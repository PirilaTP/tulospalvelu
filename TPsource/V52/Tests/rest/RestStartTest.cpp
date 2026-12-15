// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// Phase 5 batch 3: new start time (V-SYO-3, -3a, -3b, -4, -5, K14, K23).
// The decision, the time format, the body, the register of start times set
// through the API, the service pipeline with a fake adapter that decides
// with decideStart like Hk/HkRest.cpp, and the event fields.

#include "doctest.h"
#include "RestEntry.h"
#include "RestEvents.h"
#include "RestHash.h"
#include "RestJson.h"
#include "RestPassings.h"
#include "RestService.h"

#include <map>
#include <stdio.h>
#include <string>
#include <vector>

using namespace rest;

namespace {

const long long NOW = 1781436725000LL;  // 2026-06-14T14:32:05+03:00
const long long H = 3600000LL;
const long long DAY = 24 * H;

const std::string *hdr(const HttpResponse &r, const char *name)
{
	for (size_t i = 0; i < r.headers.size(); i++)
		if (equalsIgnoreCase(r.headers[i].name, name))
			return &r.headers[i].value;
	return 0;
}

// An open competitor in an interval start, drawn at 'drawn'.
StartFacts open(long long drawn, bool gate = false)
{
	StartFacts f;
	f.interval = true;
	f.gate = gate;
	f.hasDrawn = true;
	f.drawn = drawn;
	if (!gate) {
		f.hasActual = true;
		f.actual = drawn;
	}
	return f;
}

} // namespace

TEST_CASE("Start time: decision (V-SYO-3a, V-SYO-4, K14, K23)")
{
	// Interval start, open, no times: the drawn and the actual start change.
	StartDecision d = decideStart(open(H), 2 * H, false, DAY);
	CHECK(d.check.ok());
	CHECK(d.change);
	CHECK(d.setActual);
	CHECK(d.shift == H);

	// Not an interval start: 422, also with force.
	StartFacts f = open(H);
	f.interval = false;
	d = decideStart(f, 2 * H, true, DAY);
	CHECK(d.check.status == 422);
	CHECK(d.check.error == "not_interval_start");
	CHECK_FALSE(d.change);

	// A decided or DNS status: 409, also with force (reopen first).
	f = open(H);
	f.status = 'E';
	d = decideStart(f, 2 * H, true, DAY);
	CHECK(d.check.status == 409);
	CHECK(d.check.error == "state_conflict");

	// The same start again: 200 without a change.
	d = decideStart(open(H), H, false, DAY);
	CHECK(d.check.ok());
	CHECK_FALSE(d.change);

	// Start gate, not started: only the drawn start changes, no shift.
	d = decideStart(open(H, true), 2 * H, false, DAY);
	CHECK(d.check.ok());
	CHECK(d.change);
	CHECK_FALSE(d.setActual);
	CHECK(d.shift == 0);

	// Start gate, the actual start equals the drawn one: both change.
	f = open(H, true);
	f.hasActual = true;
	f.actual = H;
	d = decideStart(f, H + 30000, false, DAY);
	CHECK(d.change);
	CHECK(d.setActual);
	CHECK(d.shift == 30000);

	// Start gate, an actual start that differs: 409, with force both change (K23).
	f.actual = H + 5000;
	d = decideStart(f, H + 30000, false, DAY);
	CHECK(d.check.status == 409);
	CHECK(d.check.error == "actual_start_exists");
	d = decideStart(f, H + 30000, true, DAY);
	CHECK(d.check.ok());
	CHECK(d.setActual);
	CHECK(d.shift == 25000);
	// ... and force with the actual start as the new drawn one is still a change.
	d = decideStart(f, H + 5000, true, DAY);
	CHECK(d.change);
	CHECK(d.shift == 0);

	// Times: kept on the clock; one that would not come after the new start
	// is a conflict, also with force.
	f = open(H);
	f.hasTimes = true;
	f.minTime = 20 * 60000;          // 20 min from the start
	d = decideStart(f, H + 10 * 60000, false, DAY);
	CHECK(d.change);
	CHECK(d.shift == 10 * 60000);
	d = decideStart(f, H + 20 * 60000, true, DAY);
	CHECK(d.check.status == 409);
	CHECK(d.check.error == "time_conflict");
	CHECK_FALSE(d.change);
	// An earlier start makes the times longer: always fine.
	d = decideStart(f, H - 60000, false, DAY);
	CHECK(d.change);
	CHECK(d.shift == -60000);

	// Over midnight: the shift is the short way round.
	f = open(11 * H + 59 * 60000);   // record units are in -12h..12h
	d = decideStart(f, -12 * H + 60000, false, DAY);
	CHECK(d.change);
	CHECK(d.shift == 2 * 60000);

	// No drawn start yet: set, nothing to shift.
	f = StartFacts();
	f.interval = true;
	d = decideStart(f, H, false, DAY);
	CHECK(d.change);
	CHECK(d.setActual);
	CHECK(d.shift == 0);
}

