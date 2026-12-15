// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// Phase 5 batch 6: runner of a relay leg (V-SYO-19, -20, -21, -24).
// The body, the encoding and length checks, and the service pipeline with
// a fake adapter that stores the name like Juk/VRest.cpp.

#include "doctest.h"
#include "RestEntry.h"
#include "RestHash.h"
#include "RestJson.h"
#include "RestService.h"

#include <map>
#include <stdio.h>
#include <string>
#include <vector>

using namespace rest;

namespace {

const long long NOW = 1781436725000LL;  // 2026-06-14T14:32:05+03:00

// UTF-8 of the letters used below.
const std::string A_UML = "\xC3\xA4";       // a with diaeresis, cp1252 0xE4
const std::string O_UML = "\xC3\xB6";       // o with diaeresis, cp1252 0xF6
const std::string S_CARON = "\xC5\xA1";     // s with caron, cp1252 0x9A (refused)
const std::string S_CARON_UP = "\xC5\xA0";  // S with caron, cp1252 0x8A
const std::string EURO = "\xE2\x82\xAC";    // cp1252 0x80
const std::string CYR = "\xD0\x96";         // Cyrillic Zhe, not in cp1252

const std::string *hdr(const HttpResponse &r, const char *name)
{
	for (size_t i = 0; i < r.headers.size(); i++)
		if (equalsIgnoreCase(r.headers[i].name, name))
			return &r.headers[i].value;
	return 0;
}

} // namespace

TEST_CASE("Runner: body (V-SYO-19)")
{
	EntryBody b;
	EntryRequest r;
	CHECK(parseRunnerBody("{\"first_name\": \"Matti\", \"last_name\": \"Virtanen\", \"license\": 123456, "
		"\"club\": \"KyS\", \"reason\": \"runner_change\"}", b, r).ok());
	CHECK(r.hasFirstName);
	CHECK(r.hasLastName);
	CHECK(r.hasClub);
	CHECK(r.hasLicense);
	CHECK(r.firstName == "Matti");
	CHECK(r.lastName == "Virtanen");
	CHECK(r.club == "KyS");
	CHECK(r.license == 123456);
	CHECK(b.reason == "runner_change");

	EntryRequest r2;
	CHECK(parseRunnerBody("{\"club\": \"\", \"first_name\": null}", b, r2).ok());
	CHECK(r2.hasClub);
	CHECK(r2.club.empty());
	CHECK_FALSE(r2.hasFirstName);
	CHECK_FALSE(r2.hasLastName);
	CHECK_FALSE(r2.hasLicense);

	const char *bad[] = { "", "[]", "{}", "{\"first_name\": null}", "{\"last_name\": \"\"}",
		"{\"first_name\": 5}", "{\"club\": true}", "{\"license\": -1}", "{\"license\": \"1\"}",
		"{\"license\": 2147483648}", "{\"nimi\": \"x\"}", 0 };
	for (int i = 0; bad[i]; i++) {
		INFO(bad[i]);
		EntryRequest x;
		EntryCheck c = parseRunnerBody(bad[i], b, x);
		CHECK(c.status == 400);
		CHECK(c.error == "invalid_body");
	}
}

