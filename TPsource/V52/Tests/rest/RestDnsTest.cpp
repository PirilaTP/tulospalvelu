// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// Phase 5 batch 2: the entry pipeline of the service and the DNS
// operations (V-SYO-1, -2, -4, -8..12, -22..25, K27, K29, decision 149).
// The adapter is a fake that keeps its records in memory and decides with
// decideDns like the real adapters (Hk/HkRest.cpp, Juk/VRest.cpp).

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

// "Merkitty ei lahteneeksi (DNS)" with a-umlaut in UTF-8.
const char *MSG_MARKED = "Merkitty ei l\xC3\xA4" "hteneeksi (DNS)";

// Header of a response, or NULL.
const std::string *hdr(const HttpResponse &r, const char *name)
{
	for (size_t i = 0; i < r.headers.size(); i++)
		if (equalsIgnoreCase(r.headers[i].name, name))
			return &r.headers[i].value;
	return 0;
}

DnsFacts facts(char status)
{
	DnsFacts f;
	f.status = status;
	return f;
}

} // namespace

TEST_CASE("DNS: decision from the state (V-SYO-1, -2, -4, -22, -25, K27)")
{
	// Mark: open -> E, already E -> unchanged.
	DnsDecision d = decideDns(ENTRY_SET, facts('-'), false);
	CHECK(d.check.ok());
	CHECK(d.change);
	CHECK(d.newStatus == 'E');
	CHECK(d.message == MSG_MARKED);
	d = decideDns(ENTRY_SET, facts('E'), false);
	CHECK(d.check.ok());
	CHECK_FALSE(d.change);

	// Every sign of a start blocks the mark (V-SYO-25 adds splits, the
	// actual start and the card read to the branch's checks).
	DnsFacts f = facts('-');
	f.finish = true;
	d = decideDns(ENTRY_SET, f, false);
	CHECK(d.check.status == 409);
	CHECK(d.check.error == "state_conflict");
	CHECK(d.message.find("maaliaika") != std::string::npos);
	CHECK_FALSE(d.change);
	f = facts('-');
	f.splits = true;
	CHECK(decideDns(ENTRY_SET, f, false).check.status == 409);
	f = facts('-');
	f.started = true;
	CHECK(decideDns(ENTRY_SET, f, false).check.status == 409);
	f = facts('-');
	f.cardRead = true;
	CHECK(decideDns(ENTRY_SET, f, false).check.status == 409);
	d = decideDns(ENTRY_SET, facts('H'), false);
	CHECK(d.check.status == 409);
	CHECK(d.message.find("\"Hyl.\" (H)") != std::string::npos);

	// force marks anyway.
	d = decideDns(ENTRY_SET, facts('K'), true);
	CHECK(d.check.ok());
	CHECK(d.change);
	CHECK(d.newStatus == 'E');
	CHECK(d.message.find("pakotettu") != std::string::npos);

	// Reopen: E -> '-' always (K27), '-' unchanged, other statuses 409 also
	// with force.
	d = decideDns(ENTRY_CLEAR, facts('E'), false);
	CHECK(d.check.ok());
	CHECK(d.change);
	CHECK(d.newStatus == '-');
	f = facts('E');
	f.finish = true;
	CHECK(decideDns(ENTRY_CLEAR, f, false).change);
	d = decideDns(ENTRY_CLEAR, facts('-'), false);
	CHECK(d.check.ok());
	CHECK_FALSE(d.change);
	CHECK(d.message == "Oli jo avoin");
	CHECK(decideDns(ENTRY_CLEAR, facts('T'), false).check.status == 409);
	CHECK(decideDns(ENTRY_CLEAR, facts('H'), true).check.status == 409);
}

