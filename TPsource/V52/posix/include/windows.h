/*
 * windows.h for the POSIX build: the part of the Windows API the console programs
 * use, on top of POSIX.  Read posix/README.md first.
 *
 * Declarations only, apart from trivial one-liners; the code is in
 * posix/win32compat.cpp (files, time, text, sockets, threads) and posix/console.cpp
 * (the console).  What is missing on purpose fails at run time with an error code,
 * not silently: serial ports, printers, WinHTTP.
 *
 * Sizes follow Windows, not the host: DWORD and LONG are 32 bits as on Win32.
 * wchar_t is 4 bytes here and 2 on Windows; see README.md for what that means.
 */
#ifndef TP_POSIX_WINDOWS_H
#define TP_POSIX_WINDOWS_H

#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <pthread.h>
#include <strings.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <errno.h>

/* Generic names (CreateFile, MessageBox, ...) follow UNICODE as on Windows:
   CreateFileW in a Unicode project (tputilv2, the programs), CreateFileA in dbboxm. */

/* ---- Calling conventions and keywords ---------------------------------- */
#define __fastcall
#define _fastcall
#define __stdcall
#define _stdcall
#define __cdecl
#define _cdecl
#ifndef cdecl
#define cdecl
#endif
#define WINAPI
#define APIENTRY
#define CALLBACK
#define __declspec(x)
#define near
#define far
#define huge

/* ---- Types ------------------------------------------------------------- */
typedef int BOOL;
typedef unsigned char BYTE;
typedef uint16_t WORD;
typedef uint32_t DWORD;
typedef int32_t LONG;
typedef unsigned long ULONG; /* as in include/tptype.h */
typedef unsigned int UINT;
typedef short SHORT;
typedef unsigned short USHORT;
typedef char CHAR;
typedef wchar_t WCHAR;
typedef wchar_t TCHAR;
typedef int64_t LONGLONG;
typedef uint64_t ULONGLONG;
typedef int64_t __int64;
/* basetsd.h; the same types as include/tptype.h gives these names */
typedef signed char INT8;
typedef unsigned char UINT8;
typedef short INT16;
typedef unsigned short UINT16;
typedef int INT32;
typedef unsigned int UINT32;
typedef int64_t INT64;
typedef uint64_t UINT64;
typedef int INT;
typedef unsigned char UCHAR;
typedef void *HANDLE;
typedef void *LPVOID;
typedef const void *LPCVOID;
typedef void *HWND, *HMENU, *HFONT, *HDC, *HINSTANCE, *HMODULE, *HGDIOBJ;
typedef char *LPSTR;
typedef const char *LPCSTR;
typedef wchar_t *LPWSTR, *LPTSTR;
typedef const wchar_t *LPCWSTR, *LPCTSTR;
typedef DWORD *LPDWORD;
typedef BOOL *PBOOL;
typedef uint32_t COLORREF;
typedef uintptr_t WPARAM;
typedef intptr_t LPARAM;
typedef intptr_t LRESULT;
typedef uintptr_t SIZE_T;

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define MAX_PATH 260
#define MAXDWORD 0xffffffffu
#define INFINITE 0xffffffffu

#define TEXT(x) L##x
#define _T(x) L##x
#define MAKEWORD(a, b) ((WORD)(((BYTE)(a)) | (((WORD)((BYTE)(b))) << 8)))
#define LOWORD(l) ((WORD)((uintptr_t)(l) & 0xffff))
#define HIWORD(l) ((WORD)(((uintptr_t)(l) >> 16) & 0xffff))
#define RGB(r, g, b) ((COLORREF)(((BYTE)(r) | ((WORD)((BYTE)(g)) << 8)) | (((DWORD)(BYTE)(b)) << 16)))
#define ZeroMemory(p, n) memset((p), 0, (n))
#define FillMemory(p, n, v) memset((p), (v), (n))
#define CopyMemory(d, s, n) memcpy((d), (s), (n))
#define MulDiv(a, b, c) ((int)(((int64_t)(a) * (int64_t)(b)) / (c)))
#ifndef NOMINMAX
#ifndef max
#define max(a, b) (((a) > (b)) ? (a) : (b))
#endif
#ifndef min
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif
#endif