TEST_CASE("Start time: clock time format")
{
	long long ms = 0;
	CHECK(parseClockTime("13:42:30", ms));
	CHECK(ms == 13 * H + 42 * 60000 + 30000);
	CHECK(parseClockTime("9:05:00", ms));
	CHECK(ms == 9 * H + 5 * 60000);
	CHECK(parseClockTime("00:00:00", ms));
	CHECK(ms == 0);
	CHECK(parseClockTime("23:59:59.5", ms));
	CHECK(ms == 23 * H + 59 * 60000 + 59500);
	CHECK(parseClockTime("10:00:00.125", ms));
	CHECK(ms == 10 * H + 125);
	const char *bad[] = { "", "13:42", "24:00:00", "13:60:00", "13:42:60", "13:42:30.", "13:42:30.1234",
		"13:42:30,5", "113:42:30", "13-42-30", " 13:42:30", "13:42:30 ", "1a:00:00", "13:4:30", 0 };
	for (int i = 0; bad[i]; i++) {
		INFO(bad[i]);
		CHECK_FALSE(parseClockTime(bad[i], ms));
	}
	CHECK(formatClockTime(13 * H + 42 * 60000 + 30000) == "13:42:30");
	CHECK(formatClockTime(9 * H + 5 * 60000) == "09:05:00");
	CHECK(formatClockTime(10 * H + 500) == "10:00:00.5");
	CHECK(formatClockTime(10 * H + 120) == "10:00:00.12");
	CHECK(formatClockTime(10 * H + 7) == "10:00:00.007");
	CHECK(formatClockTime(-1) == "");
}

TEST_CASE("Start time: body (V-SYO-3)")
{
	EntryBody b;
	long long ms = -1;
	CHECK(parseStartBody("{\"start\": \"13:42:30\", \"reason\": \"late\"}", b, ms).ok());
	CHECK(ms == 13 * H + 42 * 60000 + 30000);
	CHECK(b.reason == "late");
	CHECK_FALSE(b.force);
	CHECK(parseStartBody("{\"start\": \"13:42:30\", \"force\": true}", b, ms).ok());
	CHECK(b.force);
	const char *bad[] = { "", "[]", "{}", "{\"start\": null}", "{\"start\": 1342}",
		"{\"start\": \"13:42\"}", "{\"start\": \"13:42:30\", \"bib\": 5}",
		"{\"start\": \"13:42:30\", \"force\": \"yes\"}", 0 };
	for (int i = 0; bad[i]; i++) {
		INFO(bad[i]);
		EntryCheck c = parseStartBody(bad[i], b, ms);
		CHECK(c.status == 400);
		CHECK(c.error == "invalid_body");
	}
}