TEST_CASE("DNS: entry body (V-SYO-24)")
{
	EntryBody b;
	CHECK(parseEntryBody("", 0, b).ok());
	CHECK(b.reason.empty());
	CHECK_FALSE(b.force);
	CHECK(parseEntryBody("  \r\n", 0, b).ok());
	CHECK(parseEntryBody("{\"reason\":\"late\",\"force\":true}", 0, b).ok());
	CHECK(b.reason == "late");
	CHECK(b.force);
	CHECK(parseEntryBody("{\"reason\":null}", 0, b).ok());
	CHECK(parseEntryBody("[]", 0, b).error == "invalid_body");
	CHECK(parseEntryBody("{", 0, b).status == 400);
	CHECK(parseEntryBody("{\"force\":1}", 0, b).status == 400);
	CHECK(parseEntryBody("{\"reason\":5}", 0, b).status == 400);
	CHECK(parseEntryBody("{\"other\":1}", 0, b).status == 400);
	static const char *const extra[] = { "other", 0 };
	CHECK(parseEntryBody("{\"other\":1}", extra, b).ok());
	CHECK(parseEntryBody("{\"reason\":\"" + std::string(201, 'x') + "\"}", 0, b).status == 400);
	CHECK(parseEntryBody("{\"reason\":\"" + std::string(200, 'x') + "\"}", 0, b).ok());
}

TEST_CASE("DNS: batch body (V-SYO-11)")
{
	std::vector<DnsBatchItem> items;
	EntryBody b;
	EntryCheck c = parseDnsBatch("{\"entries\":[101,{\"bib\":102}],\"reason\":\"start list\"}", false, 500,
		items, b);
	REQUIRE(c.ok());
	REQUIRE(items.size() == 2);
	CHECK(items[0].bib == 101);
	CHECK(items[1].bib == 102);
	CHECK(items[1].leg == 0);
	CHECK(b.reason == "start list");

	c = parseDnsBatch("{\"entries\":[{\"bib\":12,\"leg\":2}]}", true, 500, items, b);
	REQUIRE(c.ok());
	CHECK(items[0].leg == 2);
	// A relay entry needs a leg, an individual one must not have it.
	CHECK(parseDnsBatch("{\"entries\":[12]}", true, 500, items, b).status == 400);
	CHECK(parseDnsBatch("{\"entries\":[{\"bib\":12,\"leg\":2}]}", false, 500, items, b).error ==
		"leg_not_applicable");

	CHECK(parseDnsBatch("", false, 500, items, b).status == 400);
	CHECK(parseDnsBatch("{\"entries\":[]}", false, 500, items, b).status == 400);
	CHECK(parseDnsBatch("{\"entries\":[0]}", false, 500, items, b).status == 400);
	CHECK(parseDnsBatch("{\"entries\":[1.5]}", false, 500, items, b).status == 400);
	CHECK(parseDnsBatch("{\"entries\":[\"101\"]}", false, 500, items, b).status == 400);
	CHECK(parseDnsBatch("{\"entries\":[101,101]}", false, 500, items, b).status == 400);
	CHECK(parseDnsBatch("{\"entries\":[{\"bib\":1,\"x\":2}]}", false, 500, items, b).status == 400);
	CHECK(parseDnsBatch("{\"entries\":[1,2,3]}", false, 2, items, b).error == "too_many_entries");
	CHECK(parseDnsBatch("{\"bibs\":[1]}", false, 500, items, b).status == 400);
}

