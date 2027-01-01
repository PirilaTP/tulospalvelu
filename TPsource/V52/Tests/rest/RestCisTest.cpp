// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestCis.h.

// Phase 6 commentator features: smart order (V-SRJ-7), arrival estimates
// and virtual rank (V-SRJ-8, V-ARV-1), row and competitor fields
// (V-SRJ-9..12, V-KLP-5, V-KLP-6), control expected and best (V-PST-7,
// V-PST-8) and compare (V-KLP-7).

#include "doctest.h"
#include "RestCis.h"
#include "RestCompetitors.h"
#include "RestJsonReader.h"
#include "RestStandings.h"
#include <string>

using namespace rest;

namespace {

const long long H = 3600000LL;
const long long MIN = 60000LL;

HttpRequest get(const std::string &target)
{
	HttpRequestParser p((HttpLimits()));
	std::string text = "GET " + target + " HTTP/1.1\r\nHost: tulos\r\n\r\n";
	REQUIRE(p.feed(text.data(), text.size()) == HTTP_COMPLETE);
	return p.request();
}

ModelPoint pt(long long t, bool ranked, long long clock = -1)
{
	ModelPoint p;
	p.timeMs = t;
	p.rankKey = (ranked && t >= 0) ? t : -1;
	p.clockMs = clock;
	return p;
}

ModelRow runner(int bib, const char *last, char status, long long start, long long s31,
	long long s32, long long finish)
{
	ModelRow r;
	r.record = bib;
	r.bib = bib;
	r.firstName = "Eetu";
	r.lastName = last;
	r.name = std::string(last) + " Eetu";
	r.club = "OK Testi";
	r.status = status;
	r.startClockMs = start;
	bool ok = status == '-' || status == 'T';
	r.points.push_back(pt(finish, ok));
	r.points.push_back(pt(s31, ok));
	r.points.push_back(pt(s32, ok));
	return r;
}

// H21: controls 31 (1.0 km) and 32 (2.0 km), then the finish. At 10:20
// three have finished, 4 is past 32, 5 past 31, 6 has started without a
// split, 7 starts at 10:40 and 8 has abandoned.
void h21(ClassModel &m)
{
	m.classIdx = 0;
	m.className = "H21";
	m.pointCount = 3;
	m.year = 2026;
	m.month = 6;
	m.day = 14;
	SplitDef a;
	a.code = 31;
	a.name = "1.0 km";
	m.splitDefs.push_back(a);
	SplitDef b;
	b.code = 32;
	b.name = "2.0 km";
	m.splitDefs.push_back(b);
	m.rows.push_back(runner(1, "Aalto", '-', 10 * H, 300000, 600000, 900000));
	m.rows.push_back(runner(2, "Berg", '-', 10 * H + 1 * MIN, 310000, 620000, 950000));
	m.rows.push_back(runner(3, "Cede", '-', 10 * H + 2 * MIN, 290000, 640000, 1000000));
	m.rows.push_back(runner(4, "Dahl", '-', 10 * H + 3 * MIN, 280000, 590000, -1));
	m.rows.push_back(runner(5, "Eklo", '-', 10 * H + 4 * MIN, 320000, -1, -1));
	m.rows.push_back(runner(6, "Fors", '-', 10 * H + 5 * MIN, -1, -1, -1));
	m.rows.push_back(runner(7, "Gran", '-', 10 * H + 40 * MIN, -1, -1, -1));
	m.rows.push_back(runner(8, "Hiet", 'K', 10 * H + 6 * MIN, 250000, -1, -1));
	computeStandings(m);
}

int rowOf(const ClassModel &m, int bib)
{
	for (size_t i = 0; i < m.rows.size(); i++)
		if (m.rows[i].bib == bib)
			return (int)i;
	return -1;
}

// ms since 1970 of a local time of the day, with UTC offset 0.
long long at(long long localMs)
{
	return 1781395200000LL + localMs;   // 2026-06-14T00:00:00Z
}

std::string doc(JsonWriter &w)
{
	w.endObject();
	REQUIRE(w.ok());
	return w.str();
}

std::string standings(const ClassModel &m, const std::string &query, long long nowLocal, int &status)
{
	StandingsQuery q;
	std::string msg;
	if (!parseStandingsQuery(get("/api/v1/classes/H21/standings" + query), q, msg)) {
		status = 400;
		return msg;
	}
	StandingsContext c;
	c.nowMs = at(nowLocal);
	JsonWriter w;
	w.beginObject();
	std::string code;
	status = writeStandings(w, m, q, c, code, msg);
	return doc(w);
}

std::vector<int> bibs(const JsonRef &rows)
{
	std::vector<int> out;
	for (size_t i = 0; i < rows.size(); i++) {
		long long b = 0;
		rows.at(i).member("bib").asInteger(b);
		out.push_back((int)b);
	}
	return out;
}

long long num(const JsonRef &r)
{
	long long v = -99;
	if (!r.asInteger(v))
		return -99;
	return v;
}

} // namespace

