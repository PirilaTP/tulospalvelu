// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestModel.h.

#include "doctest.h"
#include "RestModel.h"

using namespace rest;

namespace {

SplitDef def(int code, const char *name, int vis = 10)
{
	SplitDef d;
	d.code = code;
	d.name = name;
	d.visibility = vis;
	return d;
}

CourseDef course(const int *codes, const long *dist, int n, long finish)
{
	CourseDef c;
	c.codes.assign(codes, codes + n);
	c.distancesM.assign(dist, dist + n);
	c.finishM = finish;
	return c;
}

std::string payload(void (*fill)(JsonWriter &))
{
	JsonWriter w;
	w.beginObject();
	fill(w);
	w.endObject();
	REQUIRE(w.ok());
	return w.str();
}

} // namespace

TEST_CASE("visibility limit by role and min_level (V-JUL-1)") {
	int lim = -1;
	CHECK(visibilityLimit(ROLE_PUBLIC, 1, 0, lim));
	CHECK(lim == 9);
	CHECK(visibilityLimit(ROLE_COMMENTATOR, 1, 0, lim));
	CHECK(lim == 1);
	CHECK(visibilityLimit(ROLE_SAFETY, 1, 0, lim));
	CHECK(lim == 0);
	std::string three = "3", zero = "0", ten = "10", bad = "x", big = "11", empty = "";
	CHECK(visibilityLimit(ROLE_COMMENTATOR, 1, &three, lim));
	CHECK(lim == 3);
	CHECK(visibilityLimit(ROLE_PUBLIC, 1, &zero, lim));
	CHECK(lim == 9);   // a looser limit is ignored
	CHECK(visibilityLimit(ROLE_SAFETY, 1, &ten, lim));
	CHECK(lim == 10);
	CHECK_FALSE(visibilityLimit(ROLE_PUBLIC, 1, &bad, lim));
	CHECK_FALSE(visibilityLimit(ROLE_PUBLIC, 1, &big, lim));
	CHECK_FALSE(visibilityLimit(ROLE_PUBLIC, 1, &empty, lim));
}

TEST_CASE("distance texts (V-VAP-2)") {
	long m = 0;
	CHECK(parseDistanceText("3.2 km", m));
	CHECK(m == 3200);
	CHECK(parseDistanceText("3200 m", m));
	CHECK(m == 3200);
	CHECK(parseDistanceText("3,2", m));
	CHECK(m == 3200);
	CHECK(parseDistanceText("12", m));
	CHECK(m == 12000);
	CHECK(parseDistanceText("800", m));
	CHECK(m == 800);
	CHECK(parseDistanceText("Rasti 1,5km", m));
	CHECK(m == 1500);
	CHECK(parseDistanceText("2.", m));
	CHECK(m == 2000);
	CHECK_FALSE(parseDistanceText("Juomapiste", m));
	CHECK_FALSE(parseDistanceText("", m));
}

TEST_CASE("split points: occurrences, sources and finish (V-VAP-1..3)") {
	std::vector<SplitDef> defs;
	defs.push_back(def(31, "1,2 km"));
	defs.push_back(def(45, ""));
	defs.push_back(def(31, "Kierros 2"));
	defs.push_back(def(0, "4 km"));
	std::vector<CourseDef> courses;
	int codes[] = { 31, 45, 31 };
	long dist[] = { 1180, 2500, 3900 };
	courses.push_back(course(codes, dist, 3, 5100));

	std::vector<SplitPoint> s = buildSplits(defs, courses, "5,2 km", 0);
	REQUIRE(s.size() == 5);
	CHECK(s[0].point == "31");
	CHECK(s[0].occurrence == 1);
	CHECK(s[0].distanceM == 1180);
	CHECK(s[0].distanceSource == "course");
	CHECK(s[2].point == "31.2");
	CHECK(s[2].occurrence == 2);
	CHECK(s[2].distanceM == 3900);
	CHECK(s[3].code == "");
	CHECK(s[3].point == "va4");
	CHECK(s[3].distanceM == 4000);
	CHECK(s[3].distanceSource == "text");
	CHECK(s[4].point == "finish");
	CHECK(s[4].index == 5);
	CHECK(s[4].distanceM == 5100);
	CHECK(s[4].distanceSource == "course");

	// Without a course: text, then the class distance for the finish.
	std::vector<SplitPoint> t = buildSplits(defs, std::vector<CourseDef>(), "5,2 km", 0);
	CHECK(t[0].distanceM == 1200);
	CHECK(t[0].distanceSource == "text");
	CHECK(t[1].distanceM == -1);
	CHECK(t[1].distanceSource == "none");
	CHECK(t[4].distanceM == 5200);
	CHECK(t[4].distanceSource == "class");
	std::vector<SplitPoint> u = buildSplits(std::vector<SplitDef>(), std::vector<CourseDef>(), "", 0);
	REQUIRE(u.size() == 1);
	CHECK(u[0].distanceSource == "none");
}

