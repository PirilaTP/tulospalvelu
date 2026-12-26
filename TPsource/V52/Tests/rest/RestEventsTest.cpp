// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestEvents.h.

// Event buffer V-ARK-2, V-PST-1..5, V-PST-9, gap V-WS-4.

#include "doctest.h"
#include "RestEvents.h"
#include <string.h>

using namespace rest;

static Event ev(int type, int classId, int point, int code, int bib)
{
	Event e;
	clearEvent(e);
	e.type = type;
	e.classId = classId;
	e.point = point;
	e.controlCode = code;
	e.bib = bib;
	return e;
}

TEST_CASE("event type names") {
	CHECK(std::string(eventTypeName(EVENT_PASSING)) == "passing");
	CHECK(std::string(eventTypeName(EVENT_START_CHANGE)) == "start_change");
	CHECK(std::string(eventTypeName(EVENT_COMPETITOR_UPDATE)) == "competitor_update");
	CHECK(eventTypeName(-1) == 0);
	CHECK(eventTypeName(EVENT_TYPE_COUNT) == 0);
	for (int i = 0; i < EVENT_TYPE_COUNT; i++)
		CHECK(eventTypeFromName(eventTypeName(i)) == i);
	CHECK(eventTypeFromName("Passing") == -1);
}

TEST_CASE("clearEvent sets the null markers") {
	Event e;
	memset(&e, 0x5a, sizeof(e));
	clearEvent(e);
	CHECK(e.seq == 0);
	CHECK(e.timeMs == -1);
	CHECK(e.clockMs == -1);
	CHECK(e.gapMs == -1);
	CHECK(e.rank == 0);
	CHECK(e.name[0] == 0);
	CHECK(e.cleared == 0);
}

TEST_CASE("setEventText cuts at a UTF-8 character boundary") {
	char buf[8];
	// "A" + U+00C4 (2 bytes) + "B"
	const std::string s = "A\xC3\x84" "B";
	setEventText(buf, 5, s);
	CHECK(std::string(buf) == s);
	setEventText(buf, 4, s);
	CHECK(std::string(buf) == "A\xC3\x84");
	setEventText(buf, 3, s);
	CHECK(std::string(buf) == "A");
	setEventText(buf, 1, s);
	CHECK(std::string(buf) == "");
	// U+20AC (3 bytes) cut after its first or second byte
	const std::string euro = "\xE2\x82\xAC";
	setEventText(buf, 3, euro);
	CHECK(std::string(buf) == "");
	setEventText(buf, 4, euro);
	CHECK(std::string(buf) == euro);
}

TEST_CASE("append numbers events from 1 and newest first query") {
	EventBuffer b(10);
	CHECK(b.lastSeq() == 0);
	CHECK(b.oldestSeq() == 0);
	CHECK(b.append(ev(EVENT_PASSING, 1, 1, 101, 11)) == 1);
	CHECK(b.append(ev(EVENT_PASSING, 1, 2, 102, 11)) == 2);
	CHECK(b.append(ev(EVENT_PASSING, 1, 0, 0, 11)) == 3);
	CHECK(b.size() == 3);
	CHECK(b.oldestSeq() == 1);

	EventQuery q;
	EventQueryResult r = b.query(q);
	REQUIRE(r.events.size() == 3);
	CHECK(r.events[0].seq == 3);
	CHECK(r.events[2].seq == 1);
	CHECK(r.lastSeq == 3);
	CHECK_FALSE(r.gap);
	CHECK_FALSE(r.more);
}

TEST_CASE("limit and more") {
	EventBuffer b(10);
	for (int i = 0; i < 6; i++)
		b.append(ev(EVENT_PASSING, 1, 1, 101, i));
	EventQuery q;
	q.limit = 4;
	EventQueryResult r = b.query(q);
	REQUIRE(r.events.size() == 4);
	CHECK(r.events[0].seq == 6);
	CHECK(r.events[3].seq == 3);
	CHECK(r.more);

	q.newestFirst = false;
	q.since = 1;
	r = b.query(q);
	REQUIRE(r.events.size() == 4);
	CHECK(r.events[0].seq == 2);
	CHECK(r.events[3].seq == 5);
	CHECK(r.more);

	q.limit = 0;
	r = b.query(q);
	CHECK(r.events.size() == 5);
	CHECK_FALSE(r.more);
}

TEST_CASE("since returns only newer events") {
	EventBuffer b(10);
	for (int i = 0; i < 5; i++)
		b.append(ev(EVENT_PASSING, 1, 1, 101, i));
	EventQuery q;
	q.since = 3;
	EventQueryResult r = b.query(q);
	REQUIRE(r.events.size() == 2);
	CHECK(r.events[0].seq == 5);
	CHECK(r.events[1].seq == 4);
	CHECK_FALSE(r.gap);

	q.since = 5;
	r = b.query(q);
	CHECK(r.events.empty());
	CHECK_FALSE(r.gap);

	// A client ahead of the buffer (e.g. after a program restart) gets
	// nothing and a gap, so that it reloads; lastSeq tells it where the
	// buffer is (review of #116, R3).
	q.since = 99;
	r = b.query(q);
	CHECK(r.events.empty());
	CHECK(r.gap);
	CHECK(r.lastSeq == 5);
	q.since = 6;
	CHECK(b.query(q).gap);
}