TEST_CASE("smart order: finished, then on the course by the latest split, then not started (V-SRJ-7)")
{
	ClassModel m;
	h21(m);
	VisiblePoints v = visiblePointsOf(m, 9);
	REQUIRE(v.splits.size() == 3);
	CHECK(v.modelPoint[0] == 1);
	CHECK(v.modelPoint[2] == 0);
	std::vector<int> o = smartOrder(m, v, 10 * H + 20 * MIN);
	std::vector<int> b;
	for (size_t i = 0; i < o.size(); i++)
		b.push_back(m.rows[o[i]].bib);
	// 4 leads at 32 (rank 1) and goes before the finishers, who were
	// slower there; 5 is fifth at 31, behind everyone placed; 6 and 7 in
	// start order; 8 (dnf) is left out.
	int want[] = { 4, 1, 2, 3, 5, 6, 7 };
	CHECK(b == std::vector<int>(want, want + 7));
}

TEST_CASE("smart order: a runner is placed before the first placed row that was slower at the split")
{
	ClassModel m;
	h21(m);
	// 4 is third at 32 (after 1 and 2): 1, 2, then 4, then 3.
	m.rows[rowOf(m, 4)].points[2] = pt(630000, true);
	computeStandings(m);
	VisiblePoints v = visiblePointsOf(m, 9);
	std::vector<int> o = smartOrder(m, v, 10 * H + 20 * MIN);
	REQUIRE(o.size() >= 4);
	CHECK(m.rows[o[0]].bib == 1);
	CHECK(m.rows[o[1]].bib == 2);
	CHECK(m.rows[o[2]].bib == 4);
	CHECK(m.rows[o[3]].bib == 3);
}

TEST_CASE("arrival estimate: median leg, virtual rank and clock time (V-ARV-1, V-SRJ-8)")
{
	ClassModel m;
	h21(m);
	VisiblePoints v = visiblePointsOf(m, 9);
	ArrivalEstimator e(m, v, 3, false);

	// 4: 32 -> finish legs 300, 330, 360 s: median 330 s, 590 + 330 = 920 s.
	ArrivalEstimate d = e.next(rowOf(m, 4));
	REQUIRE(d.valid);
	CHECK(d.toPos == 2);
	CHECK(d.fromPos == 1);
	CHECK(d.durationMs == 330000);
	CHECK(d.timeMs == 920000);
	CHECK(d.virtualRank == 2);            // 900 < 920 < 950
	CHECK(d.clockMs == 10 * H + 3 * MIN + 920000);
	CHECK(d.estimate.method == ESTIMATE_MEDIAN_LEG);
	CHECK(d.estimate.samples == 3);

	// 5: 31 -> 32 legs 300, 310, 350, 310: median 310 s; 630 s is 4th.
	ArrivalEstimate x = e.next(rowOf(m, 5));
	REQUIRE(x.valid);
	CHECK(x.timeMs == 630000);
	CHECK(x.virtualRank == 4);
	CHECK(x.estimate.samples == 4);

	// 6: start -> 31, 5 accepted times (8 abandoned): median 300 s.
	ArrivalEstimate f = e.next(rowOf(m, 6));
	REQUIRE(f.valid);
	CHECK(f.fromPos == -1);
	CHECK(f.timeMs == 300000);
	CHECK(f.virtualRank == 3);
	CHECK(f.clockMs == 10 * H + 10 * MIN);

	// A point the row has passed has no estimate.
	CHECK_FALSE(e.at(rowOf(m, 4), 1).valid);
	CHECK(e.at(rowOf(m, 4), 1).toPos == -1);
}

