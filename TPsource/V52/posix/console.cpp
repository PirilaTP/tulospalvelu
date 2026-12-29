// The Windows console API of the POSIX build (include/wincon.h).
//
// One screen buffer of CHAR_INFO cells and one input queue, as a Windows console
// has.  The functions here behave as their Windows namesakes on that state; the
// back end (console_backend.h) shows the buffer and fills the queue.
//
// Characters are kept as Unicode.  The narrow (A) functions convert with the
// console code page, which the programs set to 850 (SetConsoleOutputCP): the
// tputilv2 screen routines write OEM bytes, as they did in DOS.

#include "console_backend.h"

#include <deque>
#include <vector>

#include "codepages.inc"

namespace {

#ifdef PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP
pthread_mutex_t lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;	// glibc
#else
pthread_mutex_t lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;	// macOS
#endif

struct State {
	TpScreen screen;
	std::vector<CHAR_INFO> cells;
	WORD attr;
	UINT cp_in, cp_out;
	DWORD in_mode, out_mode;
	std::deque<INPUT_RECORD> input;
	bool eof;
	std::vector<PHANDLER_ROUTINE> handlers;
	bool started;
} con;

// Fixed values for GetStdHandle; WriteFile on them goes to the console.
char std_in_tag, std_out_tag, std_err_tag;
HANDLE const STD_IN = (HANDLE)&std_in_tag;
HANDLE const STD_OUT = (HANDLE)&std_out_tag;
HANDLE const STD_ERR = (HANDLE)&std_err_tag;

struct Guard {
	Guard() { tp_console_lock(); }
	~Guard() { tp_console_unlock(); }
};

void resize(int w, int h)
{
	std::vector<CHAR_INFO> cells(w * h);
	for (size_t i = 0; i < cells.size(); i++) {
		cells[i].Char.UnicodeChar = L' ';
		cells[i].Attributes = 7;
	}
	for (int y = 0; y < h && y < con.screen.height; y++)
		for (int x = 0; x < w && x < con.screen.width; x++)
			cells[y * w + x] = con.cells[y * con.screen.width + x];
	con.cells.swap(cells);
	con.screen.width = w;
	con.screen.height = h;
	con.screen.cells = con.cells.data();
	if (con.screen.cursor.X >= w)
		con.screen.cursor.X = w - 1;
	if (con.screen.cursor.Y >= h)
		con.screen.cursor.Y = h - 1;
}

void start()
{
	if (con.started)
		return;
	con.started = true;
	con.attr = 7;
	con.cp_in = con.cp_out = 850;
	con.in_mode = ENABLE_PROCESSED_INPUT | ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT;
	con.out_mode = ENABLE_PROCESSED_OUTPUT | ENABLE_WRAP_AT_EOL_OUTPUT;
	con.screen.cursor_visible = true;
	resize(80, 25);
	tp_backend_start();
}

bool is_console(HANDLE h) { return h == STD_IN || h == STD_OUT || h == STD_ERR; }

wchar_t from_cp(UINT cp, char c)
{
	unsigned char b = (unsigned char)c;
	if (b < 0x80)
		return b;
	return cp == 1252 || cp == CP_ACP ? cp1252_high[b - 0x80] : cp850_high[b - 0x80];
}

char to_cp(UINT cp, wchar_t c)
{
	if (c < 0x80)
		return (char)c;
	const uint16_t *t = cp == 1252 || cp == CP_ACP ? cp1252_high : cp850_high;
	for (int i = 0; i < 128; i++)
		if (t[i] == c)
			return (char)(0x80 + i);
	return '?';
}

CHAR_INFO *cell(int x, int y) { return &con.cells[y * con.screen.width + x]; }

bool in_screen(COORD c) { return c.X >= 0 && c.Y >= 0 && c.X < con.screen.width && c.Y < con.screen.height; }

// Clips region to the screen and to a buffer of size with origin from.
bool clip(COORD size, COORD from, SMALL_RECT *region)
{
	if (region->Left < 0) region->Left = 0;
	if (region->Top < 0) region->Top = 0;
	if (region->Right >= con.screen.width) region->Right = (SHORT)(con.screen.width - 1);
	if (region->Bottom >= con.screen.height) region->Bottom = (SHORT)(con.screen.height - 1);
	if (region->Right - region->Left >= size.X - from.X) region->Right = (SHORT)(region->Left + size.X - from.X - 1);
	if (region->Bottom - region->Top >= size.Y - from.Y) region->Bottom = (SHORT)(region->Top + size.Y - from.Y - 1);
	return region->Left <= region->Right && region->Top <= region->Bottom;
}

BOOL write_output(const CHAR_INFO *buf, COORD size, COORD from, PSMALL_RECT region, bool narrow)
{
	Guard g;
	start();
	if (!clip(size, from, region))
		return TRUE;
	for (int y = region->Top; y <= region->Bottom; y++)
		for (int x = region->Left; x <= region->Right; x++) {
			const CHAR_INFO &src = buf[(from.Y + y - region->Top) * size.X + from.X + x - region->Left];
			CHAR_INFO *dst = cell(x, y);
			dst->Char.UnicodeChar = narrow ? from_cp(con.cp_out, src.Char.AsciiChar) : src.Char.UnicodeChar;
			dst->Attributes = src.Attributes;
		}
	tp_backend_changed(region->Top, region->Bottom);
	return TRUE;
}

BOOL read_output(PCHAR_INFO buf, COORD size, COORD from, PSMALL_RECT region, bool narrow)
{
	Guard g;
	start();
	if (!clip(size, from, region))
		return TRUE;
	for (int y = region->Top; y <= region->Bottom; y++)
		for (int x = region->Left; x <= region->Right; x++) {
			CHAR_INFO &dst = buf[(from.Y + y - region->Top) * size.X + from.X + x - region->Left];
			const CHAR_INFO *src = cell(x, y);
			if (narrow) {
				dst.Char.UnicodeChar = 0;
				dst.Char.AsciiChar = to_cp(con.cp_out, src->Char.UnicodeChar);
			}
			else
				dst.Char.UnicodeChar = src->Char.UnicodeChar;
			dst.Attributes = src->Attributes;
		}
	return TRUE;
}

// Writes characters at the cursor as a stream (WriteConsole, WriteFile on stdout).
void write_stream(const wchar_t *s, DWORD n)
{
	int top = con.screen.cursor.Y, bottom = top;
	for (DWORD i = 0; i < n; i++) {
		wchar_t c = s[i];
		COORD &cur = con.screen.cursor;
		if (c == L'\r')
			cur.X = 0;
		else if (c == L'\n') {
			cur.X = 0;
			cur.Y++;
		}
		else if (c == L'\b') {
			if (cur.X > 0)
				cur.X--;
		}
		else if (c == L'\t')
			cur.X = (SHORT)((cur.X / 8 + 1) * 8);
		else {
			CHAR_INFO *ce = cell(cur.X, cur.Y);
			ce->Char.UnicodeChar = c;
			ce->Attributes = con.attr;
			cur.X++;
		}
		if (cur.X >= con.screen.width) {
			cur.X = 0;
			cur.Y++;
		}
		if (cur.Y >= con.screen.height) {
			int w = con.screen.width;
			memmove(&con.cells[0], &con.cells[w], (con.cells.size() - w) * sizeof(CHAR_INFO));
			for (int x = 0; x < w; x++) {
				cell(x, con.screen.height - 1)->Char.UnicodeChar = L' ';
				cell(x, con.screen.height - 1)->Attributes = con.attr;
			}
			cur.Y = (SHORT)(con.screen.height - 1);
			top = 0;
		}
		if (cur.Y > bottom)
			bottom = cur.Y;
	}
	tp_backend_changed(top, bottom);
}

// Moves events from the back end to the queue; waits up to timeout_ms if empty.
void fill_input(int timeout_ms)
{
	if (!con.input.empty() || con.eof)
		return;
	INPUT_RECORD ev[64];
	int n = 0;
	tp_console_unlock();
	bool more = tp_backend_read(ev, 64, &n, timeout_ms);
	tp_console_lock();
	for (int i = 0; i < n; i++)
		con.input.push_back(ev[i]);
	if (!more)
		con.eof = true;
}

void to_narrow_event(INPUT_RECORD *r)
{
	if (r->EventType == KEY_EVENT) {
		wchar_t c = r->Event.KeyEvent.uChar.UnicodeChar;
		r->Event.KeyEvent.uChar.UnicodeChar = 0;
		r->Event.KeyEvent.uChar.AsciiChar = to_cp(con.cp_in, c);
	}
}

BOOL read_input(PINPUT_RECORD buf, DWORD n, LPDWORD nread, bool narrow, bool remove, bool wait)
{
	Guard g;
	start();
	if (nread)
		*nread = 0;
	if (n == 0)
		return TRUE;
	if (wait) {
		while (con.input.empty()) {
			if (con.eof) {
				// Windows consoles never end; neither does this one.
				tp_console_unlock();
				Sleep(1000);
				tp_console_lock();
				continue;
			}
			fill_input(-1);
		}
	}
	else
		fill_input(0);
	DWORD k = 0;
	for (; k < n && k < con.input.size(); k++) {
		buf[k] = con.input[k];
		if (narrow)
			to_narrow_event(&buf[k]);
	}
	if (remove)
		con.input.erase(con.input.begin(), con.input.begin() + k);
	if (nread)
		*nread = k;
	return TRUE;
}

}	// namespace

