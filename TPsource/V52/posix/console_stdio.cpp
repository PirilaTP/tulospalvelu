// Console back end without a terminal: the bytes of standard input (UTF-8) become
// key events, one per character, and the screen is not shown.  Enough to run the
// programs from a script or a test; posix/README.md tells what it does not do.
//
// TP_CONSOLE_DUMP=<file>: the screen is written to that file as UTF-8 text after
// every change, so that a script can see what the program shows.

#include "console_backend.h"

#include <poll.h>

#include <string>

#undef fopen	// TP_CONSOLE_DUMP is a native path

static const char *dump_file;

void tp_backend_start(void)
{
	dump_file = getenv("TP_CONSOLE_DUMP");
	if (dump_file && !*dump_file)
		dump_file = NULL;
}

static void put_utf8(std::string &out, uint32_t c)
{
	if (c < 0x80)
		out += (char)c;
	else if (c < 0x800) {
		out += (char)(0xC0 | (c >> 6));
		out += (char)(0x80 | (c & 0x3F));
	}
	else {
		out += (char)(0xE0 | ((c >> 12) & 0x0F));
		out += (char)(0x80 | ((c >> 6) & 0x3F));
		out += (char)(0x80 | (c & 0x3F));
	}
}

// Called with the console locked.  Written to a temporary file and renamed, so a
// reader never sees half a screen.
void tp_backend_changed(int, int)
{
	if (!dump_file)
		return;
	const TpScreen *s = tp_console_screen();
	std::string text;
	for (int y = 0; y < s->height; y++) {
		std::string line;
		for (int x = 0; x < s->width; x++) {
			wchar_t c = s->cells[y * s->width + x].Char.UnicodeChar;
			put_utf8(line, c < 0x20 ? ' ' : (uint32_t)c);
		}
		size_t end = line.find_last_not_of(' ');
		if (end != std::string::npos)
			text += line.substr(0, end + 1);
		text += '\n';
	}
	std::string tmp = std::string(dump_file) + ".tmp";
	FILE *f = fopen(tmp.c_str(), "wb");
	if (!f)
		return;
	fwrite(text.data(), 1, text.size(), f);
	fclose(f);
	rename(tmp.c_str(), dump_file);
}

void tp_backend_title(const wchar_t *) {}

static INPUT_RECORD key_for_char(uint32_t c)
{
	switch (c) {
		case '\r':
		case '\n':
			return tp_key_event(VK_RETURN, 0, L'\r', 0);
		case '\b':
		case 0x7F:
			return tp_key_event(VK_BACK, 0, L'\b', 0);
		case '\t':
			return tp_key_event(VK_TAB, 0, L'\t', 0);
		case 0x1B:
			return tp_key_event(VK_ESCAPE, 0, 0x1B, 0);
		case ' ':
			return tp_key_event(VK_SPACE, 0, L' ', 0);
	}
	if (c < 0x20)	// Ctrl-A ... Ctrl-Z
		return tp_key_event((WORD)('A' + c - 1), 0, (wchar_t)c, LEFT_CTRL_PRESSED);
	WORD vk = 0;
	if (c >= 'a' && c <= 'z')
		vk = (WORD)(c - 'a' + 'A');
	else if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
		vk = (WORD)c;
	return tp_key_event(vk, 0, (wchar_t)c, c >= 'A' && c <= 'Z' ? SHIFT_PRESSED : 0);
}

bool tp_backend_read(INPUT_RECORD *events, int max, int *count, int timeout_ms)
{
	static unsigned char pending[8];
	static int npending;
	*count = 0;
	struct pollfd p = { 0, POLLIN, 0 };
	int r = poll(&p, 1, timeout_ms);
	if (r <= 0)
		return true;
	unsigned char buf[256];
	ssize_t n = read(0, buf, sizeof(buf) < (size_t)max ? sizeof(buf) : (size_t)max);
	if (n <= 0)
		return false;
	for (ssize_t i = 0; i < n && *count < max; i++) {
		pending[npending++] = buf[i];
		unsigned char b = pending[0];
		int need = b < 0x80 ? 1 : (b & 0xE0) == 0xC0 ? 2 : (b & 0xF0) == 0xE0 ? 3 : (b & 0xF8) == 0xF0 ? 4 : 1;
		if (npending < need)
			continue;
		uint32_t c = need == 1 ? b : (uint32_t)(b & (0x7F >> need));
		for (int k = 1; k < need; k++)
			c = (c << 6) | (pending[k] & 0x3F);
		npending = 0;
		events[(*count)++] = key_for_char(c);
	}
	return true;
}