TEST_CASE("arrival estimate: median pace when there are too few leg samples, else none")
{
	ClassModel m;
	h21(m);
	VisiblePoints v = visiblePointsOf(m, 9);
	ArrivalEstimator e(m, v, 10, false);
	// Pace per km of the furthest known point: 300, 310, 320, 295, 320 s.
	ArrivalEstimate x = e.next(rowOf(m, 5));
	REQUIRE(x.valid);
	CHECK(x.estimate.method == ESTIMATE_MEDIAN_PACE);
	CHECK(x.estimate.samples == 5);
	CHECK(x.durationMs == 310000);        // 1 km at 310 s/km
	// The finish has no distance: no method applies.
	ArrivalEstimate d = e.next(rowOf(m, 4));
	CHECK_FALSE(d.valid);
	CHECK(d.toPos == 2);
	CHECK(d.estimate.method == ESTIMATE_NONE);

	JsonWriter w;
	w.beginObject();
	writeExpected(w, m, v, d, 0);
	JsonDocument j;
	REQUIRE(j.parse(doc(w)));
	JsonRef ex = j.root().member("expected");
	CHECK(ex.member("point").asString() == "finish");
	CHECK(ex.member("time_ms").isNull());
	CHECK(ex.member("rank").isNull());
	CHECK(ex.member("estimate_method").asString() == "none");
}

TEST_CASE("arrival estimate in a relay leg without a split: clock and duration, no virtual rank")
{
	ClassModel m;
	m.classIdx = 0;
	m.className = "H21";
	m.leg = 1;
	m.pointCount = 2;
	m.year = 2026;
	m.month = 6;
	m.day = 14;
	SplitDef a;
	a.code = 31;
	m.splitDefs.push_back(a);
	// Team times at 31; the leg started at the changeover clock.
	ModelRow x = runner(11, "Xa", '-', 11 * H, -1, -1, -1);
	x.points.resize(2);
	x.points[1] = pt(3900000, true, 11 * H + 5 * MIN);
	ModelRow y = runner(12, "Yb", '-', 11 * H + 2 * MIN, -1, -1, -1);
	y.points.resize(2);
	y.points[1] = pt(4100000, true, 11 * H + 8 * MIN);
	ModelRow z = runner(13, "Zc", '-', 11 * H + 3 * MIN, -1, -1, -1);
	z.points.resize(2);
	m.rows.push_back(x);
	m.rows.push_back(y);
	m.rows.push_back(z);
	computeStandings(m);
	VisiblePoints v = visiblePointsOf(m, 9);
	ArrivalEstimator e(m, v, 2, true);
	ArrivalEstimate r = e.next(2);
	REQUIRE(r.valid);
	CHECK(r.durationMs == 330000);        // legs 300 s and 360 s
	CHECK(r.clockMs == 11 * H + 3 * MIN + 330000);
	CHECK(r.timeMs == -1);
	CHECK(r.virtualRank == 0);
}

