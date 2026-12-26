// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestApp.h.

// Change notification of the REST API (phase 2, batch 2; requirements
// V-VM-1, V-VM-13, V-VM-14, V-VM-16, V-VM-17, V-ARK-2).
//
// The save path (Hk/HkDat.cpp PUTREC, Juk/vdat.cpp tallenna) calls the
// domain adapter (Hk/HkRest.cpp, Juk/VRest.cpp), which calls this unit:
// - ChangeTracker: change counters for the whole competition, per class
//   and per class + leg, read without a lock; the set of changed records
//   (one mark per record, cannot overflow) for the read model builder;
//   the time of the first change since the last build (decideBuild).
// - EventLog: the event buffer (RestEvents.h) behind its own spin lock, so
//   that the save path and the request threads can use it at once.
// - The comparison rules that turn an old and a new value into an event.
//
// Pure unit (V-TST-5): no globals, no windows.h. All operations take
// constant time apart from classChanged(-1) and takeDirty().

#ifndef RESTCHANGES_DEFINED
#define RESTCHANGES_DEFINED

#include <stddef.h>
#include <vector>
#include "RestAtomic.h"
#include "RestEvents.h"

namespace rest {

#pragma pack(push, 8)

// "No time" for the comparison helpers.
const long long NO_TIME = -1;

enum TimeChange {
	TIME_SAME,      // no change (also none -> none)
	TIME_SET,       // none -> time: a passing
	TIME_CHANGED,   // time -> another time: a correction
	TIME_CLEARED    // time -> none: a correction with cleared (V-PST-9)
};

TimeChange classifyTime(long long oldMs, long long newMs);

// EVENT_PASSING for TIME_SET, EVENT_CORRECTION for TIME_CHANGED and
// TIME_CLEARED, -1 for TIME_SAME.
int timeEventType(TimeChange c);

// Status letters (tark) that mean "in the race or accepted": '-' accepted,
// 'T' not yet checked, 'I' card read, 'B' seen. Other letters (dnf, dsq,
// dns, absent, vacant, ...) are outcomes that a status event reports.
bool isRunningStatus(char st);

// A status event is published when the letter changes and at least one
// side is an outcome (V-PST-5). Changes inside the running group (e.g.
// card read -> accepted) are not events; the passing already told it.
bool statusEventNeeded(char oldSt, char newSt);

// Milliseconds of the day 0..86399999 (also for negative input).
long long msOfDay(long long ms);

// UTF-8 of a wide string into a fixed buffer, cut at a character
// boundary, always terminated. 16-bit wchar_t (surrogate pairs) and
// 32-bit wchar_t are both handled; an unpaired surrogate becomes U+FFFD.
// Does not allocate (it runs in the save path).
void setEventTextW(char *dst, size_t size, const wchar_t *text);

class ChangeTracker {
public:
	// classes: class slots 0..classes-1, legs: leg slots per class (1 for
	// the individual competition), records: record numbers 0..records-1.
	ChangeTracker(int classes, int legs, int records);
	~ChangeTracker();

	// A record changed in class classIdx, leg 0..legs-1 or -1 for all
	// legs. Increments the competition, class and leg counters and marks
	// the record. A class or leg outside the slots counts as a change of
	// every class, a record outside the slots as a change of every record:
	// a change is never lost, at worst more is rebuilt.
	void recordChanged(int record, int classIdx, int leg, long long nowMs);

	// Class data, split points or courses of a class changed; -1 = all
	// classes (class file written, stage change, V-VM-16).
	void classChanged(int classIdx, long long nowMs);

	long version() const;
	long classVersion(int classIdx) const;     // -1 if out of range
	long legVersion(int classIdx, int leg) const;

	// Time of the first change of the class (and leg) after the last
	// clearPending (BuildState::changedAtMs); 0 = none.
	long long pendingSinceMs(int classIdx, int leg = 0) const;
	// Called by the builder before it copies the class (leg). A change
	// during the copy sets the time again, which only causes one more
	// build.
	void clearPending(int classIdx, int leg = 0);

	// Moves the marked records to out (ascending order not guaranteed) and
	// clears the marks. Returns true if every record must be read again
	// (record outside the slots, markAllDirty); out is then empty.
	bool takeDirty(std::vector<int> &out);
	size_t dirtyCount() const;
	// Full reload: initial load and stage change (V-VM-15).
	void markAllDirty();

	int classSlots() const { return classes_; }
	int legSlots() const { return legs_; }

private:
	ChangeTracker(const ChangeTracker &);
	ChangeTracker &operator=(const ChangeTracker &);
	void bumpClass(int classIdx, int leg, long long nowMs);   // caller holds lock_

	int classes_;
	int legs_;
	int records_;
	// Separate 4-byte aligned counters, not fields of packed structures
	// (V-ARK-9). Written with atomicIncrement, read with atomicLoad.
	volatile long version_;
	volatile long *classVersion_;   // [classes_]
	volatile long *legVersion_;     // [classes_ * legs_]

	mutable SpinLock lock_;         // guards the members below
	long long *pendingSince_;       // [classes_ * legs_]
	unsigned char *dirtyMark_;      // [records_]
	std::vector<int> dirty_;
	bool allDirty_;
};

// EventBuffer with a lock. publish() is called in the save path, query()
// in request threads; the lock is held for the copy only.
class EventLog {
public:
	explicit EventLog(size_t capacity);
	long long publish(const Event &e);
	EventQueryResult query(const EventQuery &q) const;
	// Stage change (decision 29): empty, seq continues.
	void reset();
	long long lastSeq() const;
	size_t capacity() const { return buf_.capacity(); }
private:
	EventLog(const EventLog &);
	EventLog &operator=(const EventLog &);
	mutable SpinLock lock_;
	EventBuffer buf_;
};

#pragma pack(pop)

} // namespace rest

#endif
