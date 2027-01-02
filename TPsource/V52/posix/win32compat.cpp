// The Windows API and the Microsoft C run-time extensions for the POSIX build:
// files, time, threads, text conversion, sockets and printf/scanf formats.
// The console is in console.cpp.  See README.md and the headers in include/.

#include <windows.h>
#include <WinHTTP.h>

#include <dirent.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>

#include <string>

// This file implements the wrappers msvcrt.h puts in place of the C library
// names, so here the names mean the C library again.
#undef swprintf
#undef vswprintf
#undef swscanf
#undef vswscanf
#undef fwprintf
#undef vfwprintf
#undef wprintf
#undef sscanf
#undef vsscanf
#undef wcstok
#undef fopen
#undef _exit

// ---------------------------------------------------------------------------
// Handles

// A HANDLE from CreateFile, CreateThread or CreateEvent points to one of these.  The console
// handles (GetStdHandle) are separate fixed values, see console.cpp.
struct TpHandle {
	enum Kind { File = 0x46494c45, Thread = 0x54485244, Event = 0x45564e54 } kind;
	int fd;
	pthread_t thread;
	pthread_mutex_t lock;
	pthread_cond_t done_cv;
	bool done;      // thread ended, or event set
	bool manual;    // event: stays set until ResetEvent
	LPTHREAD_START_ROUTINE start;
	LPVOID arg;
};

static TpHandle *as_handle(HANDLE h, TpHandle::Kind kind)
{
	if (h == NULL || h == INVALID_HANDLE_VALUE)
		return NULL;
	TpHandle *t = (TpHandle *)h;
	return t->kind == kind ? t : NULL;
}

int tp_handle_fd(HANDLE h)
{
	TpHandle *t = as_handle(h, TpHandle::File);
	return t ? t->fd : -1;
}

HANDLE tp_fd_handle(int fd)
{
	if (fd < 0)
		return INVALID_HANDLE_VALUE;
	TpHandle *t = new TpHandle();
	t->kind = TpHandle::File;
	t->fd = fd;
	return (HANDLE)t;
}

DWORD GetLastError(void) { return (DWORD)errno; }
void SetLastError(DWORD err) { errno = (int)err; }

// ---------------------------------------------------------------------------
// File names

// Appends the UTF-8 encoding of c to out.
static void put_utf8(std::string &out, uint32_t c)
{
	if (c < 0x80)
		out += (char)c;
	else if (c < 0x800) {
		out += (char)(0xC0 | (c >> 6));
		out += (char)(0x80 | (c & 0x3F));
	}
	else if (c < 0x10000) {
		out += (char)(0xE0 | (c >> 12));
		out += (char)(0x80 | ((c >> 6) & 0x3F));
		out += (char)(0x80 | (c & 0x3F));
	}
	else {
		out += (char)(0xF0 | (c >> 18));
		out += (char)(0x80 | ((c >> 12) & 0x3F));
		out += (char)(0x80 | ((c >> 6) & 0x3F));
		out += (char)(0x80 | (c & 0x3F));
	}
}

// Windows file names are case-insensitive: data folders copied from Windows refer
// to KILP.DAT, kilp.dat and Kilp.dat alike.  If a path does not exist as written,
// each component is looked up without regard to ASCII case.
static std::string resolve_case(const std::string &path)
{
	struct stat st;
	if (path.empty() || stat(path.c_str(), &st) == 0)
		return path;
	std::string done = path[0] == '/' ? "/" : "";
	size_t pos = done.size();
	while (pos <= path.size()) {
		size_t end = path.find('/', pos);
		if (end == std::string::npos)
			end = path.size();
		std::string part = path.substr(pos, end - pos);
		if (!part.empty()) {
			std::string cand = done + part;
			if (stat(cand.c_str(), &st) != 0 && part != "." && part != "..") {
				DIR *d = opendir(done.empty() ? "." : done.c_str());
				if (d) {
					struct dirent *e;
					while ((e = readdir(d)) != NULL) {
						if (strcasecmp(e->d_name, part.c_str()) == 0) {
							cand = done + e->d_name;
							break;
						}
					}
					closedir(d);
				}
			}
			done = cand;
			if (end < path.size())
				done += '/';
		}
		else if (end < path.size() && pos != 0)
			;	// "a//b"
		pos = end + 1;
	}
	return done;
}

static std::string native_path(const wchar_t *name)
{
	std::string s;
	if (!name)
		return s;
	for (; *name; name++)
		put_utf8(s, *name == L'\\' ? L'/' : (uint32_t)*name);
	return resolve_case(s);
}

static uint32_t cp1252_to_unicode(unsigned char c);

static std::string native_path_a(const char *name)
{
	std::string s;
	if (!name)
		return s;
	for (; *name; name++)
		put_utf8(s, *name == '\\' ? '/' : cp1252_to_unicode((unsigned char)*name));
	return resolve_case(s);
}

char *tp_native_path(const wchar_t *name, char *out, size_t size)
{
	std::string s = native_path(name);
	snprintf(out, size, "%s", s.c_str());
	return out;
}

char *tp_native_path_a(const char *name, char *out, size_t size)
{
	std::string s = native_path_a(name);
	snprintf(out, size, "%s", s.c_str());
	return out;
}

// "COM1", "\\.\COM12": serial ports are not supported yet.
static bool is_device_name(const std::string &p)
{
	std::string n = p;
	if (n.compare(0, 4, "//./") == 0)
		n = n.substr(4);
	return strncasecmp(n.c_str(), "COM", 3) == 0 && n.size() > 3 && isdigit((unsigned char)n[3]);
}

// ---------------------------------------------------------------------------
// Files

static HANDLE create_file(const std::string &path, DWORD access, DWORD disposition)
{
	if (is_device_name(path)) {
		errno = ENOTSUP;
		return INVALID_HANDLE_VALUE;
	}
	int flags = 0;
	if ((access & GENERIC_READ) && (access & GENERIC_WRITE))
		flags = O_RDWR;
	else if (access & GENERIC_WRITE)
		flags = O_WRONLY;
	else
		flags = O_RDONLY;
	switch (disposition) {
		case CREATE_NEW: flags |= O_CREAT | O_EXCL; break;
		case CREATE_ALWAYS: flags |= O_CREAT | O_TRUNC; break;
		case OPEN_ALWAYS: flags |= O_CREAT; break;
		case TRUNCATE_EXISTING: flags |= O_TRUNC; break;
		default: break;
	}
	int fd = open(path.c_str(), flags, 0666);
	return tp_fd_handle(fd);
}

HANDLE CreateFileA(LPCSTR name, DWORD access, DWORD, LPSECURITY_ATTRIBUTES, DWORD disposition, DWORD, HANDLE)
{
	return create_file(native_path_a(name), access, disposition);
}

HANDLE CreateFileW(LPCWSTR name, DWORD access, DWORD, LPSECURITY_ATTRIBUTES, DWORD disposition, DWORD, HANDLE)
{
	return create_file(native_path(name), access, disposition);
}

static void *thread_handle_main(void *p);

