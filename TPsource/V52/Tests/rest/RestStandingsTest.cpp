// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestStandings.h.

// Class standings: status codes (V-API-6), display times (V-API-5),
// point ids (V-API-4), parameters and payload (V-SRJ-1..6, V-API-11).

#include "doctest.h"
#include "RestStandings.h"
#include <string>

using namespace rest;

namespace {

HttpRequest get(const std::string &target)
{
	HttpRequestParser p((HttpLimits()));
	std::string text = "GET " + target + " HTTP/1.1\r\nHost: tulos\r\n\r\n";
	REQUIRE(p.feed(text.data(), text.size()) == HTTP_COMPLETE);
	return p.request();
}

ModelPoint pt(long long t, bool ranked = true, long long clock = -1)
{
	ModelPoint p;
	p.timeMs = t;
	p.rankKey = (ranked && t >= 0) ? t : -1;
	p.clockMs = clock;
	return p;
}

ModelRow runner(int bib, const char *last, char status, long long start, long long split1,
	long long finish, long long finishClock = -1)
{
	ModelRow r;
	r.record = bib;
	r.bib = bib;
	r.firstName = "Eetu";
	r.lastName = last;
	r.name = std::string(last) + " Eetu";
	r.club = "OK Testi";
	r.country = "FIN";
	r.status = status;
	r.startClockMs = start;
	bool ok = status == '-' || status == 'T';
	r.points.push_back(pt(finish, ok, finishClock));
	r.points.push_back(pt(split1, ok));
	return r;
}

// H21: split 1 is control 31, then the finish. Stage date 2026-06-14.
void h21(ClassModel &m)
{
	m.classIdx = 0;
	m.className = "H21";
	m.pointCount = 2;
	m.year = 2026;
	m.month = 6;
	m.day = 14;
	SplitDef d;
	d.code = 31;
	d.name = "2.1 km";
	d.visibility = 10;
	m.splitDefs.push_back(d);
	const long long H = 3600000;
	m.rows.push_back(runner(1, "Aalto", '-', 10 * H, 600000, 2400000, 10 * H + 2400000));
	m.rows.push_back(runner(2, "Berg", 'T', 10 * H + 60000, 590000, 2300000, 10 * H + 2360000));
	m.rows.push_back(runner(3, "Cede", 'K', 10 * H + 120000, 700000, -1));
	m.rows.push_back(runner(4, "Dahl", '-', 10 * H + 180000, 650000, -1));          // running
	m.rows.push_back(runner(5, "Eklo", '-', 12 * H, -1, -1));                       // not started
	m.rows.push_back(runner(6, "Fors", 'H', 10 * H + 240000, 580000, 2200000));     // dsq
	m.rows.push_back(runner(7, "Gran", 'E', 10 * H + 300000, -1, -1));              // dns
	computeStandings(m);
}

std::string standings(const ClassModel &m, const std::string &query, int &status,
	long long nowLocalMs = 11 * 3600000LL)
{
	StandingsQuery q;
	std::string msg;
	HttpRequest req = get("/x" + query);
	if (!parseStandingsQuery(req, q, msg)) {
		status = 400;
		return msg;
	}
	StandingsContext c;
	c.nowMs = nowLocalMs - 3 * 3600000LL;   // UTC; local = UTC + 3 h
	c.utcOffsetMin = 180;
	JsonWriter w;
	w.beginObject();
	std::string code;
	status = writeStandings(w, m, q, c, code, msg);
	if (status != 200)
		return code;
	w.endObject();
	REQUIRE(w.ok());
	return w.str();
}

bool has(const std::string &s, const std::string &part) { return s.find(part) != std::string::npos; }

size_t pos(const std::string &s, const std::string &part) { return s.find(part); }

} // namespace

TEST_CASE("status groups and IOF status as the program writes them") {
	CHECK(statusGroup('H') == STATUS_GROUP_DSQ);
	CHECK(statusGroup('m') == STATUS_GROUP_DSQ);
	CHECK(statusGroup('K') == STATUS_GROUP_DNF);
	CHECK(statusGroup('X') == STATUS_GROUP_DNF);
	CHECK(statusGroup('e') == STATUS_GROUP_DNS);
	CHECK(statusGroup('V') == STATUS_GROUP_DNS);
	CHECK(statusGroup('-') == STATUS_GROUP_RUNNING);
	CHECK(statusGroup('I') == STATUS_GROUP_RUNNING);

	CHECK(std::string(iofStatus('T', true)) == "OK");
	CHECK(std::string(iofStatus('-', true)) == "Finished");
	CHECK(std::string(iofStatus('I', true)) == "Finished");
	CHECK(std::string(iofStatus('-', false)) == "Active");
	CHECK(std::string(iofStatus('H', false)) == "Disqualified");
	CHECK(std::string(iofStatus('k', false)) == "DidNotFinish");
	CHECK(std::string(iofStatus('B', false)) == "DidNotStart");
	CHECK(std::string(iofStatus('P', false)) == "DidNotEnter");
	CHECK(std::string(iofStatus('M', true)) == "MissingPunch");
	CHECK(std::string(iofStatus('O', true)) == "OverTime");
	CHECK(std::string(iofStatus('X', true)) == "NotCompeting");
}

