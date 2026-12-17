// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestSafety.h.

// Safety picture (V-TUR-1..6, V-TUR-9..15).

#include "doctest.h"
#include "RestJsonReader.h"
#include "RestSafety.h"
#include <string>

using namespace rest;

namespace {

const long long MIN = 60000;
const long long H = 60 * MIN;

HttpRequest get(const std::string &target)
{
	HttpRequestParser p((HttpLimits()));
	std::string text = "GET " + target + " HTTP/1.1\r\nHost: t\r\n\r\n";
	REQUIRE(p.feed(text.data(), text.size()) == HTTP_COMPLETE);
	return p.request();
}

RosterRow row(int bib, int classIdx, long long start, char status = '-')
{
	RosterRow r;
	r.bib = bib;
	r.classIdx = classIdx;
	r.startClockMs = start;
	r.status = status;
	r.name = "N" + std::to_string(bib);
	r.club = "Club";
	return r;
}

SafetyParams params()
{
	SafetyParams p;
	p.maxTimeMs = 240 * MIN;
	p.leaderFactor = 2.0;
	p.startGraceMs = 10 * MIN;
	p.cardsRead = true;
	return p;
}

// An individual competition: class H21 (limit 3 h), class D21 (no limit).
void model(RosterModel &m)
{
	m.year = 2026;
	m.month = 6;
	m.day = 14;
	RosterClass h;
	h.classIdx = 0;
	h.name = "H21";
	h.timeLimitMs = 3 * H;
	h.splits = 2;
	SplitDef a, b;
	a.code = 101;
	b.code = 150;
	h.splitDefs.push_back(a);
	h.splitDefs.push_back(b);
	CourseDef c;
	c.codes.push_back(101);
	c.codes.push_back(150);
	c.distancesM.push_back(1200);
	c.distancesM.push_back(3400);
	h.courses.push_back(c);
	m.classes.push_back(h);
	RosterClass d;
	d.classIdx = 1;
	d.name = "D21";
	m.classes.push_back(d);

	RosterRow r = row(1, 0, 10 * H);             // in forest, last seen 150
	r.course = "A";
	r.startPlace = "1";
	r.splitsDone = 2;
	r.lastSplit = 2;
	r.lastCode = 150;
	r.lastClockMs = 10 * H + 30 * MIN;
	r.card = 2045678;
	m.rows.push_back(r);
	r = row(2, 0, 10 * H);                       // finished 50 min, card read
	r.finishClockMs = 10 * H + 50 * MIN;
	r.resultMs = 50 * MIN;
	r.cardRead = true;
	m.rows.push_back(r);
	r = row(3, 0, 10 * H);                       // finished, card not read: uncertain
	r.finishClockMs = 11 * H;
	r.resultMs = 60 * MIN;
	m.rows.push_back(r);
	m.rows.push_back(row(4, 0, 10 * H, 'E'));    // dns
	m.rows.push_back(row(5, 0, 10 * H, 'K'));    // dnf
	m.rows.push_back(row(6, 1, 10 * H + 30 * MIN));   // in forest, no observation
	m.rows.push_back(row(7, 1, 13 * H));         // not started yet
	m.rows.push_back(row(8, 1, 10 * H, 'P'));    // absent: not counted
	finishRoster(m);
}

std::string json(void (*f)(JsonWriter &, const RosterModel &, const SafetyContext &), const RosterModel &m,
	const SafetyContext &c)
{
	JsonWriter w;
	w.beginObject();
	f(w, m, c);
	w.endObject();
	REQUIRE(w.ok());
	return w.str();
}

long long num(const JsonRef &v)
{
	long long n = -999;
	v.asInteger(n);
	return n;
}

SafetyContext context(long long clock)
{
	SafetyContext c;
	c.nowMs = clock;   // utcOffsetMin 0: ms since 1970 mod day = clock
	c.params = params();
	return c;
}

} // namespace