TEST_CASE("split points: several courses give a range (V-VAP-2)") {
	std::vector<SplitDef> defs;
	defs.push_back(def(50, ""));
	std::vector<CourseDef> courses;
	int a[] = { 50 };
	long da[] = { 2000 };
	int b[] = { 41, 50 };
	long db[] = { 900, 2300 };
	courses.push_back(course(a, da, 1, 4000));
	courses.push_back(course(b, db, 2, 4200));
	std::vector<SplitPoint> s = buildSplits(defs, courses, "", 0);
	CHECK(s[0].distanceM == -1);
	CHECK(s[0].distanceMinM == 2000);
	CHECK(s[0].distanceMaxM == 2300);
	CHECK(s[1].distanceMinM == 4000);
	CHECK(s[1].distanceMaxM == 4200);
}

TEST_CASE("split points: hidden points are left out, index kept (V-VAP-5)") {
	std::vector<SplitDef> defs;
	defs.push_back(def(31, "", 0));
	defs.push_back(def(32, "", 3));
	defs.push_back(def(33, "", 10));
	std::vector<SplitPoint> pub = buildSplits(defs, std::vector<CourseDef>(), "", 9);
	REQUIRE(pub.size() == 2);
	CHECK(pub[0].index == 3);
	CHECK(pub[1].point == "finish");
	CHECK(buildSplits(defs, std::vector<CourseDef>(), "", 1).size() == 3);
	CHECK(buildSplits(defs, std::vector<CourseDef>(), "", 0).size() == 4);
}

TEST_CASE("local times in ISO 8601 (V-API-5)") {
	CHECK(isoLocalTime(LocalTime(), 180) == "");
	CHECK(isoLocalTime(LocalTime::at(2026, 6, 14, 10LL * 3600000), 180) == "2026-06-14T10:00:00+03:00");
	// After midnight belongs to the next day, before to the previous one.
	CHECK(isoLocalTime(LocalTime::at(2026, 12, 31, 25LL * 3600000 + 61000), 120) == "2027-01-01T01:01:01+02:00");
	CHECK(isoLocalTime(LocalTime::at(2024, 3, 1, -3600000LL), -300) == "2024-02-29T23:00:00-05:00");
}

static CompetitionInfo comp;
static void fillCompetition(JsonWriter &w) { writeCompetition(w, comp, "2026-06-14T09:00:00+03:00"); }

TEST_CASE("competition payload (V-KIL-1)") {
	comp = CompetitionInfo();
	comp.name = "Testikisa";
	comp.date = "2026-06-14";
	comp.sport = "orienteering";
	CHECK(payload(fillCompetition) == "{\"name\":\"Testikisa\",\"date\":\"2026-06-14\","
		"\"sport\":\"orienteering\",\"sub_sport\":null,\"kind\":\"individual\",\"stages\":1,"
		"\"active_stage\":1,\"server_time\":\"2026-06-14T09:00:00+03:00\",\"active_heat\":null}");
}

static std::vector<ClassInfo> cls;
static std::vector<ClassCombination> combos;
static void fillClasses(JsonWriter &w) { writeClasses(w, cls, combos, 180); }