TEST_CASE("display times") {
	CHECK(formatDuration(0, 0, false) == "0:00");
	CHECK(formatDuration(65000, 0, false) == "1:05");
	CHECK(formatDuration(3599999, 0, false) == "59:59");
	CHECK(formatDuration(3600000, 0, false) == "1:00:00");
	CHECK(formatDuration(37230500, 1, false) == "10:20:30.5");
	CHECK(formatDuration(65432, 2, false) == "1:05.43");
	CHECK(formatDuration(65432, 3, false) == "1:05.432");
	CHECK(formatDuration(5000, 0, true) == "+0:05");
	CHECK(formatDuration(-5000, 0, true) == "-0:05");
	CHECK(formatDuration(-5000, 0, false) == "");
}

TEST_CASE("point ids resolve to model points") {
	std::vector<SplitDef> defs(3);
	defs[0].code = 31;
	defs[1].code = 32;
	defs[2].code = 31;
	defs[1].visibility = 3;
	std::vector<SplitPoint> sp = buildSplits(defs, std::vector<CourseDef>(), "", 9);
	PointRef r;
	CHECK(resolvePoint("31", sp, 4, r));
	CHECK(r.modelPoint == 1);
	CHECK(r.index == 1);
	CHECK(resolvePoint("31.2", sp, 4, r));
	CHECK(r.modelPoint == 3);
	CHECK(resolvePoint("finish", sp, 4, r));
	CHECK(r.modelPoint == 0);
	CHECK(r.index == 4);
	CHECK_FALSE(resolvePoint("32", sp, 4, r));   // hidden for this caller
	CHECK_FALSE(resolvePoint("99", sp, 4, r));
	CHECK(resolvePoint("start", sp, 4, r));
	CHECK(r.modelPoint == POINT_START);
	CHECK(resolvePoint("dnf", sp, 4, r));
	CHECK(r.modelPoint == POINT_DNF);
}

TEST_CASE("query parameters") {
	StandingsQuery q;
	std::string msg;
	CHECK(parseStandingsQuery(get("/x"), q, msg));
	CHECK(q.point == "finish");
	CHECK(parseStandingsQuery(get("/x?point=31&include=dnf,dns&splits=all&split_mode=leg"), q, msg));
	CHECK(q.point == "31");
	CHECK(q.includeDnf);
	CHECK_FALSE(q.includeDsq);
	CHECK(q.includeDns);
	CHECK(q.splitsAll);
	CHECK(q.splitModeLeg);
	CHECK(parseStandingsQuery(get("/x?splits=31,finish"), q, msg));
	CHECK(q.splits.size() == 2);
	CHECK_FALSE(parseStandingsQuery(get("/x?include=late"), q, msg));
	CHECK_FALSE(parseStandingsQuery(get("/x?split_mode=fast"), q, msg));
	CHECK_FALSE(parseStandingsQuery(get("/x?upcoming=true"), q, msg));   // needs point=start
	CHECK(parseStandingsQuery(get("/x?point=start&upcoming=true"), q, msg));
	CHECK_FALSE(parseStandingsQuery(get("/x?upcoming=yes&point=start"), q, msg));
	CHECK_FALSE(parseStandingsQuery(get("/x?point="), q, msg));
}

TEST_CASE("finish standings with ranks, gaps and status") {
	ClassModel m;
	h21(m);
	int st;
	std::string j = standings(m, "", st);
	REQUIRE(st == 200);
	CHECK(has(j, "\"class\":{\"id\":1,\"name\":\"H21\"}"));
	CHECK(has(j, "\"point\":{\"point\":\"finish\",\"index\":2,\"name\":null}"));
	CHECK(has(j, "\"count\":2"));
	// Berg first (2300000), Aalto second, 100 s behind.
	CHECK(pos(j, "\"bib\":2") < pos(j, "\"bib\":1,"));
	CHECK(has(j, "{\"rank\":1,\"bib\":2,\"first_name\":\"Eetu\",\"last_name\":\"Berg\""));
	CHECK(has(j, "\"time_ms\":2400000,\"time\":\"40:00\",\"behind_ms\":100000,\"behind\":\"+1:40\""));
	CHECK(has(j, "\"status\":\"OK\",\"status_code\":\"T\""));
	CHECK(has(j, "\"status\":\"Finished\",\"status_code\":\"-\""));
	CHECK(has(j, "\"start_time\":\"2026-06-14T10:00:00+03:00\""));
	// Aalto finished at 10:40 local; now 11:00 -> 1200 s ago.
	CHECK(has(j, "\"result_age_s\":1200"));
	CHECK(has(j, "\"last_passed\":{\"point\":\"finish\",\"index\":2,\"time_ms\":2400000,\"time\":\"40:00\",\"rank\":2}"));
	CHECK_FALSE(has(j, "\"bib\":6"));   // dsq is not ranked
}