TEST_CASE("Safety: clock difference over midnight")
{
	CHECK(clockDiff(10 * H, 9 * H) == H);
	CHECK(clockDiff(H / 2, 23 * H) == 90 * MIN);       // start 23:00, now 00:30
	CHECK(clockDiff(23 * H, H / 2) == -90 * MIN);
	CHECK(clockDiff(9 * H, 10 * H) == -H);
	SafetyContext c;
	c.nowMs = 1764633600000LL + 5 * H;   // 2025-12-02 05:00 UTC
	c.utcOffsetMin = 120;
	CHECK(c.nowClockMs() == 7 * H);
}

TEST_CASE("Safety: states, uncertain and overdue (V-TUR-1, V-TUR-3, V-TUR-4)")
{
	RosterModel m;
	model(m);
	const RosterClass *h21 = &m.classes[0], *d21 = &m.classes[1];
	CHECK(h21->leaderMs == 50 * MIN);
	SafetyParams p = params();
	long long now = 11 * H;

	RowSafety s = assessRow(m.rows[0], h21, now, p);
	CHECK(s.state == SAFETY_IN_FOREST);
	CHECK(s.runningMs == H);
	CHECK_FALSE(s.uncertain);
	// limits: class 3 h, max 4 h, leader 2 x 50 min = 100 min -> leader
	CHECK(s.limitMs == 100 * MIN);
	CHECK(std::string(s.limitSource) == "leader");
	CHECK_FALSE(s.overdue);
	s = assessRow(m.rows[0], h21, 11 * H + 41 * MIN, p);
	CHECK(s.overdue);

	CHECK(assessRow(m.rows[1], h21, now, p).state == SAFETY_FINISHED);
	CHECK_FALSE(assessRow(m.rows[1], h21, now, p).uncertain);
	s = assessRow(m.rows[2], h21, now, p);
	CHECK(s.state == SAFETY_FINISHED);
	CHECK(s.uncertain);
	CHECK(std::string(s.uncertainReason) == "card_not_read");
	p.cardsRead = false;   // no card reading in this competition
	CHECK_FALSE(assessRow(m.rows[2], h21, now, p).uncertain);
	p = params();
	CHECK(assessRow(m.rows[3], h21, now, p).state == SAFETY_DNS);
	CHECK(assessRow(m.rows[4], h21, now, p).state == SAFETY_DNF);

	// D21: no class limit, no leader: max_time
	s = assessRow(m.rows[5], d21, now, p);
	CHECK(s.state == SAFETY_IN_FOREST);
	CHECK(s.uncertain);   // 30 min after the start, nothing seen
	CHECK(std::string(s.uncertainReason) == "no_observation");
	CHECK(s.limitMs == 240 * MIN);
	CHECK(std::string(s.limitSource) == "max_time");
	CHECK_FALSE(assessRow(m.rows[5], d21, 10 * H + 39 * MIN, p).uncertain);   // within the grace
	CHECK(assessRow(m.rows[6], d21, now, p).state == SAFETY_NOT_STARTED);
	CHECK(assessRow(m.rows[7], d21, now, p).state == SAFETY_NOT_COUNTED);

	// the class limit when it is the smallest
	p.leaderFactor = 5.0;
	s = assessRow(m.rows[0], h21, now, p);
	CHECK(std::string(s.limitSource) == "class_limit");
	CHECK(s.limitMs == 3 * H);
}

TEST_CASE("Safety: summary and last seen (V-TUR-1, V-TUR-6)")
{
	RosterModel m;
	model(m);
	SafetyContext c = context(11 * H);
	JsonDocument d;
	REQUIRE(d.parse(json(writeSafetySummary, m, c)));
	JsonRef t = d.root().member("totals");
	CHECK(num(t.member("registered")) == 7);
	CHECK(num(t.member("start_passed")) == 6);
	CHECK(num(t.member("dns")) == 1);
	CHECK(num(t.member("in_forest")) == 2);
	CHECK(num(t.member("finished")) == 2);
	CHECK(num(t.member("dnf")) == 1);
	CHECK(num(t.member("uncertain")) == 2);
	CHECK(num(t.member("overdue")) == 0);
	CHECK_FALSE(t.member("teams_in_forest").exists());
	CHECK(d.root().member("stale").isBool());
	CHECK(d.root().member("limits").member("leader_factor").asNumber() == doctest::Approx(2.0));
	JsonRef bc = d.root().member("by_class");
	REQUIRE(bc.size() == 2);
	CHECK(bc.at(0).member("class").asString() == "H21");
	CHECK(num(bc.at(0).member("in_forest")) == 1);
	JsonRef ls = d.root().member("by_last_seen");
	REQUIRE(ls.size() == 2);
	CHECK(ls.at(0).member("code").asString() == "150");
	CHECK(ls.at(1).member("code").asString() == "start");

	REQUIRE(d.parse(json(writeLastSeen, m, c)));
	CHECK(num(d.root().member("in_forest")) == 2);
}

