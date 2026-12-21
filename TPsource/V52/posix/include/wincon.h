/*
 * The Windows console API for the POSIX build, implemented in posix/console.cpp.
 *
 * The console is an 80 x 25 (or larger) grid of CHAR_INFO cells, as on Windows.  The
 * programs draw into it with WriteConsoleOutput* and read keys with ReadConsoleInput;
 * console.cpp keeps the grid in memory and, when standard output is a terminal,
 * shows it there with ANSI escape sequences and turns terminal input into key events.
 */
#ifndef TP_POSIX_WINCON_H
#define TP_POSIX_WINCON_H

typedef struct _COORD { SHORT X, Y; } COORD, *PCOORD;
typedef struct _SMALL_RECT { SHORT Left, Top, Right, Bottom; } SMALL_RECT, *PSMALL_RECT;
/* 4 bytes as on Windows, not 8: the programs size their screen save buffers as
   4 bytes a cell.  So the character is a UTF-16 unit, not a wchar_t. */
typedef struct _CHAR_INFO {
	union { uint16_t UnicodeChar; CHAR AsciiChar; } Char;
	WORD Attributes;
} CHAR_INFO, *PCHAR_INFO;
typedef struct _CONSOLE_SCREEN_BUFFER_INFO {
	COORD dwSize, dwCursorPosition;
	WORD wAttributes;
	SMALL_RECT srWindow;
	COORD dwMaximumWindowSize;
} CONSOLE_SCREEN_BUFFER_INFO, *PCONSOLE_SCREEN_BUFFER_INFO;
typedef struct _CONSOLE_CURSOR_INFO { DWORD dwSize; BOOL bVisible; } CONSOLE_CURSOR_INFO, *PCONSOLE_CURSOR_INFO;

typedef struct _KEY_EVENT_RECORD {
	BOOL bKeyDown;
	WORD wRepeatCount, wVirtualKeyCode, wVirtualScanCode;
	union { WCHAR UnicodeChar; CHAR AsciiChar; } uChar;
	DWORD dwControlKeyState;
} KEY_EVENT_RECORD;
typedef struct _MOUSE_EVENT_RECORD { COORD dwMousePosition; DWORD dwButtonState, dwControlKeyState, dwEventFlags; } MOUSE_EVENT_RECORD;
typedef struct _WINDOW_BUFFER_SIZE_RECORD { COORD dwSize; } WINDOW_BUFFER_SIZE_RECORD;
typedef struct _INPUT_RECORD {
	WORD EventType;
	union {
		KEY_EVENT_RECORD KeyEvent;
		MOUSE_EVENT_RECORD MouseEvent;
		WINDOW_BUFFER_SIZE_RECORD WindowBufferSizeEvent;
	} Event;
} INPUT_RECORD, *PINPUT_RECORD;
#define KEY_EVENT 0x1
#define MOUSE_EVENT 0x2
#define WINDOW_BUFFER_SIZE_EVENT 0x4
#define FOCUS_EVENT 0x10
#define MENU_EVENT 0x8

#define RIGHT_ALT_PRESSED 0x1
#define LEFT_ALT_PRESSED 0x2
#define RIGHT_CTRL_PRESSED 0x4
#define LEFT_CTRL_PRESSED 0x8
#define SHIFT_PRESSED 0x10
#define NUMLOCK_ON 0x20
#define SCROLLLOCK_ON 0x40
#define CAPSLOCK_ON 0x80
#define ENHANCED_KEY 0x100

