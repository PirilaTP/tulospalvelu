// The console of the POSIX build: what console.cpp (the Windows console API) and
// the back end that connects it to the outside world share.
//
// console.cpp keeps the screen buffer and the input queue and implements the API
// on them.  The back end shows the buffer and produces key events; the one in
// console_stdio.cpp shows nothing and turns standard input into plain key events.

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
// Waits up to timeout_ms (-1: no limit) for input and appends the key events.
// Returns false if no more input will ever come.
bool tp_backend_read(INPUT_RECORD *events, int max, int *count, int timeout_ms);

// Runs the SetConsoleCtrlHandler handlers for event (CTRL_C_EVENT, ...);
// returns whether one of them took it.
BOOL tp_console_ctrl_event(DWORD event);

// For back ends: a key event as Windows reports it, with scan code and both chars.
INPUT_RECORD tp_key_event(WORD vk, WORD scan, wchar_t ch, DWORD ctrl_state);
// The PC keyboard scan code (set 1) of a virtual key; letters and digits too.
WORD tp_scan_code(WORD vk);

#endif
