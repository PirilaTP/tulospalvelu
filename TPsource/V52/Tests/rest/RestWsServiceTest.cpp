// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestService.h.

// WebSocket in the service, without sockets: upgrade, hello, subscriptions,
// resume with since, gap, slow client and the limits (V-WS-1..7, V-VER-5).

#include "doctest.h"
#include "RestChanges.h"
#include "RestHash.h"
#include "RestJsonReader.h"
#include "RestService.h"
#include <stdio.h>
#include <string>

using namespace rest;

namespace {

const long long NOW = 1764633600000LL;

class EventData : public DataProvider {
public:
	explicit EventData(size_t capacity = 50) : log(capacity), haveLog(true) {}
	bool ready() { return true; }
	int stage() { return 1; }
	long long dataVersion() { return log.lastSeq(); }
	SourceInfo source() { SourceInfo s; s.lastUpdateMs = NOW; return s; }
	HandlerResult handle(RouteId, const RouteMatch &, const HttpRequest &, RoleSet, JsonWriter &)
	{
		return HandlerResult();
	}
	bool queryEvents(const EventQuery &q, EventQueryResult &out)
	{
		if (!haveLog)
			return false;
		out = log.query(q);
		return true;
	}
	void eventContext(PassingsContext &c)
	{
		c.classNames.clear();
		c.classNames.push_back("H21");
		c.classNames.push_back("D21");
	}
	long long add(int type, int classId, int point, int code, int bib = 7)
	{
		Event e;
		clearEvent(e);
		e.type = type;
		e.classId = classId;
		e.point = point;
		e.controlCode = code;
		e.occurrence = code ? 1 : 0;
		e.bib = bib;
		e.badge = 123456;
		e.timeMs = 600000;
		setEventText(e.name, sizeof(e.name), "Testi Teppo");
		return log.publish(e);
	}
	EventLog log;
	bool haveLog;
};

RestConfig config()
{
	RestConfig c;
	ApiKey safety;
	safety.clientId = "turva";
	safety.sha256Hex = toHex(sha256("safety-key"));
	safety.roles = ROLE_SAFETY;
	c.auth.keys.push_back(safety);
	ApiKey ops;
	ops.clientId = "ops";
	ops.sha256Hex = toHex(sha256("ops-key"));
	ops.roles = ROLE_OPERATIONS;
	c.auth.keys.push_back(ops);
	c.auth.anonymousRoles = ROLE_PUBLIC | ROLE_COMMENTATOR;
	c.websocket.maxClients = 2;
	c.websocket.maxQueue = 20;
	return c;
}

AppInfo app()
{
	AppInfo a;
	a.application = "HkKisaWin";
	a.appVersion = "5.21";
	a.appBuild = "test";
	a.startedAtMs = NOW - 1000;
	return a;
}

HttpRequest upgrade(const std::string &target = "/api/v1/ws", const std::string &extra = "")
{
	HttpRequestParser p((HttpLimits()));
	std::string text = "GET " + target + " HTTP/1.1\r\nHost: tulos\r\nUpgrade: websocket\r\n"
		"Connection: Upgrade\r\nSec-WebSocket-Version: 13\r\n"
		"Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n" + extra + "\r\n";
	REQUIRE(p.feed(text.data(), text.size()) == HTTP_COMPLETE);
	return p.request();
}

std::string field(const std::string &json, const char *name)
{
	JsonDocument d;
	REQUIRE(d.parse(json));
	JsonRef v = d.root().member(name);
	if (!v.exists())
		return "";
	long long n;
	if (v.asInteger(n)) {
		char b[24];
		sprintf(b, "%lld", n);
		return b;
	}
	if (v.isBool())
		return v.asBool() ? "true" : "false";
	if (v.isNull())
		return "null";
	return v.asString();
}

} // namespace

