// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestChanges.h.

// Change counters and the set of changed records (V-VM-1, V-VM-14,
// V-VM-16), the event rules (V-VM-17, V-PST-5, V-PST-9) and the locked
// event log (V-ARK-2). The stress test uses C++11 threads (tests only).

#include "doctest.h"
#include "RestChanges.h"
#include <algorithm>
#include <string>
#include <thread>
#include <vector>

using namespace rest;

TEST_CASE("time comparison gives passing, correction and clear") {
	CHECK(classifyTime(NO_TIME, NO_TIME) == TIME_SAME);
	CHECK(classifyTime(1000, 1000) == TIME_SAME);
	CHECK(classifyTime(NO_TIME, 1000) == TIME_SET);
	CHECK(classifyTime(1000, 2000) == TIME_CHANGED);
	CHECK(classifyTime(1000, NO_TIME) == TIME_CLEARED);
	// Time 0 is a real time (e.g. a start at 00:00:00), not "none".
	CHECK(classifyTime(NO_TIME, 0) == TIME_SET);

	CHECK(timeEventType(TIME_SAME) == -1);
	CHECK(timeEventType(TIME_SET) == EVENT_PASSING);
	CHECK(timeEventType(TIME_CHANGED) == EVENT_CORRECTION);
	CHECK(timeEventType(TIME_CLEARED) == EVENT_CORRECTION);
}

TEST_CASE("status events only for outcomes") {
	CHECK_FALSE(statusEventNeeded('-', '-'));
	CHECK_FALSE(statusEventNeeded('I', '-'));   // card read -> accepted
	CHECK_FALSE(statusEventNeeded('T', 'B'));
	CHECK(statusEventNeeded('-', 'K'));         // dnf
	CHECK(statusEventNeeded('-', 'H'));         // dsq
	CHECK(statusEventNeeded('H', '-'));         // dsq cancelled
	CHECK(statusEventNeeded('T', 'E'));         // dns
	CHECK(statusEventNeeded('K', 'H'));
	CHECK(isRunningStatus('-'));
	CHECK_FALSE(isRunningStatus('P'));
}

TEST_CASE("milliseconds of day") {
	CHECK(msOfDay(0) == 0);
	CHECK(msOfDay(86400000LL) == 0);
	CHECK(msOfDay(86400000LL + 5) == 5);
	CHECK(msOfDay(-1) == 86399999LL);
	CHECK(msOfDay(-86400000LL * 3 - 10) == 86400000LL - 10);
}

TEST_CASE("wide text to fixed UTF-8 buffer") {
	char b[16];
	setEventTextW(b, sizeof(b), L"Virtanen");
	CHECK(std::string(b) == "Virtanen");
	setEventTextW(b, sizeof(b), 0);
	CHECK(std::string(b) == "");

	setEventTextW(b, sizeof(b), L"\x00c4\x00e4ni\x00f6");   // Aanio with dots
	CHECK(std::string(b) == "\xc3\x84\xc3\xa4ni\xc3\xb6");

	// Cut at a character boundary: 7 bytes room, "ab" + three 2-byte chars
	// would need 8.
	char s[8];
	setEventTextW(s, sizeof(s), L"ab\x00e4\x00e4\x00e4");
	CHECK(std::string(s) == "ab\xc3\xa4\xc3\xa4");

	// U+20AC (3 bytes) and a character outside the BMP (4 bytes).
	setEventTextW(b, sizeof(b), L"\x20ac");
	CHECK(std::string(b) == "\xe2\x82\xac");
	// Arrays, not std::wstring: with -fshort-wchar the library's wstring
	// still assumes a 32-bit wchar_t.
	wchar_t smile[3] = { 0, 0, 0 };
	if (sizeof(wchar_t) == 2) {
		smile[0] = (wchar_t)0xD83D;
		smile[1] = (wchar_t)0xDE00;
	} else
		smile[0] = (wchar_t)0x1F600;
	setEventTextW(b, sizeof(b), smile);
	CHECK(std::string(b) == "\xf0\x9f\x98\x80");

	// An unpaired surrogate becomes U+FFFD.
	wchar_t bad[3] = { (wchar_t)0xD800, L'x', 0 };
	setEventTextW(b, sizeof(b), bad);
	CHECK(std::string(b) == "\xef\xbf\xbdx");

	char one[1];
	setEventTextW(one, sizeof(one), L"abc");
	CHECK(one[0] == 0);
}

TEST_CASE("record change increments competition, class and leg counters") {
	ChangeTracker t(3, 2, 100);
	CHECK(t.version() == 0);
	CHECK(t.classVersion(1) == 0);

	t.recordChanged(10, 1, 0, 5000);
	CHECK(t.version() == 1);
	CHECK(t.classVersion(0) == 0);
	CHECK(t.classVersion(1) == 1);
	CHECK(t.legVersion(1, 0) == 1);
	CHECK(t.legVersion(1, 1) == 0);
	CHECK(t.pendingSinceMs(1, 0) == 5000);
	CHECK(t.pendingSinceMs(1, 1) == 0);
	CHECK(t.pendingSinceMs(0) == 0);

	// The first change time stays until the builder clears it, per leg.
	t.recordChanged(11, 1, 1, 6000);
	t.recordChanged(12, 1, 0, 6500);
	CHECK(t.pendingSinceMs(1, 0) == 5000);
	CHECK(t.pendingSinceMs(1, 1) == 6000);
	CHECK(t.legVersion(1, 1) == 1);
	t.clearPending(1, 0);
	CHECK(t.pendingSinceMs(1, 0) == 0);
	CHECK(t.pendingSinceMs(1, 1) == 6000);
	t.clearPending(1, 1);
	t.recordChanged(11, 1, -1, 7000);   // all legs
	CHECK(t.pendingSinceMs(1, 0) == 7000);
	CHECK(t.pendingSinceMs(1, 1) == 7000);
	CHECK(t.pendingSinceMs(1, 2) == 0);   // out of range
	CHECK(t.legVersion(1, 0) == 3);
	CHECK(t.legVersion(1, 1) == 2);
	CHECK(t.classVersion(1) == 4);
	CHECK(t.version() == 4);

	CHECK(t.classVersion(3) == -1);
	CHECK(t.legVersion(0, 2) == -1);
}

