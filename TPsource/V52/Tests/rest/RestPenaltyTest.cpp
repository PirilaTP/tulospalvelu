// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// Phase 5 batch 5: shooting penalties (V-SYO-16, -17, -18, -5, -24).
// The bodies, the decision, the service pipeline with a fake adapter that
// decides with decidePenalties like Hk/HkRest.cpp and Juk/VRest.cpp, and
// the fields of the penalty event.

#include "doctest.h"
#include "RestEntry.h"
#include "RestEvents.h"
#include "RestHash.h"
#include "RestJson.h"
#include "RestPassings.h"
#include "RestService.h"

#include <map>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

using namespace rest;

namespace {

const long long NOW = 1781436725000LL;  // 2026-06-14T14:32:05+03:00

const std::string *hdr(const HttpResponse &r, const char *name)
{
	for (size_t i = 0; i < r.headers.size(); i++)
		if (equalsIgnoreCase(r.headers[i].name, name))
			return &r.headers[i].value;
	return 0;
}

PenaltyFacts facts(const char *current, int maxMisses = 5)
{
	PenaltyFacts f;
	f.current = current;
	f.count = (int)f.current.size();
	f.maxMisses = maxMisses;
	return f;
}

} // namespace

TEST_CASE("Penalties: bodies (V-SYO-16)")
{
	EntryBody b;
	std::string s;
	CHECK(parsePenaltiesBody("{\"shootings\": [1, 0, 2, null], \"reason\": \"range 3\"}", b, s).ok());
	CHECK(s == "102-");
	CHECK(b.reason == "range 3");
	CHECK(parsePenaltiesBody("{\"shootings\": [12]}", b, s).ok());
	CHECK(s == "?");
	const char *bad[] = { "", "[]", "{}", "{\"shootings\": []}", "{\"shootings\": 1}", "{\"shootings\": [\"1\"]}",
		"{\"shootings\": [-1]}", "{\"shootings\": [100]}", "{\"shootings\": [1.5]}",
		"{\"shootings\": [0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0]}", "{\"shootings\": [1], \"misses\": 1}", 0 };
	for (int i = 0; bad[i]; i++) {
		INFO(bad[i]);
		EntryCheck c = parsePenaltiesBody(bad[i], b, s);
		CHECK(c.status == 400);
		CHECK(c.error == "invalid_body");
	}

	CHECK(parseMissesBody("{\"misses\": 2}", b, s).ok());
	CHECK(s == "2");
	CHECK(parseMissesBody("{\"misses\": null, \"force\": true}", b, s).ok());
	CHECK(s == "-");
	CHECK(b.force);
	const char *bad2[] = { "", "{}", "{\"misses\": \"2\"}", "{\"misses\": -1}", "{\"misses\": [2]}",
		"{\"misses\": 2, \"shooting\": 1}", 0 };
	for (int i = 0; bad2[i]; i++) {
		INFO(bad2[i]);
		CHECK(parseMissesBody(bad2[i], b, s).status == 400);
	}
}

TEST_CASE("Penalties: decision (V-SYO-17)")
{
	// The whole table.
	PenaltyDecision d = decidePenalties(facts("----"), 0, "102-");
	CHECK(d.check.ok());
	CHECK(d.change);
	CHECK(d.shootings == "102-");
	d = decidePenalties(facts("102-"), 0, "102-");
	CHECK(d.check.ok());
	CHECK_FALSE(d.change);
	d = decidePenalties(facts("----"), 0, "10");
	CHECK(d.check.status == 422);
	CHECK(d.check.error == "invalid_penalty");
	d = decidePenalties(facts("----"), 0, "1060");
	CHECK(d.check.error == "invalid_penalty");
	CHECK(d.check.message.find("0..5") != std::string::npos);
	d = decidePenalties(facts("----"), 0, "1?00");
	CHECK(d.check.error == "invalid_penalty");

	// One shooting: the others stay.
	d = decidePenalties(facts("10--"), 3, "2");
	CHECK(d.change);
	CHECK(d.shootings == "102-");
	d = decidePenalties(facts("102-"), 3, "-");
	CHECK(d.shootings == "10--");
	d = decidePenalties(facts("102-"), 3, "2");
	CHECK_FALSE(d.change);
	d = decidePenalties(facts("102-"), 5, "2");
	CHECK(d.check.status == 422);
	CHECK(d.check.message.find("1..4") != std::string::npos);

	// Not used, not supported: before anything else.
	PenaltyFacts f = facts("");
	d = decidePenalties(f, 1, "x");
	CHECK(d.check.error == "penalties_not_used");
	f = facts("--");
	f.support = PENALTIES_NOT_USED;
	d = decidePenalties(f, 1, "1");
	CHECK(d.check.error == "penalties_not_used");
	f.support = PENALTIES_UNSUPPORTED;
	d = decidePenalties(f, 1, "1");
	CHECK(d.check.status == 422);
	CHECK(d.check.error == "unsupported_penalty_type");

	CHECK(penaltyTotal("102-") == 3);
	CHECK(penaltyTotal("----") == 0);
	JsonWriter w;
	writePenaltyArray(w, "102-");
	CHECK(w.str() == "[1,0,2,null]");
}