TEST_CASE("ws service: upgrade checks, roles and limits") {
	EventData d;
	RestService s(config(), app(), ApiDescriptions(), &d);
	ServiceResult r = s.handle(upgrade(), "10.0.0.1", NOW, 120);
	REQUIRE(r.webSocket);
	CHECK(r.response.status == 101);
	CHECK(r.wsHead.find("Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=") != std::string::npos);
	CHECK(r.ws.client == "10.0.0.1");
	CHECK(s.wsClients() == 1);
	CHECK(r.log.back().find("GET /api/v1/ws 101") != std::string::npos);

	// key in the query for browsers (V-WS-2), redacted in the log (V-PRX-12)
	r = s.handle(upgrade("/api/v1/ws?key=safety-key"), "10.0.0.1", NOW, 120);
	REQUIRE(r.webSocket);
	CHECK(r.ws.clientId == "turva");
	CHECK((r.ws.roles & ROLE_SAFETY) != 0);
	CHECK(r.log.back().find("safety-key") == std::string::npos);
	CHECK(s.wsClients() == 2);

	// max_clients = 2
	r = s.handle(upgrade(), "10.0.0.1", NOW, 120);
	CHECK_FALSE(r.webSocket);
	CHECK(r.response.status == 503);
	CHECK(r.response.body.find("too_many_clients") != std::string::npos);
	WsSession closed;
	s.wsClosed(closed, "test");
	CHECK(s.wsClients() == 1);

	// not an upgrade, wrong subprotocol, role
	r = s.handle(upgrade("/api/v1/ws", "Sec-WebSocket-Protocol: other\r\n"), "10.0.0.1", NOW, 120);
	CHECK(r.response.status == 403);
	HttpRequestParser p((HttpLimits()));
	std::string plain = "GET /api/v1/ws HTTP/1.1\r\nHost: t\r\n\r\n";
	REQUIRE(p.feed(plain.data(), plain.size()) == HTTP_COMPLETE);
	r = s.handle(p.request(), "10.0.0.1", NOW, 120);
	CHECK(r.response.status == 426);
	RestConfig pub = config();
	pub.auth.anonymousRoles = ROLE_PUBLIC;
	RestService q(pub, app(), ApiDescriptions(), &d);
	CHECK(q.handle(upgrade(), "10.0.0.1", NOW, 120).response.status == 401);
	CHECK(q.handle(upgrade("/api/v1/ws?key=ops-key"), "10.0.0.1", NOW, 120).response.status == 403);
	// switched off
	RestConfig off = config();
	off.websocket.maxClients = 0;
	RestService o(off, app(), ApiDescriptions(), &d);
	CHECK(o.handle(upgrade(), "10.0.0.1", NOW, 120).response.status == 503);
	ServiceResult v = o.handle(upgrade("/api/v1/version"), "10.0.0.1", NOW, 120);
	CHECK(v.response.body.find("\"websocket\":false") != std::string::npos);
	v = s.handle(upgrade("/api/v1/version"), "10.0.0.1", NOW, 120);
	CHECK(v.response.body.find("\"websocket\":true") != std::string::npos);
	// no event log
	d.haveLog = false;
	EventData none;
	none.haveLog = false;
	RestService n(config(), app(), ApiDescriptions(), &none);
	WsSession ns;
	CHECK(n.wsOpen(ns, NOW, 120).size() == 1);
	CHECK(n.wsPoll(ns, NOW, 120).empty());
}

TEST_CASE("ws service: hello, subscribe and new events (V-VER-5, V-WS-3, V-WS-4)") {
	EventData d;
	RestService s(config(), app(), ApiDescriptions(), &d);
	d.add(EVENT_PASSING, 1, 0, 0);   // before the connection: not sent
	ServiceResult r = s.handle(upgrade(), "10.0.0.1", NOW, 120);
	REQUIRE(r.webSocket);
	WsSession &w = r.ws;
	std::vector<std::string> out = s.wsOpen(w, NOW, 120);
	REQUIRE(out.size() == 1);
	CHECK(field(out[0], "type") == "hello");
	CHECK(field(out[0], "protocol") == "tulospalvelu.v1");
	CHECK(field(out[0], "last_seq") == "1");

	d.add(EVENT_PASSING, 1, 0, 0);   // before subscribe: not sent
	CHECK(s.wsPoll(w, NOW, 120).empty());

	out = s.wsText(w, "{\"op\":\"subscribe\",\"classes\":[\"H21\"],\"types\":[\"passing\",\"punch\"],\"id\":\"a\"}",
		NOW, 120);
	REQUIRE(out.size() == 1);
	CHECK(field(out[0], "type") == "subscribed");
	CHECK(field(out[0], "id") == "a");
	CHECK(field(out[0], "last_seq") == "2");
	CHECK(s.wsPoll(w, NOW, 120).empty());

	d.add(EVENT_PUNCH, 1, 2, 150);
	d.add(EVENT_PASSING, 1, 2, 150);
	d.add(EVENT_PASSING, 2, 2, 150);     // other class
	d.add(EVENT_STATUS, 1, 0, 0);        // other type
	out = s.wsPoll(w, NOW, 120);
	REQUIRE(out.size() == 2);
	CHECK(field(out[0], "type") == "punch");     // punch first (V-WS-6a)
	CHECK(field(out[0], "seq") == "3");
	CHECK(field(out[1], "type") == "passing");
	CHECK(field(out[1], "class") == "H21");
	CHECK(field(out[1], "card") == "");           // not for commentators
	CHECK(w.cursor == 6);
	CHECK(s.wsPoll(w, NOW, 120).empty());

	// application ping and invalid messages keep the connection (decision 77)
	out = s.wsText(w, "{\"op\":\"ping\",\"id\":5}", NOW, 120);
	REQUIRE(out.size() == 1);
	CHECK(field(out[0], "type") == "pong");
	CHECK(field(out[0], "id") == "5");
	out = s.wsText(w, "{\"op\":\"subscribe\",\"classes\":[\"X\"]}", NOW, 120);
	REQUIRE(out.size() == 1);
	CHECK(field(out[0], "error") == "class_not_found");
	CHECK(w.closeCode == 0);

	// status/api counts
	ServiceResult st = s.handle(upgrade("/api/v1/status/api", "Authorization: Bearer ops-key\r\n"),
		"10.0.0.1", NOW, 120);
	CHECK(st.response.body.find("\"websocket\":{\"clients\":1,\"max_clients\":2,\"opened\":1,"
		"\"dropped_slow\":0,\"messages\":2}") != std::string::npos);
}