TEST_CASE("Start time: start times set through the API (V-SYO-3b)")
{
	StartSources s;
	s.noteApi(5, 0, H);
	CHECK(s.isApi(5, 0, H));
	CHECK_FALSE(s.isApi(5, 0, H + 1));
	CHECK_FALSE(s.isApi(5, 1, H));
	CHECK(s.size() == 1);
	// Set again through the API: the note follows.
	s.noteApi(5, 0, 2 * H);
	CHECK(s.size() == 1);
	CHECK(s.isApi(5, 0, 2 * H));
	// Changed by the program from the API's value: true, and forgotten.
	CHECK(s.takeApi(5, 0, 2 * H));
	CHECK(s.size() == 0);
	CHECK_FALSE(s.takeApi(5, 0, 2 * H));
	// From another value: false, and forgotten too.
	s.noteApi(6, 0, H);
	CHECK_FALSE(s.takeApi(6, 0, H + 1));
	CHECK(s.size() == 0);
	CHECK_FALSE(s.takeApi(7, 0, H));

	// Full: the oldest note goes.
	for (int r = 1; r <= StartSources::CAPACITY + 1; r++)
		s.noteApi(r, 0, H);
	CHECK(s.size() == StartSources::CAPACITY);
	CHECK_FALSE(s.isApi(1, 0, H));
	CHECK(s.isApi(2, 0, H));
	CHECK(s.isApi(StartSources::CAPACITY + 1, 0, H));
	s.reset();
	CHECK(s.size() == 0);

	// Overrides wait for the audit log; over PENDING they are counted.
	StartOverride o;
	o.bib = 101;
	o.apiMs = 10 * H;
	o.newMs = 10 * H + 5000;
	for (int i = 0; i < StartSources::PENDING + 2; i++)
		s.addOverride(o);
	CHECK(s.dropped() == 2);
	std::vector<StartOverride> out;
	s.drain(out);
	CHECK(out.size() == (size_t)StartSources::PENDING);
	CHECK(out[0].bib == 101);
	out.clear();
	s.drain(out);
	CHECK(out.empty());
}