TEST_CASE("Safety: in-forest list and filters (V-TUR-2)")
{
	RosterModel m;
	model(m);
	SafetyContext c = context(11 * H);
	JsonWriter w;
	int status;
	std::string code, msg;
	w.beginObject();
	REQUIRE(writeInForest(w, m, c, get("/api/v1/safety/in-forest"), status, code, msg));
	w.endObject();
	JsonDocument d;
	REQUIRE(d.parse(w.str()));
	CHECK(num(d.root().member("count")) == 2);
	JsonRef a = d.root().member("competitors").at(0);
	CHECK(num(a.member("bib")) == 1);
	CHECK(a.member("class").asString() == "H21");
	CHECK(a.member("course").asString() == "A");
	CHECK(a.member("start_time").asString() == "2026-06-14T10:00:00+00:00");
	CHECK(num(a.member("running_ms")) == H);
	CHECK(num(a.member("last_seen").member("control_code")) == 150);
	CHECK(num(a.member("last_seen").member("distance_m")) == 3400);
	CHECK(a.member("last_seen").member("time").asString() == "2026-06-14T10:30:00+00:00");
	// expected: start + median of the class's results (50 and 60 min -> 60)
	CHECK(a.member("expected_finish").asString() == "2026-06-14T11:00:00+00:00");
	CHECK(num(a.member("card")) == 2045678);
	CHECK(a.member("limit_source").asString() == "leader");
	JsonRef b = d.root().member("competitors").at(1);
	CHECK(b.member("last_seen").isNull());
	CHECK(b.member("uncertain_reason").asString() == "no_observation");

	const char *filters[] = { "?class=D21", "?course=A", "?start=1", "?last_code=start", "?last_code=150" };
	const int counts[] = { 1, 1, 1, 1, 1 };
	for (int i = 0; i < 5; i++) {
		JsonWriter f;
		f.beginObject();
		REQUIRE(writeInForest(f, m, c, get(std::string("/x") + filters[i]), status, code, msg));
		f.endObject();
		REQUIRE(d.parse(f.str()));
		INFO(filters[i]);
		CHECK(num(d.root().member("count")) == counts[i]);
	}
	JsonWriter e;
	e.beginObject();
	CHECK_FALSE(writeInForest(e, m, c, get("/x?class=X"), status, code, msg));
	CHECK(status == 404);
	CHECK(code == "class_not_found");
}

TEST_CASE("Safety: request overrides (V-TUR-3)")
{
	SafetyConfig cfg;
	cfg.maxTimeMin = 240;
	cfg.leaderFactor = 2.0;
	cfg.startGraceMin = 10;
	cfg.staleS = 60;
	SafetyParams p;
	std::string msg;
	REQUIRE(safetyParams(cfg, true, get("/x?max_time_min=90&leader_factor=1.5"), p, msg));
	CHECK(p.maxTimeMs == 90 * MIN);
	CHECK(p.leaderFactor == doctest::Approx(1.5));
	CHECK(p.startGraceMs == 10 * MIN);
	CHECK_FALSE(safetyParams(cfg, true, get("/x?max_time_min=0"), p, msg));
	CHECK_FALSE(safetyParams(cfg, true, get("/x?max_time_min=x"), p, msg));
	CHECK_FALSE(safetyParams(cfg, true, get("/x?leader_factor=0.5"), p, msg));
	CHECK_FALSE(safetyParams(cfg, true, get("/x?leader_factor=2x"), p, msg));
}

