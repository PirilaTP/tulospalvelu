// Terminal input bytes to Windows key events: UTF-8 characters, control keys and
// the escape sequences of xterm-compatible terminals (VT220 keypad, xterm
// modifiers, the Linux console's F1-F5), as the programs read them with
// ReadConsoleInput: virtual key code, scan code, character and modifier state.

#include "console_backend.h"

#include <string.h>

namespace {

DWORD modifier_state(int m)
{
	// xterm: parameter 1 + (Shift 1 | Alt 2 | Ctrl 4)
	DWORD s = 0;
	if (m > 1) {
		m -= 1;
		if (m & 1) s |= SHIFT_PRESSED;
		if (m & 2) s |= LEFT_ALT_PRESSED;
		if (m & 4) s |= LEFT_CTRL_PRESSED;
	}
	return s;
}

INPUT_RECORD special(WORD vk, DWORD state)
{
	bool enhanced = vk >= VK_PRIOR && vk <= VK_DOWN || vk == VK_INSERT || vk == VK_DELETE;
	return tp_key_event(vk, 0, 0, state | (enhanced ? ENHANCED_KEY : 0));
}

}	// namespace

INPUT_RECORD tp_key_for_char(uint32_t c, DWORD state)
{
	switch (c) {
		case '\r':
		case '\n':
			return tp_key_event(VK_RETURN, 0, L'\r', state);
		case '\b':
		case 0x7F:
			return tp_key_event(VK_BACK, 0, L'\b', state);
		case '\t':
			return tp_key_event(VK_TAB, 0, L'\t', state);
		case 0x1B:
			return tp_key_event(VK_ESCAPE, 0, 0x1B, state);
		case ' ':
			return tp_key_event(VK_SPACE, 0, L' ', state);
	}
	if (c >= 1 && c <= 26)	// Ctrl-A ... Ctrl-Z
		return tp_key_event((WORD)('A' + c - 1), 0, (wchar_t)c, state | LEFT_CTRL_PRESSED);
	WORD vk = 0;
	if (c >= 'a' && c <= 'z')
		vk = (WORD)(c - 'a' + 'A');
	else if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
		vk = (WORD)c;
	if (c >= 'A' && c <= 'Z')
		state |= SHIFT_PRESSED;
	return tp_key_event(vk, 0, (wchar_t)c, state);
}

// Decodes one escape sequence that starts at s (s[0] == ESC) and is n bytes or
// longer.  Returns its length, 0 if more bytes are needed, -1 if it is not a
// key sequence this knows (then ESC is taken as the Esc key).
static int decode_sequence(const unsigned char *s, int n, INPUT_RECORD *ev)
{
	if (n < 2)
		return 0;
	if (s[1] != '[' && s[1] != 'O')
		return -1;
	if (n < 3)
		return 0;
	bool ss3 = s[1] == 'O';
	// Linux console F1-F5: ESC [ [ A..E
	if (!ss3 && s[2] == '[') {
		if (n < 4)
			return 0;
		if (s[3] >= 'A' && s[3] <= 'E') {
			*ev = special((WORD)(VK_F1 + s[3] - 'A'), 0);
			return 4;
		}
		return -1;
	}
	int params[4] = { 0, 0, 0, 0 }, np = 0, i = 2;
	for (; i < n && ((s[i] >= '0' && s[i] <= '9') || s[i] == ';'); i++) {
		if (s[i] == ';') {
			if (np < 3)
				np++;
		}
		else
			params[np] = params[np] * 10 + (s[i] - '0');
	}
	if (i >= n)
		return i < 16 ? 0 : -1;
	unsigned char f = s[i];
	if (f < 0x40 || f > 0x7E)
		return -1;
	int len = i + 1;
	DWORD state = modifier_state(np >= 1 ? params[1] : (ss3 ? params[0] : 0));
	WORD vk = 0;
	switch (f) {
		case 'A': vk = VK_UP; break;
		case 'B': vk = VK_DOWN; break;
		case 'C': vk = VK_RIGHT; break;
		case 'D': vk = VK_LEFT; break;
		case 'H': vk = VK_HOME; break;
		case 'F': vk = VK_END; break;
		case 'P': vk = VK_F1; break;
		case 'Q': vk = VK_F2; break;
		case 'R': vk = VK_F3; break;
		case 'S': vk = VK_F4; break;
		case 'Z':
			*ev = tp_key_event(VK_TAB, 0, L'\t', SHIFT_PRESSED);
			return len;
		case '~':
			switch (params[0]) {
				case 1: case 7: vk = VK_HOME; break;
				case 2: vk = VK_INSERT; break;
				case 3: vk = VK_DELETE; break;
				case 4: case 8: vk = VK_END; break;
				case 5: vk = VK_PRIOR; break;
				case 6: vk = VK_NEXT; break;
				case 11: case 12: case 13: case 14: case 15:
					vk = (WORD)(VK_F1 + params[0] - 11); break;
				case 17: case 18: case 19: case 20: case 21:
					vk = (WORD)(VK_F6 + params[0] - 17); break;
				case 23: vk = VK_F11; break;
				case 24: vk = VK_F12; break;
				default: return len;	// a key nobody uses here: dropped
			}
			break;
		default:
			return len;	// mouse, focus and other reports: dropped
	}
	*ev = special(vk, state);
	return len;
}

// Length of the UTF-8 sequence starting with b (1 for a byte that starts none).
static int utf8_length(unsigned char b)
{
	return b < 0x80 ? 1 : (b & 0xE0) == 0xC0 ? 2 : (b & 0xF0) == 0xE0 ? 3 : (b & 0xF8) == 0xF0 ? 4 : 1;
}

static uint32_t utf8_value(const unsigned char *s, int len)
{
	if (len == 1)
		return s[0];
	uint32_t c = s[0] & (0x7F >> len);
	for (int k = 1; k < len; k++)
		c = (c << 6) | (s[k] & 0x3F);
	return c;
}

void tp_keys_feed(TpKeyDecoder *d, const unsigned char *bytes, int n, bool flush,
                  INPUT_RECORD *out, int max, int *count)
{
	for (int i = 0; i < n; i++) {
		if (d->n < (int)sizeof(d->buf))
			d->buf[d->n++] = bytes[i];
	}
	int pos = 0;
	while (pos < d->n && *count < max) {
		const unsigned char *s = d->buf + pos;
		int left = d->n - pos;
		if (s[0] == 0x1B) {
			INPUT_RECORD ev;
			int len = decode_sequence(s, left, &ev);
			if (len > 0) {
				out[(*count)++] = ev;
				pos += len;
				continue;
			}
			if (len == 0 && !flush)
				break;	// wait for the rest
			if (left >= 2 && s[1] != 0x1B && s[1] != '[' && s[1] != 'O') {
				// Alt + character
				int ulen = utf8_length(s[1]);
				if (ulen > left - 1 && !flush)
					break;
				if (ulen > left - 1)
					ulen = left - 1;
				out[(*count)++] = tp_key_for_char(utf8_value(s + 1, ulen), LEFT_ALT_PRESSED);
				pos += 1 + ulen;
				continue;
			}
			out[(*count)++] = tp_key_for_char(0x1B, 0);
			pos++;
			continue;
		}
		int len = utf8_length(s[0]);
		if (len > left) {
			if (!flush)
				break;
			len = 1;
		}
		out[(*count)++] = tp_key_for_char(utf8_value(s, len), 0);
		pos += len;
	}
	memmove(d->buf, d->buf + pos, d->n - pos);
	d->n -= pos;
}