#define VK_BACK 0x08
#define VK_TAB 0x09
#define VK_RETURN 0x0D
#define VK_SHIFT 0x10
#define VK_CONTROL 0x11
#define VK_MENU 0x12
#define VK_PAUSE 0x13
#define VK_CAPITAL 0x14
#define VK_ESCAPE 0x1B
#define VK_SPACE 0x20
#define VK_PRIOR 0x21
#define VK_NEXT 0x22
#define VK_END 0x23
#define VK_HOME 0x24
#define VK_LEFT 0x25
#define VK_UP 0x26
#define VK_RIGHT 0x27
#define VK_DOWN 0x28
#define VK_INSERT 0x2D
#define VK_DELETE 0x2E
#define VK_LWIN 0x5B
#define VK_RWIN 0x5C
#define VK_APPS 0x5D
#define VK_NUMPAD0 0x60
#define VK_MULTIPLY 0x6A
#define VK_ADD 0x6B
#define VK_SUBTRACT 0x6D
#define VK_DECIMAL 0x6E
#define VK_DIVIDE 0x6F
#define VK_F1 0x70
#define VK_F2 0x71
#define VK_F3 0x72
#define VK_F4 0x73
#define VK_F5 0x74
#define VK_F6 0x75
#define VK_F7 0x76
#define VK_F8 0x77
#define VK_F9 0x78
#define VK_F10 0x79
#define VK_F11 0x7A
#define VK_F12 0x7B
#define VK_NUMLOCK 0x90
#define VK_SCROLL 0x91
#define VK_PROCESSKEY 0xE5

#define FOREGROUND_BLUE 0x1
#define FOREGROUND_GREEN 0x2
#define FOREGROUND_RED 0x4
#define FOREGROUND_INTENSITY 0x8
#define BACKGROUND_BLUE 0x10
#define BACKGROUND_GREEN 0x20
#define BACKGROUND_RED 0x40
#define BACKGROUND_INTENSITY 0x80

#define STD_INPUT_HANDLE ((DWORD)-10)
#define STD_OUTPUT_HANDLE ((DWORD)-11)
#define STD_ERROR_HANDLE ((DWORD)-12)

#define ENABLE_PROCESSED_INPUT 0x1
#define ENABLE_LINE_INPUT 0x2
#define ENABLE_ECHO_INPUT 0x4
#define ENABLE_WINDOW_INPUT 0x8
#define ENABLE_MOUSE_INPUT 0x10
#define ENABLE_INSERT_MODE 0x20
#define ENABLE_QUICK_EDIT_MODE 0x40
#define ENABLE_EXTENDED_FLAGS 0x80
#define ENABLE_PROCESSED_OUTPUT 0x1
#define ENABLE_WRAP_AT_EOL_OUTPUT 0x2

#define CTRL_C_EVENT 0
#define CTRL_BREAK_EVENT 1
#define CTRL_CLOSE_EVENT 2
#define CTRL_LOGOFF_EVENT 5
#define CTRL_SHUTDOWN_EVENT 6
typedef BOOL (*PHANDLER_ROUTINE)(DWORD);

HANDLE GetStdHandle(DWORD which);
BOOL AllocConsole(void);
BOOL FreeConsole(void);
HWND GetConsoleWindow(void);
BOOL SetConsoleCtrlHandler(PHANDLER_ROUTINE handler, BOOL add);
BOOL SetConsoleTitleW(LPCWSTR title);
BOOL SetConsoleTitleA(LPCSTR title);
#ifdef UNICODE
#define SetConsoleTitle SetConsoleTitleW
#else
#define SetConsoleTitle SetConsoleTitleA
#endif
BOOL SetConsoleCP(UINT cp);
BOOL SetConsoleOutputCP(UINT cp);
UINT GetConsoleCP(void);
UINT GetConsoleOutputCP(void);
BOOL GetConsoleMode(HANDLE h, LPDWORD mode);
BOOL SetConsoleMode(HANDLE h, DWORD mode);

BOOL GetConsoleScreenBufferInfo(HANDLE h, PCONSOLE_SCREEN_BUFFER_INFO info);
BOOL SetConsoleScreenBufferSize(HANDLE h, COORD size);
BOOL SetConsoleWindowInfo(HANDLE h, BOOL absolute, const SMALL_RECT *window);
COORD GetLargestConsoleWindowSize(HANDLE h);
BOOL SetConsoleCursorPosition(HANDLE h, COORD pos);
BOOL GetConsoleCursorInfo(HANDLE h, PCONSOLE_CURSOR_INFO info);
BOOL SetConsoleCursorInfo(HANDLE h, const CONSOLE_CURSOR_INFO *info);
BOOL SetConsoleTextAttribute(HANDLE h, WORD attr);

