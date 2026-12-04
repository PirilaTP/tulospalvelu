// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila

// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.

// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.

// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

// REST API: atomic counters and a short spin lock for the change counters
// (V-VM-1) and the reference counts of the read models (V-VM-6). C++03 has
// no std::atomic, so the operations are functions implemented in
// RestAtomic.cpp: Interlocked* on Windows, the GCC __sync builtins
// elsewhere (the g++ unit tests). This header does not include windows.h,
// so the pure units that use it stay free of it (V-TST-5). Counters are
// separate 4-byte aligned volatile longs, not fields of packed structures
// (V-ARK-9). Tested in Tests/rest/RestSnapshotTest.cpp.

#ifndef RESTATOMIC_DEFINED
#define RESTATOMIC_DEFINED

namespace rest {

// All return the new value, except atomicExchange and
// atomicCompareExchange, which return the previous value. Full barriers.
long atomicIncrement(volatile long *p);
long atomicDecrement(volatile long *p);
long atomicAdd(volatile long *p, long delta);
long atomicExchange(volatile long *p, long value);
long atomicCompareExchange(volatile long *p, long exchange, long comparand);
long atomicLoad(volatile long *p);

// Gives the rest of the time slice to another thread.
void yieldThread();
// Sleeps at least ms milliseconds (0 = yield).
void sleepMs(int ms);

#pragma pack(push, 8)

// Lock for a few instructions (swapping a pointer and its reference
// count). Never held while allocating, building or doing I/O.
class SpinLock {
public:
	SpinLock() : state_(0) {}
	void lock();
	void unlock();
private:
	SpinLock(const SpinLock &);
	SpinLock &operator=(const SpinLock &);
	volatile long state_;
};

class SpinGuard {
public:
	explicit SpinGuard(SpinLock &l) : l_(l) { l_.lock(); }
	~SpinGuard() { l_.unlock(); }
private:
	SpinGuard(const SpinGuard &);
	SpinGuard &operator=(const SpinGuard &);
	SpinLock &l_;
};

#pragma pack(pop)

} // namespace rest

#endif