TEST_CASE("standings order=smart carries expected for the rows on the course")
{
	ClassModel m;
	h21(m);
	int status = 0;
	std::string out = standings(m, "?order=smart", 10 * H + 20 * MIN, status);
	REQUIRE(status == 200);
	JsonDocument j;
	REQUIRE(j.parse(out));
	CHECK(j.root().member("order").asString() == "smart");
	JsonRef rows = j.root().member("rows");
	int want[] = { 4, 1, 2, 3, 5, 6, 7 };
	CHECK(bibs(rows) == std::vector<int>(want, want + 7));
	JsonRef ex = rows.at(0).member("expected");
	CHECK(ex.member("point").asString() == "finish");
	CHECK(num(ex.member("time_ms")) == 920000);
	CHECK(num(ex.member("rank")) == 2);
	CHECK(ex.member("estimate_method").asString() == "median_leg");
	CHECK(num(ex.member("estimate_samples")) == 3);
	CHECK(ex.member("clock_time").asString() == "2026-06-14T10:18:20+00:00");
	CHECK(rows.at(1).member("expected").isNull());   // finished
	CHECK(rows.at(6).member("expected").isNull());   // not started

	CHECK(standings(m, "?order=smart&point=31", 0, status) == "order=smart needs point=finish.");
	CHECK(status == 400);
	standings(m, "?order=best", 0, status);
	CHECK(status == 400);
	standings(m, "?order=rank", 0, status);
	CHECK(status == 200);
}

TEST_CASE("row fields: subclass, heat, course, vip, shootings, points, total, pursuit (V-SRJ-9..12)")
{
	ClassModel m;
	h21(m);
	m.hasTotals = true;
	m.pursuit = true;
	RowExtra &a = m.rows[rowOf(m, 1)].extra;
	a.subclass = "M35";
	a.heat = 2;
	a.course = "A1";
	a.vip = 3;
	a.shootings = "01-";
	a.points = 55;
	a.totalMs = 1800000;
	a.totalRanked = true;
	a.pursuitBehindMs = 30000;
	RowExtra &b = m.rows[rowOf(m, 2)].extra;
	b.totalMs = 1700000;
	b.totalRanked = true;
	b.heat = 1;
	computeStandings(m);
	CHECK(m.rows[rowOf(m, 1)].totalRank == 2);
	CHECK(m.rows[rowOf(m, 1)].totalGapMs == 100000);
	CHECK(m.rows[rowOf(m, 2)].totalRank == 1);

	int status = 0;
	std::string out = standings(m, "", 11 * H, status);
	REQUIRE(status == 200);
	JsonDocument j;
	REQUIRE(j.parse(out));
	JsonRef r = j.root().member("rows").at(0);   // 1 is first at the finish
	REQUIRE(num(r.member("bib")) == 1);
	CHECK(r.member("subclass").asString() == "M35");
	CHECK(num(r.member("heat")) == 2);
	CHECK(r.member("course").asString() == "A1");
	CHECK(num(r.member("vip")) == 3);
	JsonRef s = r.member("shootings");
	REQUIRE(s.member("misses").size() == 3);
	CHECK(num(s.member("misses").at(1)) == 1);
	CHECK(s.member("misses").at(2).isNull());
	CHECK(num(s.member("total")) == 1);
	CHECK(num(r.member("points")) == 55);
	JsonRef t = r.member("total");
	CHECK(num(t.member("time_ms")) == 1800000);
	CHECK(num(t.member("rank")) == 2);
	CHECK(num(t.member("behind_ms")) == 100000);
	CHECK(t.member("behind").asString() == "+1:40");
	CHECK(num(r.member("start_behind_ms")) == 30000);
	CHECK_FALSE(r.member("leg_result").exists());   // individual

	JsonRef r2 = j.root().member("rows").at(1);
	CHECK(r2.member("subclass").isNull());
	CHECK(r2.member("shootings").isNull());
	CHECK(num(r2.member("vip")) == 0);

	// heat= filter (V-SRJ-11)
	out = standings(m, "?heat=2", 11 * H, status);
	REQUIRE(status == 200);
	REQUIRE(j.parse(out));
	CHECK(bibs(j.root().member("rows")) == std::vector<int>(1, 1));
	CHECK(num(j.root().member("heat")) == 2);
	standings(m, "?heat=0", 0, status);
	CHECK(status == 400);
	standings(m, "?heat=x", 0, status);
	CHECK(status == 400);
}

