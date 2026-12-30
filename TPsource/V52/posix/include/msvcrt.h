/*
 * The Microsoft extensions of the C run-time library that the programs use, for the
 * POSIX build.  Included from windows.h and from the io.h, process.h, ... stand-ins.
 *
 * Two differences need more than a new name:
 *
 *  - Wide printf and scanf.  In Microsoft's swprintf, swscanf and fwprintf a plain
 *    %s or %c takes a wide argument; in ISO C it takes a narrow one.  The wrappers
 *    below rewrite the format (%s -> %ls, %c -> %lc, %S -> %s, %I64d -> %lld) and
 *    accept both the two-argument Microsoft form swprintf(buf, fmt, ...) and the
 *    ISO form swprintf(buf, size, fmt, ...).
 *  - Two-argument wcstok, which keeps its position in thread-local state.
 *
 * File names: wide names are converted to UTF-8 and a backslash becomes a slash,
 * so "kisa\\KILP.DAT" opens kisa/KILP.DAT.
 */
#ifndef TP_POSIX_MSVCRT_H
#define TP_POSIX_MSVCRT_H

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <cwctype>
#include <ctime>
#include <cerrno>
#include <fcntl.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

/* ---- Low-level I/O (io.h) ------------------------------------------------ */
#ifndef O_BINARY
#define O_BINARY 0
#endif
#ifndef O_TEXT
#define O_TEXT 0
#endif
#define _O_BINARY O_BINARY
#define _O_TEXT O_TEXT
#define _O_RDONLY O_RDONLY
#define _O_WRONLY O_WRONLY
#define _O_RDWR O_RDWR
#define _O_CREAT O_CREAT
#define _O_TRUNC O_TRUNC
#define _O_APPEND O_APPEND
#define _O_EXCL O_EXCL
#ifndef S_IREAD
#define S_IREAD S_IRUSR
#endif
#ifndef S_IWRITE
#define S_IWRITE S_IWUSR
#endif
#define _S_IREAD S_IREAD
#define _S_IWRITE S_IWRITE
#define SH_DENYNO 0x40
#define _SH_DENYNO SH_DENYNO

int _open(const char *name, int flags, ...);
int _wopen(const wchar_t *name, int flags, ...);
int _creat(const char *name, int mode);
#define _read read
#define _write write
#define _close close
#define _lseek lseek
#define _tell(fd) lseek((fd), 0, SEEK_CUR)
#define _lseeki64 lseek
#define _commit fsync
#define _dup dup
#define _fileno fileno
#define _fdopen fdopen
#define _access access
#define _unlink unlink
#define _isatty isatty
long _filelength(int fd);
int64_t _filelengthi64(int fd);
int _chsize(int fd, long size);
FILE *_wfopen(const wchar_t *name, const wchar_t *mode);
int _wfopen_s(FILE **f, const wchar_t *name, const wchar_t *mode);
FILE *_wfdopen(int fd, const wchar_t *mode);
int _wrename(const wchar_t *from, const wchar_t *to);
int _wremove(const wchar_t *name);
#define _wunlink _wremove
int _waccess(const wchar_t *name, int mode);
int _wmkdir(const wchar_t *name);
int _mkdir(const char *name);
int _wchdir(const wchar_t *name);
wchar_t *_wgetcwd(wchar_t *buf, int size);
#define _getcwd getcwd
#define _chdir chdir

/* fopen with a Windows file name (Windows-1252, '\\' as separator, any case). */
FILE *tp_fopen(const char *name, const char *mode);
#define fopen tp_fopen

/* Converts a wide file name to a native path: UTF-8, '\\' -> '/'.  Returns out. */
char *tp_native_path(const wchar_t *name, char *out, size_t size);
/* The same for a narrow (Windows-1252) name. */
char *tp_native_path_a(const char *name, char *out, size_t size);

/* ---- Numbers to text and back ------------------------------------------- */
#define _wtoi(s) ((int)wcstol((s), NULL, 10))
#define _wtol(s) wcstol((s), NULL, 10)
#define _wtof(s) wcstod((s), NULL)
#define _wtoi64(s) wcstoll((s), NULL, 10)
#define _atoi64(s) atoll(s)
char *_itoa(int value, char *buf, int radix);
char *_ltoa(long value, char *buf, int radix);
char *_ultoa(unsigned long value, char *buf, int radix);
char *_i64toa(int64_t value, char *buf, int radix);
wchar_t *_itow(int value, wchar_t *buf, int radix);
wchar_t *_ltow(long value, wchar_t *buf, int radix);
wchar_t *_ultow(unsigned long value, wchar_t *buf, int radix);
wchar_t *_i64tow(int64_t value, wchar_t *buf, int radix);
#define itoa _itoa
#define ltoa _ltoa
static inline unsigned long _lrotl(unsigned long v, int n) { uint32_t x = (uint32_t)v; n &= 31; return (uint32_t)((x << n) | (x >> ((32 - n) & 31))); }
static inline unsigned long _lrotr(unsigned long v, int n) { uint32_t x = (uint32_t)v; n &= 31; return (uint32_t)((x >> n) | (x << ((32 - n) & 31))); }
void _swab(const char *from, char *to, int n);