namespace {

struct FakeCompetitor {
	StartFacts f;
	std::vector<long long> times;    // finish and splits, from the start
	bool api;
	FakeCompetitor() : api(false) {}
};

// Records in memory; times in ms of the day (the record units of the fake).
class StartData : public DataProvider {
public:
	StartData() : calls(0) {}
	bool ready() { return true; }
	int stage() { return 1; }
	long long dataVersion() { return 5; }
	SourceInfo source() { SourceInfo s; s.lastUpdateMs = NOW - 1000; return s; }
	HandlerResult handle(RouteId, const RouteMatch &, const HttpRequest &, RoleSet, JsonWriter &)
	{
		return HandlerResult::fail(500, "unexpected", "not used");
	}
	bool links(std::vector<LinkSample> &out, LinkContext &ctx)
	{
		out.clear();
		ctx.ownStage = 1;
		ctx.ownRecords = 10;
		return true;
	}
	static std::string etagOf(const FakeCompetitor &c)
	{
		char b[64];
		sprintf(b, "%lld/%lld", c.f.drawn, c.f.actual);
		return recordEtag(b);
	}
	static EntryStart info(const FakeCompetitor &c)
	{
		EntryStart s;
		s.interval = c.f.interval;
		s.gate = c.f.gate;
		s.drawnMs = c.f.hasDrawn ? c.f.drawn : -1;
		s.actualMs = c.f.hasActual ? c.f.actual : -1;
		s.api = c.api;
		return s;
	}
	EntryOutcome enter(const EntryRequest &r)
	{
		calls++;
		last = r;
		EntryOutcome o;
		std::map<int, FakeCompetitor>::iterator it = records.find(r.bib);
		if (it == records.end()) {
			o.check = EntryCheck::fail(404, "competitor_not_found", "Unknown competitor.");
			return o;
		}
		FakeCompetitor &c = it->second;
		o.found = true;
		o.name = "Liisa";
		o.status = std::string(1, c.f.status);
		o.etag = etagOf(c);
		o.start = info(c);
		o.start.previousMs = o.start.drawnMs;
		o.oldValue = formatClockTime(o.start.drawnMs);
		o.newValue = o.oldValue;
		if (r.action == ENTRY_READ)
			return o;
		EntryCheck im = checkIfMatch(r.hasIfMatch ? &r.ifMatch : 0, o.etag, true);
		if (!im.ok()) {
			o.check = im;
			return o;
		}
		StartFacts f = c.f;
		for (size_t i = 0; i < c.times.size(); i++)
			if (!f.hasTimes || c.times[i] < f.minTime) {
				f.hasTimes = true;
				f.minTime = c.times[i];
			}
		StartDecision d = decideStart(f, r.startMs, r.force, DAY);
		o.check = d.check;
		if (!d.change)
			return o;
		long long before = o.start.drawnMs;
		c.f.hasDrawn = true;
		c.f.drawn = r.startMs;
		if (d.setActual) {
			c.f.hasActual = true;
			c.f.actual = r.startMs;
		}
		for (size_t i = 0; i < c.times.size(); i++)
			c.times[i] -= d.shift;
		c.api = true;
		o.etag = etagOf(c);
		o.start = info(c);
		o.start.previousMs = before;
		o.newValue = formatClockTime(c.f.drawn);
		o.changed = true;
		return o;
	}
	void startOverrides(std::vector<StartOverride> &out)
	{
		out.insert(out.end(), overrides.begin(), overrides.end());
		overrides.clear();
	}
	int calls;
	EntryRequest last;
	std::map<int, FakeCompetitor> records;
	std::vector<StartOverride> overrides;
};

HttpRequest request(const char *method, const std::string &target, const char *key,
	const std::string &body = std::string(), const char *extraHeader = 0)
{
	HttpRequestParser p((HttpLimits()));
	std::string text = std::string(method) + " " + target + " HTTP/1.1\r\nHost: tulos\r\n";
	if (key)
		text += std::string("X-Api-Key: ") + key + "\r\n";
	if (extraHeader)
		text += std::string(extraHeader) + "\r\n";
	if (!body.empty()) {
		char b[64];
		sprintf(b, "Content-Length: %u\r\n", (unsigned)body.size());
		text += std::string("Content-Type: application/json\r\n") + b;
	}
	text += "\r\n" + body;
	REQUIRE(p.feed(text.data(), text.size()) == HTTP_COMPLETE);
	return p.request();
}

ApiKey key(const char *id, RoleSet roles)
{
	ApiKey k;
	k.clientId = id;
	k.sha256Hex = toHex(sha256(std::string(id) + "-key"));
	k.roles = roles;
	return k;
}

RestConfig startConfig()
{
	RestConfig c;
	c.entry.enabled = true;
	c.entry.allowForce = true;
	c.entry.primary = true;
	c.auth.keys.push_back(key("start", ROLE_ENTRY));
	ApiKey chief = key("chief", ROLE_ENTRY);
	chief.entryForce = true;
	c.auth.keys.push_back(chief);
	ApiKey dnsOnly = key("dnsonly", ROLE_ENTRY);
	dnsOnly.entryOps.push_back("dns");
	c.auth.keys.push_back(dnsOnly);
	c.auth.keys.push_back(key("ops", ROLE_OPERATIONS));
	return c;
}

AppInfo app(bool relay)
{
	AppInfo a;
	a.application = relay ? "ViestiWin" : "HkKisaWin";
	a.relay = relay;
	a.startedAtMs = NOW - 1000;
	return a;
}

ServiceResult call(RestService &s, const HttpRequest &r)
{
	return s.handle(r, "10.0.0.5", NOW, 180);
}

std::string ifMatch(const std::string &etag)
{
	return "If-Match: " + etag;
}

} // namespace