TEST_CASE("row fields without totals or pursuit leave the fields out; relay has leg_result")
{
	ClassModel m;
	h21(m);
	int status = 0;
	std::string out = standings(m, "", 11 * H, status);
	JsonDocument j;
	REQUIRE(j.parse(out));
	JsonRef r = j.root().member("rows").at(0);
	CHECK_FALSE(r.member("total").exists());
	CHECK_FALSE(r.member("start_behind_ms").exists());

	m.rows[rowOf(m, 1)].extra.legTimeMs = 400000;
	m.rows[rowOf(m, 1)].extra.legRanked = true;
	m.rows[rowOf(m, 2)].extra.legTimeMs = 380000;
	m.rows[rowOf(m, 2)].extra.legRanked = true;
	computeStandings(m);
	JsonWriter w;
	w.beginObject();
	writeRowExtra(w, m, m.rows[rowOf(m, 1)], true);
	REQUIRE(j.parse(doc(w)));
	JsonRef l = j.root().member("leg_result");
	CHECK(num(l.member("time_ms")) == 400000);
	CHECK(num(l.member("rank")) == 2);
	CHECK(num(l.member("behind_ms")) == 20000);
}

TEST_CASE("competitor detail: personal best, target, ranking, title and expected (V-KLP-5, V-KLP-6)")
{
	ClassModel m;
	h21(m);
	RowExtra &x = m.rows[rowOf(m, 4)].extra;
	x.personalBestMs = 2100000;
	x.targetMs = 2000000;
	x.ranking.push_back(0);
	x.ranking.push_back(12);
	x.ranking.push_back(1450);
	x.drawGroup = 2;
	x.title = "SM";
	CompetitorContext c;
	c.nowMs = at(10 * H + 20 * MIN);
	JsonWriter w;
	w.beginObject();
	writeCompetitorDetail(w, m, rowOf(m, 4), c);
	JsonDocument j;
	REQUIRE(j.parse(doc(w)));
	JsonRef r = j.root();
	CHECK(num(r.member("personal_best_ms")) == 2100000);
	CHECK(r.member("personal_best").asString() == "35:00");
	CHECK(num(r.member("target_ms")) == 2000000);
	CHECK(num(r.member("ranking").member("points").at(2)) == 1450);
	CHECK(num(r.member("ranking").member("draw_group")) == 2);
	CHECK(r.member("title").asString() == "SM");
	CHECK(num(r.member("expected").member("time_ms")) == 920000);
	CHECK(r.member("subclass").isNull());

	JsonWriter w2;
	w2.beginObject();
	writeCompetitorDetail(w2, m, rowOf(m, 1), c);
	REQUIRE(j.parse(doc(w2)));
	CHECK(j.root().member("personal_best_ms").isNull());
	CHECK(j.root().member("ranking").isNull());
	CHECK(j.root().member("title").isNull());
	CHECK(j.root().member("expected").isNull());
}

