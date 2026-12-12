// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestPassings.h.

// Passings of a control (V-PST-1..5, V-PST-9) and competitors (V-KLP-1..3,
// V-KLP-8).

#include "doctest.h"
#include "RestChanges.h"
#include "RestCompetitors.h"
#include "RestPassings.h"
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

bool has(const std::string &s, const std::string &part) { return s.find(part) != std::string::npos; }

std::vector<std::string> names()
{
	std::vector<std::string> n;
	n.push_back("H21");
	n.push_back("D21");
	return n;
}

Event passing(int classId, int bib, int point, int code, long long t, long long clock)
{
	Event e;
	clearEvent(e);
	e.type = EVENT_PASSING;
	e.classId = classId;
	e.bib = bib;
	e.point = point;
	e.controlCode = code;
	e.timeMs = t;
	e.clockMs = clock;
	e.status = '-';
	e.recordedAtMs = 1781436725000LL;   // 2026-06-14T11:32:05Z
	setEventText(e.name, sizeof(e.name), "Virtanen Matti");
	setEventText(e.club, sizeof(e.club), "OK Testi");
	return e;
}

} // namespace

TEST_CASE("passings parameters") {
	EventQuery q;
	int st;
	std::string code, msg;
	REQUIRE(parsePassingsQuery("31", get("/x"), names(), q, st, code, msg));
	CHECK(q.controlCode == 31);
	CHECK(q.limit == 50);
	CHECK(q.newestFirst);
	CHECK(q.typeMask == ((1u << EVENT_PASSING) | (1u << EVENT_CORRECTION)));
	REQUIRE(parsePassingsQuery("all", get("/x?since=12&limit=5&classes=D21,1&types=status"), names(),
		q, st, code, msg));
	CHECK(q.controlCode == EVENT_CONTROL_ALL);
	CHECK(q.since == 12);
	CHECK(q.limit == 5);
	REQUIRE(q.classIds.size() == 2);
	CHECK(q.classIds[0] == 2);
	CHECK(q.classIds[1] == 1);
	CHECK(q.typeMask == (1u << EVENT_STATUS));
	REQUIRE(parsePassingsQuery("finish", get("/x"), names(), q, st, code, msg));
	CHECK(q.controlCode == EVENT_CONTROL_FINISH);

	CHECK_FALSE(parsePassingsQuery("x1", get("/x"), names(), q, st, code, msg));
	CHECK(st == 400);
	CHECK_FALSE(parsePassingsQuery("31", get("/x?limit=0"), names(), q, st, code, msg));
	CHECK_FALSE(parsePassingsQuery("31", get("/x?limit=501"), names(), q, st, code, msg));
	CHECK_FALSE(parsePassingsQuery("31", get("/x?since=-1"), names(), q, st, code, msg));
	CHECK_FALSE(parsePassingsQuery("31", get("/x?types=jump"), names(), q, st, code, msg));
	CHECK_FALSE(parsePassingsQuery("31", get("/x?classes=M99"), names(), q, st, code, msg));
	CHECK(st == 404);
	CHECK(code == "class_not_found");
}

TEST_CASE("passings from the event log, newest first") {
	EventLog log(10);
	log.publish(passing(1, 5, 1, 31, 600000, 10LL * 3600000 + 600000));
	log.publish(passing(2, 7, 1, 31, 650000, 10LL * 3600000 + 650000));
	log.publish(passing(1, 5, 0, 0, 2400000, 10LL * 3600000 + 2400000));
	Event c = passing(1, 9, 1, 31, -1, -1);
	c.type = EVENT_CORRECTION;
	c.cleared = 1;
	log.publish(c);

	EventQuery q;
	int st;
	std::string code, msg;
	REQUIRE(parsePassingsQuery("31", get("/x?classes=H21"), names(), q, st, code, msg));
	EventQueryResult r = log.query(q);
	PassingsContext ctx;
	ctx.classNames = names();
	ctx.year = 2026;
	ctx.month = 6;
	ctx.day = 14;
	ctx.utcOffsetMin = 180;
	JsonWriter w;
	w.beginObject();
	writePassings(w, "31", r, ctx);
	w.endObject();
	REQUIRE(w.ok());
	const std::string &j = w.str();
	CHECK(has(j, "\"control\":\"31\",\"last_seq\":4,\"gap\":false,\"more\":false"));
	// The correction (seq 4) first, then bib 5 at control 31; D21 and the
	// finish are left out.
	CHECK(j.find("\"seq\":4") < j.find("\"seq\":1"));
	CHECK_FALSE(has(j, "\"seq\":2"));
	CHECK_FALSE(has(j, "\"seq\":3"));
	CHECK(has(j, "{\"seq\":1,\"type\":\"passing\",\"recorded_at\":\"2026-06-14T14:32:05+03:00\","
		"\"class\":\"H21\",\"bib\":5,\"name\":\"Virtanen Matti\",\"club\":\"OK Testi\",\"country\":null,"
		"\"point\":\"split\",\"index\":1,\"control_code\":31,\"time_ms\":600000,\"time\":\"10:00\","
		"\"clock_time\":\"2026-06-14T10:10:00+03:00\",\"rank\":null,\"behind_ms\":null,"
		"\"status\":\"Active\",\"status_code\":\"-\",\"cleared\":false}"));
	CHECK(has(j, "\"type\":\"correction\""));
	CHECK(has(j, "\"time_ms\":null,\"time\":null,\"clock_time\":null"));
	CHECK(has(j, "\"cleared\":true"));
}