namespace {

// Records in memory, decided with decideDns as the adapters do.
class DnsData : public DataProvider {
public:
	DnsData() : linked(false), calls(0) {}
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
		if (linked) {
			LinkSample l;
			l.index = 1;
			l.type = "udp";
			l.open = true;
			l.sends = true;
			l.receives = true;
			l.heardAgoMs = 500;
			out.push_back(l);
		}
		ctx.ownStage = 1;
		ctx.ownRecords = 10;
		return true;
	}
	EntryOutcome enter(const EntryRequest &r)
	{
		calls++;
		last = r;
		EntryOutcome o;
		std::map<int, DnsFacts>::iterator it = records.find(r.bib);
		if (it == records.end()) {
			o.check = EntryCheck::fail(404, "competitor_not_found", "Unknown competitor.");
			return o;
		}
		o.found = true;
		o.name = "Liisa L\xC3\xA4htij\xC3\xA4";
		o.status = std::string(1, it->second.status);
		o.oldValue = o.status;
		o.etag = recordEtag(o.status);
		EntryCheck im = checkIfMatch(r.hasIfMatch ? &r.ifMatch : 0, o.etag, false);
		if (!im.ok()) {
			o.check = im;
			return o;
		}
		DnsDecision d = decideDns(r.action, it->second, r.force);
		o.check = d.check;
		o.message = d.message;
		if (d.change) {
			it->second.status = d.newStatus;
			o.status = std::string(1, d.newStatus);
			o.changed = true;
			o.etag = recordEtag(o.status);
		}
		o.newValue = o.status;
		return o;
	}
	bool linked;
	int calls;
	EntryRequest last;
	std::map<int, DnsFacts> records;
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

RestConfig dnsConfig()
{
	RestConfig c;
	c.entry.enabled = true;
	c.entry.allowForce = true;
	c.auth.keys.push_back(key("start", ROLE_ENTRY));
	c.auth.keys.push_back(key("ops", ROLE_OPERATIONS));
	ApiKey chief = key("chief", ROLE_ENTRY);
	chief.entryForce = true;
	c.auth.keys.push_back(chief);
	ApiKey shoot = key("shoot", ROLE_ENTRY);
	shoot.entryOps.push_back("penalties");
	c.auth.keys.push_back(shoot);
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

TEST_CASE("DNS: POST /api/v1/competitors/{bib}/dns answers in the DNS app's contract (V-SYO-22, K29)")
{
	DnsData d;
	d.linked = true;
	d.records[101] = facts('-');
	DnsFacts done = facts('-');
	done.finish = true;
	d.records[102] = done;
	RestService s(dnsConfig(), app(false), ApiDescriptions(), &d);

	ServiceResult r = call(s, request("POST", "/api/v1/competitors/101/dns", "start-key"));
	CHECK(r.response.status == 200);
	CHECK(r.response.body == std::string("{\"kilpno\":101,\"bib\":101,\"name\":\"Liisa L\xC3\xA4htij\xC3\xA4\","
		"\"status\":\"E\",\"changed\":true,\"message\":\"") + MSG_MARKED + "\"}");
	CHECK(*hdr(r.response, "Cache-Control") == "no-store");
	CHECK(*hdr(r.response, "ETag") == recordEtag("E"));
	CHECK(d.last.action == ENTRY_SET);
	CHECK(d.last.op == ENTRY_DNS);

	// Repeated: 200 and changed false.
	r = call(s, request("POST", "/api/v1/competitors/101/dns", "start-key"));
	CHECK(r.response.status == 200);
	CHECK(r.response.body.find("\"changed\":false") != std::string::npos);

	// A result blocks it: 409 with the same body and the error (decision 149).
	r = call(s, request("POST", "/api/v1/competitors/102/dns", "start-key"));
	CHECK(r.response.status == 409);
	CHECK(r.response.body.find("\"kilpno\":102,") == 1);
	CHECK(r.response.body.find("\"status\":\"-\",\"changed\":false,\"message\":\"Ei voitu") !=
		std::string::npos);
	CHECK(r.response.body.find("\"error\":\"state_conflict\"}") != std::string::npos);

	// Unknown bib from the adapter, invalid bib from the path.
	r = call(s, request("POST", "/api/v1/competitors/999/dns", "start-key"));
	CHECK(r.response.status == 404);
	CHECK(r.response.body.find("\"error\":\"competitor_not_found\"") != std::string::npos);
	int before = d.calls;
	CHECK(call(s, request("POST", "/api/v1/competitors/x1/dns", "start-key")).response.status == 404);
	CHECK(d.calls == before);

	// Reopen: DELETE .../dns and POST .../open (V-SYO-2).
	r = call(s, request("DELETE", "/api/v1/competitors/101/dns", "start-key"));
	CHECK(r.response.status == 200);
	CHECK(r.response.body.find("\"status\":\"-\",\"changed\":true,\"message\":\"Palautettu avoimeksi\"") !=
		std::string::npos);
	CHECK(d.last.action == ENTRY_CLEAR);
	r = call(s, request("POST", "/api/v1/competitors/101/open", "start-key"));
	CHECK(r.response.status == 200);
	CHECK(r.response.body.find("\"changed\":false,\"message\":\"Oli jo avoin\"") != std::string::npos);

	// The audit log has every request (V-SYO-8).
	std::vector<AuditEntry> a = s.audit().query(0, 100);
	REQUIRE(a.size() == 7);
	CHECK(a[0].operation == "dns");
	CHECK(a[0].clientId == "start");
	CHECK(a[0].client == "10.0.0.5");
	CHECK(a[0].bib == 101);
	CHECK(a[0].oldValue == "-");
	CHECK(a[0].newValue == "E");
	CHECK(a[0].changed);
	CHECK(a[0].status == 200);
	CHECK(a[0].result == "ok");
	CHECK(a[2].result == "state_conflict");
	CHECK(a[2].status == 409);
	CHECK(a[4].result == "competitor_not_found");
	CHECK(a[5].operation == "open");
	CHECK(a[5].method == "DELETE");
	CHECK(a[5].path == "/api/v1/competitors/101/dns");
}

TEST_CASE("DNS: rights, data and link are checked before the record (V-SYO-7, -10, -12)")
{
	DnsData d;
	d.linked = true;
	d.records[101] = facts('-');

	// entry.enabled off (decision 152).
	RestConfig off = dnsConfig();
	off.entry.enabled = false;
	RestService s0(off, app(false), ApiDescriptions(), &d);
	ServiceResult r = call(s0, request("POST", "/api/v1/competitors/101/dns", "start-key"));
	CHECK(r.response.status == 403);
	CHECK(r.response.body.find("\"error\":\"entry_disabled\"") != std::string::npos);
	CHECK(d.calls == 0);
	CHECK(s0.audit().lastSeq() == 1);

	RestService s(dnsConfig(), app(false), ApiDescriptions(), &d);
	// No entry role: the route's role check answers.
	r = call(s, request("POST", "/api/v1/competitors/101/dns", "ops-key"));
	CHECK(r.response.status == 403);
	CHECK(r.response.body.find("\"error\":\"forbidden\"") != std::string::npos);
	CHECK(call(s, request("POST", "/api/v1/competitors/101/dns", 0)).response.status == 401);
	// The key allows only penalties.
	r = call(s, request("POST", "/api/v1/competitors/101/dns", "shoot-key"));
	CHECK(r.response.status == 403);
	CHECK(r.response.body.find("\"error\":\"operation_not_allowed\"") != std::string::npos);
	// force needs the key's right, in the query or in the body.
	r = call(s, request("POST", "/api/v1/competitors/101/dns?force=true", "start-key"));
	CHECK(r.response.status == 403);
	CHECK(r.response.body.find("\"error\":\"force_not_allowed\"") != std::string::npos);
	CHECK(call(s, request("POST", "/api/v1/competitors/101/dns", "start-key", "{\"force\":true}"))
		.response.status == 403);
	CHECK(call(s, request("POST", "/api/v1/competitors/101/dns?force=yes", "start-key")).response.status == 400);
	CHECK(call(s, request("POST", "/api/v1/competitors/101/dns", "start-key", "{\"x\":1}")).response.status == 400);
	CHECK(d.calls == 0);

	// No link to the main computer (V-SYO-7).
	d.linked = false;
	r = call(s, request("POST", "/api/v1/competitors/101/dns", "start-key"));
	CHECK(r.response.status == 503);
	CHECK(r.response.body.find("\"error\":\"stale_replica\"") != std::string::npos);
	CHECK(hdr(r.response, "Retry-After") != 0);
	CHECK(d.calls == 0);

	// With force and the right, a decided status is overridden.
	d.linked = true;
	d.records[103] = facts('K');
	r = call(s, request("POST", "/api/v1/competitors/103/dns", "chief-key",
		"{\"force\":true,\"reason\":\"official\"}"));
	CHECK(r.response.status == 200);
	CHECK(d.last.force);
	std::vector<AuditEntry> a = s.audit().query(0, 1);
	REQUIRE(a.size() == 1);
	CHECK(a[0].force);
	CHECK(a[0].reason == "official");
	CHECK(a[0].clientId == "chief");
}

TEST_CASE("DNS: If-Match is checked when given (V-SYO-5)")
{
	DnsData d;
	d.linked = true;
	d.records[101] = facts('-');
	RestService s(dnsConfig(), app(false), ApiDescriptions(), &d);
	std::string wrong = "If-Match: " + recordEtag("E");
	ServiceResult r = call(s, request("POST", "/api/v1/competitors/101/dns", "start-key", "", wrong.c_str()));
	CHECK(r.response.status == 412);
	CHECK(r.response.body.find("\"error\":\"precondition_failed\"") != std::string::npos);
	std::string right = "If-Match: " + recordEtag("-");
	CHECK(call(s, request("POST", "/api/v1/competitors/101/dns", "start-key", "", right.c_str()))
		.response.status == 200);
}

TEST_CASE("DNS: routes by domain and method (V-API-11)")
{
	DnsData d;
	d.linked = true;
	d.records[12] = facts('-');
	RestService s(dnsConfig(), app(false), ApiDescriptions(), &d);
	ServiceResult r = call(s, request("POST", "/api/v1/teams/12/legs/2/dns", "start-key"));
	CHECK(r.response.status == 400);
	CHECK(r.response.body.find("leg_not_applicable") != std::string::npos);
	r = call(s, request("GET", "/api/v1/competitors/12/dns", "start-key"));
	CHECK(r.response.status == 405);
	CHECK(*hdr(r.response, "Allow") == "POST, DELETE");
	CHECK(call(s, request("PUT", "/api/v1/competitors/12/open", "start-key")).response.status == 405);

	RestService v(dnsConfig(), app(true), ApiDescriptions(), &d);
	CHECK(call(v, request("POST", "/api/v1/competitors/12/dns", "start-key")).response.status == 400);
	r = call(v, request("POST", "/api/v1/teams/12/legs/2/dns", "start-key"));
	CHECK(r.response.status == 200);
	CHECK(r.response.body.find("{\"kilpno\":12,\"bib\":12,\"leg\":2,") == 0);
	CHECK(d.last.leg == 2);
	CHECK(call(v, request("POST", "/api/v1/teams/12/legs/x/dns", "start-key")).response.status == 404);
	r = call(v, request("POST", "/api/v1/teams/12/legs/2/open", "start-key"));
	CHECK(r.response.status == 200);
	CHECK(d.last.action == ENTRY_CLEAR);
	CHECK(call(v, request("DELETE", "/api/v1/teams/12/legs/2/dns", "start-key")).response.status == 200);
	std::vector<AuditEntry> a = v.audit().query(0, 10);
	REQUIRE(a.size() == 4);
	CHECK(a[0].leg == 2);
	CHECK(a[1].result == "leg_not_found");
}

TEST_CASE("DNS: POST /api/v1/dns marks a list (V-SYO-11)")
{
	DnsData d;
	d.linked = true;
	d.records[101] = facts('-');
	d.records[102] = facts('E');
	DnsFacts done = facts('-');
	done.splits = true;
	d.records[103] = done;
	RestService s(dnsConfig(), app(false), ApiDescriptions(), &d);
	ServiceResult r = call(s, request("POST", "/api/v1/dns", "start-key",
		"{\"entries\":[101,102,103,104],\"reason\":\"start list\"}"));
	CHECK(r.response.status == 200);
	const std::string &b = r.response.body;
	CHECK(b.find("\"total\":4,\"results\":[{\"bib\":101,\"http_status\":200,\"changed\":true,") != std::string::npos);
	CHECK(b.find("{\"bib\":102,\"http_status\":200,\"changed\":false,") != std::string::npos);
	CHECK(b.find("{\"bib\":103,\"http_status\":409,\"changed\":false,") != std::string::npos);
	CHECK(b.find("{\"bib\":104,\"http_status\":404,\"changed\":false,\"name\":null,\"status\":null,"
		"\"error\":\"competitor_not_found\"") != std::string::npos);
	CHECK(b.find("],\"changed\":1,\"failed\":2}") != std::string::npos);
	std::vector<AuditEntry> a = s.audit().query(0, 10);
	REQUIRE(a.size() == 4);
	CHECK(a[0].reason == "start list");
	CHECK(a[3].bib == 104);

	CHECK(call(s, request("POST", "/api/v1/dns", "start-key", "{\"entries\":[]}")).response.status == 400);
	CHECK(call(s, request("POST", "/api/v1/dns", "shoot-key", "{\"entries\":[101]}")).response.status == 403);
	d.linked = false;
	CHECK(call(s, request("POST", "/api/v1/dns", "start-key", "{\"entries\":[101]}")).response.status == 503);
}

TEST_CASE("DNS: CORS preflight allows the entry methods (V-SEC-3)")
{
	DnsData d;
	RestConfig c = dnsConfig();
	c.server.corsOrigins.push_back("https://dns.example");
	RestService s(c, app(false), ApiDescriptions(), &d);
	ServiceResult r = call(s, request("OPTIONS", "/api/v1/competitors/101/dns", 0, "",
		"Origin: https://dns.example"));
	CHECK(r.response.status == 204);
	CHECK(*hdr(r.response, "Access-Control-Allow-Methods") == "GET, HEAD, POST, PUT, DELETE");
	CHECK(hdr(r.response, "Access-Control-Allow-Headers")->find("If-Match") != std::string::npos);
}