TEST_CASE("control query: code, classes and window_s")
{
	std::vector<std::string> names;
	names.push_back("H21");
	names.push_back("D21");
	ControlQuery q;
	int status = 0;
	std::string code, msg;
	REQUIRE(parseControlQuery("32", get("/x?classes=D21,1&window_s=300"), names, true, q, status, code, msg));
	CHECK(q.code == 32);
	REQUIRE(q.classIdx.size() == 2);
	CHECK(q.classIdx[0] == 1);
	CHECK(q.classIdx[1] == 0);
	CHECK(q.windowS == 300);
	CHECK_FALSE(parseControlQuery("x", get("/x"), names, true, q, status, code, msg));
	CHECK(status == 400);
	CHECK_FALSE(parseControlQuery("0", get("/x"), names, true, q, status, code, msg));
	CHECK_FALSE(parseControlQuery("32", get("/x?classes=H99"), names, true, q, status, code, msg));
	CHECK(status == 404);
	CHECK(code == "class_not_found");
	CHECK_FALSE(parseControlQuery("32", get("/x?window_s=0"), names, true, q, status, code, msg));
	CHECK(status == 400);
	CHECK_FALSE(parseControlQuery("32", get("/x?window_s=60"), names, false, q, status, code, msg));
	CHECK(msg == "window_s is only for expected.");
}

TEST_CASE("control expected: rows approaching the control, soonest first, window (V-PST-7)")
{
	ClassModel m;
	h21(m);
	std::vector<const ClassModel *> models(1, &m);
	std::vector<std::string> names(1, "H21");
	CisContext c;
	c.nowMs = at(10 * H + 10 * MIN);
	ControlQuery q;
	int status;
	std::string code, msg;
	REQUIRE(parseControlQuery("32", get("/x"), names, true, q, status, code, msg));
	CHECK(controlUsed(models, q, 9));
	JsonWriter w;
	w.beginObject();
	writeControlExpected(w, models, q, c);
	JsonDocument j;
	REQUIRE(j.parse(doc(w)));
	JsonRef rows = j.root().member("rows");
	// 5 at 10:14:30 (from 31), 6 at 10:15:10 (from the start, median 610 s)
	int want[] = { 5, 6 };
	CHECK(bibs(rows) == std::vector<int>(want, want + 2));
	CHECK(num(rows.at(0).member("expected_in_s")) == 270);
	CHECK(rows.at(0).member("last_passed").member("point").asString() == "31");
	CHECK(num(rows.at(0).member("expected").member("rank")) == 4);
	CHECK(rows.at(1).member("last_passed").isNull());
	CHECK(rows.at(1).member("expected").member("from").asString() == "start");
	CHECK(num(rows.at(1).member("expected").member("time_ms")) == 610000);

	REQUIRE(parseControlQuery("32", get("/x?window_s=300"), names, true, q, status, code, msg));
	JsonWriter w2;
	w2.beginObject();
	writeControlExpected(w2, models, q, c);
	REQUIRE(j.parse(doc(w2)));
	CHECK(bibs(j.root().member("rows")) == std::vector<int>(1, 5));
	CHECK(num(j.root().member("window_s")) == 300);

	REQUIRE(parseControlQuery("99", get("/x"), names, true, q, status, code, msg));
	CHECK_FALSE(controlUsed(models, q, 9));
}

TEST_CASE("control best: best time, leaders and best leg per class (V-PST-8)")
{
	ClassModel m;
	h21(m);
	std::vector<const ClassModel *> models(1, &m);
	std::vector<std::string> names(1, "H21");
	CisContext c;
	ControlQuery q;
	int status;
	std::string code, msg;
	REQUIRE(parseControlQuery("32", get("/x"), names, false, q, status, code, msg));
	JsonWriter w;
	w.beginObject();
	writeControlBest(w, models, q, c);
	JsonDocument j;
	REQUIRE(j.parse(doc(w)));
	JsonRef cl = j.root().member("classes");
	REQUIRE(cl.size() == 1);
	JsonRef b = cl.at(0);
	CHECK(b.member("class").asString() == "H21");
	CHECK(b.member("point").asString() == "32");
	CHECK(num(b.member("passed")) == 4);
	CHECK(num(b.member("best_time_ms")) == 590000);
	REQUIRE(b.member("leaders").size() == 1);
	CHECK(num(b.member("leaders").at(0).member("bib")) == 4);
	// Legs 31 -> 32: 300 (1), 310 (2), 350 (3), 310 (4).
	CHECK(b.member("best_leg").member("from").asString() == "31");
	CHECK(num(b.member("best_leg").member("time_ms")) == 300000);
	CHECK(num(b.member("best_leg").member("bib")) == 1);

	// Two leaders with the same time.
	m.rows[rowOf(m, 1)].points[1] = pt(280000, true);
	computeStandings(m);
	REQUIRE(parseControlQuery("31", get("/x"), names, false, q, status, code, msg));
	JsonWriter w2;
	w2.beginObject();
	writeControlBest(w2, models, q, c);
	REQUIRE(j.parse(doc(w2)));
	CHECK(j.root().member("classes").at(0).member("leaders").size() == 2);
	CHECK(j.root().member("classes").at(0).member("best_leg").member("from").asString() == "start");
}

