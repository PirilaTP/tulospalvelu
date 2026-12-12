// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestRoster.h.

// Read model of the whole competition (V-VM-5).

#include "doctest.h"
#include "RestJsonReader.h"
#include "RestRoster.h"
#include <string>

using namespace rest;

namespace {

RosterClass cls(int idx, int leg)
{
	RosterClass c;
	c.classIdx = idx;
	c.leg = leg;
	c.name = "C" + std::to_string(idx);
	return c;
}

RosterRow row(int idx, int leg, char status, long long result, bool counted = true)
{
	RosterRow r;
	r.classIdx = idx;
	r.leg = leg;
	r.status = status;
	r.resultMs = result;
	r.counted = counted;
	return r;
}

} // namespace

TEST_CASE("Roster: slots, row counts and the leader (V-VM-5, V-TUR-3)")
{
	RosterModel m;
	m.classes.push_back(cls(0, 0));
	m.classes.push_back(cls(2, 0));
	m.rows.push_back(row(0, 0, '-', 3600000));
	m.rows.push_back(row(0, 0, 'T', 3500000));
	m.rows.push_back(row(0, 0, 'H', 3000000));          // disqualified: not the leader
	m.rows.push_back(row(0, 0, '-', 2000000, false));   // absent: not counted
	m.rows.push_back(row(0, 0, '-', -1));               // on the course
	m.rows.push_back(row(2, 0, 'K', 1000000));          // dnf only
	m.rows.push_back(row(1, 0, '-', 1000));             // class 1 not in the model
	m.rows.push_back(row(0, 1, '-', 1000));             // leg 1 not in the model
	finishRoster(m);
	CHECK(m.classes[0].rows == 5);
	CHECK(m.classes[0].leaderMs == 3500000);
	CHECK(m.classes[1].rows == 1);
	CHECK(m.classes[1].leaderMs == -1);
	CHECK(m.rows[0].slot == 0);
	CHECK(m.rows[5].slot == 1);
	CHECK(m.rows[6].slot == -1);
	CHECK(m.rows[7].slot == -1);
	CHECK(m.slotOf(2, 0) == 1);
	CHECK(m.slotOf(2, 1) == -1);
	// finishRoster can run again on the same model
	finishRoster(m);
	CHECK(m.classes[0].rows == 5);
}

TEST_CASE("Roster: relay slots per class and leg")
{
	RosterModel m;
	m.relay = true;
	for (int c = 0; c < 2; c++)
		for (int l = 1; l <= 3; l++)
			m.classes.push_back(cls(c, l));
	m.rows.push_back(row(1, 2, '-', 1800000));
	m.rows.push_back(row(1, 2, 'I', 1700000));
	m.rows.push_back(row(1, 3, '-', -1));
	finishRoster(m);
	CHECK(m.rows[0].slot == m.slotOf(1, 2));
	CHECK(m.rows[2].slot == m.slotOf(1, 3));
	CHECK(m.classes[m.slotOf(1, 2)].leaderMs == 1700000);
	CHECK(m.classes[m.slotOf(1, 2)].rows == 2);
	CHECK(m.classes[m.slotOf(0, 1)].rows == 0);
}

TEST_CASE("Roster: when to build (cache.snapshot_interval_ms)")
{
	CHECK(rosterDue(5, -1, 1000, 0, 1000));      // first build at once
	CHECK_FALSE(rosterDue(5, 5, 9000, 1000, 1000));   // unchanged
	CHECK_FALSE(rosterDue(6, 5, 1500, 1000, 1000));   // changed, too soon
	CHECK(rosterDue(6, 5, 2000, 1000, 1000));
}

TEST_CASE("Roster: statistics object")
{
	RosterStats s;
	s.builds = 3;
	s.rows = 3000;
	s.version = 77;
	s.maxLockMs = 4;
	JsonWriter w;
	w.beginObject();
	writeRosterStats(w, s);
	w.endObject();
	JsonDocument d;
	REQUIRE(d.parse(w.str()));
	JsonRef c = d.root().member("competition_model");
	long long n = 0;
	CHECK(c.member("rows").asInteger(n));
	CHECK(n == 3000);
	CHECK(c.member("lock_ms_max").asInteger(n));
	CHECK(n == 4);
}