TEST_CASE("ws service: since resumes from the buffer or gives a gap (V-WS-4)") {
	EventData d;
	RestService s(config(), app(), ApiDescriptions(), &d);
	for (int i = 0; i < 10; i++)
		d.add(EVENT_PASSING, 1 + i % 2, 0, 0, 100 + i);
	ServiceResult r = s.handle(upgrade("/api/v1/ws?key=safety-key"), "10.0.0.1", NOW, 120);
	WsSession &w = r.ws;
	s.wsOpen(w, NOW, 120);
	std::vector<std::string> out =
		s.wsText(w, "{\"op\":\"subscribe\",\"classes\":[\"D21\"],\"since\":4}", NOW, 120);
	// subscribed, then seq 6, 8 and 10 (class D21 after seq 4)
	REQUIRE(out.size() == 4);
	CHECK(field(out[0], "type") == "subscribed");
	CHECK(field(out[1], "seq") == "6");
	CHECK(field(out[3], "seq") == "10");
	CHECK(field(out[1], "card") == "123456");   // safety role (V-WS-6)
	CHECK(w.cursor == 10);

	// since older than the buffer (capacity 50): gap
	for (int i = 0; i < 60; i++)
		d.add(EVENT_PASSING, 1, 0, 0);
	ServiceResult r2 = s.handle(upgrade(), "10.0.0.1", NOW, 120);
	WsSession &w2 = r2.ws;
	s.wsOpen(w2, NOW, 120);
	out = s.wsText(w2, "{\"op\":\"subscribe\",\"since\":3}", NOW, 120);
	REQUIRE(out.size() == 2);
	CHECK(field(out[1], "type") == "gap");
	CHECK(field(out[1], "since") == "3");
	CHECK(field(out[1], "last_seq") == "70");
	CHECK(w2.cursor == 70);
	// more than websocket.max_queue (20) buffered: gap as well
	WsSession w3;
	w3.roles = ROLE_COMMENTATOR;
	s.wsOpen(w3, NOW, 120);
	out = s.wsText(w3, "{\"op\":\"subscribe\",\"since\":45}", NOW, 120);
	REQUIRE(out.size() == 2);
	CHECK(field(out[1], "type") == "gap");
}