TEST_CASE("Safety: relay changeover area (V-TUR-10..15)")
{
	RosterModel m;
	m.relay = true;
	m.year = 2026;
	m.month = 6;
	m.day = 14;
	for (int leg = 1; leg <= 3; leg++) {
		RosterClass c;
		c.classIdx = 0;
		c.leg = leg;
		c.name = "H21";
		c.classStartClockMs = 12 * H;
		m.classes.push_back(c);
	}
	// team 1: leg 1 running, legs 2 and 3 waiting
	// team 2: leg 1 finished and checked, leg 2 finished but not checked, leg 3 waiting
	// team 3: leg 3 has a mass start at 13:00
	for (int team = 1; team <= 3; team++) {
		for (int leg = 1; leg <= 3; leg++) {
			RosterRow r = row(team, 0, -1);
			r.leg = leg;
			r.runner = leg - 1;
			r.prevLegStatus = leg == 1 ? 0 : '-';
			if (team == 1 && leg == 1)
				r.startClockMs = 12 * H;
			if (team == 2) {
				if (leg == 1) {
					r.status = 'T';
					r.startClockMs = 12 * H;
					r.finishClockMs = 12 * H + 40 * MIN;
				} else if (leg == 2) {
					r.prevLegStatus = 'T';
					r.startClockMs = 12 * H + 40 * MIN;
					r.finishClockMs = 13 * H + 20 * MIN;
				}
			}
			if (team == 3 && leg == 3)
				r.legStartClockMs = 13 * H;
			m.rows.push_back(r);
		}
	}
	finishRoster(m);

	// before the class start: every open runner waits (V-TUR-11)
	long long before = 11 * H;
	int n = 0;
	for (size_t i = 0; i < m.rows.size(); i++)
		if (changeoverRule(m.rows[i], &m.classes[m.rows[i].slot], before) == CHANGEOVER_BEFORE_START)
			n++;
	CHECK(n == 7);   // team 2 legs 1 (checked) and 2 (finished) are not open waiting

	long long now = 13 * H + 30 * MIN;
	const RosterRow &t2l2 = m.rows[4];
	CHECK(changeoverRule(t2l2, &m.classes[t2l2.slot], now) == CHANGEOVER_FINISHED_UNCHECKED);
	CHECK(changeoverRule(t2l2, &m.classes[t2l2.slot], before) == CHANGEOVER_FINISHED_UNCHECKED);
	const RosterRow &t1l1 = m.rows[0];
	CHECK(changeoverRule(t1l1, &m.classes[t1l1.slot], now) == CHANGEOVER_NONE);   // leg 1 is never waiting
	const RosterRow &t3l3 = m.rows[8];
	CHECK(changeoverRule(t3l3, &m.classes[t3l3.slot], now) == CHANGEOVER_NONE);   // mass start passed (V-TUR-14)
	CHECK(changeoverRule(t3l3, &m.classes[t3l3.slot], 12 * H + 30 * MIN) == CHANGEOVER_WAITING);
	// the mass-started runner is in the forest
	CHECK(assessRow(t3l3, &m.classes[t3l3.slot], now, params()).state == SAFETY_IN_FOREST);

	SafetyContext c = context(now);
	JsonWriter w;
	int status;
	std::string code, msg;
	w.beginObject();
	REQUIRE(writeChangeover(w, m, c, get("/x?list=true"), status, code, msg));
	w.endObject();
	JsonDocument d;
	REQUIRE(d.parse(w.str()));
	JsonRef t = d.root().member("total");
	// waiting: team 1 legs 2 and 3, team 2 leg 3, team 3 leg 2 = 4; finished unchecked: team 2 leg 2
	CHECK(num(t.member("waiting_for_handover")) == 4);
	CHECK(num(t.member("finished_unchecked")) == 1);
	CHECK(num(t.member("waiting_before_start")) == 0);
	CHECK(num(t.member("total")) == 5);
	CHECK(d.root().member("by_class").at(0).member("phase").asString() == "after_start");
	CHECK(d.root().member("runners").size() == 5);
	JsonWriter l;
	l.beginObject();
	REQUIRE(writeChangeover(l, m, c, get("/x?leg=3"), status, code, msg));
	l.endObject();
	REQUIRE(d.parse(l.str()));
	CHECK(num(d.root().member("total").member("total")) == 2);
	CHECK_FALSE(d.root().member("runners").exists());

	JsonWriter s;
	s.beginObject();
	REQUIRE(d.parse(json(writeSafetySummary, m, c)));
	CHECK(num(d.root().member("totals").member("teams_in_forest")) == 2);
}

