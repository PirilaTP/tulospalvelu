// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestApp.h.

#include "RestChanges.h"

#include <string.h>
#include <wchar.h>

namespace rest {

namespace {

// Code unit of a wchar_t without sign extension. Decided by the
// preprocessor so that bcc32 does not warn about a constant condition.
inline unsigned long wideUnit(wchar_t w)
{
#if WCHAR_MAX <= 0xFFFF
	return (unsigned long)w & 0xFFFFUL;
#else
	return (unsigned long)w;
#endif
}

} // namespace

TimeChange classifyTime(long long oldMs, long long newMs)
{
	bool hadOld = oldMs != NO_TIME;
	bool hasNew = newMs != NO_TIME;
	if (!hadOld && !hasNew)
		return TIME_SAME;
	if (!hadOld)
		return TIME_SET;
	if (!hasNew)
		return TIME_CLEARED;
	return oldMs == newMs ? TIME_SAME : TIME_CHANGED;
}

int timeEventType(TimeChange c)
{
	switch (c) {
	case TIME_SET:
		return EVENT_PASSING;
	case TIME_CHANGED:
	case TIME_CLEARED:
		return EVENT_CORRECTION;
	default:
		return -1;
	}
}

bool isRunningStatus(char st)
{
	return st == '-' || st == 'T' || st == 'I' || st == 'B';
}

bool statusEventNeeded(char oldSt, char newSt)
{
	if (oldSt == newSt)
		return false;
	return !(isRunningStatus(oldSt) && isRunningStatus(newSt));
}

long long msOfDay(long long ms)
{
	const long long day = 86400000LL;
	ms %= day;
	if (ms < 0)
		ms += day;
	return ms;
}

void setEventTextW(char *dst, size_t size, const wchar_t *text)
{
	if (size == 0)
		return;
	size_t n = 0;
	if (text) {
		for (size_t i = 0; text[i]; i++) {
			unsigned long c = wideUnit(text[i]);
			if (c >= 0xD800UL && c <= 0xDBFFUL) {
				unsigned long lo = wideUnit(text[i + 1]);
				if (lo >= 0xDC00UL && lo <= 0xDFFFUL) {
					c = 0x10000UL + ((c - 0xD800UL) << 10) + (lo - 0xDC00UL);
					i++;
				} else
					c = 0xFFFDUL;
			} else if ((c >= 0xDC00UL && c <= 0xDFFFUL) || c > 0x10FFFFUL)
				c = 0xFFFDUL;
			unsigned char b[4];
			size_t len;
			if (c < 0x80UL) {
				b[0] = (unsigned char)c;
				len = 1;
			} else if (c < 0x800UL) {
				b[0] = (unsigned char)(0xC0 | (c >> 6));
				b[1] = (unsigned char)(0x80 | (c & 0x3F));
				len = 2;
			} else if (c < 0x10000UL) {
				b[0] = (unsigned char)(0xE0 | (c >> 12));
				b[1] = (unsigned char)(0x80 | ((c >> 6) & 0x3F));
				b[2] = (unsigned char)(0x80 | (c & 0x3F));
				len = 3;
			} else {
				b[0] = (unsigned char)(0xF0 | (c >> 18));
				b[1] = (unsigned char)(0x80 | ((c >> 12) & 0x3F));
				b[2] = (unsigned char)(0x80 | ((c >> 6) & 0x3F));
				b[3] = (unsigned char)(0x80 | (c & 0x3F));
				len = 4;
			}
			if (n + len > size - 1)
				break;
			memcpy(dst + n, b, len);
			n += len;
		}
	}
	dst[n] = 0;
}

// ---------------------------------------------------------------------

ChangeTracker::ChangeTracker(int classes, int legs, int records)
	: classes_(classes > 0 ? classes : 0), legs_(legs > 0 ? legs : 1),
	records_(records > 0 ? records : 0), version_(0), allDirty_(false)
{
	classVersion_ = new long[classes_ > 0 ? classes_ : 1];
	legVersion_ = new long[classes_ * legs_ > 0 ? classes_ * legs_ : 1];
	pendingSince_ = new long long[classes_ * legs_ > 0 ? classes_ * legs_ : 1];
	dirtyMark_ = new unsigned char[records_ > 0 ? records_ : 1];
	for (int i = 0; i < classes_; i++)
		classVersion_[i] = 0;
	for (int i = 0; i < classes_ * legs_; i++) {
		legVersion_[i] = 0;
		pendingSince_[i] = 0;
	}
	memset(dirtyMark_, 0, records_ > 0 ? records_ : 1);
}

ChangeTracker::~ChangeTracker()
{
	delete[] classVersion_;
	delete[] legVersion_;
	delete[] pendingSince_;
	delete[] dirtyMark_;
}

void ChangeTracker::bumpClass(int classIdx, int leg, long long nowMs)
{
	if (classIdx < 0 || classIdx >= classes_ || leg >= legs_) {
		for (int c = 0; c < classes_; c++)
			bumpClass(c, -1, nowMs);
		return;
	}
	atomicIncrement(&classVersion_[classIdx]);
	int first = leg < 0 ? 0 : leg, last = leg < 0 ? legs_ - 1 : leg;
	for (int l = first; l <= last; l++) {
		int i = classIdx * legs_ + l;
		atomicIncrement(&legVersion_[i]);
		if (pendingSince_[i] == 0)
			pendingSince_[i] = nowMs > 0 ? nowMs : 1;
	}
}

void ChangeTracker::recordChanged(int record, int classIdx, int leg, long long nowMs)
{
	SpinGuard g(lock_);
	if (record < 0 || record >= records_)
		allDirty_ = true;
	else if (!dirtyMark_[record]) {
		// The mark is set only after the record is in the list: a failed
		// push_back must not leave a mark without a list entry (review of
		// #113, finding 4). If it fails, every record is read again.
		try {
			dirty_.push_back(record);
			dirtyMark_[record] = 1;
		}
		catch (...) {
			allDirty_ = true;
		}
	}
	bumpClass(classIdx, leg, nowMs);
	// Last, so that a reader who sees the new competition version also
	// sees the class versions.
	atomicIncrement(&version_);
}

void ChangeTracker::classChanged(int classIdx, long long nowMs)
{
	SpinGuard g(lock_);
	bumpClass(classIdx, -1, nowMs);
	atomicIncrement(&version_);
}

long ChangeTracker::version() const
{
	return atomicLoad(const_cast<volatile long *>(&version_));
}

long ChangeTracker::classVersion(int classIdx) const
{
	if (classIdx < 0 || classIdx >= classes_)
		return -1;
	return atomicLoad(&classVersion_[classIdx]);
}

long ChangeTracker::legVersion(int classIdx, int leg) const
{
	if (classIdx < 0 || classIdx >= classes_ || leg < 0 || leg >= legs_)
		return -1;
	return atomicLoad(&legVersion_[classIdx * legs_ + leg]);
}

long long ChangeTracker::pendingSinceMs(int classIdx, int leg) const
{
	if (classIdx < 0 || classIdx >= classes_ || leg < 0 || leg >= legs_)
		return 0;
	SpinGuard g(lock_);
	return pendingSince_[classIdx * legs_ + leg];
}

void ChangeTracker::clearPending(int classIdx, int leg)
{
	if (classIdx < 0 || classIdx >= classes_ || leg < 0 || leg >= legs_)
		return;
	SpinGuard g(lock_);
	pendingSince_[classIdx * legs_ + leg] = 0;
}

bool ChangeTracker::takeDirty(std::vector<int> &out)
{
	out.clear();
	SpinGuard g(lock_);
	bool all = allDirty_;
	allDirty_ = false;
	if (!all)
		out.swap(dirty_);
	for (size_t i = 0; i < (all ? dirty_.size() : out.size()); i++)
		dirtyMark_[all ? dirty_[i] : out[i]] = 0;
	dirty_.clear();
	return all;
}

size_t ChangeTracker::dirtyCount() const
{
	SpinGuard g(lock_);
	return allDirty_ ? (size_t)records_ : dirty_.size();
}

void ChangeTracker::markAllDirty()
{
	SpinGuard g(lock_);
	allDirty_ = true;
}

// ---------------------------------------------------------------------

EventLog::EventLog(size_t capacity) : buf_(capacity)
{
}

long long EventLog::publish(const Event &e)
{
	SpinGuard g(lock_);
	return buf_.append(e);
}

EventQueryResult EventLog::query(const EventQuery &q) const
{
	SpinGuard g(lock_);
	return buf_.query(q);
}

void EventLog::reset()
{
	SpinGuard g(lock_);
	buf_.reset();
}

long long EventLog::lastSeq() const
{
	SpinGuard g(lock_);
	return buf_.lastSeq();
}

} // namespace rest