/* ---- Errors ------------------------------------------------------------- */
/* GetLastError returns errno: the programs only show the number or compare with 0. */
DWORD GetLastError(void);
void SetLastError(DWORD err);
#define ERROR_SUCCESS 0
#define ERROR_FILE_NOT_FOUND ENOENT
#define ERROR_ACCESS_DENIED EACCES
#define ERROR_NOT_SUPPORTED ENOTSUP

#define FORMAT_MESSAGE_ALLOCATE_BUFFER 0x100
#define FORMAT_MESSAGE_IGNORE_INSERTS 0x200
#define FORMAT_MESSAGE_FROM_SYSTEM 0x1000
#define MAKELANGID(p, s) 0
#define LANG_NEUTRAL 0
#define SUBLANG_DEFAULT 0
#define SUBLANG_ENGLISH_US 0
DWORD FormatMessageW(DWORD flags, LPCVOID source, DWORD id, DWORD lang, LPWSTR buf, DWORD size, va_list *args);
DWORD FormatMessageA(DWORD flags, LPCVOID source, DWORD id, DWORD lang, LPSTR buf, DWORD size, va_list *args);
#ifdef UNICODE
#define FormatMessage FormatMessageW
#else
#define FormatMessage FormatMessageA
#endif
void *LocalFree(void *p);

/* ---- Files -------------------------------------------------------------- */
#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define FILE_SHARE_READ 1
#define FILE_SHARE_WRITE 2
#define CREATE_NEW 1
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define OPEN_ALWAYS 4
#define TRUNCATE_EXISTING 5
#define FILE_ATTRIBUTE_NORMAL 0x80
#define FILE_FLAG_WRITE_THROUGH 0x80000000u
#define FILE_FLAG_OVERLAPPED 0x40000000u
#define FILE_BEGIN 0
#define FILE_CURRENT 1
#define FILE_END 2
#define INVALID_SET_FILE_POINTER ((DWORD)-1)
#define INVALID_FILE_SIZE ((DWORD)-1)

typedef struct _SECURITY_ATTRIBUTES { DWORD nLength; LPVOID lpSecurityDescriptor; BOOL bInheritHandle; } SECURITY_ATTRIBUTES, *LPSECURITY_ATTRIBUTES;
typedef struct _OVERLAPPED { uintptr_t Internal, InternalHigh; DWORD Offset, OffsetHigh; HANDLE hEvent; } OVERLAPPED, *LPOVERLAPPED;

HANDLE CreateFileA(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disposition, DWORD flags, HANDLE templ);
HANDLE CreateFileW(LPCWSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disposition, DWORD flags, HANDLE templ);
#ifdef UNICODE
#define CreateFile CreateFileW
#else
#define CreateFile CreateFileA
#endif
BOOL CloseHandle(HANDLE h);
BOOL ReadFile(HANDLE h, LPVOID buf, DWORD len, LPDWORD read, LPOVERLAPPED ov);
BOOL WriteFile(HANDLE h, LPCVOID buf, DWORD len, LPDWORD written, LPOVERLAPPED ov);
DWORD SetFilePointer(HANDLE h, LONG dist, LONG *dist_high, DWORD method);
DWORD GetFileSize(HANDLE h, LPDWORD high);
BOOL FlushFileBuffers(HANDLE h);
DWORD GetCurrentDirectoryW(DWORD size, LPWSTR buf);
DWORD GetCurrentDirectoryA(DWORD size, LPSTR buf);
#ifdef UNICODE
#define GetCurrentDirectory GetCurrentDirectoryW
#else
#define GetCurrentDirectory GetCurrentDirectoryA
#endif
BOOL SetCurrentDirectoryW(LPCWSTR dir);
#ifdef UNICODE
#define SetCurrentDirectory SetCurrentDirectoryW
#else
#define SetCurrentDirectory SetCurrentDirectoryA
#endif
BOOL CreateDirectoryW(LPCWSTR dir, LPSECURITY_ATTRIBUTES sa);
#ifdef UNICODE
#define CreateDirectory CreateDirectoryW
#else
#define CreateDirectory CreateDirectoryA
#endif
BOOL DeleteFileW(LPCWSTR name);
#ifdef UNICODE
#define DeleteFile DeleteFileW
#else
#define DeleteFile DeleteFileA
#endif
BOOL CopyFileW(LPCWSTR from, LPCWSTR to, BOOL fail_if_exists);
#ifdef UNICODE
#define CopyFile CopyFileW
#else
#define CopyFile CopyFileA
#endif
BOOL MoveFileW(LPCWSTR from, LPCWSTR to);
#ifdef UNICODE
#define MoveFile MoveFileW
#else
#define MoveFile MoveFileA
#endif

