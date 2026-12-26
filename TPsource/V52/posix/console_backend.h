// The console of the POSIX build: what console.cpp (the Windows console API) and
// the back end that connects it to the outside world share.
//
// console.cpp keeps the screen buffer and the input queue and implements the API
// on them.  The back end (console_stdio.cpp) shows the buffer and produces key
// events: on a terminal through terminal.cpp, otherwise from the bytes of
// standard input, with the screen only in the TP_CONSOLE_DUMP file.

#ifndef TP_POSIX_CONSOLE_BACKEND_H
#define TP_POSIX_CONSOLE_BACKEND_H

#include <windows.h>

// The screen buffer, read by the back end under tp_console_lock.
struct TpScreen {
	int width, height;
	CHAR_INFO *cells;	// width * height, UnicodeChar holds the character
	COORD cursor;
	bool cursor_visible;
};

void tp_console_lock(void);
void tp_console_unlock(void);
const TpScreen *tp_console_screen(void);

// Back end: called by console.cpp.
void tp_backend_start(void);	// once, before the first use
void tp_backend_changed(int top, int bottom);	// rows top..bottom were written
void tp_backend_title(const wchar_t *title);
void tp_backend_exit(void);	// the program ends now: put the terminal back
// Waits up to timeout_ms (-1: no limit) for input and appends the key events.
// Returns false if no more input will ever come.
bool tp_backend_read(INPUT_RECORD *events, int max, int *count, int timeout_ms);

// Runs the SetConsoleCtrlHandler handlers for event (CTRL_C_EVENT, ...);
// returns whether one of them took it.
BOOL tp_console_ctrl_event(DWORD event);

// Whether Ctrl-C is a signal (ENABLE_PROCESSED_INPUT) rather than a key.
bool tp_console_processed_input(void);

// For back ends: a key event as Windows reports it, with scan code and both chars.
INPUT_RECORD tp_key_event(WORD vk, WORD scan, wchar_t ch, DWORD ctrl_state);
// The PC keyboard scan code (set 1) of a virtual key; letters and digits too.
WORD tp_scan_code(WORD vk);

// keys.cpp: input bytes to key events.  Bytes of an unfinished escape or UTF-8
// sequence wait in the decoder for the next call; flush takes them as they are
// (after a pause, a lone ESC is the Esc key).  A call may bring at most as many
// bytes as buf has room for (sizeof(buf) - n); the rest would be dropped.
struct TpKeyDecoder {
	unsigned char buf[64];
	int n;
};
void tp_keys_feed(TpKeyDecoder *d, const unsigned char *bytes, int n, bool flush,
                  INPUT_RECORD *out, int max, int *count);
INPUT_RECORD tp_key_for_char(uint32_t c, DWORD state);

// terminal.cpp: the console on an ANSI terminal, used when standard input and
// output are terminals.
bool tp_term_open(void);	// false: not a terminal, nothing done
void tp_term_close(void);
void tp_term_changed(int top, int bottom);
void tp_term_title(const wchar_t *title);
bool tp_term_read(INPUT_RECORD *events, int max, int *count, int timeout_ms);
// For the screen dump: the character shown for a cell (control characters as
// the glyphs of code page 437, as a Windows console shows them).
uint32_t tp_display_char(uint32_t c);

#endif
