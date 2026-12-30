// The console back end: on a terminal the console is shown and read there
// (terminal.cpp); otherwise the bytes of standard input (UTF-8, with the escape
// sequences of a terminal for function and arrow keys) become key events and the
// screen is not shown.  posix/README.md tells more.
//
// TP_CONSOLE_DUMP=<file>: the screen is written to that file as UTF-8 text after
// every change, so that a script can see what the program shows.
// TP_CONSOLE=stdio: read standard input even if it is a terminal.

#include "console_backend.h"

#include <poll.h>

#include <string>

#undef fopen	// TP_CONSOLE_DUMP is a native path

static const char *dump_file;
static bool terminal;

void tp_backend_start(void)
{
	dump_file = getenv("TP_CONSOLE_DUMP");
	if (dump_file && !*dump_file)
		dump_file = NULL;
	const char *mode = getenv("TP_CONSOLE");
	if (!mode || strcmp(mode, "stdio") != 0)
		terminal = tp_term_open();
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
static void dump(void);

void tp_backend_changed(int top, int bottom)
{
	if (terminal)
		tp_term_changed(top, bottom);
	if (dump_file)
		dump();
}

static void dump(void)
{
	const TpScreen *s = tp_console_screen();
	std::string text;
	for (int y = 0; y < s->height; y++) {
		std::string line;
		for (int x = 0; x < s->width; x++) {
			wchar_t c = s->cells[y * s->width + x].Char.UnicodeChar;
			put_utf8(line, c == 0 ? ' ' : tp_display_char(c));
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

void tp_backend_title(const wchar_t *title)
{
	if (terminal)
		tp_term_title(title);
}

void tp_backend_exit(void)
{
	if (terminal)
		tp_term_close();
}

bool tp_backend_read(INPUT_RECORD *events, int max, int *count, int timeout_ms)
{
	if (terminal)
		return tp_term_read(events, max, count, timeout_ms);
	static TpKeyDecoder decoder;
	*count = 0;
	struct pollfd p = { 0, POLLIN, 0 };
	if (poll(&p, 1, decoder.n ? 50 : timeout_ms) <= 0) {
		// A pause after an unfinished sequence: take what there is (a lone ESC).
		if (decoder.n)
			tp_keys_feed(&decoder, NULL, 0, true, events, max, count);
		return true;
	}
	// Read no more than the decoder has room for: it keeps the bytes of an
	// unfinished sequence, and what does not fit would be lost.
	int room = (int)sizeof(decoder.buf) - decoder.n;
	if (room <= 0) {
		tp_keys_feed(&decoder, NULL, 0, true, events, max, count);
		return true;
	}
	unsigned char buf[sizeof(decoder.buf)];
	ssize_t n = read(0, buf, room);
	if (n <= 0) {
		tp_keys_feed(&decoder, NULL, 0, true, events, max, count);
		return false;
	}
	tp_keys_feed(&decoder, buf, (int)n, false, events, max, count);
	return true;
}