/* A HANDLE from CreateFile wraps a file descriptor; these convert. */
int tp_handle_fd(HANDLE h);
HANDLE tp_fd_handle(int fd);

/* ---- Time --------------------------------------------------------------- */
typedef struct _SYSTEMTIME {
	WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds;
} SYSTEMTIME, *LPSYSTEMTIME;
typedef struct _FILETIME { DWORD dwLowDateTime, dwHighDateTime; } FILETIME, *LPFILETIME;
typedef struct _TIME_ZONE_INFORMATION {
	LONG Bias;
	WCHAR StandardName[32];
	SYSTEMTIME StandardDate;
	LONG StandardBias;
	WCHAR DaylightName[32];
	SYSTEMTIME DaylightDate;
	LONG DaylightBias;
} TIME_ZONE_INFORMATION, *LPTIME_ZONE_INFORMATION;
#define TIME_ZONE_ID_INVALID ((DWORD)0xFFFFFFFF)
#define TIME_ZONE_ID_UNKNOWN 0
#define TIME_ZONE_ID_STANDARD 1
#define TIME_ZONE_ID_DAYLIGHT 2

void GetSystemTime(LPSYSTEMTIME st);
void GetLocalTime(LPSYSTEMTIME st);
void GetSystemTimeAsFileTime(LPFILETIME ft);
BOOL SystemTimeToFileTime(const SYSTEMTIME *st, LPFILETIME ft);
BOOL FileTimeToSystemTime(const FILETIME *ft, LPSYSTEMTIME st);
DWORD GetTimeZoneInformation(LPTIME_ZONE_INFORMATION tz);
BOOL TzSpecificLocalTimeToSystemTime(const TIME_ZONE_INFORMATION *tz, const SYSTEMTIME *local, LPSYSTEMTIME utc);
BOOL SystemTimeToTzSpecificLocalTime(const TIME_ZONE_INFORMATION *tz, const SYSTEMTIME *utc, LPSYSTEMTIME local);
DWORD GetTickCount(void);
ULONGLONG GetTickCount64(void);
void Sleep(DWORD ms);

/* ---- Threads and locks -------------------------------------------------- */
/* CRITICAL_SECTION is re-entrant on Windows, so it is a recursive mutex here. */
typedef pthread_mutex_t CRITICAL_SECTION, *LPCRITICAL_SECTION;
void InitializeCriticalSection(LPCRITICAL_SECTION cs);
void DeleteCriticalSection(LPCRITICAL_SECTION cs);
void EnterCriticalSection(LPCRITICAL_SECTION cs);
void LeaveCriticalSection(LPCRITICAL_SECTION cs);
BOOL TryEnterCriticalSection(LPCRITICAL_SECTION cs);