TEST_CASE("ws service: since ahead of the server gives a gap (review of #116, R3)") {
	EventData d;
	RestService s(config(), app(), ApiDescriptions(), &d);
	for (int i = 0; i < 10; i++)
		d.add(EVENT_PASSING, 1 + i % 2, 0, 0, 100 + i);
	// The client kept seq 250 from before a program restart.
	ServiceResult r = s.handle(upgrade("/api/v1/ws?key=safety-key"), "10.0.0.1", NOW, 120);
	WsSession &w = r.ws;
	s.wsOpen(w, NOW, 120);
	std::vector<std::string> out = s.wsText(w, "{\"op\":\"subscribe\",\"since\":250}", NOW, 120);
	REQUIRE(out.size() == 2);
	CHECK(field(out[0], "type") == "subscribed");
	CHECK(field(out[1], "type") == "gap");
	CHECK(field(out[1], "since") == "250");
	CHECK(field(out[1], "last_seq") == "10");
	CHECK(w.cursor == 10);
	// New events after the gap are sent.
	d.add(EVENT_PASSING, 1, 0, 0, 200);
	out = s.wsPoll(w, NOW, 120);
	REQUIRE(out.size() == 1);
	CHECK(field(out[0], "seq") == "11");

	// since equal to the cursor: nothing to resume, no gap
	ServiceResult r2 = s.handle(upgrade("/api/v1/ws?key=safety-key"), "10.0.0.1", NOW, 120);
	WsSession &w2 = r2.ws;
	s.wsOpen(w2, NOW, 120);
	s.wsPoll(w2, NOW, 120);   // cursor = 11 before the subscribe
	out = s.wsText(w2, "{\"op\":\"subscribe\",\"since\":11}", NOW, 120);
	REQUIRE(out.size() == 1);
	CHECK(field(out[0], "type") == "subscribed");
}

TEST_CASE("ws service: a wrapped buffer gives a gap, a client too far behind is closed (V-WS-7)") {
	EventData d;
	RestService s(config(), app(), ApiDescriptions(), &d);
	WsSession w;
	w.roles = ROLE_COMMENTATOR;
	s.wsOpen(w, NOW, 120);
	s.wsText(w, "{\"op\":\"subscribe\"}", NOW, 120);
	// 40 events fit in one poll (200): all sent
	for (int i = 0; i < 40; i++)
		d.add(EVENT_PASSING, 1, 0, 0);
	std::vector<std::string> out = s.wsPoll(w, NOW, 120);
	CHECK(out.size() == 40);
	CHECK(w.closeCode == 0);
	// the buffer (50) wraps before the client reads again: gap, not a close
	for (int i = 0; i < 60; i++)
		d.add(EVENT_PASSING, 1, 0, 0);
	out = s.wsPoll(w, NOW, 120);
	REQUIRE(out.size() == 1);
	CHECK(field(out[0], "type") == "gap");
	CHECK(w.cursor == d.log.lastSeq());

	// more than one poll and more than max_queue (20) behind: 1008
	EventData big(1000);
	RestService b(config(), app(), ApiDescriptions(), &big);
	WsSession v;
	v.roles = ROLE_COMMENTATOR;
	b.wsOpen(v, NOW, 120);
	b.wsText(v, "{\"op\":\"subscribe\"}", NOW, 120);
	for (int i = 0; i < 300; i++)
		big.add(EVENT_PASSING, 1, 0, 0);
	CHECK(b.wsPoll(v, NOW, 120).empty());
	CHECK(v.closeCode == 1008);
	CHECK(v.closeReason == "client too slow");
}

TEST_CASE("ws service: unsubscribe and resubscribe") {
	EventData d;
	RestService s(config(), app(), ApiDescriptions(), &d);
	WsSession w;
	w.roles = ROLE_COMMENTATOR;
	s.wsOpen(w, NOW, 120);
	s.wsText(w, "{\"op\":\"subscribe\",\"controls\":[\"150\",\"finish\"]}", NOW, 120);
	d.add(EVENT_PASSING, 1, 2, 150);
	d.add(EVENT_PASSING, 1, 0, 0);
	CHECK(s.wsPoll(w, NOW, 120).size() == 2);
	std::vector<std::string> out = s.wsText(w, "{\"op\":\"unsubscribe\",\"controls\":[\"finish\"]}", NOW, 120);
	CHECK(field(out[0], "type") == "unsubscribed");
	d.add(EVENT_PASSING, 1, 0, 0);
	d.add(EVENT_PASSING, 1, 2, 150);
	out = s.wsPoll(w, NOW, 120);
	REQUIRE(out.size() == 1);
	CHECK(field(out[0], "control_code") == "150");
	s.wsText(w, "{\"op\":\"unsubscribe\"}", NOW, 120);
	d.add(EVENT_PASSING, 1, 2, 150);
	CHECK(s.wsPoll(w, NOW, 120).empty());
}