namespace {

void model(ClassModel &m)
{
	m.classIdx = 1;
	m.className = "D21";
	m.pointCount = 2;
	m.year = 2026;
	m.month = 6;
	m.day = 14;
	SplitDef d;
	d.code = 31;
	m.splitDefs.push_back(d);
	const long long H = 3600000;
	for (int i = 0; i < 3; i++) {
		ModelRow r;
		r.record = 10 + i;
		r.bib = 100 + i;
		r.firstName = "Anna";
		r.lastName = i == 0 ? "Aho" : (i == 1 ? "Berg" : "Kivi");
		r.name = r.lastName + " Anna";
		r.club = "OK Testi";
		r.startClockMs = 10 * H + i * 60000;
		r.points.resize(2);
		if (i < 2) {
			r.points[0].timeMs = r.points[0].rankKey = 2000000 + i * 100000;
			r.points[1].timeMs = r.points[1].rankKey = 500000 + i * 10000;
		}
		if (i == 0) {
			r.iofId = 12345;
			r.nationalId = 777;
			r.textId = "FIN-1";
		}
		m.rows.push_back(r);
	}
	computeStandings(m);
}

} // namespace

TEST_CASE("competitor detail with splits, result and the running state") {
	ClassModel m;
	model(m);
	CHECK(findRow(m, 11) == 1);
	CHECK(findRow(m, 99) == -1);
	CompetitorContext c;
	c.nowMs = 10LL * 3600000 + 30LL * 60000 - 3LL * 3600000;   // 10:30 local
	c.utcOffsetMin = 180;

	JsonWriter w;
	w.beginObject();
	writeCompetitorDetail(w, m, 1, c);
	w.endObject();
	REQUIRE(w.ok());
	std::string j = w.str();
	CHECK(has(j, "\"class\":{\"id\":2,\"name\":\"D21\"},\"bib\":101"));
	CHECK_FALSE(has(j, "\"ids\""));   // public role
	CHECK(has(j, "\"status\":\"Finished\""));
	CHECK(has(j, "{\"point\":\"31\",\"index\":1,\"name\":null,\"time_ms\":510000,\"time\":\"8:30\","
		"\"rank\":2,\"behind_ms\":10000,\"behind\":\"+0:10\",\"clock_time\":null}"));
	CHECK(has(j, "\"result\":{\"time_ms\":2100000,\"time\":\"35:00\",\"rank\":2,\"behind_ms\":100000,"
		"\"behind\":\"+1:40\"}"));
	CHECK(has(j, "\"running\":null"));

	// Kivi started 10:02 and has no finish: 28 minutes running, which is
	// faster than both finishers' time -> virtual rank 1.
	w = JsonWriter();
	w.beginObject();
	writeCompetitorDetail(w, m, 2, c);
	w.endObject();
	j = w.str();
	CHECK(has(j, "\"running\":{\"elapsed_ms\":1680000,\"elapsed\":\"28:00\",\"virtual_rank\":1}"));
	CHECK(has(j, "\"status\":\"Active\""));

	// ids for the commentator role, only the existing ones (V-KLP-2).
	c.showIds = true;
	w = JsonWriter();
	w.beginObject();
	writeSearchHit(w, m, 0, c);
	w.endObject();
	CHECK(has(w.str(), "\"ids\":{\"iof\":12345,\"national\":777,\"text\":\"FIN-1\"}"));
	w = JsonWriter();
	w.beginObject();
	writeSearchHit(w, m, 1, c);
	w.endObject();
	CHECK(has(w.str(), "\"ids\":{}"));

	// Relay: ids.iof is always null (V-KLP-8), team and leg are given.
	c.relay = true;
	m.leg = 1;
	w = JsonWriter();
	w.beginObject();
	writeSearchHit(w, m, 0, c);
	w.endObject();
	CHECK(has(w.str(), "\"leg\":2,"));
	CHECK(has(w.str(), "\"ids\":{\"iof\":null,\"national\":777,\"text\":\"FIN-1\"}"));
	w = JsonWriter();
	w.beginObject();
	writeTeamLeg(w, m, 0, c);
	w.endObject();
	CHECK(has(w.str(), "{\"leg\":2,\"runner\":{\"first_name\":\"Anna\",\"last_name\":\"Aho\","
		"\"name\":\"Aho Anna\",\"ids\":{\"iof\":null,\"national\":777}},\"status\":\"Finished\""));
}

TEST_CASE("competitor search") {
	CompetitorSearch s;
	std::string msg;
	CHECK_FALSE(parseCompetitorSearch(get("/x"), s, msg));
	CHECK_FALSE(parseCompetitorSearch(get("/x?iof_id=abc"), s, msg));
	CHECK_FALSE(parseCompetitorSearch(get("/x?name=a"), s, msg));
	REQUIRE(parseCompetitorSearch(get("/x?name=BER"), s, msg));
	ClassModel m;
	model(m);
	CHECK_FALSE(searchMatches(m.rows[0], s));
	CHECK(searchMatches(m.rows[1], s));
	REQUIRE(parseCompetitorSearch(get("/x?iof_id=12345&text_id=FIN-1"), s, msg));
	CHECK(searchMatches(m.rows[0], s));
	CHECK_FALSE(searchMatches(m.rows[1], s));
	REQUIRE(parseCompetitorSearch(get("/x?national_id=777&name=kivi"), s, msg));
	CHECK_FALSE(searchMatches(m.rows[0], s));   // all criteria must match
}