// ---------------------------------------------------------------------------
// Shared with the back end

void tp_console_lock(void) { pthread_mutex_lock(&lock); }
void tp_console_unlock(void) { pthread_mutex_unlock(&lock); }
const TpScreen *tp_console_screen(void) { return &con.screen; }
bool tp_console_processed_input(void) { return (con.in_mode & ENABLE_PROCESSED_INPUT) != 0; }

WORD tp_scan_code(WORD vk)
{
	static const struct { WORD vk, scan; } table[] = {
		{ VK_ESCAPE, 1 }, { VK_BACK, 14 }, { VK_TAB, 15 }, { VK_RETURN, 28 }, { VK_SPACE, 57 },
		{ VK_F1, 59 }, { VK_F2, 60 }, { VK_F3, 61 }, { VK_F4, 62 }, { VK_F5, 63 }, { VK_F6, 64 },
		{ VK_F7, 65 }, { VK_F8, 66 }, { VK_F9, 67 }, { VK_F10, 68 }, { VK_F11, 87 }, { VK_F12, 88 },
		{ VK_HOME, 71 }, { VK_UP, 72 }, { VK_PRIOR, 73 }, { VK_LEFT, 75 }, { VK_RIGHT, 77 },
		{ VK_END, 79 }, { VK_DOWN, 80 }, { VK_NEXT, 81 }, { VK_INSERT, 82 }, { VK_DELETE, 83 },
	};
	for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++)
		if (table[i].vk == vk)
			return table[i].scan;
	static const char letters[] = "QWERTYUIOP\0\0\0\0ASDFGHJKL\0\0\0\0\0ZXCVBNM";
	if (vk >= 'A' && vk <= 'Z')
		for (int i = 0; i < (int)sizeof(letters); i++)
			if (letters[i] == vk)
				return (WORD)(16 + i);
	if (vk >= '1' && vk <= '9')
		return (WORD)(vk - '1' + 2);
	if (vk == '0')
		return 11;
	return 0;
}

