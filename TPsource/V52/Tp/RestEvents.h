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

// REST API: event buffer shared by the API and, later, the "Viimeiset
// tapahtumat" windows (V-ARK-2). Events are written synchronously on the
// save path (V-VM-17) and read by GET /controls/{code}/passings (V-PST-1..3)
// and the WebSocket (phase 3). A fixed ring of fixed-size records: append
// is constant time and allocates nothing, so it can run under
// tall_CriticalSection (V-VM-13). seq starts at 1 and never goes back,
// also not when the buffer is emptied on a stage change; a reader whose
// position has been overwritten gets gap = true (V-WS-4).
// Not thread safe: the adapter holds its own short lock around append and
// query. Pure unit, C++03. Tested in Tests/rest/RestEventsTest.cpp.

#ifndef RESTEVENTS_DEFINED
#define RESTEVENTS_DEFINED

#include <stddef.h>
#include <string>
#include <vector>

namespace rest {

// Fixed layout for all structures here: tputil.h sets 1-byte packing for
// bcc32 in the adapters that include this header (V-ARK-9).
#pragma pack(push, 8)

// Event types (V-PST-5). The values are stored in Event::type.
enum EventType {
	EVENT_PASSING = 0,          // split or finish time
	EVENT_STATUS,               // dnf, dsq, dns
	EVENT_CORRECTION,           // an earlier time changed or was cleared (V-PST-9)
	EVENT_START_CHANGE,
	EVENT_PUNCH,                // stored punch (V-WS-6)
	EVENT_PENALTY,              // shooting penalties (V-SYO-16)
	EVENT_COMPETITOR_UPDATE,    // name, card, ... (V-SYO-14, V-SYO-19)
	EVENT_TYPE_COUNT
};

// "passing", "status", ...; NULL for an unknown value.
const char *eventTypeName(int type);
// Inverse of eventTypeName; -1 if unknown.
int eventTypeFromName(const std::string &name);

// Point of an event in the message convention (V-PST-9: splitIndex):
// -1 start, 0 finish, > 0 intermediate point index of the class.
enum {
	EVENT_POINT_START = -1,
	EVENT_POINT_FINISH = 0
};

// Event::origin (phase 5 batch 3, V-SYO-3b).
enum {
	EVENT_ORIGIN_API = 1,           // the change came through the API
	EVENT_ORIGIN_PREVIOUS_API = 2   // it replaced a start time set through the API
};

#define REST_EVENT_NAME_BYTES 64
#define REST_EVENT_CLUB_BYTES 48
#define REST_EVENT_COUNTRY_BYTES 4

// One event. Plain data without constructors (V-ARK-9: fixed layout,
// checked in RestEvents.cpp). Use clearEvent() before filling. Texts are
// UTF-8, NUL terminated, cut at a character boundary (setEventText).
struct Event {
	long long seq;              // set by EventBuffer::append
	long long recordedAtMs;     // wall clock, ms since 1970 UTC
	long long timeMs;           // time from start at the point; -1 = null (cleared, dns)
	long long clockMs;          // clock time of the passing, ms of day; -1 = unknown
	long long gapMs;            // gap to the leader at the point; -1 = null
	int type;                   // EventType
	int classId;                // class index + 1
	int leg;                    // relay leg 1..n, 0 = individual
	int bib;                    // competitor or team number
	int record;                 // record number (DATAREF) for look-ups
	int point;                  // EVENT_POINT_START, EVENT_POINT_FINISH or split index
	int controlCode;            // 0 = none (start, finish, point without a code)
	int rank;                   // rank at the point; 0 = null
	char status;                // status letter (tark: - T I H K O E V P X M B)
	char cleared;               // 1 = the time was cleared (V-PST-9)
	char name[REST_EVENT_NAME_BYTES];
	char club[REST_EVENT_CLUB_BYTES];
	char country[REST_EVENT_COUNTRY_BYTES];
	char occurrence;            // pass of controlCode on the course, 1..; 0 = unknown
	                            // (point ids {code} and {code}.{n}, V-API-4)
	char origin;                // EVENT_ORIGIN_* bits; start_change only (V-SYO-3b)
	int badge;                  // card number at the time of the event; 0 = none
	                            // (V-MAL-5; shown to the safety role only)
	char shootings[8];          // penalty only: '0'..'9' or '-' per shooting,
	                            // NUL terminated (V-SYO-16)
	char shooting;              // penalty only: the shooting that changed, 1..;
	                            // 0 = none or several
	char vip;                   // highlight class 0..3 of the competitor (V-SRJ-12,
	                            // V-PST-6: vip_passing); 0 = none
};


// Zeroes the event and sets the null markers (-1).
void clearEvent(Event &e);

// Copies UTF-8 text into a fixed field, cut at a character boundary so
// that the result is valid UTF-8 if the input is.
void setEventText(char *dst, size_t size, const std::string &text);

// Filter of a query.
struct EventQuery {
	long long since;            // only seq > since; 0 = from the oldest held
	size_t limit;               // at most this many; 0 = no limit
	bool newestFirst;           // true: the newest matching events (passings);
	                            // false: the oldest after since (resume, WebSocket)
	int controlCode;            // EVENT_CONTROL_ALL, EVENT_CONTROL_FINISH or a code
	std::vector<int> classIds;  // empty = all classes
	unsigned int typeMask;      // bit (1 << EventType); 0 = all types
	EventQuery() : since(0), limit(50), newestFirst(true), controlCode(-1), typeMask(0) {}
};

enum {
	EVENT_CONTROL_ALL = -1,     // code=all (V-PST-2)
	EVENT_CONTROL_FINISH = -2   // the finish (point EVENT_POINT_FINISH)
};

struct EventQueryResult {
	std::vector<Event> events;
	long long lastSeq;          // newest seq in the buffer (0 = nothing yet)
	bool gap;                   // events after since were already overwritten
	bool more;                  // limit left out matching events
	EventQueryResult() : lastSeq(0), gap(false), more(false) {}
};

class EventBuffer {
public:
	// capacity >= 1 (events.buffer_size, default 5000, V-PST-4).
	explicit EventBuffer(size_t capacity);

	// Stores a copy with the next seq and returns that seq.
	long long append(const Event &e);

	// Empties the buffer; seq continues from where it was.
	void reset();

	EventQueryResult query(const EventQuery &q) const;

	long long lastSeq() const { return lastSeq_; }
	// Oldest seq still held; 0 when empty.
	long long oldestSeq() const;
	size_t size() const { return count_; }
	size_t capacity() const { return ring_.size(); }

private:
	const Event &at(long long seq) const;
	static bool matches(const Event &e, const EventQuery &q);

	std::vector<Event> ring_;
	size_t count_;
	long long lastSeq_;
};

#pragma pack(pop)

} // namespace rest

#endif
