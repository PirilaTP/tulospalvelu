// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// Review of pull request #118, finding 1: helpers for the core tests that
// make a document build fail while it holds the program's locks.
// - freeForOtherThread: another thread can take the lock now (a timing
//   save or the program's own print would need it). The test thread could
//   take its own lock again, so the check runs in a new thread.
// - throwingOnLock: the lock callback of the builders throws right after
//   both locks are taken (the reviewer's probe).
// - FailingSink: the structured list fails in the middle of the print
//   pipeline, while the pipeline itself holds tall_CriticalSection.
// Include after doctest.h, DocSinkCheck.h and windows.h.

#ifndef DOCFAILCHECK_H
#define DOCFAILCHECK_H

#include <new>
#include <stdexcept>

namespace docfailcheck {

struct TryLockArg {
	CRITICAL_SECTION *cs;
	volatile LONG got;
};

inline DWORD WINAPI tryLockThread(LPVOID p)
{
	TryLockArg *a = (TryLockArg *)p;
	if (TryEnterCriticalSection(a->cs)) {
		InterlockedExchange(&a->got, 1);
		LeaveCriticalSection(a->cs);
	}
	return 0;
}

inline bool freeForOtherThread(CRITICAL_SECTION *cs)
{
	TryLockArg a;
	a.cs = cs;
	a.got = 0;
	HANDLE h = CreateThread(0, 0, tryLockThread, &a, 0, 0);
	if (!h)
		return false;
	WaitForSingleObject(h, 5000);
	CloseHandle(h);
	return a.got == 1;
}

inline void throwingOnLock(void *, bool)
{
	throw std::runtime_error("failure under the locks");
}

struct FailingSink : docsinkcheck::Recorder {
	int cells;
	FailingSink() : cells(0) {}
	void cell(int col, const wchar_t *value)
	{
		if (++cells > 2)
			throw std::bad_alloc();
		docsinkcheck::Recorder::cell(col, value);
	}
};

} // namespace docfailcheck

#endif