TEST_CASE("classes payload (V-KIL-2, V-KIL-3)") {
	cls.clear();
	combos.clear();
	ClassInfo c;
	c.id = 1;
	c.name = "H21";
	c.distance = "10,5 km";
	c.firstStart = LocalTime::at(2026, 6, 14, 11LL * 3600000);
	c.startType = "interval";
	c.entries = 42;
	cls.push_back(c);
	ClassCombination k;
	k.name = "H";
	k.classes.push_back("H21");
	combos.push_back(k);
	CHECK(payload(fillClasses) == "{\"classes\":[{\"id\":1,\"name\":\"H21\",\"long_name\":null,"
		"\"distance\":\"10,5 km\",\"first_start\":\"2026-06-14T11:00:00+03:00\","
		"\"start_type\":\"interval\",\"hidden_results\":false,\"entries\":42,\"legs\":null,"
		"\"mass_starts\":null}],\"combinations\":[{\"name\":\"H\",\"classes\":[\"H21\"]}]}");

	cls[0].legs = 2;
	cls[0].massStarts.push_back(LocalTime());
	cls[0].massStarts.push_back(LocalTime::at(2026, 6, 14, 12LL * 3600000));
	std::string s = payload(fillClasses);
	CHECK(s.find("\"legs\":2,\"mass_starts\":[null,\"2026-06-14T12:00:00+03:00\"]") != std::string::npos);
}

static std::vector<SplitPoint> splits;
static void fillSplits(JsonWriter &w) { writeSplits(w, "H21", 0, splits); }
static std::vector<std::pair<int, ControlUse> > uses;
static void fillControls(JsonWriter &w) { writeControls(w, uses); }

TEST_CASE("splits and controls payloads (V-VAP-1, V-VAP-4)") {
	std::vector<SplitDef> defs;
	defs.push_back(def(45, "2 km"));
	defs.push_back(def(31, ""));
	splits = buildSplits(defs, std::vector<CourseDef>(), "", 0);
	CHECK(payload(fillSplits) == "{\"class\":\"H21\",\"splits\":["
		"{\"index\":1,\"code\":\"45\",\"occurrence\":1,\"point\":\"45\",\"name\":\"2 km\",\"distance_m\":2000,"
		"\"distance_min_m\":2000,\"distance_max_m\":2000,\"distance_source\":\"text\",\"visibility\":10},"
		"{\"index\":2,\"code\":\"31\",\"occurrence\":1,\"point\":\"31\",\"name\":null,\"distance_m\":null,"
		"\"distance_min_m\":null,\"distance_max_m\":null,\"distance_source\":\"none\",\"visibility\":10},"
		"{\"index\":3,\"code\":\"finish\",\"occurrence\":1,\"point\":\"finish\",\"name\":null,\"distance_m\":null,"
		"\"distance_min_m\":null,\"distance_max_m\":null,\"distance_source\":\"none\",\"visibility\":10}]}");

	uses.clear();
	addControlUses("H21", 0, splits, uses);
	addControlUses("D21", 0, splits, uses);
	REQUIRE(uses.size() == 4);
	CHECK(payload(fillControls) == "{\"controls\":["
		"{\"code\":\"31\",\"x\":null,\"y\":null,\"used_in\":["
		"{\"class\":\"H21\",\"index\":2,\"occurrence\":1,\"distance_m\":null},"
		"{\"class\":\"D21\",\"index\":2,\"occurrence\":1,\"distance_m\":null}]},"
		"{\"code\":\"45\",\"x\":null,\"y\":null,\"used_in\":["
		"{\"class\":\"H21\",\"index\":1,\"occurrence\":1,\"distance_m\":2000},"
		"{\"class\":\"D21\",\"index\":1,\"occurrence\":1,\"distance_m\":2000}]}]}");
}