typedef DWORD (*LPTHREAD_START_ROUTINE)(LPVOID);
HANDLE CreateThread(LPSECURITY_ATTRIBUTES sa, SIZE_T stack, LPTHREAD_START_ROUTINE fn, LPVOID arg, DWORD flags, LPDWORD id);
DWORD GetCurrentThreadId(void);
#define GetCurrentProcess() ((HANDLE)0)
/* Waits for a thread to end or an event to be set (CreateEvent). */
DWORD WaitForSingleObject(HANDLE h, DWORD ms);
#define WAIT_OBJECT_0 0
#define WAIT_TIMEOUT 258
#define WAIT_FAILED 0xffffffffu
BOOL SetThreadPriority(HANDLE h, int prio);
#define THREAD_PRIORITY_NORMAL 0
#define THREAD_PRIORITY_ABOVE_NORMAL 1
#define THREAD_PRIORITY_HIGHEST 2
#define THREAD_PRIORITY_TIME_CRITICAL 15
#define GetCurrentThread() ((HANDLE)0)

/* Events: unnamed, auto-reset or manual-reset, as the programs use them. */
HANDLE CreateEventW(LPSECURITY_ATTRIBUTES sa, BOOL manual, BOOL initial, LPCWSTR name);
HANDLE CreateEventA(LPSECURITY_ATTRIBUTES sa, BOOL manual, BOOL initial, LPCSTR name);
#define CreateEvent CreateEventW
BOOL SetEvent(HANDLE h);
BOOL ResetEvent(HANDLE h);