TEST_CASE("Start time: GET and PUT /api/v1/competitors/{bib}/start-time (V-SYO-3, -5)")
{
	StartData d;
	FakeCompetitor c;
	c.f = open(10 * H);
	d.records[101] = c;
	RestService s(startConfig(), app(false), ApiDescriptions(), &d);

	// GET: the record's ETag, no-store, no audit entry.
	ServiceResult r = call(s, request("GET", "/api/v1/competitors/101/start-time", "start-key"));
	CHECK(r.response.status == 200);
	CHECK(r.response.body == "{\"bib\":101,\"name\":\"Liisa\",\"status\":\"-\",\"interval_start\":true,"
		"\"start_gate\":false,\"start\":\"10:00:00\",\"actual_start\":\"10:00:00\",\"source\":\"program\"}");
	std::string etag = StartData::etagOf(d.records[101]);
	CHECK(*hdr(r.response, "ETag") == etag);
	CHECK(*hdr(r.response, "Cache-Control") == "no-store");
	CHECK(d.last.action == ENTRY_READ);
	CHECK(s.audit().size() == 0);

	// PUT without If-Match: 428, audited, the adapter is not called.
	int before = d.calls;
	std::string body = "{\"start\": \"10:02:30\", \"reason\": \"late\"}";
	r = call(s, request("PUT", "/api/v1/competitors/101/start-time", "start-key", body));
	CHECK(r.response.status == 428);
	CHECK(r.response.body.find("\"error\":\"precondition_required\"") != std::string::npos);
	CHECK(d.calls == before);

	// A stale ETag: 412.
	std::string h = ifMatch("\"old\"");
	r = call(s, request("PUT", "/api/v1/competitors/101/start-time", "start-key", body, h.c_str()));
	CHECK(r.response.status == 412);

	// The right ETag: 200, the new ETag, the previous start.
	h = ifMatch(etag);
	r = call(s, request("PUT", "/api/v1/competitors/101/start-time", "start-key", body, h.c_str()));
	CHECK(r.response.status == 200);
	CHECK(r.response.body == "{\"bib\":101,\"name\":\"Liisa\",\"status\":\"-\",\"interval_start\":true,"
		"\"start_gate\":false,\"start\":\"10:02:30\",\"actual_start\":\"10:02:30\",\"source\":\"api\","
		"\"changed\":true,\"previous_start\":\"10:00:00\"}");
	CHECK(*hdr(r.response, "ETag") == StartData::etagOf(d.records[101]));
	CHECK(d.last.op == ENTRY_START_TIME);
	CHECK(d.last.action == ENTRY_SET);
	CHECK(d.last.startMs == 10 * H + 150000);
	bool logged = false;
	for (size_t i = 0; i < r.log.size(); i++)
		logged = logged || r.log[i] == "entry 10.0.0.5 start_time bib=101 client=start 10:00:00 -> 10:02:30";
	CHECK(logged);

	// The same ETag again: the record has changed, 412.
	r = call(s, request("PUT", "/api/v1/competitors/101/start-time", "start-key", body, h.c_str()));
	CHECK(r.response.status == 412);

	// The audit log (V-SYO-8).
	std::vector<AuditEntry> a = s.audit().query(0, 10);
	REQUIRE(a.size() == 4);
	CHECK(a[0].operation == "start_time");
	CHECK(a[0].result == "precondition_required");
	CHECK(a[0].status == 428);
	CHECK(a[0].newValue == "10:02:30");
	CHECK(a[0].reason == "late");
	CHECK(a[1].result == "precondition_failed");
	CHECK(a[2].result == "ok");
	CHECK(a[2].oldValue == "10:00:00");
	CHECK(a[2].newValue == "10:02:30");
	CHECK(a[2].changed);
	CHECK(a[2].method == "PUT");
	CHECK(a[2].path == "/api/v1/competitors/101/start-time");
}