// Local midnight of 2026-06-14 and 2026-06-15 in ms since 1970 (utcOffsetMin 0).
const long long JUNE14 = 1781395200000LL, JUNE15 = 1781481600000LL;

SafetyContext contextAt(long long nowMs)
{
	SafetyContext c;
	c.nowMs = nowMs;
	c.params = params();
	return c;
}

TEST_CASE("Safety: the clock is anchored at the zero time and the date (review of #116, R2)")
{
	RosterModel m;
	m.year = 2026;
	m.month = 6;
	m.day = 14;
	m.zeroClockMs = 22 * H;
	RosterClass d;
	d.classIdx = 0;
	d.name = "D21";
	m.classes.push_back(d);
	m.rows.push_back(row(1, 0, 23 * H));   // started 23:00 on the 14th
	finishRoster(m);
	const RosterRow &r = m.rows[0];
	const RosterClass *c = &m.classes[0];

	// 13 h later, at 12:00 on the 15th: still in the forest and overdue.
	SafetyClock k = safetyClock(m, contextAt(JUNE15 + 12 * H));
	CHECK(k.anchored);
	CHECK(k.nowSinceZeroMs == 14 * H);
	RowSafety s = assessRow(r, c, k, params());
	CHECK(s.state == SAFETY_IN_FOREST);
	CHECK(s.runningMs == 13 * H);
	CHECK(s.overdue);
	// The old rule took 13 h as 11 h before the start.
	CHECK(assessRow(r, c, SafetyClock(12 * H), params()).state == SAFETY_NOT_STARTED);

	// Over midnight as before: 00:30 is 90 min after the start.
	s = assessRow(r, c, safetyClock(m, contextAt(JUNE15 + 30 * MIN)), params());
	CHECK(s.state == SAFETY_IN_FOREST);
	CHECK(s.runningMs == 90 * MIN);
	// Before the start, and before the zero time.
	CHECK(assessRow(r, c, safetyClock(m, contextAt(JUNE14 + 22 * H + 30 * MIN)), params()).state ==
		SAFETY_NOT_STARTED);
	SafetyClock early = safetyClock(m, contextAt(JUNE14 + 20 * H));
	CHECK(early.beforeZero());
	CHECK(assessRow(r, c, early, params()).state == SAFETY_NOT_STARTED);

	// No zero time or no date: the old rule.
	m.zeroClockMs = -1;
	CHECK_FALSE(safetyClock(m, contextAt(JUNE15 + 12 * H)).anchored);
	m.zeroClockMs = 22 * H;
	m.year = 0;
	CHECK_FALSE(safetyClock(m, contextAt(JUNE15 + 12 * H)).anchored);
}

TEST_CASE("Safety: a relay that starts at 23:00 is still started the next noon (review of #116, R2)")
{
	RosterModel m;
	m.relay = true;
	m.year = 2026;
	m.month = 6;
	m.day = 14;
	m.zeroClockMs = 22 * H;
	RosterClass c;
	c.classIdx = 0;
	c.leg = 5;
	c.name = "Ve";
	c.classStartClockMs = 23 * H;
	m.classes.push_back(c);
	RosterRow r = row(1, 0, -1);
	r.leg = 5;
	r.runner = 4;
	r.prevLegStatus = '-';
	m.rows.push_back(r);
	finishRoster(m);
	SafetyClock noon = safetyClock(m, contextAt(JUNE15 + 11 * H + 30 * MIN));
	CHECK(changeoverRule(m.rows[0], &m.classes[0], noon) == CHANGEOVER_WAITING);
	CHECK(changeoverRule(m.rows[0], &m.classes[0], SafetyClock(11 * H + 30 * MIN)) ==
		CHANGEOVER_BEFORE_START);   // the old rule
	// A relay runner without a start waits; it is not "start unknown".
	CHECK(assessRow(m.rows[0], &m.classes[0], noon, params()).state == SAFETY_NOT_STARTED);

	SafetyContext ctx = contextAt(JUNE15 + 11 * H + 30 * MIN);
	JsonWriter w;
	int status;
	std::string code, msg;
	w.beginObject();
	REQUIRE(writeChangeover(w, m, ctx, get("/x"), status, code, msg));
	w.endObject();
	JsonDocument doc;
	REQUIRE(doc.parse(w.str()));
	CHECK(doc.root().member("by_class").at(0).member("phase").asString() == "after_start");
	CHECK(num(doc.root().member("total").member("waiting_for_handover")) == 1);
}