/* ---- Characters and time -------------------------------------------------- */
#ifndef __APPLE__	/* macOS has it in wctype.h */
static inline int iswascii(wint_t c) { return c < 0x80; }
#endif
static inline int localtime_s(struct tm *out, const time_t *t) { return localtime_r(t, out) ? 0 : errno; }
static inline int gmtime_s(struct tm *out, const time_t *t) { return gmtime_r(t, out) ? 0 : errno; }

/* ---- Strings -------------------------------------------------------------- */
#define stricmp strcasecmp
#define _stricmp strcasecmp
#define strnicmp strncasecmp
#define _strnicmp strncasecmp
#define _wcsicmp wcscasecmp
#define wcsicmp wcscasecmp
#define _wcsnicmp wcsncasecmp
#define wcsnicmp wcsncasecmp
#define _strdup strdup
#define _wcsdup wcsdup
char *_strupr(char *s);
char *_strlwr(char *s);
wchar_t *_wcsupr(wchar_t *s);
wchar_t *_wcslwr(wchar_t *s);
#define strupr _strupr
#define strlwr _strlwr
#define _snprintf snprintf
#define _vsnprintf vsnprintf

/* Two-argument wcstok (Microsoft's non-conforming form) next to the ISO one. */
wchar_t *tp_wcstok(wchar_t *s, const wchar_t *delim);
static inline wchar_t *tp_wcstok(wchar_t *s, const wchar_t *delim, wchar_t **state) { return ::wcstok(s, delim, state); }
#define wcstok tp_wcstok

/* Wide printf and scanf with Microsoft format semantics, see the top of this file. */
int tp_vswprintf(wchar_t *buf, size_t size, const wchar_t *fmt, va_list ap);
int tp_swprintf(wchar_t *buf, const wchar_t *fmt, ...);
int tp_swprintf(wchar_t *buf, size_t size, const wchar_t *fmt, ...);
int tp_vswscanf(const wchar_t *buf, const wchar_t *fmt, va_list ap);
int tp_swscanf(const wchar_t *buf, const wchar_t *fmt, ...);
int tp_fwprintf(FILE *f, const wchar_t *fmt, ...);
int tp_vfwprintf(FILE *f, const wchar_t *fmt, va_list ap);
int tp_wprintf(const wchar_t *fmt, ...);
int tp_sscanf(const char *buf, const char *fmt, ...);
int tp_vsscanf(const char *buf, const char *fmt, va_list ap);
static inline int tp_vswprintf(wchar_t *buf, const wchar_t *fmt, va_list ap) { return tp_vswprintf(buf, (size_t)1 << 20, fmt, ap); }
#define swprintf tp_swprintf
#define _swprintf tp_swprintf
#define wsprintf tp_swprintf
#define wsprintfW tp_swprintf
#define _snwprintf tp_swprintf
#define vswprintf tp_vswprintf
#define _vsnwprintf tp_vswprintf
#define swscanf tp_swscanf
#define vswscanf tp_vswscanf
#define fwprintf tp_fwprintf
#define vfwprintf tp_vfwprintf
#define wprintf tp_wprintf
#define sscanf tp_sscanf
#define vsscanf tp_vsscanf

/* ---- Processes and threads (process.h) ------------------------------------ */
uintptr_t _beginthread(void (*fn)(void *), unsigned stack, void *arg);
uintptr_t _beginthread(void *(*fn)(void *), unsigned stack, void *arg);
void _endthread(void);
#define _getpid getpid
/* _exit puts the terminal back first (the programs end with _exit(0)). */
void tp_exit_now(int code);
#define _exit tp_exit_now
int _wsystem(const wchar_t *cmd);
intptr_t _wspawnl(int mode, const wchar_t *path, const wchar_t *arg0, ...);
#define _P_WAIT 0
#define _P_NOWAIT 1
#define _P_DETACH 4

/* ---- Keyboard (conio.h), served by posix/console.cpp ---------------------- */
int _kbhit(void);
int _getch(void);
wint_t _getwch(void);
#define kbhit _kbhit
#define getch _getch

#endif
