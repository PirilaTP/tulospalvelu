// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// Scope guard for a critical section (review of #113, finding 1). The
// REST code takes the program's own locks (tall_CriticalSection,
// kilpdat_CriticalSection) and copies data while holding them. Code that
// can throw (string and vector allocations) must never leave the lock
// held: a lock that stays held freezes timing, saves and closing. Every
// Enter/Leave pair in the REST adapters is therefore a guard.
//
//   rest::CsGuard g(&tall_CriticalSection);
//   ... may throw ...
//   g.release();          // early release (optional; idempotent)
//
// ScopedLockT is the same guard for any lock type through a small
// operations class, so that the behaviour is tested with g++ as well.
// C++03 (V-YHT-3).

#ifndef RESTLOCK_H
#define RESTLOCK_H

#ifdef _WIN32
#include <windows.h>
#endif

namespace rest {

#pragma pack(push, 8)

// Ops::enter(Lock *) and Ops::leave(Lock *).
template <class Lock, class Ops>
class ScopedLockT {
public:
	explicit ScopedLockT(Lock *lock) : lock_(lock)
	{
		Ops::enter(lock_);
	}
	~ScopedLockT()
	{
		release();
	}
	// Leaves the lock now; the destructor then does nothing.
	void release()
	{
		if (lock_) {
			Lock *l = lock_;
			lock_ = 0;
			Ops::leave(l);
		}
	}
	bool held() const { return lock_ != 0; }

private:
	ScopedLockT(const ScopedLockT &);
	ScopedLockT &operator=(const ScopedLockT &);
	Lock *lock_;
};

#ifdef _WIN32
struct CsOps {
	static void enter(CRITICAL_SECTION *cs) { EnterCriticalSection(cs); }
	static void leave(CRITICAL_SECTION *cs) { LeaveCriticalSection(cs); }
};

typedef ScopedLockT<CRITICAL_SECTION, CsOps> CsGuard;

// Gives back the levels of cs that the calling thread took after the
// object was made and still holds when it goes out of scope (review of
// PR #118, finding 1). The program's print pipeline takes
// tall_CriticalSection again with bare calls; an exception that passes
// through it leaves that level held although the caller's guards have
// been released. Made before the guards of a document build, the object
// leaves such levels at the end of the scope. On the normal path the
// thread holds as many levels as at the start, and nothing is done.
// Reads the owner and recursion fields of the critical section: they
// tell the calling thread's own state reliably (another thread cannot
// make them name the calling thread).
class CsOwnedRestore {
public:
	explicit CsOwnedRestore(CRITICAL_SECTION *cs) : cs_(cs), base_(owned(cs)) {}
	~CsOwnedRestore()
	{
		restore();
	}
	// Leaves the extra levels now; returns how many were left.
	int restore()
	{
		int n = 0;
		while (n < 1000 && owned(cs_) > base_) {
			CsOps::leave(cs_);
			n++;
		}
		return n;
	}
	// Levels of cs held by the calling thread; 0 when it does not own cs.
	static long owned(CRITICAL_SECTION *cs)
	{
		if ((DWORD)(ULONG_PTR)cs->OwningThread != GetCurrentThreadId())
			return 0;
		return cs->RecursionCount;
	}

private:
	CsOwnedRestore(const CsOwnedRestore &);
	CsOwnedRestore &operator=(const CsOwnedRestore &);
	CRITICAL_SECTION *cs_;
	long base_;
};
#endif

#pragma pack(pop)

} // namespace rest

#endif