INPUT_RECORD tp_key_event(WORD vk, WORD scan, wchar_t ch, DWORD ctrl_state)
{
	INPUT_RECORD r;
	memset(&r, 0, sizeof(r));
	r.EventType = KEY_EVENT;
	r.Event.KeyEvent.bKeyDown = TRUE;
	r.Event.KeyEvent.wRepeatCount = 1;
	r.Event.KeyEvent.wVirtualKeyCode = vk;
	r.Event.KeyEvent.wVirtualScanCode = scan ? scan : tp_scan_code(vk);
	r.Event.KeyEvent.uChar.UnicodeChar = ch;
	r.Event.KeyEvent.dwControlKeyState = ctrl_state;
	return r;
}

// ---------------------------------------------------------------------------
// The API

HANDLE GetStdHandle(DWORD which)
{
	if (which == STD_INPUT_HANDLE)
		return STD_IN;
	if (which == STD_OUTPUT_HANDLE)
		return STD_OUT;
	if (which == STD_ERROR_HANDLE)
		return STD_ERR;
	return INVALID_HANDLE_VALUE;
}

BOOL AllocConsole(void) { return TRUE; }
BOOL FreeConsole(void) { return TRUE; }
HWND GetConsoleWindow(void) { return NULL; }

BOOL SetConsoleCtrlHandler(PHANDLER_ROUTINE handler, BOOL add)
{
	Guard g;
	if (handler && add)
		con.handlers.push_back(handler);
	return TRUE;
}

