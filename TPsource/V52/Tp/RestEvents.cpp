// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestEvents.h.

#include "RestEvents.h"
#include <string.h>

namespace rest {

// Compile-time layout checks (V-ARK-9): the same on bcc32, MSVC and g++.
// A negative array size fails the build.
typedef char RestEventSizeCheck[sizeof(Event) == 208 ? 1 : -1];
typedef char RestEventNameOffsetCheck[offsetof(Event, name) == 74 ? 1 : -1];
typedef char RestEventCountryOffsetCheck[offsetof(Event, country) == 186 ? 1 : -1];
typedef char RestEventOriginOffsetCheck[offsetof(Event, origin) == 191 ? 1 : -1];
typedef char RestEventShootingsOffsetCheck[offsetof(Event, shootings) == 196 ? 1 : -1];
typedef char RestEventVipOffsetCheck[offsetof(Event, vip) == 205 ? 1 : -1];

static const char *const TYPE_NAMES[EVENT_TYPE_COUNT] = {
	"passing", "status", "correction", "start_change", "punch", "penalty", "competitor_update"
};

const char *eventTypeName(int type)
{
	if (type < 0 || type >= EVENT_TYPE_COUNT)
		return 0;
	return TYPE_NAMES[type];
}

int eventTypeFromName(const std::string &name)
{
	for (int i = 0; i < EVENT_TYPE_COUNT; i++) {
		if (name == TYPE_NAMES[i])
			return i;
	}
	return -1;
}

void clearEvent(Event &e)
{
	memset(&e, 0, sizeof(e));
	e.timeMs = -1;
	e.clockMs = -1;
	e.gapMs = -1;
}

void setEventText(char *dst, size_t size, const std::string &text)
{
	if (size == 0)
		return;
	size_t n = text.size();
	if (n > size - 1) {
		n = size - 1;
		// Step back over continuation bytes (10xxxxxx) so that a multi-byte
		// character is not cut in the middle.
		while (n > 0 && ((unsigned char)text[n] & 0xC0) == 0x80)
			n--;
	}
	memcpy(dst, text.data(), n);
	dst[n] = 0;
}

EventBuffer::EventBuffer(size_t capacity) : count_(0), lastSeq_(0)
{
	if (capacity < 1)
		capacity = 1;
	Event blank;
	clearEvent(blank);
	ring_.assign(capacity, blank);
}

long long EventBuffer::append(const Event &e)
{
	lastSeq_++;
	Event &slot = ring_[(size_t)(lastSeq_ % (long long)ring_.size())];
	slot = e;
	slot.seq = lastSeq_;
	if (count_ < ring_.size())
		count_++;
	return lastSeq_;
}

void EventBuffer::reset()
{
	count_ = 0;
}

long long EventBuffer::oldestSeq() const
{
	return count_ ? lastSeq_ - (long long)count_ + 1 : 0;
}

const Event &EventBuffer::at(long long seq) const
{
	return ring_[(size_t)(seq % (long long)ring_.size())];
}

bool EventBuffer::matches(const Event &e, const EventQuery &q)
{
	if (q.typeMask && !(q.typeMask & (1u << e.type)))
		return false;
	if (q.controlCode == EVENT_CONTROL_FINISH) {
		if (e.point != EVENT_POINT_FINISH)
			return false;
	}
	else if (q.controlCode != EVENT_CONTROL_ALL) {
		if (e.controlCode != q.controlCode || e.point <= 0)
			return false;
	}
	if (!q.classIds.empty()) {
		bool found = false;
		for (size_t i = 0; i < q.classIds.size() && !found; i++)
			found = q.classIds[i] == e.classId;
		if (!found)
			return false;
	}
	return true;
}

EventQueryResult EventBuffer::query(const EventQuery &q) const
{
	EventQueryResult r;
	r.lastSeq = lastSeq_;
	long long since = q.since < 0 ? 0 : q.since;
	long long oldest = oldestSeq();
	if (since > lastSeq_) {
		// A client ahead of us has numbers from before a program restart:
		// report a gap so that it reloads and goes on from lastSeq (review
		// of #116, R3; V-WS-4).
		since = lastSeq_;
		r.gap = true;
	}
	// Events since+1 .. oldest-1 existed but are gone (also after reset()).
	else if (since > 0 && since + 1 < (oldest ? oldest : lastSeq_ + 1))
		r.gap = true;
	if (!count_)
		return r;
	long long first = since + 1 > oldest ? since + 1 : oldest;
	if (q.newestFirst) {
		for (long long s = lastSeq_; s >= first; s--) {
			const Event &e = at(s);
			if (!matches(e, q))
				continue;
			if (q.limit && r.events.size() >= q.limit) {
				r.more = true;
				break;
			}
			r.events.push_back(e);
		}
	}
	else {
		for (long long s = first; s <= lastSeq_; s++) {
			const Event &e = at(s);
			if (!matches(e, q))
				continue;
			if (q.limit && r.events.size() >= q.limit) {
				r.more = true;
				break;
			}
			r.events.push_back(e);
		}
	}
	return r;
}

} // namespace rest
