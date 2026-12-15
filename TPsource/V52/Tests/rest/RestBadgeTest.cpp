// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// Phase 5 batch 4: card change (V-SYO-13, -14, -15, -5, -24).
// The body, the decision, and the service pipeline with a fake adapter
// that decides with decideBadge like Hk/HkRest.cpp and Juk/VRest.cpp.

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

const std::string *hdr(const HttpResponse &r, const char *name)
{
	for (size_t i = 0; i < r.headers.size(); i++)
		if (equalsIgnoreCase(r.headers[i].name, name))
			return &r.headers[i].value;
	return 0;
}

BadgeFacts facts(long long current, bool rental = false)
{
	BadgeFacts f;
	f.current = current;
	f.currentRental = rental;
	return f;
}

} // namespace

TEST_CASE("Badge: body (V-SYO-13)")
{
	EntryBody b;
	long long card = 0;
	int slot = -1, rental = 5;
	CHECK(parseBadgeBody("{\"card\": 2045678, \"reason\": \"broken\"}", b, card, slot, rental).ok());
	CHECK(card == 2045678);
	CHECK(slot == 0);
	CHECK(rental == -1);
	CHECK(b.reason == "broken");
	CHECK_FALSE(b.force);
	CHECK(parseBadgeBody("{\"card\": 8001234, \"slot\": 1, \"rental\": true, \"force\": true}", b, card, slot,
		rental).ok());
	CHECK(card == 8001234);
	CHECK(slot == 1);
	CHECK(rental == 1);
	CHECK(b.force);
	CHECK(parseBadgeBody("{\"card\": 2147483647, \"slot\": null, \"rental\": false}", b, card, slot,
		rental).ok());
	CHECK(card == 2147483647LL);
	CHECK(slot == 0);
	CHECK(rental == 0);
	const char *bad[] = { "", "[]", "{}", "{\"card\": null}", "{\"card\": \"2045678\"}", "{\"card\": 0}",
		"{\"card\": -5}", "{\"card\": 2147483648}", "{\"card\": 12.5}", "{\"card\": 1, \"slot\": 2}",
		"{\"card\": 1, \"slot\": \"0\"}", "{\"card\": 1, \"rental\": 1}", "{\"card\": 1, \"bib\": 5}",
		"{\"card\": 1, \"force\": \"yes\"}", 0 };
	for (int i = 0; bad[i]; i++) {
		INFO(bad[i]);
		EntryCheck c = parseBadgeBody(bad[i], b, card, slot, rental);
		CHECK(c.status == 400);
		CHECK(c.error == "invalid_body");
	}
}

TEST_CASE("Badge: decision (V-SYO-14, V-SYO-15)")
{
	// A free card: changed.
	BadgeDecision d = decideBadge(facts(100), 200, -1, false);
	CHECK(d.check.ok());
	CHECK(d.change);
	CHECK_FALSE(d.readoutKept);

	// The same card again: 200 without a change; rental counts only when given.
	d = decideBadge(facts(100), 100, -1, false);
	CHECK(d.check.ok());
	CHECK_FALSE(d.change);
	d = decideBadge(facts(100, true), 100, 1, false);
	CHECK_FALSE(d.change);
	d = decideBadge(facts(100, true), 100, 0, false);
	CHECK(d.change);

	// Second slot without two cards: 422, also with force.
	BadgeFacts f = facts(0);
	f.slotAllowed = false;
	d = decideBadge(f, 200, -1, true);
	CHECK(d.check.status == 422);
	CHECK(d.check.error == "second_card_not_used");
	CHECK_FALSE(d.change);

	// Held by another: 409, also with force (V-SYO-14).
	f = facts(100);
	f.holder = 55;
	d = decideBadge(f, 200, -1, true);
	CHECK(d.check.status == 409);
	CHECK(d.check.error == "card_in_use");
	CHECK(d.check.message.find("competitor 55") != std::string::npos);
	f.holderLeg = 3;
	d = decideBadge(f, 200, -1, false);
	CHECK(d.check.message.find("team 55, leg 3") != std::string::npos);

	// A card has been read: 409; force changes and keeps the read data.
	f = facts(100);
	f.readout = true;
	d = decideBadge(f, 200, -1, false);
	CHECK(d.check.status == 409);
	CHECK(d.check.error == "readout_exists");
	CHECK_FALSE(d.change);
	d = decideBadge(f, 200, -1, true);
	CHECK(d.check.ok());
	CHECK(d.change);
	CHECK(d.readoutKept);
	// ... but the same card again is no change, read or not.
	d = decideBadge(f, 100, -1, false);
	CHECK(d.check.ok());
	CHECK_FALSE(d.change);
}