TEST_CASE("Safety: an individual runner without a start time is in the forest, uncertain (review of #116, R1)")
{
	RosterModel m;
	model(m);
	RosterRow r = row(9, 1, -1);   // D21 has no class start either
	m.rows.push_back(r);
	RosterRow f = row(10, 1, -1);  // no start time but finished: finished
	f.finishClockMs = 11 * H;
	m.rows.push_back(f);
	m.rows.push_back(row(11, 1, -1, 'E'));   // no start time, dns: dns
	finishRoster(m);
	const RosterClass *d21 = &m.classes[1];

	RowSafety s = assessRow(m.rows[8], d21, 11 * H, params());
	CHECK(s.state == SAFETY_IN_FOREST);
	CHECK(s.uncertain);
	CHECK(std::string(s.uncertainReason) == "start_unknown");
	CHECK(s.runningMs == -1);
	CHECK_FALSE(s.overdue);
	CHECK_FALSE(s.startPassed);
	CHECK(assessRow(m.rows[9], d21, 11 * H, params()).state == SAFETY_FINISHED);
	CHECK(assessRow(m.rows[10], d21, 11 * H, params()).state == SAFETY_DNS);

	// Before the zero time nobody is in the forest.
	m.zeroClockMs = 9 * H;
	SafetyClock early = safetyClock(m, contextAt(JUNE14 + 8 * H));
	CHECK(assessRow(m.rows[8], d21, early, params()).state == SAFETY_NOT_STARTED);
	m.zeroClockMs = -1;

	SafetyContext c = context(11 * H);
	JsonDocument d;
	REQUIRE(d.parse(json(writeSafetySummary, m, c)));
	CHECK(num(d.root().member("totals").member("in_forest")) == 3);   // 1, 6 and 9

	JsonWriter w;
	int status;
	std::string code, msg;
	w.beginObject();
	REQUIRE(writeInForest(w, m, c, get("/x?class=D21"), status, code, msg));
	w.endObject();
	REQUIRE(d.parse(w.str()));
	JsonRef list = d.root().member("competitors");
	REQUIRE(list.size() == 2);
	JsonRef u = list.at(1);
	CHECK(num(u.member("bib")) == 9);
	CHECK(u.member("running_ms").isNull());
	CHECK(u.member("running_time").isNull());
	CHECK(u.member("start_time").isNull());
	CHECK(u.member("expected_finish").isNull());
	CHECK(u.member("uncertain_reason").asString() == "start_unknown");
}

TEST_CASE("Safety: stale from the model's freshness (review of #116, R4; decision 143)")
{
	RosterModel m;
	m.version = 40;
	m.builtAtMs = 1000000;
	// Unchanged data: fresh however old the model is.
	CHECK_FALSE(safetyStale(m, 40, false, 1000000 + 3600 * 1000, 60));
	// Changed, the model younger than stale_s: fresh.
	CHECK_FALSE(safetyStale(m, 41, false, 1000000 + 60 * 1000, 60));
	// Changed and older than stale_s: stale (e.g. the builds stopped).
	CHECK(safetyStale(m, 41, false, 1000000 + 61 * 1000, 60));
	// The latest build failed: stale at once.
	CHECK(safetyStale(m, 41, true, 1000000 + 1000, 60));
	CHECK(safetyStale(m, 40, true, 1000000 + 1000, 60));
	// stale_s 0 = only failures count.
	CHECK_FALSE(safetyStale(m, 41, false, 1000000 + 3600 * 1000, 0));

	model(m);
	SafetyContext c = context(11 * H);
	c.stale = true;
	JsonDocument d;
	REQUIRE(d.parse(json(writeSafetySummary, m, c)));
	CHECK(d.root().member("stale").asBool());
}