TEST_CASE("unknown class counts as a change of every class") {
	ChangeTracker t(2, 1, 10);
	t.recordChanged(1, 7, 0, 100);
	CHECK(t.classVersion(0) == 1);
	CHECK(t.classVersion(1) == 1);
	CHECK(t.version() == 1);
	t.classChanged(-1, 200);
	CHECK(t.classVersion(0) == 2);
	CHECK(t.legVersion(1, 0) == 2);
	CHECK(t.version() == 2);
	t.classChanged(0, 300);
	CHECK(t.classVersion(0) == 3);
	CHECK(t.classVersion(1) == 2);
}

TEST_CASE("each changed record is marked once") {
	ChangeTracker t(1, 1, 10);
	t.recordChanged(3, 0, 0, 1);
	t.recordChanged(5, 0, 0, 1);
	t.recordChanged(3, 0, 0, 1);
	CHECK(t.dirtyCount() == 2);
	std::vector<int> d;
	CHECK_FALSE(t.takeDirty(d));
	std::sort(d.begin(), d.end());
	REQUIRE(d.size() == 2);
	CHECK(d[0] == 3);
	CHECK(d[1] == 5);
	CHECK(t.dirtyCount() == 0);
	CHECK_FALSE(t.takeDirty(d));
	CHECK(d.empty());

	// Marked again after it was taken.
	t.recordChanged(3, 0, 0, 1);
	CHECK_FALSE(t.takeDirty(d));
	CHECK(d.size() == 1);
}

TEST_CASE("record outside the slots and markAllDirty ask for a full read") {
	ChangeTracker t(1, 1, 10);
	t.recordChanged(2, 0, 0, 1);
	t.recordChanged(10, 0, 0, 1);
	CHECK(t.dirtyCount() == 10);
	std::vector<int> d;
	CHECK(t.takeDirty(d));
	CHECK(d.empty());
	// The marks were cleared with the full read.
	t.recordChanged(2, 0, 0, 1);
	CHECK_FALSE(t.takeDirty(d));
	CHECK(d.size() == 1);

	t.markAllDirty();
	CHECK(t.takeDirty(d));
	CHECK_FALSE(t.takeDirty(d));
}

TEST_CASE("concurrent changes are all counted and marked") {
	const int threads = 4, perThread = 5000, records = 1000;
	ChangeTracker t(10, 2, records);
	std::vector<std::thread> th;
	for (int n = 0; n < threads; n++) {
		th.push_back(std::thread([&t, n, perThread, records]() {
			for (int i = 0; i < perThread; i++)
				t.recordChanged((n * perThread + i) % records, i % 10, i % 2, 1 + i);
		}));
	}
	std::vector<int> seen;
	std::vector<int> part;
	for (int round = 0; round < 50; round++) {
		t.takeDirty(part);
		seen.insert(seen.end(), part.begin(), part.end());
	}
	for (size_t n = 0; n < th.size(); n++)
		th[n].join();
	t.takeDirty(part);
	seen.insert(seen.end(), part.begin(), part.end());

	CHECK(t.version() == threads * perThread);
	long sum = 0;
	for (int c = 0; c < 10; c++)
		sum += t.classVersion(c);
	CHECK(sum == threads * perThread);
	// Every record was marked at least once and no mark was lost.
	std::sort(seen.begin(), seen.end());
	seen.erase(std::unique(seen.begin(), seen.end()), seen.end());
	CHECK(seen.size() == (size_t)records);
}

TEST_CASE("event log numbers events and resets without restarting seq") {
	EventLog log(3);
	Event e;
	clearEvent(e);
	e.type = EVENT_PASSING;
	CHECK(log.publish(e) == 1);
	CHECK(log.publish(e) == 2);
	CHECK(log.lastSeq() == 2);
	EventQuery q;
	q.since = 0;
	EventQueryResult r = log.query(q);
	CHECK(r.events.size() == 2);
	log.reset();
	CHECK(log.query(q).events.empty());
	CHECK(log.publish(e) == 3);
	q.since = 1;
	r = log.query(q);
	CHECK(r.gap);
	CHECK(r.events.size() == 1);
	CHECK(log.capacity() == 3);
}

TEST_CASE("event log is safe from several threads") {
	EventLog log(100);
	const int threads = 4, perThread = 2000;
	std::vector<std::thread> th;
	for (int n = 0; n < threads; n++) {
		th.push_back(std::thread([&log, perThread]() {
			Event e;
			clearEvent(e);
			for (int i = 0; i < perThread; i++)
				log.publish(e);
		}));
	}
	EventQuery q;
	q.limit = 10;
	for (int i = 0; i < 200; i++)
		log.query(q);
	for (size_t n = 0; n < th.size(); n++)
		th[n].join();
	CHECK(log.lastSeq() == threads * perThread);
}