TEST_CASE("Start time: errors of the request and the record (V-SYO-3a, -4, -24)")
{
	StartData d;
	FakeCompetitor c;
	c.f = open(10 * H);
	c.times.push_back(30 * 60000);
	d.records[101] = c;
	FakeCompetitor mass;
	mass.f = open(10 * H);
	mass.f.interval = false;
	d.records[102] = mass;
	FakeCompetitor gate;
	gate.f = open(10 * H, true);
	gate.f.hasActual = true;
	gate.f.actual = 10 * H + 4000;
	d.records[103] = gate;
	RestService s(startConfig(), app(false), ApiDescriptions(), &d);
	std::string h = ifMatch(StartData::etagOf(d.records[101]));

	// Body and parameters: 400 before the adapter.
	int before = d.calls;
	CHECK(call(s, request("PUT", "/api/v1/competitors/101/start-time", "start-key", "{\"start\":\"25:00:00\"}",
		h.c_str())).response.status == 400);
	CHECK(call(s, request("PUT", "/api/v1/competitors/101/start-time?force=1", "start-key",
		"{\"start\":\"10:00:10\"}", h.c_str())).response.status == 400);
	CHECK(call(s, request("PUT", "/api/v1/competitors/x/start-time", "start-key", "{\"start\":\"10:00:10\"}",
		h.c_str())).response.status == 404);
	CHECK(d.calls == before);

	// A time conflict: 409 with the error body of V-SYO-24.
	ServiceResult r = call(s, request("PUT", "/api/v1/competitors/101/start-time", "start-key",
		"{\"start\":\"10:30:00\"}", h.c_str()));
	CHECK(r.response.status == 409);
	CHECK(r.response.body.find("{\"error\":\"time_conflict\",\"message\":") == 0);
	// Within the times: kept on the clock.
	r = call(s, request("PUT", "/api/v1/competitors/101/start-time", "start-key",
		"{\"start\":\"10:10:00\"}", h.c_str()));
	CHECK(r.response.status == 200);
	CHECK(d.records[101].times[0] == 20 * 60000);

	// Not an interval start: 422.
	h = ifMatch(StartData::etagOf(d.records[102]));
	r = call(s, request("PUT", "/api/v1/competitors/102/start-time", "start-key", "{\"start\":\"10:00:10\"}",
		h.c_str()));
	CHECK(r.response.status == 422);
	CHECK(r.response.body.find("not_interval_start") != std::string::npos);

	// Actual start: 409; force needs the right (403), then passes (K23).
	h = ifMatch(StartData::etagOf(d.records[103]));
	r = call(s, request("PUT", "/api/v1/competitors/103/start-time", "start-key", "{\"start\":\"10:00:10\"}",
		h.c_str()));
	CHECK(r.response.status == 409);
	CHECK(r.response.body.find("actual_start_exists") != std::string::npos);
	r = call(s, request("PUT", "/api/v1/competitors/103/start-time", "start-key",
		"{\"start\":\"10:00:10\",\"force\":true}", h.c_str()));
	CHECK(r.response.status == 403);
	CHECK(r.response.body.find("force_not_allowed") != std::string::npos);
	r = call(s, request("PUT", "/api/v1/competitors/103/start-time?force=true", "chief-key",
		"{\"start\":\"10:00:10\"}", h.c_str()));
	CHECK(r.response.status == 200);
	CHECK(r.response.body.find("\"start_gate\":true,\"start\":\"10:00:10\",\"actual_start\":\"10:00:10\"") !=
		std::string::npos);

	// Rights: a key limited to dns, a key without the entry role.
	r = call(s, request("GET", "/api/v1/competitors/101/start-time", "dnsonly-key"));
	CHECK(r.response.status == 403);
	CHECK(r.response.body.find("operation_not_allowed") != std::string::npos);
	CHECK(call(s, request("GET", "/api/v1/competitors/101/start-time", "ops-key")).response.status == 403);
	CHECK(call(s, request("GET", "/api/v1/competitors/101/start-time", 0)).response.status == 401);
	CHECK(call(s, request("GET", "/api/v1/competitors/999/start-time", "start-key")).response.status == 404);

	// Routes: no start time in a relay (V-SYO-3a); POST is not allowed.
	r = call(s, request("POST", "/api/v1/competitors/101/start-time", "start-key"));
	CHECK(r.response.status == 405);
	CHECK(*hdr(r.response, "Allow") == "GET, HEAD, PUT");
	RestService v(startConfig(), app(true), ApiDescriptions(), &d);
	r = call(v, request("PUT", "/api/v1/competitors/101/start-time", "start-key", "{\"start\":\"10:00:10\"}",
		h.c_str()));
	CHECK(r.response.status == 400);
	CHECK(r.response.body.find("individual_only") != std::string::npos);

	// Entry switched off: 403 entry_disabled also for the GET.
	RestConfig off = startConfig();
	off.entry.enabled = false;
	RestService o(off, app(false), ApiDescriptions(), &d);
	r = call(o, request("GET", "/api/v1/competitors/101/start-time", "start-key"));
	CHECK(r.response.status == 403);
	CHECK(r.response.body.find("entry_disabled") != std::string::npos);
}