// Called by the back end on Ctrl-C or when the terminal goes away.  Returns
// whether a handler took the event; otherwise the caller ends the program.
BOOL tp_console_ctrl_event(DWORD event)
{
	std::vector<PHANDLER_ROUTINE> handlers;
	{
		Guard g;
		handlers = con.handlers;
	}
	for (size_t i = handlers.size(); i-- > 0;)
		if (handlers[i](event))
			return TRUE;
	return FALSE;
}

BOOL SetConsoleTitleW(LPCWSTR title)
{
	Guard g;
	start();
	tp_backend_title(title);
	return TRUE;
}

BOOL SetConsoleTitleA(LPCSTR title)
{
	wchar_t w[512];
	MultiByteToWideChar(CP_ACP, 0, title, -1, w, 512);
	return SetConsoleTitleW(w);
}

BOOL SetConsoleCP(UINT cp) { Guard g; con.cp_in = cp; return TRUE; }
BOOL SetConsoleOutputCP(UINT cp) { Guard g; con.cp_out = cp; return TRUE; }
UINT GetConsoleCP(void) { Guard g; start(); return con.cp_in; }
UINT GetConsoleOutputCP(void) { Guard g; start(); return con.cp_out; }

BOOL GetConsoleMode(HANDLE h, LPDWORD mode)
{
	Guard g;
	start();
	if (!is_console(h))
		return FALSE;
	*mode = h == STD_IN ? con.in_mode : con.out_mode;
	return TRUE;
}

BOOL SetConsoleMode(HANDLE h, DWORD mode)
{
	Guard g;
	start();
	if (!is_console(h))
		return FALSE;
	(h == STD_IN ? con.in_mode : con.out_mode) = mode;
	return TRUE;
}

BOOL GetConsoleScreenBufferInfo(HANDLE h, PCONSOLE_SCREEN_BUFFER_INFO info)
{
	Guard g;
	start();
	if (!is_console(h))
		return FALSE;
	info->dwSize.X = (SHORT)con.screen.width;
	info->dwSize.Y = (SHORT)con.screen.height;
	info->dwCursorPosition = con.screen.cursor;
	info->wAttributes = con.attr;
	info->srWindow.Left = 0;
	info->srWindow.Top = 0;
	info->srWindow.Right = (SHORT)(con.screen.width - 1);
	info->srWindow.Bottom = (SHORT)(con.screen.height - 1);
	info->dwMaximumWindowSize = GetLargestConsoleWindowSize(h);
	return TRUE;
}

BOOL SetConsoleScreenBufferSize(HANDLE h, COORD size)
{
	Guard g;
	start();
	if (!is_console(h) || size.X < 1 || size.Y < 1 || size.X > 500 || size.Y > 500)
		return FALSE;
	resize(size.X, size.Y);
	tp_backend_changed(0, size.Y - 1);
	return TRUE;
}

BOOL SetConsoleWindowInfo(HANDLE h, BOOL, const SMALL_RECT *) { return is_console(h); }

COORD GetLargestConsoleWindowSize(HANDLE)
{
	COORD c;
	c.X = 200;
	c.Y = 100;
	return c;
}

BOOL SetConsoleCursorPosition(HANDLE h, COORD pos)
{
	Guard g;
	start();
	if (!is_console(h) || !in_screen(pos))
		return FALSE;
	con.screen.cursor = pos;
	tp_backend_changed(pos.Y, pos.Y);
	return TRUE;
}

BOOL GetConsoleCursorInfo(HANDLE h, PCONSOLE_CURSOR_INFO info)
{
	Guard g;
	start();
	info->dwSize = 25;
	info->bVisible = con.screen.cursor_visible;
	return is_console(h);
}

BOOL SetConsoleCursorInfo(HANDLE h, const CONSOLE_CURSOR_INFO *info)
{
	Guard g;
	start();
	con.screen.cursor_visible = info->bVisible != 0;
	tp_backend_changed(con.screen.cursor.Y, con.screen.cursor.Y);
	return is_console(h);
}

BOOL SetConsoleTextAttribute(HANDLE h, WORD attr)
{
	Guard g;
	start();
	con.attr = attr;
	return is_console(h);
}

BOOL WriteConsoleOutputW(HANDLE, const CHAR_INFO *buf, COORD size, COORD from, PSMALL_RECT region) { return write_output(buf, size, from, region, false); }
BOOL WriteConsoleOutputA(HANDLE, const CHAR_INFO *buf, COORD size, COORD from, PSMALL_RECT region) { return write_output(buf, size, from, region, true); }
BOOL ReadConsoleOutputW(HANDLE, PCHAR_INFO buf, COORD size, COORD from, PSMALL_RECT region) { return read_output(buf, size, from, region, false); }
BOOL ReadConsoleOutputA(HANDLE, PCHAR_INFO buf, COORD size, COORD from, PSMALL_RECT region) { return read_output(buf, size, from, region, true); }