namespace {

struct FakeRange {
	std::string shootings;
	int support;
	FakeRange() : support(PENALTIES_OK) {}
};

class PenaltyData : public DataProvider {
public:
	PenaltyData() : calls(0) {}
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
	static int keyOf(int bib, int leg) { return bib * 100 + leg; }
	static std::string etagOf(const FakeRange &c) { return recordEtag(c.shootings); }
	EntryOutcome enter(const EntryRequest &r)
	{
		calls++;
		last = r;
		EntryOutcome o;
		std::map<int, FakeRange>::iterator it = records.find(keyOf(r.bib, r.leg));
		if (it == records.end()) {
			o.check = EntryCheck::fail(404, r.leg ? "team_not_found" : "competitor_not_found", "Unknown.");
			return o;
		}
		FakeRange &c = it->second;
		o.found = true;
		o.name = "Liisa";
		o.status = "-";
		o.etag = etagOf(c);
		PenaltyFacts f;
		f.support = c.support;
		f.count = (int)c.shootings.size();
		f.maxMisses = 5;
		f.current = c.shootings;
		o.penalties.maxMisses = 5;
		o.penalties.previous = o.penalties.shootings = c.shootings;
		if (r.action == ENTRY_READ) {
			if (f.support != PENALTIES_OK || f.count <= 0)
				o.check = decidePenalties(f, 0, std::string()).check;
			return o;
		}
		EntryCheck im = checkIfMatch(r.hasIfMatch ? &r.ifMatch : 0, o.etag, r.shooting == 0);
		if (!im.ok()) {
			o.check = im;
			return o;
		}
		PenaltyDecision d = decidePenalties(f, r.shooting, r.shootings);
		o.check = d.check;
		if (!d.change)
			return o;
		c.shootings = d.shootings;
		o.etag = etagOf(c);
		o.penalties.shootings = c.shootings;
		o.changed = true;
		return o;
	}
	int calls;
	EntryRequest last;
	std::map<int, FakeRange> records;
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

RestConfig penaltyConfig()
{
	RestConfig c;
	c.entry.enabled = true;
	c.entry.allowForce = true;
	c.entry.primary = true;
	c.auth.keys.push_back(key("range", ROLE_ENTRY));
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

} // namespace

TEST_CASE("Penalties: GET and PUT /api/v1/competitors/{bib}/penalties (V-SYO-16, -18, -5)")
{
	PenaltyData d;
	FakeRange c;
	c.shootings = "----";
	d.records[PenaltyData::keyOf(101, 0)] = c;
	RestService s(penaltyConfig(), app(false), ApiDescriptions(), &d);

	ServiceResult r = call(s, request("GET", "/api/v1/competitors/101/penalties", "range-key"));
	CHECK(r.response.status == 200);
	CHECK(r.response.body == "{\"bib\":101,\"name\":\"Liisa\",\"status\":\"-\",\"shootings\":[null,null,null,null],"
		"\"total\":0,\"max_misses\":5}");
	std::string etag = PenaltyData::etagOf(d.records[PenaltyData::keyOf(101, 0)]);
	CHECK(*hdr(r.response, "ETag") == etag);
	CHECK(*hdr(r.response, "Cache-Control") == "no-store");
	CHECK(d.last.action == ENTRY_READ);
	CHECK(s.audit().size() == 0);

	// The whole table: If-Match needed (428), stale 412, right 200.
	int before = d.calls;
	std::string body = "{\"shootings\": [1, 0, null, null], \"reason\": \"range\"}";
	r = call(s, request("PUT", "/api/v1/competitors/101/penalties", "range-key", body));
	CHECK(r.response.status == 428);
	CHECK(d.calls == before);
	r = call(s, request("PUT", "/api/v1/competitors/101/penalties", "range-key", body, "If-Match: \"old\""));
	CHECK(r.response.status == 412);
	std::string h = "If-Match: " + etag;
	r = call(s, request("PUT", "/api/v1/competitors/101/penalties", "range-key", body, h.c_str()));
	CHECK(r.response.status == 200);
	CHECK(r.response.body == "{\"bib\":101,\"name\":\"Liisa\",\"status\":\"-\",\"shootings\":[1,0,null,null],"
		"\"total\":1,\"max_misses\":5,\"changed\":true,\"previous_shootings\":[null,null,null,null]}");
	CHECK(d.last.op == ENTRY_PENALTIES);
	CHECK(d.last.shooting == 0);
	CHECK(d.last.shootings == "10--");
	std::vector<AuditEntry> a = s.audit().query(0, 10);
	CHECK(a.back().operation == "penalties");
	CHECK(a.back().oldValue == "----");
	CHECK(a.back().newValue == "10--");
	CHECK(a.back().reason == "range");
	CHECK(a.back().changed);

	// One shooting: no If-Match needed, the others stay.
	r = call(s, request("PUT", "/api/v1/competitors/101/penalties/3", "range-key", "{\"misses\": 2}"));
	CHECK(r.response.status == 200);
	CHECK(r.response.body.find("\"shootings\":[1,0,2,null],\"total\":3") != std::string::npos);
	CHECK(d.last.shooting == 3);
	bool logged = false;
	for (size_t i = 0; i < r.log.size(); i++)
		logged = logged || r.log[i] == "entry 10.0.0.5 penalties bib=101 client=range 10-- -> 102-";
	CHECK(logged);
	// ... but a given If-Match is checked.
	r = call(s, request("PUT", "/api/v1/competitors/101/penalties/3", "range-key", "{\"misses\": 1}",
		"If-Match: \"old\""));
	CHECK(r.response.status == 412);
	// The same again: no change.
	r = call(s, request("PUT", "/api/v1/competitors/101/penalties/3", "range-key", "{\"misses\": 2}"));
	CHECK(r.response.status == 200);
	CHECK(r.response.body.find("\"changed\":false") != std::string::npos);
	// Cleared.
	r = call(s, request("PUT", "/api/v1/competitors/101/penalties/3", "range-key", "{\"misses\": null}"));
	CHECK(r.response.body.find("\"shootings\":[1,0,null,null]") != std::string::npos);
}

TEST_CASE("Penalties: errors (V-SYO-17, -24)")
{
	PenaltyData d;
	FakeRange c, none, other;
	c.shootings = "----";
	none.support = PENALTIES_NOT_USED;
	other.shootings = "--";
	other.support = PENALTIES_UNSUPPORTED;
	d.records[PenaltyData::keyOf(101, 0)] = c;
	d.records[PenaltyData::keyOf(102, 0)] = none;
	d.records[PenaltyData::keyOf(103, 0)] = other;
	RestService s(penaltyConfig(), app(false), ApiDescriptions(), &d);
	std::string h = "If-Match: " + PenaltyData::etagOf(c);

	ServiceResult r = call(s, request("PUT", "/api/v1/competitors/101/penalties/5", "range-key",
		"{\"misses\": 1}"));
	CHECK(r.response.status == 422);
	CHECK(r.response.body.find("{\"error\":\"invalid_penalty\"") == 0);
	CHECK(call(s, request("PUT", "/api/v1/competitors/101/penalties/0", "range-key",
		"{\"misses\": 1}")).response.status == 422);
	CHECK(call(s, request("PUT", "/api/v1/competitors/101/penalties/x", "range-key",
		"{\"misses\": 1}")).response.status == 422);
	CHECK(call(s, request("PUT", "/api/v1/competitors/101/penalties/1", "range-key",
		"{\"misses\": 6}")).response.status == 422);
	CHECK(call(s, request("PUT", "/api/v1/competitors/101/penalties", "range-key",
		"{\"shootings\": [1, 0]}", h.c_str())).response.status == 422);
	CHECK(d.records[PenaltyData::keyOf(101, 0)].shootings == "----");

	r = call(s, request("GET", "/api/v1/competitors/102/penalties", "range-key"));
	CHECK(r.response.status == 422);
	CHECK(r.response.body.find("penalties_not_used") != std::string::npos);
	r = call(s, request("PUT", "/api/v1/competitors/103/penalties/1", "range-key", "{\"misses\": 1}"));
	CHECK(r.response.status == 422);
	CHECK(r.response.body.find("unsupported_penalty_type") != std::string::npos);

	// Before the adapter: 400, 403, 401, 404.
	int before = d.calls;
	CHECK(call(s, request("PUT", "/api/v1/competitors/101/penalties/1", "range-key",
		"{\"misses\": \"1\"}")).response.status == 400);
	r = call(s, request("PUT", "/api/v1/competitors/101/penalties/1", "dnsonly-key", "{\"misses\": 1}"));
	CHECK(r.response.status == 403);
	CHECK(r.response.body.find("operation_not_allowed") != std::string::npos);
	CHECK(call(s, request("GET", "/api/v1/competitors/101/penalties", "dnsonly-key")).response.status == 403);
	CHECK(call(s, request("GET", "/api/v1/competitors/101/penalties", "ops-key")).response.status == 403);
	CHECK(call(s, request("PUT", "/api/v1/competitors/101/penalties/1", 0,
		"{\"misses\": 1}")).response.status == 401);
	CHECK(call(s, request("PUT", "/api/v1/competitors/x/penalties/1", "range-key",
		"{\"misses\": 1}")).response.status == 404);
	CHECK(d.calls == before);
	CHECK(call(s, request("GET", "/api/v1/competitors/999/penalties", "range-key")).response.status == 404);

	// Routes.
	r = call(s, request("POST", "/api/v1/competitors/101/penalties", "range-key"));
	CHECK(r.response.status == 405);
	CHECK(*hdr(r.response, "Allow") == "GET, HEAD, PUT");
	r = call(s, request("GET", "/api/v1/competitors/101/penalties/1", "range-key"));
	CHECK(r.response.status == 405);
	CHECK(*hdr(r.response, "Allow") == "PUT");
	RestService v(penaltyConfig(), app(true), ApiDescriptions(), &d);
	r = call(v, request("GET", "/api/v1/competitors/101/penalties", "range-key"));
	CHECK(r.response.status == 400);
	CHECK(r.response.body.find("individual_only") != std::string::npos);
	r = call(s, request("GET", "/api/v1/teams/101/legs/1/penalties", "range-key"));
	CHECK(r.response.status == 400);
	CHECK(r.response.body.find("leg_not_applicable") != std::string::npos);
}

TEST_CASE("Penalties: relay leg (V-SYO-16)")
{
	PenaltyData d;
	FakeRange c;
	c.shootings = "--";
	d.records[PenaltyData::keyOf(31, 2)] = c;
	RestService s(penaltyConfig(), app(true), ApiDescriptions(), &d);

	ServiceResult r = call(s, request("PUT", "/api/v1/teams/31/legs/2/penalties/2", "range-key",
		"{\"misses\": 3}"));
	CHECK(r.response.status == 200);
	CHECK(r.response.body == "{\"bib\":31,\"leg\":2,\"name\":\"Liisa\",\"status\":\"-\",\"shootings\":[null,3],"
		"\"total\":3,\"max_misses\":5,\"changed\":true,\"previous_shootings\":[null,null]}");
	CHECK(s.audit().query(0, 10).back().leg == 2);
	r = call(s, request("GET", "/api/v1/teams/31/legs/2/penalties", "range-key"));
	CHECK(r.response.status == 200);
	std::string h = "If-Match: " + *hdr(r.response, "ETag");
	r = call(s, request("PUT", "/api/v1/teams/31/legs/2/penalties", "range-key", "{\"shootings\": [0, 1]}",
		h.c_str()));
	CHECK(r.response.status == 200);
	CHECK(r.response.body.find("\"shootings\":[0,1],\"total\":1") != std::string::npos);
	CHECK(call(s, request("GET", "/api/v1/teams/31/legs/0/penalties", "range-key")).response.status == 404);
}

TEST_CASE("Penalties: penalty events carry the shootings (V-SYO-16)")
{
	PassingsContext ctx;
	ctx.classNames.push_back("M21");
	ctx.year = 2026;
	ctx.month = 6;
	ctx.day = 14;
	ctx.utcOffsetMin = 180;
	Event e;
	clearEvent(e);
	e.type = EVENT_PENALTY;
	e.point = EVENT_POINT_FINISH;
	e.classId = 1;
	e.bib = 101;
	memcpy(e.shootings, "102-", 5);
	e.shooting = 3;
	JsonWriter w;
	w.beginObject();
	writeEventFields(w, e, ctx);
	w.endObject();
	CHECK(w.str().find("\"cleared\":false,\"shootings\":[1,0,2,null],\"shooting\":3,\"misses\":2,"
		"\"penalty_total\":3") != std::string::npos);

	// Several changed: no single shooting.
	e.shooting = 0;
	JsonWriter w2;
	w2.beginObject();
	writeEventFields(w2, e, ctx);
	w2.endObject();
	CHECK(w2.str().find("\"shooting\":null,\"misses\":null,\"penalty_total\":3") != std::string::npos);

	// Other types do not have the fields.
	e.type = EVENT_PASSING;
	JsonWriter w3;
	w3.beginObject();
	writeEventFields(w3, e, ctx);
	w3.endObject();
	CHECK(w3.str().find("shootings") == std::string::npos);
}
