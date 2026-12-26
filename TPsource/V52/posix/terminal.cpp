// The console on an ANSI (xterm-compatible) terminal: what the Windows console
// window does for the programs on Windows.
//
// - The terminal is in raw mode on its alternate screen while the program runs,
//   and is restored when it ends, also after a crash signal.
// - A render thread draws the console screen buffer: a change marks rows dirty,
//   the thread waits a moment so that a burst of writes becomes one update, and
//   writes only the cells that differ from what is on the terminal.  Colours are
//   the 16 console colours, characters UTF-8 (the terminal must use UTF-8).
// - Input bytes become key events in keys.cpp.  Ctrl-C is a key, unless the
//   program asks for it as a signal (ENABLE_PROCESSED_INPUT): then it, and
//   SIGINT, go to the SetConsoleCtrlHandler handlers as CTRL_C_EVENT; SIGTERM and
//   SIGHUP as CTRL_CLOSE_EVENT, after which the program ends, as on Windows.
// - A smaller terminal shows the top left part of the console and says on its
//   last row how large the terminal must be; a larger one leaves the rest
//   empty.  Resizing redraws.

#include "console_backend.h"

#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <termios.h>

#include <string>
#include <vector>

#undef _exit

namespace {

struct termios saved_termios;
bool opened;
int out_fd = 1;

pthread_mutex_t render_lock = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t render_cv = PTHREAD_COND_INITIALIZER;
bool dirty, full_redraw;

// What is on the terminal now.
std::vector<CHAR_INFO> shown;
int shown_width, shown_height;
COORD shown_cursor;
bool shown_cursor_visible;
int term_rows = 25, term_cols = 80;

TpKeyDecoder decoder;

void write_all(const char *s, size_t n)
{
	while (n > 0) {
		ssize_t w = write(out_fd, s, n);
		if (w < 0) {
			if (errno == EINTR)
				continue;
			return;
		}
		s += w;
		n -= (size_t)w;
	}
}

void write_str(const char *s) { write_all(s, strlen(s)); }

const char RESTORE[] = "\033[0m\033[?7h\033[?25h\033[?1049l";

void restore(void)
{
	if (!opened)
		return;
	opened = false;
	write_all(RESTORE, sizeof(RESTORE) - 1);
	tcsetattr(0, TCSANOW, &saved_termios);
}

// Crash: put the terminal back (write and tcsetattr are async-signal-safe), then
// let the signal do what it would have done.
void crash_handler(int sig)
{
	if (opened) {
		write(out_fd, RESTORE, sizeof(RESTORE) - 1);
		tcsetattr(0, TCSANOW, &saved_termios);
	}
	signal(sig, SIG_DFL);
	raise(sig);
}

void query_size(void)
{
	struct winsize ws;
	if (ioctl(out_fd, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0 && ws.ws_col > 0) {
		term_rows = ws.ws_row;
		term_cols = ws.ws_col;
	}
}

void request_redraw(bool full)
{
	pthread_mutex_lock(&render_lock);
	dirty = true;
	if (full)
		full_redraw = true;
	pthread_cond_signal(&render_cv);
	pthread_mutex_unlock(&render_lock);
}

// Windows console colours: bit 0 blue, 1 green, 2 red, 3 intensity; ANSI: bit 0
// red, 1 green, 2 blue.
int ansi_colour(int c) { return ((c & 4) ? 1 : 0) | (c & 2) | ((c & 1) ? 4 : 0); }

void put_sgr(std::string &out, WORD attr)
{
	int fg = attr & 0x0F, bg = (attr >> 4) & 0x0F;
	char buf[32];
	snprintf(buf, sizeof(buf), "\033[0;%d;%dm",
	         (fg & 8 ? 90 : 30) + ansi_colour(fg), (bg & 8 ? 100 : 40) + ansi_colour(bg));
	out += buf;
}

void put_utf8(std::string &out, uint32_t c)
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

void render(void)
{
	std::vector<CHAR_INFO> cells;
	int w, h;
	COORD cursor;
	bool cursor_visible, full;
	pthread_mutex_lock(&render_lock);
	full = full_redraw;
	full_redraw = false;
	dirty = false;
	pthread_mutex_unlock(&render_lock);

	tp_console_lock();
	const TpScreen *s = tp_console_screen();
	w = s->width;
	h = s->height;
	cells.assign(s->cells, s->cells + w * h);
	cursor = s->cursor;
	cursor_visible = s->cursor_visible;
	tp_console_unlock();

	std::string out;
	if (full || w != shown_width || h != shown_height) {
		query_size();
		out += "\033[0m\033[2J";
		shown.assign(w * h, CHAR_INFO());
		for (size_t i = 0; i < shown.size(); i++)
			shown[i].Attributes = 0xFFFF;	// differs from every real cell
		shown_width = w;
		shown_height = h;
	}
	// A terminal smaller than the console: the top left part is drawn and the
	// last terminal row says how large the terminal must be.
	bool too_small = h > term_rows || w > term_cols;
	int rows = h < term_rows ? h : term_rows - (too_small ? 1 : 0);
	int cols = w < term_cols ? w : term_cols;
	int attr = -1;
	for (int y = 0; y < rows; y++) {
		int x = 0;
		while (x < cols) {
			const CHAR_INFO *c = &cells[y * w + x];
			CHAR_INFO *o = &shown[y * w + x];
			if (c->Char.UnicodeChar == o->Char.UnicodeChar && c->Attributes == o->Attributes) {
				x++;
				continue;
			}
			char pos[24];
			snprintf(pos, sizeof(pos), "\033[%d;%dH", y + 1, x + 1);
			out += pos;
			for (; x < cols; x++) {
				c = &cells[y * w + x];
				o = &shown[y * w + x];
				if (c->Char.UnicodeChar == o->Char.UnicodeChar && c->Attributes == o->Attributes)
					break;
				if (c->Attributes != attr) {
					put_sgr(out, c->Attributes);
					attr = c->Attributes;
				}
				put_utf8(out, tp_display_char(c->Char.UnicodeChar ? c->Char.UnicodeChar : ' '));
				*o = *c;
			}
		}
	}
	if (too_small && (full || !out.empty())) {
		char msg[160];
		snprintf(msg, sizeof(msg), " P\xC3\xA4\xC3\xA4te on %dx%d, ohjelma tarvitsee %dx%d: suurenna ikkunaa ",
		         term_cols, term_rows, w, h);
		std::string line = msg;
		// cut to the terminal width (the message is UTF-8: count characters)
		int chars = 0;
		size_t cut = 0;
		for (; cut < line.size() && chars < term_cols; cut++)
			if ((line[cut] & 0xC0) != 0x80)
				chars++;
		while (cut < line.size() && (line[cut] & 0xC0) == 0x80)
			cut++;
		char pos[24];
		snprintf(pos, sizeof(pos), "\033[%d;1H\033[0;7m", term_rows);
		out += pos;
		out += line.substr(0, cut);
		out += "\033[0m\033[K";
		attr = -1;
	}
	if (!out.empty() || cursor.X != shown_cursor.X || cursor.Y != shown_cursor.Y ||
	    cursor_visible != shown_cursor_visible) {
		char pos[40];
		bool visible = cursor_visible && cursor.X < cols && cursor.Y < rows;
		snprintf(pos, sizeof(pos), "\033[%d;%dH\033[?25%c", cursor.Y + 1, cursor.X + 1, visible ? 'h' : 'l');
		out += pos;
		shown_cursor = cursor;
		shown_cursor_visible = cursor_visible;
	}
	write_all(out.data(), out.size());
}

void *render_thread(void *)
{
	for (;;) {
		pthread_mutex_lock(&render_lock);
		while (!dirty)
			pthread_cond_wait(&render_cv, &render_lock);
		pthread_mutex_unlock(&render_lock);
		Sleep(15);	// gather a burst of writes into one update
		if (opened)
			render();
	}
	return NULL;
}

void *signal_thread(void *arg)
{
	sigset_t *set = (sigset_t *)arg;
	for (;;) {
		int sig;
		if (sigwait(set, &sig) != 0)
			continue;
		if (sig == SIGWINCH) {
			request_redraw(true);
			continue;
		}
		if (sig == SIGINT) {
			if (!tp_console_ctrl_event(CTRL_C_EVENT)) {
				restore();
				_exit(130);
			}
			continue;
		}
		// SIGTERM, SIGHUP: the console is closing.
		tp_console_ctrl_event(CTRL_CLOSE_EVENT);
		restore();
		exit(0);
	}
	return NULL;
}

}	// namespace

uint32_t tp_display_char(uint32_t c)
{
	// Code page 437 glyphs of the control characters, as a Windows console shows them.
	static const uint16_t glyph[32] = {
		0x0020, 0x263A, 0x263B, 0x2665, 0x2666, 0x2663, 0x2660, 0x2022,
		0x25D8, 0x25CB, 0x25D9, 0x2642, 0x2640, 0x266A, 0x266B, 0x263C,
		0x25BA, 0x25C4, 0x2195, 0x203C, 0x00B6, 0x00A7, 0x25AC, 0x21A8,
		0x2191, 0x2193, 0x2192, 0x2190, 0x221F, 0x2194, 0x25B2, 0x25BC,
	};
	if (c < 0x20)
		return glyph[c];
	if (c == 0x7F)
		return 0x2302;
	if (c >= 0x80 && c < 0xA0)	// C1 controls: nothing printable
		return '?';
	return c;
}

bool tp_term_open(void)
{
	if (!isatty(0) || !isatty(1))
		return false;
	const char *term = getenv("TERM");
	if (term && strcmp(term, "dumb") == 0)
		return false;
	if (tcgetattr(0, &saved_termios) != 0)
		return false;

	struct termios raw = saved_termios;
	raw.c_iflag &= ~(IXON | ICRNL | INLCR | IGNCR | ISTRIP | BRKINT);
	raw.c_lflag &= ~(ICANON | ECHO | ISIG | IEXTEN);
	raw.c_cc[VMIN] = 1;
	raw.c_cc[VTIME] = 0;
	if (tcsetattr(0, TCSAFLUSH, &raw) != 0)
		return false;
	opened = true;
	atexit(restore);
	signal(SIGSEGV, crash_handler);
	signal(SIGBUS, crash_handler);
	signal(SIGABRT, crash_handler);
	signal(SIGFPE, crash_handler);
	signal(SIGILL, crash_handler);

	// Alternate screen, no line wrap at the right edge, title.
	write_str("\033[?1049h\033[?7l\033[0m\033[2J");
	query_size();

	// Signals go to a thread of their own: the handlers the program registers
	// run outside signal context, as Windows runs them in a thread of their own.
	static sigset_t set;
	sigemptyset(&set);
	sigaddset(&set, SIGINT);
	sigaddset(&set, SIGTERM);
	sigaddset(&set, SIGHUP);
	sigaddset(&set, SIGWINCH);
	pthread_sigmask(SIG_BLOCK, &set, NULL);
	pthread_t th;
	pthread_create(&th, NULL, signal_thread, &set);
	pthread_detach(th);
	pthread_create(&th, NULL, render_thread, NULL);
	pthread_detach(th);
	request_redraw(true);
	return true;
}

void tp_term_close(void)
{
	restore();
}

void tp_term_changed(int, int) { request_redraw(false); }

void tp_term_title(const wchar_t *title)
{
	std::string out = "\033]0;";
	for (const wchar_t *p = title; p && *p; p++)
		if (*p >= 0x20)
			put_utf8(out, (uint32_t)*p);
	out += "\007";
	write_all(out.data(), out.size());
}

bool tp_term_read(INPUT_RECORD *events, int max, int *count, int timeout_ms)
{
	*count = 0;
	struct pollfd p = { 0, POLLIN, 0 };
	// After the start of an escape sequence the rest comes at once; a lone ESC
	// is the Esc key after 30 ms without more.
	if (poll(&p, 1, decoder.n ? 30 : timeout_ms) <= 0) {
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
	if (n <= 0)
		return n < 0 && (errno == EINTR || errno == EAGAIN);
	if (tp_console_processed_input()) {
		// Ctrl-C as a signal: CTRL_C_EVENT for the handlers, not a key.
		ssize_t k = 0;
		for (ssize_t i = 0; i < n; i++) {
			if (buf[i] == 0x03) {
				if (!tp_console_ctrl_event(CTRL_C_EVENT)) {
					restore();
					_exit(130);
				}
			}
			else
				buf[k++] = buf[i];
		}
		n = k;
	}
	tp_keys_feed(&decoder, buf, (int)n, false, events, max, count);
	return true;
}