BOOL WriteConsoleOutputW(HANDLE h, const CHAR_INFO *buf, COORD size, COORD from, PSMALL_RECT region);
BOOL WriteConsoleOutputA(HANDLE h, const CHAR_INFO *buf, COORD size, COORD from, PSMALL_RECT region);
#ifdef UNICODE
#define WriteConsoleOutput WriteConsoleOutputW
#else
#define WriteConsoleOutput WriteConsoleOutputA
#endif
BOOL ReadConsoleOutputW(HANDLE h, PCHAR_INFO buf, COORD size, COORD from, PSMALL_RECT region);
BOOL ReadConsoleOutputA(HANDLE h, PCHAR_INFO buf, COORD size, COORD from, PSMALL_RECT region);
#ifdef UNICODE
#define ReadConsoleOutput ReadConsoleOutputW
#else
#define ReadConsoleOutput ReadConsoleOutputA
#endif
BOOL WriteConsoleOutputCharacterW(HANDLE h, LPCWSTR chars, DWORD n, COORD at, LPDWORD written);
BOOL WriteConsoleOutputCharacterA(HANDLE h, LPCSTR chars, DWORD n, COORD at, LPDWORD written);
#ifdef UNICODE
#define WriteConsoleOutputCharacter WriteConsoleOutputCharacterW
#else
#define WriteConsoleOutputCharacter WriteConsoleOutputCharacterA
#endif
BOOL WriteConsoleOutputAttribute(HANDLE h, const WORD *attrs, DWORD n, COORD at, LPDWORD written);
BOOL FillConsoleOutputCharacterW(HANDLE h, WCHAR ch, DWORD n, COORD at, LPDWORD written);
BOOL FillConsoleOutputCharacterA(HANDLE h, CHAR ch, DWORD n, COORD at, LPDWORD written);
#ifdef UNICODE
#define FillConsoleOutputCharacter FillConsoleOutputCharacterW
#else
#define FillConsoleOutputCharacter FillConsoleOutputCharacterA
#endif
BOOL FillConsoleOutputAttribute(HANDLE h, WORD attr, DWORD n, COORD at, LPDWORD written);
BOOL ScrollConsoleScreenBufferW(HANDLE h, const SMALL_RECT *scroll, const SMALL_RECT *clip, COORD dest, const CHAR_INFO *fill);
#ifdef UNICODE
#define ScrollConsoleScreenBuffer ScrollConsoleScreenBufferW
#else
#define ScrollConsoleScreenBuffer ScrollConsoleScreenBufferA
#endif
BOOL WriteConsoleW(HANDLE h, const void *buf, DWORD n, LPDWORD written, LPVOID reserved);
BOOL WriteConsoleA(HANDLE h, const void *buf, DWORD n, LPDWORD written, LPVOID reserved);
#ifdef UNICODE
#define WriteConsole WriteConsoleW
#else
#define WriteConsole WriteConsoleA
#endif

BOOL ReadConsoleInputW(HANDLE h, PINPUT_RECORD buf, DWORD n, LPDWORD read);
BOOL ReadConsoleInputA(HANDLE h, PINPUT_RECORD buf, DWORD n, LPDWORD read);
#ifdef UNICODE
#define ReadConsoleInput ReadConsoleInputW
#else
#define ReadConsoleInput ReadConsoleInputA
#endif
BOOL PeekConsoleInputW(HANDLE h, PINPUT_RECORD buf, DWORD n, LPDWORD read);
BOOL PeekConsoleInputA(HANDLE h, PINPUT_RECORD buf, DWORD n, LPDWORD read);
#ifdef UNICODE
#define PeekConsoleInput PeekConsoleInputW
#else
#define PeekConsoleInput PeekConsoleInputA
#endif
BOOL GetNumberOfConsoleInputEvents(HANDLE h, LPDWORD n);
BOOL FlushConsoleInputBuffer(HANDLE h);
BOOL ReadConsoleW(HANDLE h, LPVOID buf, DWORD n, LPDWORD read, LPVOID control);
#ifdef UNICODE
#define ReadConsole ReadConsoleW
#else
#define ReadConsole ReadConsoleA
#endif

#endif