namespace {

struct FakeRunner {
	long long card[2];
	bool rental[2];
	bool readout;
	FakeRunner() : readout(false) { card[0] = card[1] = 0; rental[0] = rental[1] = false; }
};

// Competitors (leg 0) or relay legs (leg 1..) in memory.
class BadgeData : public DataProvider {
public:
	BadgeData() : calls(0), twoCards(true) {}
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
		char b[64];
		sprintf(b, "%lld/%lld/%d%d", c.card[0], c.card[1], (int)c.rental[0], (int)c.rental[1]);
		return recordEtag(b);
	}
	static std::string text(long long card, bool rental)
	{
		if (!card)
			return std::string();
		char b[32];
		sprintf(b, "%lld%s", card, rental ? " L" : "");
		return b;
	}
	EntryOutcome enter(const EntryRequest &r)
	{
		calls++;
		last = r;
		EntryOutcome o;
		std::map<int, FakeRunner>::iterator it = records.find(keyOf(r.bib, r.leg));
		if (it == records.end()) {
			o.check = EntryCheck::fail(404, r.leg ? "team_not_found" : "competitor_not_found", "Unknown.");
			return o;
		}
		FakeRunner &c = it->second;
		o.found = true;
		o.name = "Liisa";
		o.status = "-";
		o.etag = etagOf(c);
		EntryBadge &b = o.badge;
		b.previousCard = b.card = c.card[r.slot];
		b.previousRental = b.rental = c.rental[r.slot];
		o.oldValue = text(b.card, b.rental);
		o.newValue = o.oldValue;
		EntryCheck im = checkIfMatch(r.hasIfMatch ? &r.ifMatch : 0, o.etag, false);
		if (!im.ok()) {
			o.check = im;
			return o;
		}
		BadgeFacts f;
		f.slotAllowed = r.slot == 0 || twoCards;
		f.current = c.card[r.slot];
		f.currentRental = c.rental[r.slot];
		f.readout = c.readout;
		if (r.card != f.current)
			for (std::map<int, FakeRunner>::iterator j = records.begin(); j != records.end(); ++j)
				if (j != it && (j->second.card[0] == r.card || j->second.card[1] == r.card)) {
					f.holder = j->first / 100;
					f.holderLeg = j->first % 100;
				}
		BadgeDecision d = decideBadge(f, r.card, r.rental, r.force);
		o.check = d.check;
		if (!d.change) {
			b.holder = f.holder;
			b.holderLeg = f.holderLeg;
			return o;
		}
		c.card[r.slot] = r.card;
		if (r.rental >= 0)
			c.rental[r.slot] = r.rental == 1;
		o.etag = etagOf(c);
		b.card = c.card[r.slot];
		b.rental = c.rental[r.slot];
		b.readoutKept = d.readoutKept;
		if (!r.leg) {
			b.stages.push_back(1);
			b.stages.push_back(2);
		}
		o.newValue = text(b.card, b.rental);
		o.changed = true;
		return o;
	}
	int calls;
	bool twoCards;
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

RestConfig badgeConfig()
{
	RestConfig c;
	c.entry.enabled = true;
	c.entry.allowForce = true;
	c.entry.primary = true;
	c.auth.keys.push_back(key("desk", ROLE_ENTRY));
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

} // namespace

TEST_CASE("Badge: PUT /api/v1/competitors/{bib}/badge (V-SYO-13, -5)")
{
	BadgeData d;
	FakeRunner c;
	c.card[0] = 2045678;
	d.records[BadgeData::keyOf(101, 0)] = c;
	RestService s(badgeConfig(), app(false), ApiDescriptions(), &d);

	// Without If-Match: changed (If-Match is optional), audited.
	ServiceResult r = call(s, request("PUT", "/api/v1/competitors/101/badge", "desk-key",
		"{\"card\": 2045679, \"rental\": true, \"reason\": \"broken\"}"));
	CHECK(r.response.status == 200);
	CHECK(r.response.body == "{\"bib\":101,\"name\":\"Liisa\",\"slot\":0,\"card\":2045679,\"rental\":true,"
		"\"previous_card\":2045678,\"changed\":true,\"readout_kept\":false,\"stages\":[1,2]}");
	CHECK(*hdr(r.response, "Cache-Control") == "no-store");
	CHECK(*hdr(r.response, "ETag") == BadgeData::etagOf(d.records[BadgeData::keyOf(101, 0)]));
	CHECK(d.last.op == ENTRY_BADGE);
	CHECK(d.last.card == 2045679);
	CHECK(d.last.slot == 0);
	CHECK(d.last.rental == 1);
	REQUIRE(s.audit().size() == 1);
	std::vector<AuditEntry> a = s.audit().query(0, 10);
	CHECK(a[0].operation == "badge");
	CHECK(a[0].oldValue == "2045678");
	CHECK(a[0].newValue == "2045679 L");
	CHECK(a[0].reason == "broken");
	CHECK(a[0].changed);
	CHECK(a[0].result == "ok");
	bool logged = false;
	for (size_t i = 0; i < r.log.size(); i++)
		logged = logged || r.log[i] == "entry 10.0.0.5 badge bib=101 client=desk 2045678 -> 2045679 L";
	CHECK(logged);

	// Again: 200, no change.
	r = call(s, request("PUT", "/api/v1/competitors/101/badge", "desk-key", "{\"card\": 2045679}"));
	CHECK(r.response.status == 200);
	CHECK(r.response.body.find("\"changed\":false") != std::string::npos);
	CHECK(r.response.body.find("\"previous_card\":2045679") != std::string::npos);
	for (size_t i = 0; i < r.log.size(); i++)
		CHECK(r.log[i].find("entry ") != 0);

	// A stale ETag: 412; the right one: 200.
	r = call(s, request("PUT", "/api/v1/competitors/101/badge", "desk-key", "{\"card\": 7}",
		"If-Match: \"old\""));
	CHECK(r.response.status == 412);
	std::string h = "If-Match: " + BadgeData::etagOf(d.records[BadgeData::keyOf(101, 0)]);
	r = call(s, request("PUT", "/api/v1/competitors/101/badge", "desk-key", "{\"card\": 7, \"slot\": 1}",
		h.c_str()));
	CHECK(r.response.status == 200);
	CHECK(r.response.body.find("\"slot\":1,\"card\":7,\"rental\":false,\"previous_card\":null") !=
		std::string::npos);
}

TEST_CASE("Badge: conflicts and errors (V-SYO-14, -15, -24)")
{
	BadgeData d;
	FakeRunner a, b;
	a.card[0] = 100;
	a.readout = true;
	b.card[0] = 200;
	d.records[BadgeData::keyOf(101, 0)] = a;
	d.records[BadgeData::keyOf(102, 0)] = b;
	RestService s(badgeConfig(), app(false), ApiDescriptions(), &d);

	// The card is held by 102: 409 with the holder, also with force.
	ServiceResult r = call(s, request("PUT", "/api/v1/competitors/101/badge?force=true", "chief-key",
		"{\"card\": 200}"));
	CHECK(r.response.status == 409);
	CHECK(r.response.body == "{\"error\":\"card_in_use\",\"message\":\"The card is in use by competitor 102.\","
		"\"holder\":102}");
	CHECK(d.records[BadgeData::keyOf(101, 0)].card[0] == 100);
	CHECK(d.records[BadgeData::keyOf(102, 0)].card[0] == 200);

	// A read card: 409; force needs the right (403), then passes and keeps the data.
	r = call(s, request("PUT", "/api/v1/competitors/101/badge", "desk-key", "{\"card\": 300}"));
	CHECK(r.response.status == 409);
	CHECK(r.response.body.find("{\"error\":\"readout_exists\",\"message\":") == 0);
	r = call(s, request("PUT", "/api/v1/competitors/101/badge", "desk-key", "{\"card\": 300, \"force\": true}"));
	CHECK(r.response.status == 403);
	CHECK(r.response.body.find("force_not_allowed") != std::string::npos);
	r = call(s, request("PUT", "/api/v1/competitors/101/badge?force=true", "chief-key", "{\"card\": 300}"));
	CHECK(r.response.status == 200);
	CHECK(r.response.body.find("\"readout_kept\":true") != std::string::npos);
	std::vector<AuditEntry> au = s.audit().query(0, 10);
	CHECK(au.back().force);
	CHECK(au.back().result == "ok");

	// Second slot without two cards: 422.
	d.twoCards = false;
	r = call(s, request("PUT", "/api/v1/competitors/102/badge", "desk-key", "{\"card\": 5, \"slot\": 1}"));
	CHECK(r.response.status == 422);
	CHECK(r.response.body.find("second_card_not_used") != std::string::npos);

	// Before the adapter: body 400, unknown bib 404, rights 403/401.
	int before = d.calls;
	CHECK(call(s, request("PUT", "/api/v1/competitors/101/badge", "desk-key", "{\"card\": 0}")).response.status ==
		400);
	CHECK(call(s, request("PUT", "/api/v1/competitors/101/badge?force=1", "desk-key",
		"{\"card\": 1}")).response.status == 400);
	CHECK(call(s, request("PUT", "/api/v1/competitors/x/badge", "desk-key",
		"{\"card\": 1}")).response.status == 404);
	r = call(s, request("PUT", "/api/v1/competitors/101/badge", "dnsonly-key", "{\"card\": 1}"));
	CHECK(r.response.status == 403);
	CHECK(r.response.body.find("operation_not_allowed") != std::string::npos);
	CHECK(call(s, request("PUT", "/api/v1/competitors/101/badge", "ops-key", "{\"card\": 1}")).response.status ==
		403);
	CHECK(call(s, request("PUT", "/api/v1/competitors/101/badge", 0, "{\"card\": 1}")).response.status == 401);
	CHECK(d.calls == before);
	CHECK(call(s, request("PUT", "/api/v1/competitors/999/badge", "desk-key",
		"{\"card\": 1}")).response.status == 404);

	// Routes: only PUT; the team route is relay only, the competitor route
	// individual only.
	r = call(s, request("GET", "/api/v1/competitors/101/badge", "desk-key"));
	CHECK(r.response.status == 405);
	CHECK(*hdr(r.response, "Allow") == "PUT");
	r = call(s, request("PUT", "/api/v1/teams/101/legs/1/badge", "desk-key", "{\"card\": 1}"));
	CHECK(r.response.status == 400);
	CHECK(r.response.body.find("leg_not_applicable") != std::string::npos);
	RestService v(badgeConfig(), app(true), ApiDescriptions(), &d);
	r = call(v, request("PUT", "/api/v1/competitors/101/badge", "desk-key", "{\"card\": 1}"));
	CHECK(r.response.status == 400);
	CHECK(r.response.body.find("individual_only") != std::string::npos);

	// Entry switched off: 403 entry_disabled.
	RestConfig off = badgeConfig();
	off.entry.enabled = false;
	RestService o(off, app(false), ApiDescriptions(), &d);
	r = call(o, request("PUT", "/api/v1/competitors/101/badge", "desk-key", "{\"card\": 1}"));
	CHECK(r.response.status == 403);
	CHECK(r.response.body.find("entry_disabled") != std::string::npos);
}

TEST_CASE("Badge: PUT /api/v1/teams/{bib}/legs/{leg}/badge (V-SYO-13, -14)")
{
	BadgeData d;
	FakeRunner l1, l2;
	l1.card[0] = 100;
	l2.card[0] = 200;
	d.records[BadgeData::keyOf(31, 1)] = l1;
	d.records[BadgeData::keyOf(31, 2)] = l2;
	RestService s(badgeConfig(), app(true), ApiDescriptions(), &d);

	ServiceResult r = call(s, request("PUT", "/api/v1/teams/31/legs/1/badge", "desk-key", "{\"card\": 150}"));
	CHECK(r.response.status == 200);
	CHECK(r.response.body == "{\"bib\":31,\"leg\":1,\"name\":\"Liisa\",\"slot\":0,\"card\":150,\"rental\":false,"
		"\"previous_card\":100,\"changed\":true,\"readout_kept\":false}");
	CHECK(d.last.leg == 1);
	std::vector<AuditEntry> a = s.audit().query(0, 10);
	CHECK(a.back().leg == 1);

	// The card of leg 2 of the same team: 409 with holder and leg.
	r = call(s, request("PUT", "/api/v1/teams/31/legs/1/badge", "desk-key", "{\"card\": 200}"));
	CHECK(r.response.status == 409);
	CHECK(r.response.body == "{\"error\":\"card_in_use\",\"message\":\"The card is in use on team 31, leg 2.\","
		"\"holder\":31,\"holder_leg\":2}");

	// Unknown leg.
	CHECK(call(s, request("PUT", "/api/v1/teams/31/legs/x/badge", "desk-key",
		"{\"card\": 1}")).response.status == 404);
	CHECK(call(s, request("PUT", "/api/v1/teams/31/legs/0/badge", "desk-key",
		"{\"card\": 1}")).response.status == 404);
}