BOOL CloseHandle(HANDLE h)
{
	if (TpHandle *t = as_handle(h, TpHandle::File)) {
		int r = close(t->fd);
		t->kind = (TpHandle::Kind)0;
		delete t;
		return r == 0;
	}
	if (TpHandle *t = as_handle(h, TpHandle::Thread)) {
		// The thread may still run; it is detached and frees nothing of ours.
		pthread_detach(t->thread);
		return TRUE;
	}
	if (TpHandle *t = as_handle(h, TpHandle::Event)) {
		t->kind = (TpHandle::Kind)0;
		pthread_cond_destroy(&t->done_cv);
		pthread_mutex_destroy(&t->lock);
		delete t;
		return TRUE;
	}
	return TRUE;
}

BOOL ReadFile(HANDLE h, LPVOID buf, DWORD len, LPDWORD nread, LPOVERLAPPED)
{
	int fd = tp_handle_fd(h);
	ssize_t r = fd < 0 ? (errno = EBADF, -1) : read(fd, buf, len);
	if (nread)
		*nread = r > 0 ? (DWORD)r : 0;
	return r >= 0;
}

BOOL WriteFile(HANDLE h, LPCVOID buf, DWORD len, LPDWORD written, LPOVERLAPPED)
{
	int fd = tp_handle_fd(h);
	ssize_t r = fd < 0 ? (errno = EBADF, -1) : write(fd, buf, len);
	if (written)
		*written = r > 0 ? (DWORD)r : 0;
	return r >= 0;
}

DWORD SetFilePointer(HANDLE h, LONG dist, LONG *dist_high, DWORD method)
{
	int fd = tp_handle_fd(h);
	int64_t off = dist_high ? (((int64_t)*dist_high) << 32) | (uint32_t)dist : (int64_t)dist;
	int whence = method == FILE_END ? SEEK_END : method == FILE_CURRENT ? SEEK_CUR : SEEK_SET;
	off_t r = fd < 0 ? (errno = EBADF, (off_t)-1) : lseek(fd, (off_t)off, whence);
	if (r < 0)
		return INVALID_SET_FILE_POINTER;
	if (dist_high)
		*dist_high = (LONG)((int64_t)r >> 32);
	return (DWORD)r;
}

DWORD GetFileSize(HANDLE h, LPDWORD high)
{
	struct stat st;
	int fd = tp_handle_fd(h);
	if (fd < 0 || fstat(fd, &st) != 0)
		return INVALID_FILE_SIZE;
	if (high)
		*high = (DWORD)((uint64_t)st.st_size >> 32);
	return (DWORD)st.st_size;
}

BOOL FlushFileBuffers(HANDLE h)
{
	int fd = tp_handle_fd(h);
	return fd >= 0 && fsync(fd) == 0;
}

static DWORD cwd_w(DWORD size, LPWSTR buf)
{
	char tmp[4096];
	if (!getcwd(tmp, sizeof(tmp)))
		return 0;
	int n = MultiByteToWideChar(CP_UTF8, 0, tmp, -1, NULL, 0);
	if (!buf || (DWORD)n > size)
		return n;
	MultiByteToWideChar(CP_UTF8, 0, tmp, -1, buf, size);
	return n - 1;
}

DWORD GetCurrentDirectoryW(DWORD size, LPWSTR buf) { return cwd_w(size, buf); }

DWORD GetCurrentDirectoryA(DWORD size, LPSTR buf)
{
	char tmp[4096];
	if (!getcwd(tmp, sizeof(tmp)))
		return 0;
	DWORD n = (DWORD)strlen(tmp);
	if (!buf || n + 1 > size)
		return n + 1;
	strcpy(buf, tmp);
	return n;
}

BOOL SetCurrentDirectoryW(LPCWSTR dir) { return chdir(native_path(dir).c_str()) == 0; }
BOOL CreateDirectoryW(LPCWSTR dir, LPSECURITY_ATTRIBUTES) { return mkdir(native_path(dir).c_str(), 0777) == 0; }
BOOL DeleteFileW(LPCWSTR name) { return unlink(native_path(name).c_str()) == 0; }
BOOL MoveFileW(LPCWSTR from, LPCWSTR to) { return rename(native_path(from).c_str(), native_path(to).c_str()) == 0; }

BOOL CopyFileW(LPCWSTR from, LPCWSTR to, BOOL fail_if_exists)
{
	int in = open(native_path(from).c_str(), O_RDONLY);
	if (in < 0)
		return FALSE;
	int out = open(native_path(to).c_str(), O_WRONLY | O_CREAT | (fail_if_exists ? O_EXCL : O_TRUNC), 0666);
	if (out < 0) {
		close(in);
		return FALSE;
	}
	char buf[65536];
	ssize_t n;
	bool ok = true;
	while ((n = read(in, buf, sizeof(buf))) > 0)
		if (write(out, buf, n) != n) {
			ok = false;
			break;
		}
	close(in);
	return close(out) == 0 && ok && n >= 0;
}

// ---------------------------------------------------------------------------
// Time

static void tm_to_systemtime(const struct tm *t, int ms, LPSYSTEMTIME st)
{
	st->wYear = (WORD)(t->tm_year + 1900);
	st->wMonth = (WORD)(t->tm_mon + 1);
	st->wDayOfWeek = (WORD)t->tm_wday;
	st->wDay = (WORD)t->tm_mday;
	st->wHour = (WORD)t->tm_hour;
	st->wMinute = (WORD)t->tm_min;
	st->wSecond = (WORD)t->tm_sec;
	st->wMilliseconds = (WORD)ms;
}

void GetSystemTime(LPSYSTEMTIME st)
{
	struct timespec ts;
	struct tm t;
	clock_gettime(CLOCK_REALTIME, &ts);
	gmtime_r(&ts.tv_sec, &t);
	tm_to_systemtime(&t, (int)(ts.tv_nsec / 1000000), st);
}

void GetLocalTime(LPSYSTEMTIME st)
{
	struct timespec ts;
	struct tm t;
	clock_gettime(CLOCK_REALTIME, &ts);
	localtime_r(&ts.tv_sec, &t);
	tm_to_systemtime(&t, (int)(ts.tv_nsec / 1000000), st);
}

// FILETIME: 100 ns units since 1601-01-01 UTC.
static const int64_t FILETIME_UNIX_EPOCH = 116444736000000000LL;

static int64_t days_from_civil(int64_t y, unsigned m, unsigned d)
{
	y -= m <= 2;
	const int64_t era = (y >= 0 ? y : y - 399) / 400;
	const unsigned yoe = (unsigned)(y - era * 400);
	const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + (int64_t)doe - 719468;
}

static int64_t systemtime_to_ticks(const SYSTEMTIME *st)
{
	int64_t days = days_from_civil(st->wYear, st->wMonth, st->wDay);
	int64_t secs = days * 86400 + st->wHour * 3600 + st->wMinute * 60 + st->wSecond;
	return secs * 10000000LL + st->wMilliseconds * 10000LL + FILETIME_UNIX_EPOCH;
}