static BOOL write_chars(const wchar_t *chars, const char *narrow, DWORD n, COORD at, LPDWORD written)
{
	Guard g;
	start();
	DWORD k = 0;
	if (in_screen(at)) {
		int pos = at.Y * con.screen.width + at.X;
		for (; k < n && pos < (int)con.cells.size(); k++, pos++)
			con.cells[pos].Char.UnicodeChar = chars ? chars[k] : from_cp(con.cp_out, narrow[k]);
		tp_backend_changed(at.Y, (pos - 1) / con.screen.width);
	}
	if (written)
		*written = k;
	return TRUE;
}

BOOL WriteConsoleOutputCharacterW(HANDLE, LPCWSTR chars, DWORD n, COORD at, LPDWORD written) { return write_chars(chars, NULL, n, at, written); }
BOOL WriteConsoleOutputCharacterA(HANDLE, LPCSTR chars, DWORD n, COORD at, LPDWORD written) { return write_chars(NULL, chars, n, at, written); }

BOOL WriteConsoleOutputAttribute(HANDLE, const WORD *attrs, DWORD n, COORD at, LPDWORD written)
{
	Guard g;
	start();
	DWORD k = 0;
	if (in_screen(at)) {
		int pos = at.Y * con.screen.width + at.X;
		for (; k < n && pos < (int)con.cells.size(); k++, pos++)
			con.cells[pos].Attributes = attrs[k];
		tp_backend_changed(at.Y, (pos - 1) / con.screen.width);
	}
	if (written)
		*written = k;
	return TRUE;
}

static BOOL fill(bool chars, wchar_t ch, WORD attr, DWORD n, COORD at, LPDWORD written)
{
	Guard g;
	start();
	DWORD k = 0;
	if (in_screen(at)) {
		int pos = at.Y * con.screen.width + at.X;
		for (; k < n && pos < (int)con.cells.size(); k++, pos++) {
			if (chars)
				con.cells[pos].Char.UnicodeChar = ch;
			else
				con.cells[pos].Attributes = attr;
		}
		tp_backend_changed(at.Y, (pos - 1) / con.screen.width);
	}
	if (written)
		*written = k;
	return TRUE;
}

BOOL FillConsoleOutputCharacterW(HANDLE, WCHAR ch, DWORD n, COORD at, LPDWORD written) { return fill(true, ch, 0, n, at, written); }

BOOL FillConsoleOutputCharacterA(HANDLE, CHAR ch, DWORD n, COORD at, LPDWORD written)
{
	wchar_t w;
	{
		Guard g;
		start();
		w = from_cp(con.cp_out, ch);
	}
	return fill(true, w, 0, n, at, written);
}

BOOL FillConsoleOutputAttribute(HANDLE, WORD attr, DWORD n, COORD at, LPDWORD written) { return fill(false, 0, attr, n, at, written); }

BOOL ScrollConsoleScreenBufferW(HANDLE, const SMALL_RECT *scroll, const SMALL_RECT *clip_rect, COORD dest, const CHAR_INFO *fill_cell)
{
	Guard g;
	start();
	SMALL_RECT src = *scroll;
	COORD size;
	size.X = (SHORT)(src.Right - src.Left + 1);
	size.Y = (SHORT)(src.Bottom - src.Top + 1);
	if (size.X <= 0 || size.Y <= 0)
		return TRUE;
	std::vector<CHAR_INFO> copy(size.X * size.Y);
	COORD origin = { 0, 0 };
	SMALL_RECT r = src;
	read_output(copy.data(), size, origin, &r, false);
	for (int y = src.Top; y <= src.Bottom; y++)
		for (int x = src.Left; x <= src.Right; x++) {
			COORD c = { (SHORT)x, (SHORT)y };
			if (!in_screen(c))
				continue;
			if (clip_rect && (x < clip_rect->Left || x > clip_rect->Right || y < clip_rect->Top || y > clip_rect->Bottom))
				continue;
			cell(x, y)->Char.UnicodeChar = fill_cell->Char.UnicodeChar;
			cell(x, y)->Attributes = fill_cell->Attributes;
		}
	for (int y = 0; y < size.Y; y++)
		for (int x = 0; x < size.X; x++) {
			COORD c = { (SHORT)(dest.X + x), (SHORT)(dest.Y + y) };
			if (!in_screen(c))
				continue;
			if (clip_rect && (c.X < clip_rect->Left || c.X > clip_rect->Right || c.Y < clip_rect->Top || c.Y > clip_rect->Bottom))
				continue;
			*cell(c.X, c.Y) = copy[y * size.X + x];
		}
	tp_backend_changed(0, con.screen.height - 1);
	return TRUE;
}