/* Interlocked operations: full barriers, as on Windows. */
static inline LONG InterlockedIncrement(volatile LONG *p) { return __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedDecrement(volatile LONG *p) { return __atomic_sub_fetch(p, 1, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedExchange(volatile LONG *p, LONG v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedCompareExchange(volatile LONG *p, LONG v, LONG cmp)
{
	__atomic_compare_exchange_n(p, &cmp, v, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
	return cmp;   /* the value before, as on Windows */
}

/* ---- Text conversion ---------------------------------------------------- */
#define CP_ACP 0
#define CP_OEMCP 1
#define CP_UTF8 65001
#define MB_PRECOMPOSED 1
#define WC_NO_BEST_FIT_CHARS 0x400
/* Code page CP_ACP means Windows-1252 and CP_OEMCP 850, as on a Finnish Windows. */
int MultiByteToWideChar(UINT cp, DWORD flags, LPCSTR mb, int mblen, LPWSTR wc, int wclen);
int WideCharToMultiByte(UINT cp, DWORD flags, LPCWSTR wc, int wclen, LPSTR mb, int mblen, LPCSTR defchar, PBOOL used);

/* ---- Message boxes and the rest of the GUI the console programs touch ---- */
#define MB_OK 0x0
#define MB_OKCANCEL 0x1
#define MB_YESNOCANCEL 0x3
#define MB_YESNO 0x4
#define MB_ICONHAND 0x10
#define MB_ICONERROR 0x10
#define MB_ICONQUESTION 0x20
#define MB_ICONEXCLAMATION 0x30
#define MB_ICONWARNING 0x30
#define MB_ICONINFORMATION 0x40
#define MB_SYSTEMMODAL 0x1000
#define MB_TASKMODAL 0x2000
#define MB_SETFOREGROUND 0x10000
#define MB_TOPMOST 0x40000
#define IDOK 1
#define IDCANCEL 2
#define IDYES 6
#define IDNO 7
/* Written to standard error; the answer is the default button (OK / Yes). */
int MessageBoxW(HWND w, LPCWSTR text, LPCWSTR caption, UINT type);
int MessageBoxA(HWND w, LPCSTR text, LPCSTR caption, UINT type);
#ifdef UNICODE
#define MessageBox MessageBoxW
#else
#define MessageBox MessageBoxA
#endif
BOOL MessageBeep(UINT type);
BOOL Beep(DWORD freq, DWORD ms);
#define SendMessage(w, m, wp, lp) ((LRESULT)0)
#define SendMessageW SendMessage
#define SC_CLOSE 0xF060
#define MF_BYCOMMAND 0x0
#define MF_BYPOSITION 0x400
#define GetSystemMenu(w, revert) ((HMENU)0)
#define DeleteMenu(m, pos, flags) (FALSE)
#define RemoveMenu(m, pos, flags) (FALSE)
#define GetMenuItemCount(m) (0)
#define GetMenuStringW(m, item, buf, max, flags) (0)
#define GetMenuStringA(m, item, buf, max, flags) (0)
#define GetMenuString(m, item, buf, max, flags) (0)
#define GetModuleHandle(name) ((HMODULE)0)
#define GetModuleHandleW GetModuleHandle
#define GetProcAddress(m, name) ((void *)0)

/* Windows version: the programs only print it. */
typedef struct _OSVERSIONINFOW {
	DWORD dwOSVersionInfoSize, dwMajorVersion, dwMinorVersion, dwBuildNumber, dwPlatformId;
	WCHAR szCSDVersion[128];
} OSVERSIONINFOW, OSVERSIONINFO, *LPOSVERSIONINFOW, *LPOSVERSIONINFO;
typedef struct _OSVERSIONINFOEXW {
	DWORD dwOSVersionInfoSize, dwMajorVersion, dwMinorVersion, dwBuildNumber, dwPlatformId;
	WCHAR szCSDVersion[128];
	WORD wServicePackMajor, wServicePackMinor, wSuiteMask;
	BYTE wProductType, wReserved;
} OSVERSIONINFOEXW, OSVERSIONINFOEX, *LPOSVERSIONINFOEXW, *LPOSVERSIONINFOEX;
BOOL GetVersionExW(LPOSVERSIONINFOW info);
#define GetVersionEx(p) GetVersionExW((LPOSVERSIONINFOW)(p))
DWORD GetVersion(void);

/* ---- Serial ports: not supported yet, CreateFile on COMn fails ------------ */
typedef struct _DCB {
	DWORD DCBlength, BaudRate;
	DWORD fBinary : 1, fParity : 1, fOutxCtsFlow : 1, fOutxDsrFlow : 1, fDtrControl : 2,
	      fDsrSensitivity : 1, fTXContinueOnXoff : 1, fOutX : 1, fInX : 1, fErrorChar : 1,
	      fNull : 1, fRtsControl : 2, fAbortOnError : 1, fDummy2 : 17;
	WORD wReserved, XonLim, XoffLim;
	BYTE ByteSize, Parity, StopBits;
	char XonChar, XoffChar, ErrorChar, EofChar, EvtChar;
	WORD wReserved1;
} DCB, *LPDCB;
typedef struct _COMMTIMEOUTS {
	DWORD ReadIntervalTimeout, ReadTotalTimeoutMultiplier, ReadTotalTimeoutConstant,
	      WriteTotalTimeoutMultiplier, WriteTotalTimeoutConstant;
} COMMTIMEOUTS, *LPCOMMTIMEOUTS;
typedef struct _COMSTAT { DWORD fFlags; DWORD cbInQue, cbOutQue; } COMSTAT, *LPCOMSTAT;
#define NOPARITY 0
#define ODDPARITY 1
#define EVENPARITY 2
#define ONESTOPBIT 0
#define TWOSTOPBITS 2
#define CBR_9600 9600
#define CBR_19200 19200
#define CBR_38400 38400
#define CBR_57600 57600
#define CBR_115200 115200
#define DTR_CONTROL_DISABLE 0
#define DTR_CONTROL_ENABLE 1
#define RTS_CONTROL_DISABLE 0
#define RTS_CONTROL_ENABLE 1
#define SETRTS 3
#define CLRRTS 4
#define SETDTR 5
#define CLRDTR 6
#define EV_RXCHAR 0x0001
#define EV_CTS 0x0008
#define MS_CTS_ON 0x0010
#define PURGE_TXABORT 0x0001
#define PURGE_RXABORT 0x0002
#define PURGE_TXCLEAR 0x0004
#define PURGE_RXCLEAR 0x0008
BOOL BuildCommDCBW(LPCWSTR def, LPDCB dcb);
BOOL BuildCommDCBA(LPCSTR def, LPDCB dcb);
#ifdef UNICODE
#define BuildCommDCB BuildCommDCBW
#else
#define BuildCommDCB BuildCommDCBA
#endif
BOOL GetCommState(HANDLE h, LPDCB dcb);
BOOL SetCommState(HANDLE h, LPDCB dcb);
BOOL GetCommTimeouts(HANDLE h, LPCOMMTIMEOUTS t);
BOOL SetCommTimeouts(HANDLE h, LPCOMMTIMEOUTS t);
BOOL SetCommMask(HANDLE h, DWORD mask);
BOOL WaitCommEvent(HANDLE h, LPDWORD mask, LPOVERLAPPED ov);
BOOL GetCommModemStatus(HANDLE h, LPDWORD status);
BOOL ClearCommError(HANDLE h, LPDWORD errors, LPCOMSTAT stat);
BOOL PurgeComm(HANDLE h, DWORD flags);
BOOL SetupComm(HANDLE h, DWORD in, DWORD out);
BOOL EscapeCommFunction(HANDLE h, DWORD func);

/* ---- Sockets: Winsock names for the BSD socket API ----------------------- */
typedef int SOCKET;
#define INVALID_SOCKET (-1)
#define SOCKET_ERROR (-1)
#define closesocket close
#define ioctlsocket ioctl
typedef struct WSAData { WORD wVersion, wHighVersion; char szDescription[257], szSystemStatus[129]; unsigned short iMaxSockets, iMaxUdpDg; char *lpVendorInfo; } WSADATA, *LPWSADATA;
int WSAStartup(WORD version, LPWSADATA data);
int WSACleanup(void);
/* Returns errno as the Winsock code (EADDRINUSE -> WSAEADDRINUSE = 10048, ...): the
   programs compare with these numbers and some of their own codes (98, 99) would
   collide with Linux errno values. */
int WSAGetLastError(void);
void WSASetLastError(int err);
int tp_wsa_error(int posix_errno);
#define SD_RECEIVE SHUT_RD
#define SD_SEND SHUT_WR
#define SD_BOTH SHUT_RDWR
#define WSAEINTR 10004
#define WSAEACCES 10013
#define WSAEFAULT 10014
#define WSAEINVAL 10022
#define WSAEMFILE 10024
#define WSAEWOULDBLOCK 10035
#define WSAEINPROGRESS 10036
#define WSAEALREADY 10037
#define WSAENOTSOCK 10038
#define WSAEDESTADDRREQ 10039
#define WSAEMSGSIZE 10040
#define WSAEPROTOTYPE 10041
#define WSAENOPROTOOPT 10042
#define WSAEPROTONOSUPPORT 10043
#define WSAEOPNOTSUPP 10045
#define WSAEPFNOSUPPORT 10046
#define WSAEAFNOSUPPORT 10047
#define WSAEADDRINUSE 10048
#define WSAEADDRNOTAVAIL 10049
#define WSAENETDOWN 10050
#define WSAENETUNREACH 10051
#define WSAENETRESET 10052
#define WSAECONNABORTED 10053
#define WSAECONNRESET 10054
#define WSAENOBUFS 10055
#define WSAEISCONN 10056
#define WSAENOTCONN 10057
#define WSAESHUTDOWN 10058
#define WSAETIMEDOUT 10060
#define WSAECONNREFUSED 10061
#define WSAEHOSTDOWN 10064
#define WSAEHOSTUNREACH 10065
#define WSANOTINITIALISED 10093

/* ---- The C run-time library's Microsoft extensions ----------------------- */
#include "msvcrt.h"

/* ---- The console -------------------------------------------------------- */
#include "wincon.h"

/* ---- GDI and the print spooler (not implemented) -------------------------- */
#include "wingdi.h"

#endif