TEST_CASE("include adds outcomes after the ranked rows; point=dnf lists them") {
	ClassModel m;
	h21(m);
	int st;
	std::string j = standings(m, "?include=dnf,dsq,dns", st);
	REQUIRE(st == 200);
	CHECK(has(j, "\"count\":5"));
	CHECK(pos(j, "\"bib\":1,") < pos(j, "\"bib\":3,"));
	CHECK(pos(j, "\"bib\":3,") < pos(j, "\"bib\":6,"));
	CHECK(pos(j, "\"bib\":6,") < pos(j, "\"bib\":7,"));
	CHECK(has(j, "{\"rank\":null,\"bib\":3"));
	CHECK(has(j, "\"status\":\"DidNotFinish\",\"status_code\":\"K\""));
	CHECK(has(j, "\"status\":\"Disqualified\""));
	CHECK(has(j, "\"status\":\"DidNotStart\""));
	CHECK_FALSE(has(j, "\"bib\":4,"));   // still running

	j = standings(m, "?point=dnf", st);
	REQUIRE(st == 200);
	CHECK(has(j, "\"count\":2"));
	CHECK(has(j, "\"bib\":3,"));
	CHECK(has(j, "\"bib\":6,"));
	CHECK(has(j, "\"point\":{\"point\":\"dnf\",\"index\":null,\"name\":null}"));
}

TEST_CASE("split point standings and split columns") {
	ClassModel m;
	h21(m);
	int st;
	std::string j = standings(m, "?point=31", st);
	REQUIRE(st == 200);
	CHECK(has(j, "\"point\":{\"point\":\"31\",\"index\":1,\"name\":\"2.1 km\"}"));
	// 590000 (2), 600000 (1), 650000 (4); 3 is dnf, 6 dsq: not ranked.
	CHECK(has(j, "\"count\":3"));
	CHECK(pos(j, "\"bib\":2,") < pos(j, "\"bib\":1,"));
	CHECK(pos(j, "\"bib\":1,") < pos(j, "\"bib\":4,"));
	CHECK(has(j, "\"last_passed\":{\"point\":\"31\",\"index\":1,\"time_ms\":650000,\"time\":\"10:50\",\"rank\":3}"));

	j = standings(m, "?splits=31", st);
	REQUIRE(st == 200);
	CHECK(has(j, "\"splits\":[{\"point\":\"31\",\"index\":1,\"time_ms\":600000,\"time\":\"10:00\",\"rank\":2,\"behind_ms\":10000}]"));

	// Leg mode: the finish column is the time from control 31.
	j = standings(m, "?splits=31,finish&split_mode=leg", st);
	REQUIRE(st == 200);
	// Aalto 2400000 - 600000 = 1800000, Berg 2300000 - 590000 = 1710000.
	CHECK(has(j, "{\"point\":\"finish\",\"index\":2,\"time_ms\":1800000,\"time\":\"30:00\",\"rank\":2,\"behind_ms\":90000}"));
	CHECK(has(j, "{\"point\":\"finish\",\"index\":2,\"time_ms\":1710000,\"time\":\"28:30\",\"rank\":1,\"behind_ms\":0}"));
}

TEST_CASE("start list and upcoming starters") {
	ClassModel m;
	h21(m);
	int st;
	std::string j = standings(m, "?point=start", st);
	REQUIRE(st == 200);
	CHECK(has(j, "\"count\":7"));
	CHECK(pos(j, "\"bib\":1,") < pos(j, "\"bib\":2,"));
	CHECK(pos(j, "\"bib\":7,") < pos(j, "\"bib\":5,"));   // 10:05 before 12:00
	CHECK(has(j, "{\"rank\":null,\"bib\":5"));

	j = standings(m, "?point=start&upcoming=true", st);
	REQUIRE(st == 200);
	CHECK(has(j, "\"count\":1"));
	CHECK(has(j, "\"bib\":5,"));
}

TEST_CASE("unknown and hidden points are 404; relay rows carry leg and team") {
	ClassModel m;
	h21(m);
	int st;
	CHECK(standings(m, "?point=99", st) == "point_not_found");
	CHECK(st == 404);
	CHECK(standings(m, "?splits=31,99", st) == "point_not_found");
	CHECK(standings(m, "?include=x", st) != "");
	CHECK(st == 400);

	m.leg = 2;
	m.rows[0].teamName = "OK Testi 2";
	m.rows[0].teamNo = 2;
	StandingsQuery q;
	StandingsContext c;
	c.relay = true;
	JsonWriter w;
	w.beginObject();
	std::string code, msg;
	REQUIRE(writeStandings(w, m, q, c, code, msg) == 200);
	w.endObject();
	CHECK(has(w.str(), "\"leg\":3,"));
	CHECK(has(w.str(), "\"team\":{\"name\":\"OK Testi 2\",\"number\":2}"));
}