TEST_CASE("Start time: a replaced API start goes to the audit log (V-SYO-3b, K23)")
{
	StartData d;
	FakeCompetitor c;
	c.f = open(10 * H);
	d.records[101] = c;
	RestService s(startConfig(), app(false), ApiDescriptions(), &d);
	StartOverride o;
	o.atMs = NOW - 5000;
	o.bib = 101;
	o.apiMs = 10 * H + 150000;
	o.newMs = 10 * H + 151200;
	d.overrides.push_back(o);

	// Any request writes the waiting overrides first.
	call(s, request("GET", "/api/v1/version", 0));
	std::vector<AuditEntry> a = s.audit().query(0, 10);
	REQUIRE(a.size() == 1);
	CHECK(a[0].operation == "start_time");
	CHECK(a[0].client == "program");
	CHECK(a[0].clientId.empty());
	CHECK(a[0].bib == 101);
	CHECK(a[0].oldValue == "10:02:30");
	CHECK(a[0].newValue == "10:02:31.2");
	CHECK(a[0].result == "overridden");
	CHECK(a[0].changed);
	CHECK(a[0].timeMs == NOW - 5000);
	CHECK(d.overrides.empty());
	call(s, request("GET", "/api/v1/version", 0));
	CHECK(s.audit().size() == 1);
}

TEST_CASE("Start time: start_change events tell the source (V-SYO-3b, V-PST-5)")
{
	PassingsContext ctx;
	ctx.classNames.push_back("H21");
	ctx.year = 2026;
	ctx.month = 6;
	ctx.day = 14;
	ctx.utcOffsetMin = 180;
	Event e;
	clearEvent(e);
	e.type = EVENT_START_CHANGE;
	e.point = EVENT_POINT_START;
	e.classId = 1;
	e.bib = 101;
	e.clockMs = 10 * H;
	e.origin = EVENT_ORIGIN_API;
	JsonWriter w;
	w.beginObject();
	writeEventFields(w, e, ctx);
	w.endObject();
	CHECK(w.str().find("\"cleared\":false,\"source\":\"api\",\"previous_source\":null") != std::string::npos);

	e.origin = EVENT_ORIGIN_PREVIOUS_API;
	JsonWriter w2;
	w2.beginObject();
	writeEventFields(w2, e, ctx);
	w2.endObject();
	CHECK(w2.str().find("\"source\":\"program\",\"previous_source\":\"api\"") != std::string::npos);

	// Other types do not have the fields.
	e.type = EVENT_PASSING;
	e.point = EVENT_POINT_FINISH;
	JsonWriter w3;
	w3.beginObject();
	writeEventFields(w3, e, ctx);
	w3.endObject();
	CHECK(w3.str().find("source") == std::string::npos);
}