static void ticks_to_systemtime(int64_t ticks, LPSYSTEMTIME st)
{
	int64_t t = ticks - FILETIME_UNIX_EPOCH;
	int64_t secs = t / 10000000LL;
	int ms = (int)((t % 10000000LL) / 10000);
	if (ms < 0) {
		ms += 1000;
		secs--;
	}
	time_t tt = (time_t)secs;
	struct tm tmv;
	gmtime_r(&tt, &tmv);
	tm_to_systemtime(&tmv, ms, st);
}

void GetSystemTimeAsFileTime(LPFILETIME ft)
{
	struct timespec ts;
	clock_gettime(CLOCK_REALTIME, &ts);
	int64_t v = (int64_t)ts.tv_sec * 10000000LL + ts.tv_nsec / 100 + FILETIME_UNIX_EPOCH;
	ft->dwLowDateTime = (DWORD)v;
	ft->dwHighDateTime = (DWORD)(v >> 32);
}

BOOL SystemTimeToFileTime(const SYSTEMTIME *st, LPFILETIME ft)
{
	int64_t v = systemtime_to_ticks(st);
	ft->dwLowDateTime = (DWORD)v;
	ft->dwHighDateTime = (DWORD)(v >> 32);
	return TRUE;
}

BOOL FileTimeToSystemTime(const FILETIME *ft, LPSYSTEMTIME st)
{
	ticks_to_systemtime(((int64_t)ft->dwHighDateTime << 32) | ft->dwLowDateTime, st);
	return TRUE;
}