TEST_CASE("Runner: encoding and length (V-SYO-20)")
{
	std::string out;
	CHECK(runnerCp1252("M" + A_UML + "kel" + A_UML, out));
	CHECK(out == "M\xE4kel\xE4");
	CHECK(runnerCp1252(S_CARON_UP + "imon " + EURO, out));
	CHECK(out == "\x8Aimon \x80");
	CHECK_FALSE(runnerCp1252("Ko" + S_CARON, out));      // read back as another letter
	CHECK_FALSE(runnerCp1252(CYR, out));
	CHECK_FALSE(runnerCp1252("a\tb", out));
	CHECK_FALSE(runnerCp1252("\xC2\x81", out));           // C1 control

	// cp1252: the stored form, characters counted.
	std::string s;
	CHECK(runnerName("Virtanen", false, "Matti", false, false, 40, s).ok());
	CHECK(s == "Virtanen|Matti");
	CHECK(runnerName("H" + A_UML + "m" + A_UML + "l" + A_UML + "inen", false, "", false, false, 40, s).ok());
	CHECK(s == "H\xE4m\xE4l\xE4inen");
	CHECK(runnerName(std::string(40, 'a'), false, "", false, false, 40, s).ok());
	CHECK(runnerName(std::string(41, 'a'), false, "", false, false, 40, s).error == "too_long");
	CHECK(runnerName(std::string(30, 'a'), false, std::string(9, 'b'), false, false, 40, s).ok());
	CHECK(s.size() == 40);
	EntryCheck c = runnerName(std::string(30, 'a'), false, std::string(10, 'b'), false, false, 40, s);
	CHECK(c.status == 422);
	CHECK(c.error == "too_long");
	// setNimi drops the first name when the last name takes 39 characters.
	CHECK(runnerName(std::string(39, 'a'), false, "b", false, false, 40, s).error == "too_long");
	CHECK(runnerName("A|B", false, "", false, false, 40, s).error == "unsupported_characters");
	CHECK(runnerName("Ivanov", false, CYR, false, false, 40, s).error == "unsupported_characters");
	// A raw part is taken as is.
	CHECK(runnerName("Ko\x9A", true, "Matti", false, false, 40, s).ok());
	CHECK(s == "Ko\x9A|Matti");

	// UTF-8 (kilpparam.chars '8'): bytes counted, room for the terminators.
	CHECK(runnerName("Ivanov", false, CYR, false, true, 40, s).ok());
	CHECK(s == "Ivanov|" + CYR);
	CHECK(runnerName(std::string(39, 'a'), false, "", false, true, 40, s).ok());
	CHECK(runnerName(std::string(40, 'a'), false, "", false, true, 40, s).error == "too_long");
	CHECK(runnerName(std::string(30, 'a'), false, std::string(8, 'b'), false, true, 40, s).ok());
	CHECK(runnerName(std::string(30, 'a'), false, std::string(9, 'b'), false, true, 40, s).error == "too_long");
	CHECK(runnerName(std::string(19, 'a') + O_UML, false, std::string(18, 'b'), false, true, 40, s).error ==
		"too_long");

	CHECK(runnerClub("KyS", 30).ok());
	CHECK(runnerClub("", 30).ok());
	CHECK(runnerClub("Kalevan Rasti | Joukkue", 30).ok());
	CHECK(runnerClub(std::string(31, 'k'), 30).error == "too_long");
	CHECK(runnerClub("a\nb", 30).error == "unsupported_characters");
}