BOOL WriteConsoleW(HANDLE h, const void *buf, DWORD n, LPDWORD written, LPVOID)
{
	Guard g;
	start();
	write_stream((const wchar_t *)buf, n);
	if (written)
		*written = n;
	return is_console(h);
}

BOOL WriteConsoleA(HANDLE h, const void *buf, DWORD n, LPDWORD written, LPVOID)
{
	Guard g;
	start();
	std::vector<wchar_t> w(n);
	for (DWORD i = 0; i < n; i++)
		w[i] = from_cp(con.cp_out, ((const char *)buf)[i]);
	write_stream(w.data(), n);
	if (written)
		*written = n;
	return is_console(h);
}

BOOL ReadConsoleInputW(HANDLE, PINPUT_RECORD buf, DWORD n, LPDWORD nread) { return read_input(buf, n, nread, false, true, true); }
BOOL ReadConsoleInputA(HANDLE, PINPUT_RECORD buf, DWORD n, LPDWORD nread) { return read_input(buf, n, nread, true, true, true); }
BOOL PeekConsoleInputW(HANDLE, PINPUT_RECORD buf, DWORD n, LPDWORD nread) { return read_input(buf, n, nread, false, false, false); }
BOOL PeekConsoleInputA(HANDLE, PINPUT_RECORD buf, DWORD n, LPDWORD nread) { return read_input(buf, n, nread, true, false, false); }

BOOL GetNumberOfConsoleInputEvents(HANDLE, LPDWORD n)
{
	Guard g;
	start();
	fill_input(0);
	*n = (DWORD)con.input.size();
	return TRUE;
}

BOOL FlushConsoleInputBuffer(HANDLE)
{
	Guard g;
	start();
	fill_input(0);
	con.input.clear();
	return TRUE;
}

// Line input: the characters of key events up to Enter.
BOOL ReadConsoleW(HANDLE h, LPVOID buf, DWORD n, LPDWORD nread, LPVOID)
{
	wchar_t *out = (wchar_t *)buf;
	DWORD k = 0;
	while (k < n) {
		INPUT_RECORD r;
		DWORD got;
		if (!ReadConsoleInputW(h, &r, 1, &got) || !got)
			break;
		if (r.EventType != KEY_EVENT || !r.Event.KeyEvent.bKeyDown || !r.Event.KeyEvent.uChar.UnicodeChar)
			continue;
		wchar_t c = r.Event.KeyEvent.uChar.UnicodeChar;
		out[k++] = c;
		if (c == L'\r') {
			if (k < n)
				out[k++] = L'\n';
			break;
		}
	}
	if (nread)
		*nread = k;
	return TRUE;
}

// _exit as the programs call it: the terminal is put back first.
#undef _exit
void tp_exit_now(int code)
{
	tp_backend_exit();
	::_exit(code);
}

// conio.h
int _kbhit(void)
{
	Guard g;
	start();
	fill_input(0);
	for (size_t i = 0; i < con.input.size(); i++)
		if (con.input[i].EventType == KEY_EVENT && con.input[i].Event.KeyEvent.bKeyDown)
			return 1;
	return 0;
}

wint_t _getwch(void)
{
	for (;;) {
		INPUT_RECORD r;
		DWORD got;
		ReadConsoleInputW(STD_IN, &r, 1, &got);
		if (got && r.EventType == KEY_EVENT && r.Event.KeyEvent.bKeyDown && r.Event.KeyEvent.uChar.UnicodeChar)
			return r.Event.KeyEvent.uChar.UnicodeChar;
	}
}

int _getch(void)
{
	wint_t c = _getwch();
	Guard g;
	return (unsigned char)to_cp(con.cp_in, (wchar_t)c);
}

static_assert(sizeof(CHAR_INFO) == 4, "CHAR_INFO must be 4 bytes as on Windows");