TEST_CASE("ring overwrite gives gap") {
	EventBuffer b(3);
	for (int i = 1; i <= 5; i++)
		b.append(ev(EVENT_PASSING, 1, 1, 101, i));
	CHECK(b.size() == 3);
	CHECK(b.capacity() == 3);
	CHECK(b.oldestSeq() == 3);

	EventQuery q;
	q.newestFirst = false;
	q.limit = 0;
	q.since = 1;            // 2 was overwritten
	EventQueryResult r = b.query(q);
	CHECK(r.gap);
	REQUIRE(r.events.size() == 3);
	CHECK(r.events[0].seq == 3);
	CHECK(r.events[0].bib == 3);
	CHECK(r.events[2].bib == 5);

	q.since = 2;            // 3.. still held
	r = b.query(q);
	CHECK_FALSE(r.gap);
	CHECK(r.events.size() == 3);

	q.since = 0;            // from the oldest held: not a gap
	r = b.query(q);
	CHECK_FALSE(r.gap);
}

TEST_CASE("reset keeps seq increasing and reports the lost events as gap") {
	EventBuffer b(5);
	b.append(ev(EVENT_PASSING, 1, 1, 101, 1));
	b.append(ev(EVENT_PASSING, 1, 1, 101, 2));
	b.reset();
	CHECK(b.size() == 0);
	CHECK(b.oldestSeq() == 0);
	CHECK(b.lastSeq() == 2);

	EventQuery q;
	q.since = 1;
	EventQueryResult r = b.query(q);
	CHECK(r.gap);
	CHECK(r.events.empty());
	q.since = 2;
	CHECK_FALSE(b.query(q).gap);

	CHECK(b.append(ev(EVENT_PASSING, 1, 1, 101, 3)) == 3);
	q.since = 2;
	r = b.query(q);
	CHECK_FALSE(r.gap);
	REQUIRE(r.events.size() == 1);
	CHECK(r.events[0].bib == 3);
}

TEST_CASE("filters: control code, finish, classes and types") {
	EventBuffer b(20);
	b.append(ev(EVENT_PASSING, 1, 1, 101, 1));          // 1
	b.append(ev(EVENT_PASSING, 2, 3, 101, 2));          // 2: same code, other class and index
	b.append(ev(EVENT_PASSING, 1, 2, 102, 1));          // 3
	b.append(ev(EVENT_PASSING, 1, 0, 0, 1));            // 4: finish
	b.append(ev(EVENT_STATUS, 2, 0, 0, 2));             // 5: status at finish
	b.append(ev(EVENT_START_CHANGE, 1, -1, 0, 3));      // 6: start
	b.append(ev(EVENT_CORRECTION, 1, 1, 101, 1));       // 7

	EventQuery q;
	q.limit = 0;
	q.controlCode = 101;
	EventQueryResult r = b.query(q);
	REQUIRE(r.events.size() == 3);
	CHECK(r.events[0].seq == 7);
	CHECK(r.events[1].seq == 2);
	CHECK(r.events[2].seq == 1);

	q.controlCode = EVENT_CONTROL_FINISH;
	r = b.query(q);
	REQUIRE(r.events.size() == 2);
	CHECK(r.events[0].seq == 5);
	CHECK(r.events[1].seq == 4);

	q.controlCode = EVENT_CONTROL_ALL;
	q.classIds.push_back(2);
	r = b.query(q);
	REQUIRE(r.events.size() == 2);
	CHECK(r.events[0].seq == 5);
	CHECK(r.events[1].seq == 2);

	q.classIds.clear();
	q.typeMask = (1u << EVENT_PASSING);
	r = b.query(q);
	CHECK(r.events.size() == 4);

	q.typeMask = (1u << EVENT_CORRECTION) | (1u << EVENT_START_CHANGE);
	r = b.query(q);
	REQUIRE(r.events.size() == 2);
	CHECK(r.events[0].seq == 7);
	CHECK(r.events[1].seq == 6);
}

TEST_CASE("a filtered query with limit scans past non-matching events") {
	EventBuffer b(20);
	b.append(ev(EVENT_PASSING, 1, 1, 101, 1));
	for (int i = 0; i < 10; i++)
		b.append(ev(EVENT_PASSING, 1, 2, 102, 2));
	b.append(ev(EVENT_PASSING, 1, 1, 101, 3));
	EventQuery q;
	q.controlCode = 101;
	q.limit = 1;
	EventQueryResult r = b.query(q);
	REQUIRE(r.events.size() == 1);
	CHECK(r.events[0].bib == 3);
	CHECK(r.more);
}

TEST_CASE("cleared correction keeps its fields (V-PST-9)") {
	EventBuffer b(4);
	Event e = ev(EVENT_CORRECTION, 1, 2, 102, 7);
	e.cleared = 1;
	e.status = '-';
	setEventText(e.name, sizeof(e.name), "Virtanen Matti");
	setEventText(e.country, sizeof(e.country), "FIN");
	b.append(e);
	EventQueryResult r = b.query(EventQuery());
	REQUIRE(r.events.size() == 1);
	CHECK(r.events[0].cleared == 1);
	CHECK(r.events[0].timeMs == -1);
	CHECK(std::string(r.events[0].name) == "Virtanen Matti");
	CHECK(std::string(r.events[0].country) == "FIN");
}

TEST_CASE("capacity below one is one") {
	EventBuffer b(0);
	CHECK(b.capacity() == 1);
	b.append(ev(EVENT_PASSING, 1, 1, 101, 1));
	b.append(ev(EVENT_PASSING, 1, 1, 101, 2));
	CHECK(b.size() == 1);
	CHECK(b.oldestSeq() == 2);
}