TEST_CASE("Safety: route handler")
{
	RosterModel m;
	model(m);
	SafetyContext c = context(11 * H);
	JsonWriter w;
	w.beginObject();
	CHECK(handleSafety(R_V1_SAFETY_SUMMARY, get("/x"), 0, c, w).status == 503);
	CHECK(handleSafety(R_V1_SAFETY_CHANGEOVER, get("/x"), &m, c, w).status == 400);
	CHECK(handleSafety(R_V1_SAFETY_IN_FOREST, get("/x?class=Q"), &m, c, w).status == 404);
	JsonWriter ok;
	ok.beginObject();
	CHECK(handleSafety(R_V1_SAFETY_LAST_SEEN, get("/x"), &m, c, ok).status == 200);
}

TEST_CASE("Safety: CSV of every list (V-TUR-7)")
{
	RosterModel m;
	model(m);
	SafetyContext c = context(11 * H);
	JsonWriter w;
	w.beginObject();
	HandlerResult s = handleSafety(R_V1_SAFETY_SUMMARY, get("/x?format=csv"), &m, c, w);
	REQUIRE(s.status == 200);
	CHECK(s.contentType == "text/csv; charset=utf-8");
	CHECK(s.filename == "safety-summary.csv");
	CHECK(s.body.compare(0, 3, "\xEF\xBB\xBF") == 0);   // UTF-8 for spreadsheets
	CHECK(s.body.find("group;name;leg;registered;start_passed;dns;in_forest;finished;dnf;dsq;uncertain;overdue\r\n")
		!= std::string::npos);
	// Totals as in the JSON summary: 7 counted, 2 in the forest.
	CHECK(s.body.find("\r\ntotal;;;7;6;1;2;2;1;0;") != std::string::npos);
	CHECK(s.body.find("\r\nclass;H21;;") != std::string::npos);
	CHECK(s.body.find("\r\nlast_seen;150;;;;;1;") != std::string::npos);

	HandlerResult f = handleSafety(R_V1_SAFETY_IN_FOREST, get("/x?format=csv&delimiter=comma"), &m, c, w);
	REQUIRE(f.status == 200);
	CHECK(f.body.find("bib,name,club,class,course,start_place,start_time,running_time,last_code") !=
		std::string::npos);
	CHECK(f.body.find("\r\n1,N1,Club,H21,A,1,10:00:00,") != std::string::npos);
	CHECK(f.body.find(",150,2,10:30:00,3400,") != std::string::npos);
	CHECK(f.body.find(",2045678,") != std::string::npos);
	CHECK(f.body.find("\r\n6,N6,Club,D21,") != std::string::npos);
	CHECK(handleSafety(R_V1_SAFETY_IN_FOREST, get("/x?format=csv&class=Q"), &m, c, w).status == 404);

	HandlerResult l = handleSafety(R_V1_SAFETY_LAST_SEEN, get("/x?format=csv"), &m, c, w);
	CHECK(l.body == "\xEF\xBB\xBF" "code;count\r\n150;1\r\nstart;1\r\n");

	// Quoting: a separator or a quote in a value.
	m.rows[0].club = "Club; \"A\"";
	HandlerResult q = handleSafety(R_V1_SAFETY_IN_FOREST, get("/x?format=csv"), &m, c, w);
	CHECK(q.body.find(";\"Club; \"\"A\"\"\";") != std::string::npos);
	// A text cell that would be a formula gets an apostrophe (review of PR #118, finding 4).
	m.rows[0].club = "=HYPERLINK(\"x\")";
	m.rows[0].name = "@N1";
	m.rows[0].course = "-A";
	q = handleSafety(R_V1_SAFETY_IN_FOREST, get("/x?format=csv"), &m, c, w);
	CHECK(q.body.find("\r\n1;'@N1;\"'=HYPERLINK(\"\"x\"\")\";H21;'-A;") != std::string::npos);
	m.rows[0].name = "+1";
	m.rows[0].club = "Club";
	m.rows[0].course = "A";
	q = handleSafety(R_V1_SAFETY_IN_FOREST, get("/x?format=csv"), &m, c, w);
	CHECK(q.body.find("\r\n1;'+1;Club;") != std::string::npos);

	CHECK(handleSafety(R_V1_SAFETY_SUMMARY, get("/x?format=xml"), &m, c, w).status == 400);
	CHECK(handleSafety(R_V1_SAFETY_SUMMARY, get("/x?format=csv&delimiter=tab"), &m, c, w).status == 400);
	// JSON stays the default: no body in the result.
	JsonWriter j;
	j.beginObject();
	HandlerResult d = handleSafety(R_V1_SAFETY_SUMMARY, get("/x?format=json"), &m, c, j);
	CHECK(d.status == 200);
	CHECK(d.contentType.empty());
}