// The time zone as Windows describes it, from the system's zone rules: Bias in
// minutes (UTC = local + Bias), and when the zone has daylight saving time, the
// changes of this year as Windows' "n-th weekday of the month" dates.
static void transition(int year, bool to_dst, SYSTEMTIME *when)
{
	memset(when, 0, sizeof(*when));
	struct tm t;
	memset(&t, 0, sizeof(t));
	t.tm_year = year - 1900;
	t.tm_mday = 1;
	t.tm_hour = 12;
	t.tm_isdst = -1;
	time_t day = mktime(&t);
	struct tm prev;
	localtime_r(&day, &prev);
	for (int i = 0; i < 366; i++) {
		time_t next = day + 86400;
		struct tm cur;
		localtime_r(&next, &cur);
		if ((cur.tm_isdst > 0) != (prev.tm_isdst > 0) && (cur.tm_isdst > 0) == to_dst) {
			// the change is during this day: find the hour
			time_t h = day;
			struct tm ht;
			for (int k = 0; k < 48; k++, h += 1800) {
				localtime_r(&h, &ht);
				if ((ht.tm_isdst > 0) == to_dst)
					break;
			}
			time_t before = h - 1800;
			struct tm bt;
			localtime_r(&before, &bt);
			int days_in_month = 31;
			static const int dm[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
			days_in_month = dm[cur.tm_mon];
			when->wMonth = (WORD)(cur.tm_mon + 1);
			when->wDayOfWeek = (WORD)cur.tm_wday;
			when->wDay = (WORD)(cur.tm_mday + 7 > days_in_month ? 5 : (cur.tm_mday - 1) / 7 + 1);
			when->wHour = (WORD)((bt.tm_hour + 1) % 24);	// local time just before the change, rounded up
			return;
		}
		prev = cur;
		day = next;
	}
}

DWORD GetTimeZoneInformation(LPTIME_ZONE_INFORMATION tz)
{
	time_t now = time(NULL);
	struct tm lt;
	localtime_r(&now, &lt);
	memset(tz, 0, sizeof(*tz));
	int year = lt.tm_year + 1900;
	struct tm jan, jul;
	memset(&jan, 0, sizeof(jan));
	jan.tm_year = lt.tm_year;
	jan.tm_mday = 15;
	jan.tm_hour = 12;
	jan.tm_isdst = -1;
	jul = jan;
	jul.tm_mon = 6;
	time_t tj = mktime(&jan), tu = mktime(&jul);
	localtime_r(&tj, &jan);
	localtime_r(&tu, &jul);
	long off_jan = jan.tm_gmtoff / 60, off_jul = jul.tm_gmtoff / 60;
	long standard = off_jan < off_jul ? off_jan : off_jul;
	tz->Bias = (LONG)-standard;
	if (off_jan == off_jul)
		return TIME_ZONE_ID_UNKNOWN;
	tz->DaylightBias = (LONG)-(off_jan > off_jul ? off_jan - off_jul : off_jul - off_jan);
	transition(year, true, &tz->DaylightDate);
	transition(year, false, &tz->StandardDate);
	return lt.tm_isdst > 0 ? TIME_ZONE_ID_DAYLIGHT : TIME_ZONE_ID_STANDARD;
}

// The zone argument is ignored: the conversion uses the system time zone rules,
// which is what the programs pass in (from GetTimeZoneInformation).
BOOL TzSpecificLocalTimeToSystemTime(const TIME_ZONE_INFORMATION *, const SYSTEMTIME *local, LPSYSTEMTIME utc)
{
	struct tm t;
	memset(&t, 0, sizeof(t));
	t.tm_year = local->wYear - 1900;
	t.tm_mon = local->wMonth - 1;
	t.tm_mday = local->wDay;
	t.tm_hour = local->wHour;
	t.tm_min = local->wMinute;
	t.tm_sec = local->wSecond;
	t.tm_isdst = -1;
	time_t tt = mktime(&t);
	if (tt == (time_t)-1)
		return FALSE;
	struct tm u;
	gmtime_r(&tt, &u);
	tm_to_systemtime(&u, local->wMilliseconds, utc);
	return TRUE;
}

BOOL SystemTimeToTzSpecificLocalTime(const TIME_ZONE_INFORMATION *, const SYSTEMTIME *utc, LPSYSTEMTIME local)
{
	int64_t secs = (systemtime_to_ticks(utc) - FILETIME_UNIX_EPOCH) / 10000000LL;
	time_t tt = (time_t)secs;
	struct tm lt;
	localtime_r(&tt, &lt);
	tm_to_systemtime(&lt, utc->wMilliseconds, local);
	return TRUE;
}

DWORD GetTickCount(void) { return (DWORD)GetTickCount64(); }

ULONGLONG GetTickCount64(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (ULONGLONG)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

void Sleep(DWORD ms)
{
	struct timespec ts;
	ts.tv_sec = ms / 1000;
	ts.tv_nsec = (long)(ms % 1000) * 1000000L;
	while (nanosleep(&ts, &ts) != 0 && errno == EINTR)
		;
}

// ---------------------------------------------------------------------------
// Threads and locks

void InitializeCriticalSection(LPCRITICAL_SECTION cs)
{
	pthread_mutexattr_t attr;
	pthread_mutexattr_init(&attr);
	pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
	pthread_mutex_init(cs, &attr);
	pthread_mutexattr_destroy(&attr);
}

void DeleteCriticalSection(LPCRITICAL_SECTION cs) { pthread_mutex_destroy(cs); }
void EnterCriticalSection(LPCRITICAL_SECTION cs) { pthread_mutex_lock(cs); }
void LeaveCriticalSection(LPCRITICAL_SECTION cs) { pthread_mutex_unlock(cs); }
BOOL TryEnterCriticalSection(LPCRITICAL_SECTION cs) { return pthread_mutex_trylock(cs) == 0; }

static void *thread_handle_main(void *p)
{
	TpHandle *t = (TpHandle *)p;
	t->start(t->arg);
	pthread_mutex_lock(&t->lock);
	t->done = true;
	pthread_cond_broadcast(&t->done_cv);
	pthread_mutex_unlock(&t->lock);
	return NULL;
}

// Thread handles are never freed: the programs start a handful of long-lived threads.
HANDLE CreateThread(LPSECURITY_ATTRIBUTES, SIZE_T stack, LPTHREAD_START_ROUTINE fn, LPVOID arg, DWORD, LPDWORD id)
{
	TpHandle *t = new TpHandle();
	t->kind = TpHandle::Thread;
	t->start = fn;
	t->arg = arg;
	pthread_mutex_init(&t->lock, NULL);
	pthread_cond_init(&t->done_cv, NULL);
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	if (stack)
		pthread_attr_setstacksize(&attr, stack < 1 << 20 ? 1 << 20 : stack);
	int r = pthread_create(&t->thread, &attr, thread_handle_main, t);
	pthread_attr_destroy(&attr);
	if (r != 0) {
		errno = r;
		delete t;
		return NULL;
	}
	if (id)
		*id = (DWORD)(uintptr_t)t;
	return (HANDLE)t;
}

DWORD GetCurrentThreadId(void) { return (DWORD)(uintptr_t)pthread_self(); }

DWORD WaitForSingleObject(HANDLE h, DWORD ms)
{
	TpHandle *t = as_handle(h, TpHandle::Thread);
	if (!t)
		t = as_handle(h, TpHandle::Event);
	if (!t)
		return WAIT_FAILED;
	pthread_mutex_lock(&t->lock);
	if (ms == INFINITE) {
		while (!t->done)
			pthread_cond_wait(&t->done_cv, &t->lock);
	}
	else {
		struct timespec until;
		clock_gettime(CLOCK_REALTIME, &until);
		until.tv_sec += ms / 1000;
		until.tv_nsec += (long)(ms % 1000) * 1000000L;
		if (until.tv_nsec >= 1000000000L) {
			until.tv_sec++;
			until.tv_nsec -= 1000000000L;
		}
		while (!t->done)
			if (pthread_cond_timedwait(&t->done_cv, &t->lock, &until) == ETIMEDOUT)
				break;
	}
	bool done = t->done;
	if (done && t->kind == TpHandle::Event && !t->manual)
		t->done = false;    // an auto-reset event releases one waiter
	pthread_mutex_unlock(&t->lock);
	return done ? WAIT_OBJECT_0 : WAIT_TIMEOUT;
}

HANDLE CreateEventW(LPSECURITY_ATTRIBUTES, BOOL manual, BOOL initial, LPCWSTR)
{
	TpHandle *t = new TpHandle();
	t->kind = TpHandle::Event;
	t->fd = -1;
	t->manual = manual != FALSE;
	t->done = initial != FALSE;
	pthread_mutex_init(&t->lock, NULL);
	pthread_cond_init(&t->done_cv, NULL);
	return (HANDLE)t;
}

HANDLE CreateEventA(LPSECURITY_ATTRIBUTES sa, BOOL manual, BOOL initial, LPCSTR)
{
	return CreateEventW(sa, manual, initial, NULL);
}

BOOL SetEvent(HANDLE h)
{
	TpHandle *t = as_handle(h, TpHandle::Event);
	if (!t)
		return FALSE;
	pthread_mutex_lock(&t->lock);
	t->done = true;
	if (t->manual)
		pthread_cond_broadcast(&t->done_cv);
	else
		pthread_cond_signal(&t->done_cv);
	pthread_mutex_unlock(&t->lock);
	return TRUE;
}

BOOL ResetEvent(HANDLE h)
{
	TpHandle *t = as_handle(h, TpHandle::Event);
	if (!t)
		return FALSE;
	pthread_mutex_lock(&t->lock);
	t->done = false;
	pthread_mutex_unlock(&t->lock);
	return TRUE;
}

BOOL SetThreadPriority(HANDLE, int) { return TRUE; }

struct BeginThreadArgs {
	void (*fn_void)(void *);
	void *(*fn_ptr)(void *);
	void *arg;
};

static void *begin_thread_main(void *p)
{
	BeginThreadArgs a = *(BeginThreadArgs *)p;
	delete (BeginThreadArgs *)p;
	if (a.fn_void)
		a.fn_void(a.arg);
	else
		a.fn_ptr(a.arg);
	return NULL;
}

static uintptr_t begin_thread(BeginThreadArgs *a, unsigned stack)
{
	pthread_t th;
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
	// Windows threads get 1 MB unless asked for more; the programs ask for 40 kB
	// and rely on the reservation being larger.
	size_t size = stack < (8u << 20) ? (8u << 20) : stack;
	pthread_attr_setstacksize(&attr, size);
	int r = pthread_create(&th, &attr, begin_thread_main, a);
	pthread_attr_destroy(&attr);
	if (r != 0) {
		delete a;
		errno = r;
		return (uintptr_t)-1;
	}
	return (uintptr_t)th;
}

uintptr_t _beginthread(void (*fn)(void *), unsigned stack, void *arg)
{
	BeginThreadArgs *a = new BeginThreadArgs();
	a->fn_void = fn;
	a->arg = arg;
	return begin_thread(a, stack);
}

uintptr_t _beginthread(void *(*fn)(void *), unsigned stack, void *arg)
{
	BeginThreadArgs *a = new BeginThreadArgs();
	a->fn_ptr = fn;
	a->arg = arg;
	return begin_thread(a, stack);
}

void _endthread(void) { pthread_exit(NULL); }

// ---------------------------------------------------------------------------
// Code pages: Windows-1252 is the ANSI code page and 850 the OEM code page of a
// Finnish Windows.  As on Windows, the five bytes undefined in 1252 map to U+0081 ...

#include "codepages.inc"

static uint32_t cp1252_to_unicode(unsigned char c)
{
	return c < 0x80 ? c : cp1252_high[c - 0x80];
}

static const uint16_t *high_table(UINT cp)
{
	return cp == CP_OEMCP || cp == 850 || cp == 437 ? cp850_high : cp1252_high;
}

static int unicode_to_single_byte(UINT cp, uint32_t c, bool *ok)
{
	*ok = true;
	if (c < 0x80)
		return (int)c;
	const uint16_t *t = high_table(cp);
	for (int i = 0; i < 128; i++)
		if (t[i] == c)
			return 0x80 + i;
	*ok = false;
	return '?';
}

// Decodes one UTF-8 sequence; returns its length, or 1 for an invalid byte (taken as is).
static int utf8_decode(const unsigned char *s, int n, uint32_t *c)
{
	unsigned char b = s[0];
	if (b < 0x80) {
		*c = b;
		return 1;
	}
	int len = (b & 0xE0) == 0xC0 ? 2 : (b & 0xF0) == 0xE0 ? 3 : (b & 0xF8) == 0xF0 ? 4 : 0;
	if (len == 0 || len > n) {
		*c = 0xFFFD;
		return 1;
	}
	uint32_t v = b & (0x7F >> len);
	for (int i = 1; i < len; i++) {
		if ((s[i] & 0xC0) != 0x80) {
			*c = 0xFFFD;
			return 1;
		}
		v = (v << 6) | (s[i] & 0x3F);
	}
	*c = v;
	return len;
}

int MultiByteToWideChar(UINT cp, DWORD, LPCSTR mb, int mblen, LPWSTR wc, int wclen)
{
	const unsigned char *s = (const unsigned char *)mb;
	int n = mblen < 0 ? (int)strlen(mb) + 1 : mblen;
	int out = 0;
	for (int i = 0; i < n;) {
		uint32_t c;
		if (cp == CP_UTF8)
			i += utf8_decode(s + i, n - i, &c);
		else {
			c = s[i] < 0x80 ? s[i] : high_table(cp)[s[i] - 0x80];
			i++;
		}
		if (wclen > 0) {
			if (out >= wclen) {
				errno = ENOBUFS;
				return 0;
			}
			wc[out] = (wchar_t)c;
		}
		out++;
	}
	return out;
}

int WideCharToMultiByte(UINT cp, DWORD, LPCWSTR wc, int wclen, LPSTR mb, int mblen, LPCSTR defchar, PBOOL used)
{
	int n = wclen < 0 ? (int)wcslen(wc) + 1 : wclen;
	int out = 0;
	if (used)
		*used = FALSE;
	for (int i = 0; i < n; i++) {
		char buf[4];
		int len;
		if (cp == CP_UTF8) {
			std::string s;
			put_utf8(s, (uint32_t)wc[i]);
			len = (int)s.size();
			memcpy(buf, s.data(), len);
		}
		else {
			bool ok;
			int b = unicode_to_single_byte(cp, (uint32_t)wc[i], &ok);
			if (!ok) {
				b = defchar ? (unsigned char)*defchar : '?';
				if (used)
					*used = TRUE;
			}
			buf[0] = (char)b;
			len = 1;
		}
		if (mblen > 0) {
			if (out + len > mblen) {
				errno = ENOBUFS;
				return 0;
			}
			memcpy(mb + out, buf, len);
		}
		out += len;
	}
	return out;
}

// ---------------------------------------------------------------------------
// Errors, message boxes, version

DWORD FormatMessageW(DWORD flags, LPCVOID, DWORD id, DWORD, LPWSTR buf, DWORD size, va_list *)
{
	wchar_t text[512];
	tp_swprintf(text, sizeof(text) / sizeof(text[0]), L"%hs (%u)", strerror((int)id), (unsigned)id);
	if (flags & FORMAT_MESSAGE_ALLOCATE_BUFFER) {
		wchar_t *p = (wchar_t *)malloc((wcslen(text) + 1) * sizeof(wchar_t));
		wcscpy(p, text);
		*(wchar_t **)buf = p;
		return (DWORD)wcslen(p);
	}
	if (!buf || size == 0)
		return 0;
	wcsncpy(buf, text, size - 1);
	buf[size - 1] = 0;
	return (DWORD)wcslen(buf);
}

DWORD FormatMessageA(DWORD flags, LPCVOID, DWORD id, DWORD, LPSTR buf, DWORD size, va_list *)
{
	char text[512];
	snprintf(text, sizeof(text), "%s (%u)", strerror((int)id), (unsigned)id);
	if (flags & FORMAT_MESSAGE_ALLOCATE_BUFFER) {
		*(char **)buf = strdup(text);
		return (DWORD)strlen(text);
	}
	if (!buf || size == 0)
		return 0;
	snprintf(buf, size, "%s", text);
	return (DWORD)strlen(buf);
}

void *LocalFree(void *p)
{
	free(p);
	return NULL;
}

static int default_button(UINT type)
{
	switch (type & 0xF) {
		case MB_YESNO:
		case MB_YESNOCANCEL:
			return IDYES;
		default:
			return IDOK;
	}
}

// The console programs show only notices with these; console.cpp has the
// terminal.  Written to standard error, answered with the default button.
int MessageBoxW(HWND, LPCWSTR text, LPCWSTR caption, UINT type)
{
	std::string s;
	if (caption)
		for (const wchar_t *p = caption; *p; p++)
			put_utf8(s, (uint32_t)*p);
	s += ": ";
	if (text)
		for (const wchar_t *p = text; *p; p++)
			put_utf8(s, (uint32_t)*p);
	fprintf(stderr, "%s\n", s.c_str());
	return default_button(type);
}

int MessageBoxA(HWND, LPCSTR text, LPCSTR caption, UINT type)
{
	std::string s = native_path_a(caption ? caption : "");
	fprintf(stderr, "%s: %s\n", caption ? caption : "", text ? text : "");
	return default_button(type);
}

BOOL MessageBeep(UINT) { return TRUE; }
BOOL Beep(DWORD, DWORD) { return TRUE; }

BOOL GetVersionExW(LPOSVERSIONINFOW info)
{
	DWORD size = info->dwOSVersionInfoSize;
	memset(info, 0, size >= sizeof(OSVERSIONINFOW) ? size : sizeof(OSVERSIONINFOW));
	info->dwOSVersionInfoSize = size;
	info->dwMajorVersion = 10;
	info->dwMinorVersion = 0;
	info->dwPlatformId = 2;
	if (size >= sizeof(OSVERSIONINFOEXW))
		((LPOSVERSIONINFOEXW)info)->wProductType = 1;	// workstation
	return TRUE;
}

DWORD GetVersion(void) { return 10; }

// ---------------------------------------------------------------------------
// Serial ports, printers, GDI, WinHTTP: not available (see the headers)

#define NOT_SUPPORTED(ret) do { errno = ENOTSUP; return ret; } while (0)

BOOL BuildCommDCBW(LPCWSTR, LPDCB) { NOT_SUPPORTED(FALSE); }
BOOL BuildCommDCBA(LPCSTR, LPDCB) { NOT_SUPPORTED(FALSE); }
BOOL GetCommState(HANDLE, LPDCB) { NOT_SUPPORTED(FALSE); }
BOOL SetCommState(HANDLE, LPDCB) { NOT_SUPPORTED(FALSE); }
BOOL GetCommTimeouts(HANDLE, LPCOMMTIMEOUTS) { NOT_SUPPORTED(FALSE); }
BOOL SetCommTimeouts(HANDLE, LPCOMMTIMEOUTS) { NOT_SUPPORTED(FALSE); }
BOOL SetCommMask(HANDLE, DWORD) { NOT_SUPPORTED(FALSE); }
BOOL WaitCommEvent(HANDLE, LPDWORD, LPOVERLAPPED) { NOT_SUPPORTED(FALSE); }
BOOL GetCommModemStatus(HANDLE, LPDWORD) { NOT_SUPPORTED(FALSE); }
BOOL ClearCommError(HANDLE, LPDWORD errors, LPCOMSTAT stat)
{
	if (errors)
		*errors = 0;
	if (stat)
		memset(stat, 0, sizeof(*stat));
	NOT_SUPPORTED(FALSE);
}
BOOL PurgeComm(HANDLE, DWORD) { NOT_SUPPORTED(FALSE); }
BOOL SetupComm(HANDLE, DWORD, DWORD) { NOT_SUPPORTED(FALSE); }
BOOL EscapeCommFunction(HANDLE, DWORD) { NOT_SUPPORTED(FALSE); }

BOOL OpenPrinterW(LPWSTR, LPHANDLE printer, LPVOID)
{
	if (printer)
		*printer = NULL;
	NOT_SUPPORTED(FALSE);
}
BOOL ClosePrinter(HANDLE) { return TRUE; }
BOOL GetDefaultPrinterW(LPWSTR buf, LPDWORD size)
{
	if (buf && size && *size)
		buf[0] = 0;
	NOT_SUPPORTED(FALSE);
}
DWORD StartDocPrinterW(HANDLE, DWORD, LPBYTE) { NOT_SUPPORTED(0); }
BOOL EndDocPrinter(HANDLE) { NOT_SUPPORTED(FALSE); }
BOOL StartPagePrinter(HANDLE) { NOT_SUPPORTED(FALSE); }
BOOL EndPagePrinter(HANDLE) { NOT_SUPPORTED(FALSE); }
BOOL WritePrinter(HANDLE, LPVOID, DWORD, LPDWORD written)
{
	if (written)
		*written = 0;
	NOT_SUPPORTED(FALSE);
}
HDC CreateDCW(LPCWSTR, LPCWSTR, LPCWSTR, const void *) { NOT_SUPPORTED(NULL); }
HDC CreateICW(LPCWSTR, LPCWSTR, LPCWSTR, const void *) { NOT_SUPPORTED(NULL); }
BOOL DeleteDC(HDC) { return TRUE; }
int GetDeviceCaps(HDC, int) { return 0; }
int StartDocW(HDC, const DOCINFOW *) { NOT_SUPPORTED(SP_ERROR); }
int EndDoc(HDC) { NOT_SUPPORTED(SP_ERROR); }
int AbortDoc(HDC) { NOT_SUPPORTED(SP_ERROR); }
int StartPage(HDC) { NOT_SUPPORTED(SP_ERROR); }
int EndPage(HDC) { NOT_SUPPORTED(SP_ERROR); }
HFONT CreateFontIndirectW(const LOGFONTW *) { NOT_SUPPORTED(NULL); }
HGDIOBJ SelectObject(HDC, HGDIOBJ) { NOT_SUPPORTED(NULL); }
BOOL DeleteObject(HGDIOBJ) { return TRUE; }
int SetBkMode(HDC, int) { return 0; }
UINT SetTextAlign(HDC, UINT) { return 0; }
BOOL TextOutW(HDC, int, int, LPCWSTR, int) { NOT_SUPPORTED(FALSE); }
BOOL GetTextExtentPoint32W(HDC, LPCWSTR, int len, LPSIZE size)
{
	if (size) {
		size->cx = len;
		size->cy = 1;
	}
	NOT_SUPPORTED(FALSE);
}
int EnumFontFamiliesExW(HDC, LPLOGFONTW, FONTENUMPROCW, LPARAM, DWORD) { return 1; }

HINTERNET WinHttpOpen(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, DWORD) { NOT_SUPPORTED(NULL); }
HINTERNET WinHttpConnect(HINTERNET, LPCWSTR, INTERNET_PORT, DWORD) { NOT_SUPPORTED(NULL); }
HINTERNET WinHttpOpenRequest(HINTERNET, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR *, DWORD) { NOT_SUPPORTED(NULL); }
BOOL WinHttpSendRequest(HINTERNET, LPCWSTR, DWORD, LPVOID, DWORD, DWORD, uintptr_t) { NOT_SUPPORTED(FALSE); }
BOOL WinHttpReceiveResponse(HINTERNET, LPVOID) { NOT_SUPPORTED(FALSE); }
BOOL WinHttpQueryHeaders(HINTERNET, DWORD, LPCWSTR, LPVOID, LPDWORD, LPDWORD) { NOT_SUPPORTED(FALSE); }
BOOL WinHttpQueryDataAvailable(HINTERNET, LPDWORD n)
{
	if (n)
		*n = 0;
	NOT_SUPPORTED(FALSE);
}
BOOL WinHttpReadData(HINTERNET, LPVOID, DWORD, LPDWORD n)
{
	if (n)
		*n = 0;
	NOT_SUPPORTED(FALSE);
}
BOOL WinHttpCloseHandle(HINTERNET) { return TRUE; }
BOOL WinHttpSetTimeouts(HINTERNET, int, int, int, int) { return TRUE; }

// ---------------------------------------------------------------------------
// Winsock

int WSAStartup(WORD version, LPWSADATA data)
{
	if (data) {
		memset(data, 0, sizeof(*data));
		data->wVersion = version;
		data->wHighVersion = version;
	}
	return 0;
}

int WSACleanup(void) { return 0; }

int tp_wsa_error(int e)
{
	switch (e) {
		case 0: return 0;
		case EINTR: return WSAEINTR;
		case EACCES: return WSAEACCES;
		case EFAULT: return WSAEFAULT;
		case EINVAL: return WSAEINVAL;
		case EMFILE: return WSAEMFILE;
		case EINPROGRESS: return WSAEINPROGRESS;
		case EALREADY: return WSAEALREADY;
		case ENOTSOCK: return WSAENOTSOCK;
		case EDESTADDRREQ: return WSAEDESTADDRREQ;
		case EMSGSIZE: return WSAEMSGSIZE;
		case EPROTOTYPE: return WSAEPROTOTYPE;
		case ENOPROTOOPT: return WSAENOPROTOOPT;
		case EPROTONOSUPPORT: return WSAEPROTONOSUPPORT;
		case EOPNOTSUPP: return WSAEOPNOTSUPP;
		case EPFNOSUPPORT: return WSAEPFNOSUPPORT;
		case EAFNOSUPPORT: return WSAEAFNOSUPPORT;
		case EADDRINUSE: return WSAEADDRINUSE;
		case EADDRNOTAVAIL: return WSAEADDRNOTAVAIL;
		case ENETDOWN: return WSAENETDOWN;
		case ENETUNREACH: return WSAENETUNREACH;
		case ENETRESET: return WSAENETRESET;
		case ECONNABORTED: return WSAECONNABORTED;
		case ECONNRESET: return WSAECONNRESET;
		case ENOBUFS: return WSAENOBUFS;
		case EISCONN: return WSAEISCONN;
		case ENOTCONN: return WSAENOTCONN;
		case ESHUTDOWN: return WSAESHUTDOWN;
		case ETIMEDOUT: return WSAETIMEDOUT;
		case ECONNREFUSED: return WSAECONNREFUSED;
		case EHOSTDOWN: return WSAEHOSTDOWN;
		case EHOSTUNREACH: return WSAEHOSTUNREACH;
		default:
			if (e == EWOULDBLOCK || e == EAGAIN)
				return WSAEWOULDBLOCK;
			return e;
	}
}

int WSAGetLastError(void) { return tp_wsa_error(errno); }
void WSASetLastError(int err) { errno = err; }

// ---------------------------------------------------------------------------
// The C run-time library extensions (msvcrt.h)

int _open(const char *name, int flags, ...)
{
	int mode = 0666;
	if (flags & O_CREAT) {
		va_list ap;
		va_start(ap, flags);
		mode = va_arg(ap, int);
		va_end(ap);
	}
	return open(native_path_a(name).c_str(), flags, mode ? 0666 : 0444);
}

int _wopen(const wchar_t *name, int flags, ...)
{
	int mode = 0666;
	if (flags & O_CREAT) {
		va_list ap;
		va_start(ap, flags);
		mode = va_arg(ap, int);
		va_end(ap);
	}
	return open(native_path(name).c_str(), flags, mode ? 0666 : 0444);
}

int _creat(const char *name, int) { return open(native_path_a(name).c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666); }

long _filelength(int fd)
{
	struct stat st;
	return fstat(fd, &st) == 0 ? (long)st.st_size : -1L;
}

int64_t _filelengthi64(int fd)
{
	struct stat st;
	return fstat(fd, &st) == 0 ? (int64_t)st.st_size : -1;
}

int _chsize(int fd, long size) { return ftruncate(fd, size); }

// "rb, ccs=UTF-16LE" -> "rb,ccs=UTF-16LE": glibc reads the ccs= suffix only
// without the space Microsoft's examples put there.  Other systems drop it.
static std::string stdio_mode(const wchar_t *mode)
{
	std::string m;
	for (const wchar_t *p = mode; p && *p; p++)
		if (*p != L' ' && *p != L't')
			m += (char)*p;
#ifndef __GLIBC__
	size_t c = m.find(",ccs=");
	if (c != std::string::npos)
		m.erase(c);
#endif
	return m;
}

FILE *tp_fopen(const char *name, const char *mode)
{
	std::string p = native_path_a(name);
	if (is_device_name(p)) {
		errno = ENOTSUP;
		return NULL;
	}
	std::string m;
	for (const char *c = mode; *c; c++)
		if (*c != ' ' && *c != 't')
			m += *c;
	return fopen(p.c_str(), m.c_str());
}

FILE *_wfopen(const wchar_t *name, const wchar_t *mode)
{
	std::string m = stdio_mode(mode);
	std::string p = native_path(name);
	if (is_device_name(p)) {
		errno = ENOTSUP;
		return NULL;
	}
	return fopen(p.c_str(), m.c_str());
}

int _wfopen_s(FILE **f, const wchar_t *name, const wchar_t *mode)
{
	*f = _wfopen(name, mode);
	return *f ? 0 : errno;
}

FILE *_wfdopen(int fd, const wchar_t *mode) { return fdopen(fd, stdio_mode(mode).c_str()); }
int _wrename(const wchar_t *from, const wchar_t *to) { return rename(native_path(from).c_str(), native_path(to).c_str()); }
int _wremove(const wchar_t *name) { return remove(native_path(name).c_str()); }
int _waccess(const wchar_t *name, int mode) { return access(native_path(name).c_str(), mode); }
int _wmkdir(const wchar_t *name) { return mkdir(native_path(name).c_str(), 0777); }
int _mkdir(const char *name) { return mkdir(native_path_a(name).c_str(), 0777); }
int _wchdir(const wchar_t *name) { return chdir(native_path(name).c_str()); }

wchar_t *_wgetcwd(wchar_t *buf, int size)
{
	if (!buf) {
		size = 4096;
		buf = (wchar_t *)malloc(size * sizeof(wchar_t));
	}
	return cwd_w(size, buf) ? buf : NULL;
}

template <class C>
static C *int_to_text(int64_t value, bool is_unsigned, C *buf, int radix)
{
	char tmp[72];
	char *p = tmp + sizeof(tmp) - 1;
	*p = 0;
	uint64_t v;
	bool neg = false;
	if (!is_unsigned && radix == 10 && value < 0) {
		neg = true;
		v = (uint64_t)(-(value + 1)) + 1;
	}
	else
		v = (uint64_t)value;
	if (radix < 2 || radix > 36)
		radix = 10;
	do {
		int d = (int)(v % radix);
		*--p = (char)(d < 10 ? '0' + d : 'a' + d - 10);
		v /= radix;
	} while (v);
	if (neg)
		*--p = '-';
	C *o = buf;
	while (*p)
		*o++ = (C)*p++;
	*o = 0;
	return buf;
}

// As on Windows, int and long are 32 bits: a negative value in another radix
// is shown as its 32-bit two's complement.
char *_itoa(int v, char *b, int r) { return int_to_text<char>(r == 10 ? v : (int64_t)(uint32_t)v, r != 10, b, r); }
char *_ltoa(long v, char *b, int r) { return int_to_text<char>(r == 10 ? (int32_t)v : (int64_t)(uint32_t)v, r != 10, b, r); }
char *_ultoa(unsigned long v, char *b, int r) { return int_to_text<char>((uint32_t)v, true, b, r); }
char *_i64toa(int64_t v, char *b, int r) { return int_to_text<char>(v, r != 10, b, r); }
wchar_t *_itow(int v, wchar_t *b, int r) { return int_to_text<wchar_t>(r == 10 ? v : (int64_t)(uint32_t)v, r != 10, b, r); }
wchar_t *_ltow(long v, wchar_t *b, int r) { return int_to_text<wchar_t>(r == 10 ? (int32_t)v : (int64_t)(uint32_t)v, r != 10, b, r); }
wchar_t *_ultow(unsigned long v, wchar_t *b, int r) { return int_to_text<wchar_t>((uint32_t)v, true, b, r); }
wchar_t *_i64tow(int64_t v, wchar_t *b, int r) { return int_to_text<wchar_t>(v, r != 10, b, r); }

void _swab(const char *from, char *to, int n)
{
	for (int i = 0; i + 1 < n; i += 2) {
		char a = from[i], b = from[i + 1];
		to[i] = b;
		to[i + 1] = a;
	}
}

char *_strupr(char *s)
{
	for (char *p = s; *p; p++)
		*p = (char)toupper((unsigned char)*p);
	return s;
}

char *_strlwr(char *s)
{
	for (char *p = s; *p; p++)
		*p = (char)tolower((unsigned char)*p);
	return s;
}

wchar_t *_wcsupr(wchar_t *s)
{
	for (wchar_t *p = s; *p; p++)
		*p = (wchar_t)towupper(*p);
	return s;
}

wchar_t *_wcslwr(wchar_t *s)
{
	for (wchar_t *p = s; *p; p++)
		*p = (wchar_t)towlower(*p);
	return s;
}

static __thread wchar_t *wcstok_state;

wchar_t *tp_wcstok(wchar_t *s, const wchar_t *delim) { return ::wcstok(s, delim, &wcstok_state); }

// Rewrites a Microsoft printf or scanf format for the ISO C library:
//  - In wide functions %s, %c and %[ take wide arguments, %S and %C narrow ones;
//    in narrow functions the other way round.  h and l force narrow and wide.
//  - long is 32 bits on Windows, so the l of an integer conversion is dropped
//    (the value is read or stored as int); I64 and ll are 64 bits, I32 32 bits.
template <class C>
static std::basic_string<C> ms_format(const C *f, bool wide, bool scan)
{
	std::basic_string<C> out;
	while (*f) {
		if (*f != '%') {
			out += *f++;
			continue;
		}
		out += *f++;
		if (*f == '%') {
			out += *f++;
			continue;
		}
		// flags, width, precision
		while (*f && strchr(scan ? "*" : "-+ #0'", (char)*f) && *f < 128)
			out += *f++;
		while (*f >= '0' && *f <= '9')
			out += *f++;
		if (*f == '*')
			out += *f++;
		if (*f == '.') {
			out += *f++;
			if (*f == '*')
				out += *f++;
			while (*f >= '0' && *f <= '9')
				out += *f++;
		}
		// length
		int len = 0;	// 'h', 'l' (wide/long), 'L', 'q' (64-bit), 'z', 0
		if (f[0] == 'I' && f[1] == '6' && f[2] == '4') {
			len = 'q';
			f += 3;
		}
		else if (f[0] == 'I' && f[1] == '3' && f[2] == '2')
			f += 3;
		else if (f[0] == 'I') {
			len = 'z';
			f++;
		}
		else if (f[0] == 'l' && f[1] == 'l') {
			len = 'q';
			f += 2;
		}
		else if (f[0] == 'h' && f[1] == 'h') {
			out += 'h';
			out += 'h';
			f += 2;
		}
		else if (*f == 'h' || *f == 'l' || *f == 'w' || *f == 'L' || *f == 'z' || *f == 'j' || *f == 't') {
			len = *f == 'w' ? 'l' : *f;
			f++;
		}
		C conv = *f;
		if (!conv)
			break;
		f++;
		switch (conv) {
			case 's': case 'c': case 'S': case 'C': case '[': {
				bool upper = conv == 'S' || conv == 'C';
				bool arg_wide = len == 'l' ? true : len == 'h' ? false : (wide != upper);
				if (arg_wide)
					out += 'l';
				out += (C)(upper ? conv - 'A' + 'a' : conv);
				if (conv == '[') {
					if (*f == '^')
						out += *f++;
					if (*f == ']')
						out += *f++;
					while (*f && *f != ']')
						out += *f++;
					if (*f)
						out += *f++;
				}
				break;
			}
			case 'd': case 'i': case 'u': case 'x': case 'X': case 'o': case 'n':
				if (len == 'q') {
					out += 'l';
					out += 'l';
				}
				else if (len == 'h' || len == 'z' || len == 'j' || len == 't')
					out += (C)len;
				out += conv;
				break;
			case 'e': case 'E': case 'f': case 'F': case 'g': case 'G': case 'a': case 'A':
				// %lf is double in both; scanf needs it, printf accepts it
				if (len == 'l' || len == 'L')
					out += (C)len;
				out += conv;
				break;
			case 'p':
				out += conv;
				break;
			default:
				out += conv;
				break;
		}
	}
	return out;
}

int tp_vswprintf(wchar_t *buf, size_t size, const wchar_t *fmt, va_list ap)
{
	std::wstring f = ms_format<wchar_t>(fmt, true, false);
	int r = ::vswprintf(buf, size, f.c_str(), ap);
	if (r < 0 && size > 0) {
		// ISO vswprintf gives up on truncation; Microsoft's _snwprintf keeps the start.
		buf[size - 1] = 0;
	}
	return r;
}

int tp_swprintf(wchar_t *buf, const wchar_t *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int r = tp_vswprintf(buf, (size_t)1 << 20, fmt, ap);
	va_end(ap);
	return r;
}

int tp_swprintf(wchar_t *buf, size_t size, const wchar_t *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int r = tp_vswprintf(buf, size, fmt, ap);
	va_end(ap);
	return r;
}

int tp_vswscanf(const wchar_t *buf, const wchar_t *fmt, va_list ap)
{
	std::wstring f = ms_format<wchar_t>(fmt, true, true);
	return ::vswscanf(buf, f.c_str(), ap);
}

int tp_swscanf(const wchar_t *buf, const wchar_t *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int r = tp_vswscanf(buf, fmt, ap);
	va_end(ap);
	return r;
}

int tp_vsscanf(const char *buf, const char *fmt, va_list ap)
{
	std::string f = ms_format<char>(fmt, false, true);
	return ::vsscanf(buf, f.c_str(), ap);
}

int tp_sscanf(const char *buf, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int r = tp_vsscanf(buf, fmt, ap);
	va_end(ap);
	return r;
}

// fwprintf writes to a narrow stream: Windows-1252 to files as a Windows text
// stream would, UTF-8 to a terminal.
int tp_vfwprintf(FILE *f, const wchar_t *fmt, va_list ap)
{
	std::vector<wchar_t> buf(4096);
	for (;;) {
		va_list aq;
		va_copy(aq, ap);
		int r = tp_vswprintf(buf.data(), buf.size(), fmt, aq);
		va_end(aq);
		if (r >= 0 && (size_t)r < buf.size() - 1)
			break;
		if (buf.size() > (1u << 22))
			break;
		buf.resize(buf.size() * 4);
	}
	UINT cp = isatty(fileno(f)) ? CP_UTF8 : CP_ACP;
	int n = WideCharToMultiByte(cp, 0, buf.data(), -1, NULL, 0, NULL, NULL);
	std::string out(n, '\0');
	WideCharToMultiByte(cp, 0, buf.data(), -1, &out[0], n, NULL, NULL);
	fputs(out.c_str(), f);
	return (int)wcslen(buf.data());
}

int tp_fwprintf(FILE *f, const wchar_t *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int r = tp_vfwprintf(f, fmt, ap);
	va_end(ap);
	return r;
}

int tp_wprintf(const wchar_t *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int r = tp_vfwprintf(stdout, fmt, ap);
	va_end(ap);
	return r;
}

int _wsystem(const wchar_t *cmd)
{
	if (!cmd)
		return 1;
	std::string s;
	for (const wchar_t *p = cmd; *p; p++)
		put_utf8(s, (uint32_t)*p);
	return system(s.c_str());
}

intptr_t _wspawnl(int mode, const wchar_t *path, const wchar_t *arg0, ...)
{
	std::vector<std::string> args;
	va_list ap;
	va_start(ap, arg0);
	for (const wchar_t *a = arg0; a; a = va_arg(ap, const wchar_t *)) {
		std::string s;
		for (const wchar_t *p = a; *p; p++)
			put_utf8(s, (uint32_t)*p);
		args.push_back(s);
	}
	va_end(ap);
	std::vector<char *> argv;
	for (size_t i = 0; i < args.size(); i++)
		argv.push_back(&args[i][0]);
	argv.push_back(NULL);
	std::string prog = native_path(path);
	pid_t pid = fork();
	if (pid < 0)
		return -1;
	if (pid == 0) {
		execvp(prog.c_str(), argv.data());
		_exit(127);
	}
	if (mode != _P_WAIT)
		return pid;
	int status;
	if (waitpid(pid, &status, 0) < 0)
		return -1;
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