namespace {

struct FakeRunner {
	std::string stored;   // "Last|First" in UTF-8 (the fake stores UTF-8)
	std::string club;
	long long license;
	FakeRunner() : license(0) {}
};

class RunnerData : public DataProvider {
public:
	RunnerData() : calls(0) {}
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
	static std::string etagOf(const FakeRunner &c)
	{
		char b[32];
		sprintf(b, "/%lld", c.license);
		return recordEtag(c.stored + ";" + c.club + b);
	}
	static RunnerInfo info(const FakeRunner &c)
	{
		RunnerInfo i;
		size_t bar = c.stored.find('|');
		i.lastName = c.stored.substr(0, bar);
		i.firstName = bar == std::string::npos ? std::string() : c.stored.substr(bar + 1);
		i.club = c.club;
		i.license = c.license;
		return i;
	}
	EntryOutcome enter(const EntryRequest &r)
	{
		calls++;
		last = r;
		EntryOutcome o;
		std::map<int, FakeRunner>::iterator it = records.find(keyOf(r.bib, r.leg));
		if (it == records.end()) {
			o.check = EntryCheck::fail(404, "team_not_found", "Unknown team.");
			return o;
		}
		FakeRunner &c = it->second;
		o.found = true;
		o.status = "-";
		o.etag = etagOf(c);
		o.runner.before = o.runner.after = info(c);
		o.name = o.runner.before.firstName + " " + o.runner.before.lastName;
		EntryCheck im = checkIfMatch(r.hasIfMatch ? &r.ifMatch : 0, o.etag, false);
		if (!im.ok()) {
			o.check = im;
			return o;
		}
		std::string stored;
		EntryCheck nc = runnerName(r.hasLastName ? r.lastName : o.runner.before.lastName, !r.hasLastName,
			r.hasFirstName ? r.firstName : o.runner.before.firstName, !r.hasFirstName, true, 40, stored);
		if (!nc.ok()) {
			o.check = nc;
			return o;
		}
		FakeRunner n = c;
		n.stored = stored;
		if (r.hasClub)
			n.club = r.club;
		if (r.hasLicense)
			n.license = r.license;
		if (n.stored == c.stored && n.club == c.club && n.license == c.license)
			return o;
		c = n;
		o.etag = etagOf(c);
		o.runner.after = info(c);
		o.name = o.runner.after.firstName + " " + o.runner.after.lastName;
		o.changed = true;
		return o;
	}
	int calls;
	EntryRequest last;
	std::map<int, FakeRunner> records;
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

RestConfig runnerConfig()
{
	RestConfig c;
	c.entry.enabled = true;
	c.entry.allowForce = true;
	c.entry.primary = true;
	c.auth.keys.push_back(key("office", ROLE_ENTRY));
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

TEST_CASE("Runner: PUT /api/v1/teams/{bib}/legs/{leg}/runner (V-SYO-19, -21)")
{
	RunnerData d;
	FakeRunner c;
	c.stored = "Virtanen|Matti";
	c.club = "KyS";
	d.records[RunnerData::keyOf(31, 2)] = c;
	RestService s(runnerConfig(), app(true), ApiDescriptions(), &d);

	ServiceResult r = call(s, request("PUT", "/api/v1/teams/31/legs/2/runner", "office-key",
		"{\"first_name\": \"Liisa\", \"last_name\": \"M" + A_UML + "kel" + A_UML + "\", \"license\": 123456, "
		"\"reason\": \"runner_change\"}"));
	CHECK(r.response.status == 200);
	CHECK(r.response.body == "{\"bib\":31,\"leg\":2,\"name\":\"Liisa M" + A_UML + "kel" + A_UML + "\","
		"\"status\":\"-\",\"first_name\":\"Liisa\",\"last_name\":\"M" + A_UML + "kel" + A_UML + "\","
		"\"club\":\"KyS\",\"license\":123456,\"changed\":true,\"previous\":{\"first_name\":\"Matti\","
		"\"last_name\":\"Virtanen\",\"club\":\"KyS\",\"license\":null}}");
	CHECK(*hdr(r.response, "Cache-Control") == "no-store");
	CHECK(*hdr(r.response, "ETag") == RunnerData::etagOf(d.records[RunnerData::keyOf(31, 2)]));
	CHECK(d.last.op == ENTRY_RUNNER);
	std::vector<AuditEntry> a = s.audit().query(0, 10);
	REQUIRE(a.size() == 1);
	CHECK(a[0].operation == "runner");
	CHECK(a[0].leg == 2);
	CHECK(a[0].oldValue == "Virtanen|Matti;KyS;");
	CHECK(a[0].newValue == "M" + A_UML + "kel" + A_UML + "|Liisa;KyS;123456");
	CHECK(a[0].reason == "runner_change");
	bool logged = false;
	for (size_t i = 0; i < r.log.size(); i++)
		logged = logged || r.log[i].find("entry 10.0.0.5 runner bib=31 leg=2 client=office ") == 0;
	CHECK(logged);

	// Only the club: the name stays; "" clears the club.
	r = call(s, request("PUT", "/api/v1/teams/31/legs/2/runner", "office-key", "{\"club\": \"\"}"));
	CHECK(r.response.status == 200);
	CHECK(r.response.body.find("\"first_name\":\"Liisa\"") != std::string::npos);
	CHECK(r.response.body.find("\"club\":null,\"license\":123456,\"changed\":true") != std::string::npos);
	// The same again: no change.
	r = call(s, request("PUT", "/api/v1/teams/31/legs/2/runner", "office-key", "{\"club\": \"\"}"));
	CHECK(r.response.body.find("\"changed\":false") != std::string::npos);
	// If-Match: optional, checked when given.
	r = call(s, request("PUT", "/api/v1/teams/31/legs/2/runner", "office-key", "{\"license\": 0}",
		"If-Match: \"old\""));
	CHECK(r.response.status == 412);
}

TEST_CASE("Runner: errors (V-SYO-20, -21, -24)")
{
	RunnerData d;
	FakeRunner c;
	c.stored = "Virtanen|Matti";
	d.records[RunnerData::keyOf(31, 1)] = c;
	RestService s(runnerConfig(), app(true), ApiDescriptions(), &d);

	ServiceResult r = call(s, request("PUT", "/api/v1/teams/31/legs/1/runner", "office-key",
		"{\"last_name\": \"" + std::string(45, 'a') + "\"}"));
	CHECK(r.response.status == 422);
	CHECK(r.response.body.find("{\"error\":\"too_long\"") == 0);
	r = call(s, request("PUT", "/api/v1/teams/31/legs/1/runner", "office-key", "{\"first_name\": \"A|B\"}"));
	CHECK(r.response.status == 422);
	CHECK(r.response.body.find("unsupported_characters") != std::string::npos);
	CHECK(d.records[RunnerData::keyOf(31, 1)].stored == "Virtanen|Matti");

	// The club is checked before the adapter.
	int before = d.calls;
	r = call(s, request("PUT", "/api/v1/teams/31/legs/1/runner", "office-key",
		"{\"club\": \"" + std::string(31, 'k') + "\"}"));
	CHECK(r.response.status == 422);
	CHECK(r.response.body.find("too_long") != std::string::npos);
	CHECK(call(s, request("PUT", "/api/v1/teams/31/legs/1/runner", "office-key", "{}")).response.status == 400);
	r = call(s, request("PUT", "/api/v1/teams/31/legs/1/runner", "dnsonly-key", "{\"club\": \"x\"}"));
	CHECK(r.response.status == 403);
	CHECK(r.response.body.find("operation_not_allowed") != std::string::npos);
	CHECK(call(s, request("PUT", "/api/v1/teams/31/legs/1/runner", "ops-key",
		"{\"club\": \"x\"}")).response.status == 403);
	CHECK(call(s, request("PUT", "/api/v1/teams/31/legs/1/runner", 0, "{\"club\": \"x\"}")).response.status == 401);
	CHECK(call(s, request("PUT", "/api/v1/teams/31/legs/x/runner", "office-key",
		"{\"club\": \"x\"}")).response.status == 404);
	CHECK(d.calls == before);
	CHECK(call(s, request("PUT", "/api/v1/teams/99/legs/1/runner", "office-key",
		"{\"club\": \"x\"}")).response.status == 404);

	// Routes: PUT only; no runner in the individual competition (V-SYO-21).
	r = call(s, request("GET", "/api/v1/teams/31/legs/1/runner", "office-key"));
	CHECK(r.response.status == 405);
	CHECK(*hdr(r.response, "Allow") == "PUT");
	RestService h(runnerConfig(), app(false), ApiDescriptions(), &d);
	r = call(h, request("PUT", "/api/v1/teams/31/legs/1/runner", "office-key", "{\"club\": \"x\"}"));
	CHECK(r.response.status == 400);
	CHECK(r.response.body.find("leg_not_applicable") != std::string::npos);
}