namespace {

// {"op":"subscribe","controls":["first",...,"first+n-1"]}
std::string subscribeControls(int first, int n)
{
	std::string m = "{\"op\":\"subscribe\",\"controls\":[";
	for (int i = 0; i < n; i++) {
		char b[16];
		sprintf(b, "%s\"%d\"", i ? "," : "", first + i);
		m += b;
	}
	return m + "]}";
}

} // namespace

TEST_CASE("ws service: a subscription holds at most 200 controls and classes (review of #116, R5)") {
	EventData d;
	RestService s(config(), app(), ApiDescriptions(), &d);
	WsSession w;
	w.roles = ROLE_COMMENTATOR;
	s.wsOpen(w, NOW, 120);
	std::vector<std::string> out = s.wsText(w, subscribeControls(1, 150), NOW, 120);
	CHECK(field(out[0], "type") == "subscribed");
	out = s.wsText(w, subscribeControls(151, 48), NOW + 2000, 120);
	CHECK(field(out[0], "type") == "subscribed");
	out = s.wsText(w, "{\"op\":\"subscribe\",\"classes\":[\"H21\",\"D21\"]}", NOW + 4000, 120);
	CHECK(field(out[0], "type") == "subscribed");   // 198 + 2 = 200: allowed
	CHECK(w.sub.points.size() + w.sub.classIds.size() == 200);
	// The same control again does not grow it; a new one is refused.
	out = s.wsText(w, subscribeControls(1, 1), NOW + 6000, 120);
	CHECK(field(out[0], "type") == "subscribed");
	out = s.wsText(w, "{\"op\":\"subscribe\",\"controls\":[\"500\"],\"id\":\"x\"}", NOW + 8000, 120);
	REQUIRE(out.size() == 1);
	CHECK(field(out[0], "type") == "error");
	CHECK(field(out[0], "error") == "invalid_parameter");
	CHECK(field(out[0], "id") == "x");
	CHECK(w.sub.points.size() == 198);
	CHECK(w.closeCode == 0);   // the connection stays open
	// After an unsubscribe there is room again.
	s.wsText(w, "{\"op\":\"unsubscribe\",\"controls\":[\"1\"]}", NOW + 10000, 120);
	out = s.wsText(w, "{\"op\":\"subscribe\",\"controls\":[\"500\"]}", NOW + 12000, 120);
	CHECK(field(out[0], "type") == "subscribed");
}

TEST_CASE("ws service: more than 20 client messages a second close the connection (review of #116, R5)") {
	EventData d;
	RestService s(config(), app(), ApiDescriptions(), &d);
	WsSession w;
	w.roles = ROLE_COMMENTATOR;
	s.wsOpen(w, NOW, 120);
	for (int i = 0; i < 20; i++) {
		std::vector<std::string> out = s.wsText(w, "{\"op\":\"ping\"}", NOW + i * 10, 120);
		REQUIRE(out.size() == 1);
		CHECK(field(out[0], "type") == "pong");
	}
	CHECK(w.closeCode == 0);
	CHECK(s.wsText(w, "{\"op\":\"ping\"}", NOW + 500, 120).empty());   // the 21st within a second
	CHECK(w.closeCode == 1008);
	CHECK(w.closeReason == "too many messages");

	// 20 a second for longer is allowed.
	WsSession v;
	v.roles = ROLE_COMMENTATOR;
	s.wsOpen(v, NOW, 120);
	for (int i = 0; i < 100; i++)
		s.wsText(v, "{\"op\":\"ping\"}", NOW + i * 50, 120);
	CHECK(v.closeCode == 0);
}

TEST_CASE("upgrade attempts are rate limited and their request lines budgeted (review of #113, finding 5)") {
	EventData d;
	RestConfig c = config();
	c.auth.anonymousRoles = ROLE_PUBLIC;       // the upgrade needs a key: 401 without one
	c.rateLimitPerMinPerKey = 30;
	c.log.maxRejectLinesPerMin = 4;
	RestService s(c, app(), ApiDescriptions(), &d);
	int unauthorized = 0, limited = 0, lines = 0;
	for (int i = 0; i < 100; i++) {
		ServiceResult r = s.handle(upgrade(), "10.0.0.5", NOW + i, 0);
		if (r.response.status == 401)
			unauthorized++;
		else if (r.response.status == 429)
			limited++;
		lines += (int)r.log.size();
	}
	CHECK(unauthorized == 30);
	CHECK(limited == 70);
	CHECK(lines == 4);          // the other 96 lines are counted, not written
	CHECK(s.wsClients() == 0);
}