TEST_CASE("Safety: in the forest over time (V-TUR-8)")
{
	RosterModel m;
	model(m);
	SafetyContext c = context(11 * H);
	std::vector<HistoryPoint> pts;
	long long unknown = -1;
	safetyHistory(m, c, 30 * MIN, pts, unknown);
	REQUIRE(pts.size() == 3);
	CHECK(pts[0].clockMs == 10 * H);
	CHECK(pts[0].inForest == 3);           // 1, 2, 3 started at 10:00; the dnf left at once
	CHECK(pts[1].inForest == 4);           // + 6 started at 10:30
	CHECK(pts[2].clockMs == 11 * H);
	CHECK(pts[2].inForest == 2);           // as the summary now: 1 and 6
	CHECK(unknown == 1);                   // the dnf has no status event

	// The status event of the dnf gives the time it left the forest.
	m.rows[4].record = 5;
	for (size_t i = 0; i < m.rows.size(); i++)
		if (i != 4)
			m.rows[i].record = 100 + (int)i;
	std::vector<Event> ev;
	Event e;
	clearEvent(e);
	e.type = EVENT_STATUS;
	e.record = 5;
	e.status = 'K';
	e.clockMs = 10 * H + 40 * MIN;
	ev.push_back(e);
	c.statusEvents = &ev;
	safetyHistory(m, c, 30 * MIN, pts, unknown);
	REQUIRE(pts.size() == 3);
	CHECK(pts[0].inForest == 4);
	CHECK(pts[1].inForest == 5);
	CHECK(pts[2].inForest == 2);
	CHECK(unknown == 0);

	// Over midnight: the start at 23:30, now 00:30.
	RosterModel n;
	model(n);
	n.rows.clear();
	n.rows.push_back(row(1, 0, 23 * H + 30 * MIN));
	finishRoster(n);
	SafetyContext night = context(30 * MIN);
	safetyHistory(n, night, 30 * MIN, pts, unknown);
	REQUIRE(pts.size() == 3);
	CHECK(pts[0].clockMs == 23 * H + 30 * MIN);
	CHECK(pts[0].inForest == 1);
	CHECK(pts[2].clockMs == 30 * MIN);
	CHECK(pts[2].inForest == 1);

	// The route: JSON and CSV, interval_min 1..60.
	JsonWriter w;
	w.beginObject();
	CHECK(handleSafety(R_V1_SAFETY_HISTORY, get("/x?interval_min=30"), &m, c, w).status == 200);
	w.endObject();
	REQUIRE(w.ok());
	CHECK(w.str().find("\"interval_min\":30") != std::string::npos);
	CHECK(w.str().find("\"in_forest\":5") != std::string::npos);
	CHECK(w.str().find("\"time\":\"2026-06-14T10:30:00") != std::string::npos);
	JsonWriter x;
	x.beginObject();
	HandlerResult h = handleSafety(R_V1_SAFETY_HISTORY, get("/x?interval_min=30&format=csv"), &m, c, x);
	CHECK(h.body == "\xEF\xBB\xBF" "time;in_forest\r\n10:00:00;4\r\n10:30:00;5\r\n11:00:00;2\r\n");
	CHECK(handleSafety(R_V1_SAFETY_HISTORY, get("/x?interval_min=0"), &m, c, x).status == 400);
	CHECK(handleSafety(R_V1_SAFETY_HISTORY, get("/x?interval_min=61"), &m, c, x).status == 400);
}
