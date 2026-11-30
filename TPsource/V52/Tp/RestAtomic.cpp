// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestAtomic.h.

// Platform shim of RestAtomic.h. The only REST unit besides com/ that
// includes windows.h; it holds no logic of its own.

#include "RestAtomic.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <sched.h>
#include <time.h>
#endif

namespace rest {

#if defined(_WIN32)

long atomicIncrement(volatile long *p) { return InterlockedIncrement(p); }
long atomicDecrement(volatile long *p) { return InterlockedDecrement(p); }
long atomicAdd(volatile long *p, long delta) { return InterlockedExchangeAdd(p, delta) + delta; }
long atomicExchange(volatile long *p, long value) { return InterlockedExchange(p, value); }
long atomicCompareExchange(volatile long *p, long exchange, long comparand)
{
	return InterlockedCompareExchange(p, exchange, comparand);
}
long atomicLoad(volatile long *p) { return InterlockedCompareExchange(p, 0, 0); }
void yieldThread() { Sleep(0); }
void sleepMs(int ms) { Sleep(ms > 0 ? (DWORD)ms : 0); }

#else

long atomicIncrement(volatile long *p) { return __sync_add_and_fetch(p, 1L); }
long atomicDecrement(volatile long *p) { return __sync_sub_and_fetch(p, 1L); }
long atomicAdd(volatile long *p, long delta) { return __sync_add_and_fetch(p, delta); }
long atomicExchange(volatile long *p, long value)
{
	// __sync_lock_test_and_set is only an acquire barrier, which is not
	// enough for SpinLock::unlock. A compare-and-swap loop is a full
	// barrier like InterlockedExchange (and ThreadSanitizer sees it).
	long old = __sync_val_compare_and_swap(p, 0L, 0L);
	for (;;) {
		long seen = __sync_val_compare_and_swap(p, old, value);
		if (seen == old)
			return old;
		old = seen;
	}
}
long atomicCompareExchange(volatile long *p, long exchange, long comparand)
{
	return __sync_val_compare_and_swap(p, comparand, exchange);
}
long atomicLoad(volatile long *p) { return __sync_val_compare_and_swap(p, 0L, 0L); }
void yieldThread() { sched_yield(); }
void sleepMs(int ms)
{
	if (ms <= 0) {
		sched_yield();
		return;
	}
	struct timespec t;
	t.tv_sec = ms / 1000;
	t.tv_nsec = (long)(ms % 1000) * 1000000L;
	nanosleep(&t, 0);
}

#endif

void SpinLock::lock()
{
	for (unsigned int n = 0; atomicCompareExchange(&state_, 1, 0) != 0; n++) {
		if (n >= 16)
			yieldThread();
	}
}

void SpinLock::unlock()
{
	atomicExchange(&state_, 0);
}

} // namespace rest