TEST_CASE("class lookup by name or id (V-API-8)") {
	std::vector<std::string> names;
	names.push_back("H21");
	names.push_back("D21");
	names.push_back("12");
	CHECK(findClass(names, "D21") == 1);
	CHECK(findClass(names, "d21") == 1);
	CHECK(findClass(names, "12") == 2);   // a name wins over an id
	CHECK(findClass(names, "1") == 0);
	CHECK(findClass(names, "4") == -1);
	CHECK(findClass(names, "0") == -1);
	CHECK(findClass(names, "") == -1);
	CHECK(findClass(names, "H99") == -1);
}

TEST_CASE("info.version from a generated JSON description") {
	CHECK(jsonInfoVersion("{\"openapi\": \"3.1.0\", \"info\": {\"title\": \"x\", \"version\": \"1.0.0\"}}") == "1.0.0");
	// Words inside strings and nested objects do not match.
	CHECK(jsonInfoVersion("{\"x\": \"\\\"info\\\": {\\\"version\\\": 9\", \"info\": {\"license\": {\"version\": \"no\"},"
		" \"description\": \"version: 2\", \"version\": \"2.0.0\"}}") == "2.0.0");
	CHECK(jsonInfoVersion("{\"paths\": {\"info\": {\"version\": \"1\"}}}") == "");
	CHECK(jsonInfoVersion("{\"info\": {\"title\": \"x\"}, \"version\": \"3\"}") == "");
	CHECK(jsonInfoVersion("") == "");
	CHECK(jsonInfoVersion("{\"info\": {\"version\": \"1.0") == "");
}

TEST_CASE("status counts by status letter (V-STA-1, HkIx.cpp grouping)") {
	StatusCounts c;
	countCompetitor(c, L'-', true);    // finish time -> result
	countCompetitor(c, L'T', true);
	countCompetitor(c, L'-', false);   // no finish time -> open
	countCompetitor(c, L'I', false);   // card presented, still open
	countCompetitor(c, L'K', false);
	countCompetitor(c, L'o', true);    // lower case as upper case
	countCompetitor(c, L'X', false);
	countCompetitor(c, L'H', true);
	countCompetitor(c, L'M', false);
	countCompetitor(c, L'E', false);
	countCompetitor(c, L'P', false);
	countCompetitor(c, L'V', false);
	countCompetitor(c, L'B', false);
	CHECK(c.registered == 13);
	CHECK(c.results == 2);
	CHECK(c.open == 2);
	CHECK(c.dnf == 3);
	CHECK(c.dsq == 2);
	CHECK(c.dns == 4);
	CHECK(c.finished() == 7);
	StatusCounts t;
	t.add(c);
	t.add(c);
	CHECK(t.registered == 26);
	CHECK(t.open == 4);
}

static StatusCounts statTotals;
static std::vector<ClassStatusInfo> statClasses;
static void fillStatus(JsonWriter &w) { writeStatus(w, "emit", statTotals, statClasses); }

TEST_CASE("status payload (V-STA-1, V-STA-2)") {
	statTotals = StatusCounts();
	statClasses.clear();
	ClassStatusInfo a;
	a.className = "H21";
	countCompetitor(a.counts, L'-', true);
	countCompetitor(a.counts, L'-', false);
	statClasses.push_back(a);
	ClassStatusInfo b;
	b.className = "H21";
	b.leg = 2;
	statClasses.push_back(b);
	statTotals.add(a.counts);
	CHECK(payload(fillStatus) == "{\"card_system\":\"emit\",\"totals\":{\"registered\":2,\"results\":1,"
		"\"dnf\":0,\"dsq\":0,\"dns\":0,\"open\":1,\"cards_presented\":null,\"cards_read\":null},"
		"\"by_class\":[{\"class\":\"H21\",\"registered\":2,\"results\":1,\"dnf\":0,\"dsq\":0,\"dns\":0,"
		"\"open\":1,\"cards_presented\":null,\"cards_read\":null},{\"class\":\"H21\",\"leg\":2,"
		"\"registered\":0,\"results\":0,\"dnf\":0,\"dsq\":0,\"dns\":0,\"open\":0,\"cards_presented\":null,"
		"\"cards_read\":null}]}");
}