TEST_CASE("compare query: two different bibs; leg only and always in a relay")
{
	int a, b, leg;
	std::string msg;
	REQUIRE(parseCompareQuery(get("/x?bibs=4,1"), false, a, b, leg, msg));
	CHECK(a == 4);
	CHECK(b == 1);
	CHECK(leg == 0);
	CHECK_FALSE(parseCompareQuery(get("/x?bibs=4"), false, a, b, leg, msg));
	CHECK_FALSE(parseCompareQuery(get("/x?bibs=4,4"), false, a, b, leg, msg));
	CHECK_FALSE(parseCompareQuery(get("/x?bibs=4,1,2"), false, a, b, leg, msg));
	CHECK_FALSE(parseCompareQuery(get("/x?bibs=4,1&leg=1"), false, a, b, leg, msg));
	CHECK_FALSE(parseCompareQuery(get("/x?bibs=4,1"), true, a, b, leg, msg));
	REQUIRE(parseCompareQuery(get("/x?bibs=4,1&leg=2"), true, a, b, leg, msg));
	CHECK(leg == 2);
}

TEST_CASE("compare: times, differences and leg differences at the common points (V-KLP-7)")
{
	ClassModel m;
	h21(m);
	CisContext c;
	JsonWriter w;
	w.beginObject();
	writeCompare(w, m, rowOf(m, 1), m, rowOf(m, 4), c);
	JsonDocument j;
	REQUIRE(j.parse(doc(w)));
	JsonRef r = j.root();
	CHECK(r.member("same_class").asBool());
	CHECK(num(r.member("competitors").at(1).member("bib")) == 4);
	JsonRef p = r.member("points");
	REQUIRE(p.size() == 3);
	CHECK(p.at(0).member("point").asString() == "31");
	CHECK(p.at(0).member("from").asString() == "start");
	CHECK(num(p.at(0).member("diff_ms")) == -20000);
	CHECK(p.at(0).member("diff").asString() == "-0:20");
	CHECK(num(p.at(1).member("diff_ms")) == -10000);
	CHECK(num(p.at(1).member("leg_diff_ms")) == 10000);
	CHECK(num(p.at(1).member("rank").at(1)) == 1);
	CHECK(p.at(2).member("point").asString() == "finish");
	CHECK(p.at(2).member("diff_ms").isNull());
	CHECK(p.at(2).member("time_ms").at(1).isNull());

	// Different classes share only the points with the same id.
	ClassModel d;
	h21(d);
	d.classIdx = 1;
	d.className = "D21";
	d.splitDefs[0].code = 41;
	computeStandings(d);
	JsonWriter w2;
	w2.beginObject();
	writeCompare(w2, m, rowOf(m, 1), d, rowOf(d, 2), c);
	REQUIRE(j.parse(doc(w2)));
	CHECK_FALSE(j.root().member("same_class").asBool());
	CHECK(num(j.root().member("common_points")) == 2);
	JsonRef q = j.root().member("points");
	CHECK(q.at(0).member("point").asString() == "32");
	CHECK(q.at(0).member("from").asString() == "start");
	CHECK(num(q.at(0).member("leg_diff_ms")) == 20000);
}
