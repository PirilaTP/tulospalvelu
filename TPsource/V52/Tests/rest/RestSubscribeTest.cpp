// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestSubscribe.h.

// WebSocket messages: subscriptions and server messages (V-WS-3, V-WS-4,
// V-VER-5).

#include "doctest.h"
#include "RestJsonReader.h"
#include "RestService.h"
#include "RestSubscribe.h"
#include <string>

using namespace rest;

namespace {

std::vector<std::string> names()
{
	std::vector<std::string> n;
	n.push_back("H21");
	n.push_back("D21");
	n.push_back("H35");
	return n;
}

Event ev(int type, int classId, int point, int code, int occurrence = 0)
{
	Event e;
	clearEvent(e);
	e.type = type;
	e.classId = classId;
	e.point = point;
	e.controlCode = code;
	e.occurrence = (char)occurrence;
	e.bib = 7;
	return e;
}

WsClientMessage parse(const std::string &text)
{
	WsClientMessage m;
	std::string code, msg;
	INFO(text);
	REQUIRE(parseWsClientMessage(text, names(), m, code, msg));
	return m;
}

std::string parseError(const std::string &text)
{
	WsClientMessage m;
	std::string code, msg;
	CHECK_FALSE(parseWsClientMessage(text, names(), m, code, msg));
	CHECK_FALSE(msg.empty());
	return code;
}

} // namespace

TEST_CASE("Subscribe: point ids (V-API-4)")
{
	WsPoint p;
	CHECK(parseWsPoint("start", p));
	CHECK(p.point == EVENT_POINT_START);
	CHECK(parseWsPoint("finish", p));
	CHECK(p.point == EVENT_POINT_FINISH);
	CHECK(parseWsPoint("150", p));
	CHECK(p.code == 150);
	CHECK(p.occurrence == 1);
	CHECK(parseWsPoint("151.2", p));
	CHECK(p.code == 151);
	CHECK(p.occurrence == 2);
	const char *bad[] = { "", "0", "151.", "151.1", "151.x", ".2", "12345", "-5", "va3", "all", "FINISH" };
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
		INFO(bad[i]);
		CHECK_FALSE(parseWsPoint(bad[i], p));
	}
}

TEST_CASE("Subscribe: the example of V-WS-3")
{
	WsClientMessage m = parse("{\"op\":\"subscribe\",\"controls\":[\"150\",\"151.2\",\"finish\"],"
		"\"classes\":[\"H21\"],\"types\":[\"passing\",\"correction\"],\"since\":12345}");
	CHECK(m.op == WS_CLIENT_SUBSCRIBE);
	REQUIRE(m.points.size() == 3);
	CHECK(m.pointIds[1] == "151.2");
	REQUIRE(m.classIds.size() == 1);
	CHECK(m.classIds[0] == 1);
	CHECK(m.typeMask == ((1u << EVENT_PASSING) | (1u << EVENT_CORRECTION)));
	CHECK(m.hasSince);
	CHECK(m.since == 12345);
	// numbers are accepted for codes and class ids (V-API-8), id is echoed
	m = parse("{\"op\":\"subscribe\",\"controls\":[150],\"classes\":[2],\"id\":9}");
	CHECK(m.points[0].code == 150);
	CHECK(m.classIds[0] == 2);
	CHECK(m.id == "9");
	CHECK(parse("{\"op\":\"ping\",\"id\":\"a\"}").op == WS_CLIENT_PING);
}

TEST_CASE("Subscribe: invalid messages keep the connection")
{
	CHECK(parseError("not json") == "invalid_message");
	CHECK(parseError("[1]") == "invalid_message");
	CHECK(parseError("{\"op\":\"listen\"}") == "unknown_op");
	CHECK(parseError("{\"controls\":[\"150\"]}") == "unknown_op");
	CHECK(parseError("{\"op\":\"subscribe\",\"controls\":\"150\"}") == "invalid_parameter");
	CHECK(parseError("{\"op\":\"subscribe\",\"controls\":[\"x\"]}") == "control_not_found");
	CHECK(parseError("{\"op\":\"subscribe\",\"classes\":[\"H99\"]}") == "class_not_found");
	CHECK(parseError("{\"op\":\"subscribe\",\"types\":[\"new_leader_x\"]}") == "invalid_parameter");
	CHECK(parseError("{\"op\":\"subscribe\",\"since\":-1}") == "invalid_parameter");
	CHECK(parseError("{\"op\":\"subscribe\",\"since\":\"5\"}") == "invalid_parameter");
	CHECK(parseError("{\"op\":\"unsubscribe\",\"since\":5}") == "invalid_parameter");
	CHECK(parseError("{\"op\":\"subscribe\",\"extra\":1}") == "invalid_parameter");
	CHECK(parseError("{\"op\":\"subscribe\",\"id\":[1]}") == "invalid_parameter");
}

TEST_CASE("Subscribe: filter and state")
{
	WsSubscription s;
	CHECK_FALSE(wsMatches(s, ev(EVENT_PASSING, 1, 0, 0)));   // nothing before subscribe
	applyWsMessage(s, parse("{\"op\":\"subscribe\"}"));
	CHECK(wsMatches(s, ev(EVENT_PASSING, 1, 0, 0)));         // everything
	CHECK(wsMatches(s, ev(EVENT_STATUS, 3, 0, 0)));

	s = WsSubscription();
	applyWsMessage(s, parse("{\"op\":\"subscribe\",\"controls\":[\"150\",\"151.2\",\"finish\"],"
		"\"classes\":[\"H21\"],\"types\":[\"passing\"]}"));
	CHECK(wsMatches(s, ev(EVENT_PASSING, 1, 0, 0)));         // finish
	CHECK(wsMatches(s, ev(EVENT_PASSING, 1, 2, 150, 1)));
	CHECK_FALSE(wsMatches(s, ev(EVENT_PASSING, 1, 4, 150, 2)));   // second pass of 150
	CHECK(wsMatches(s, ev(EVENT_PASSING, 1, 2, 150, 0)));    // unknown pass: any
	CHECK(wsMatches(s, ev(EVENT_PASSING, 1, 5, 151, 2)));
	CHECK_FALSE(wsMatches(s, ev(EVENT_PASSING, 1, 3, 151, 1)));
	CHECK_FALSE(wsMatches(s, ev(EVENT_PASSING, 1, 3, 152, 1)));
	CHECK_FALSE(wsMatches(s, ev(EVENT_PASSING, 1, -1, 0)));  // start
	CHECK_FALSE(wsMatches(s, ev(EVENT_PASSING, 2, 0, 0)));   // other class
	CHECK_FALSE(wsMatches(s, ev(EVENT_CORRECTION, 1, 0, 0)));

	// subscribe adds, duplicates are kept once
	applyWsMessage(s, parse("{\"op\":\"subscribe\",\"classes\":[\"D21\",\"H21\"],\"types\":[\"correction\"]}"));
	CHECK(s.classIds.size() == 2);
	CHECK(wsMatches(s, ev(EVENT_CORRECTION, 2, 0, 0)));
	// unsubscribe removes
	applyWsMessage(s, parse("{\"op\":\"unsubscribe\",\"controls\":[\"finish\"],\"classes\":[\"H21\"]}"));
	CHECK(s.points.size() == 2);
	CHECK(s.pointIds[0] == "150");
	CHECK_FALSE(wsMatches(s, ev(EVENT_PASSING, 2, 0, 0)));
	CHECK(wsMatches(s, ev(EVENT_PASSING, 2, 2, 150, 1)));
	CHECK_FALSE(wsMatches(s, ev(EVENT_PASSING, 1, 2, 150, 1)));
	// unsubscribe without lists ends the subscription
	applyWsMessage(s, parse("{\"op\":\"unsubscribe\"}"));
	CHECK_FALSE(s.active);
	CHECK_FALSE(wsMatches(s, ev(EVENT_PASSING, 2, 2, 150, 1)));
}

TEST_CASE("Subscribe: resume query")
{
	WsSubscription s;
	applyWsMessage(s, parse("{\"op\":\"subscribe\",\"controls\":[\"150\"],\"classes\":[\"D21\"],"
		"\"types\":[\"passing\"]}"));
	EventQuery q = wsResumeQuery(s, 40, 100);
	CHECK(q.since == 40);
	CHECK(q.limit == 100);
	CHECK_FALSE(q.newestFirst);
	CHECK(q.controlCode == EVENT_CONTROL_ALL);
	REQUIRE(q.classIds.size() == 1);
	CHECK(q.classIds[0] == 2);
	CHECK(q.typeMask == (1u << EVENT_PASSING));
}

TEST_CASE("Subscribe: server messages are valid JSON")
{
	AppInfo app;
	app.application = "HkKisaWin";
	app.appVersion = "5.21";
	app.appBuild = "5.22.003/2026-08-31";
	JsonDocument d;
	REQUIRE(d.parse(wsHelloMessage(app, 1, 42, 1764633600000LL, 120)));
	CHECK(d.root().member("type").asString() == "hello");
	CHECK(d.root().member("protocol").asString() == REST_WS_PROTOCOL);
	CHECK(d.root().member("api_version").asString() == REST_API_VERSION);
	CHECK(d.root().member("domain").asString() == "individual");
	long long n = 0;
	CHECK(d.root().member("last_seq").asInteger(n));
	CHECK(n == 42);
	CHECK(d.root().member("server_time").asString() == "2025-12-02T02:00:00+02:00");

	WsSubscription s;
	WsClientMessage m = parse("{\"op\":\"subscribe\",\"controls\":[\"151.2\"],\"classes\":[\"D21\"],"
		"\"types\":[\"passing\"],\"id\":\"x1\"}");
	applyWsMessage(s, m);
	REQUIRE(d.parse(wsSubscribedMessage(s, m, names(), 50)));
	CHECK(d.root().member("type").asString() == "subscribed");
	CHECK(d.root().member("id").asString() == "x1");
	CHECK(d.root().member("controls").at(0).asString() == "151.2");
	CHECK(d.root().member("classes").at(0).asString() == "D21");
	CHECK(d.root().member("types").at(0).asString() == "passing");
	CHECK(d.root().member("active").asBool());

	PassingsContext c;
	c.classNames = names();
	Event e = ev(EVENT_PASSING, 1, 2, 150, 1);
	e.seq = 51;
	e.timeMs = 754000;
	setEventText(e.name, sizeof(e.name), "Virtanen Matti");
	REQUIRE(d.parse(wsEventMessage(e, c)));
	CHECK(d.root().member("type").asString() == "passing");
	CHECK(d.root().member("seq").asInteger(n));
	CHECK(n == 51);
	CHECK(d.root().member("class").asString() == "H21");
	CHECK(d.root().member("control_code").asInteger(n));
	CHECK(n == 150);
	CHECK(d.root().member("time").asString() == "12:34");

	REQUIRE(d.parse(wsGapMessage(10, 30, 99)));
	CHECK(d.root().member("type").asString() == "gap");
	REQUIRE(d.parse(wsPongMessage("", 0, 0)));
	CHECK(d.root().member("id").isNull());
	REQUIRE(d.parse(wsErrorMessage("class_not_found", "Unknown class: \"X\"", "7")));
	CHECK(d.root().member("error").asString() == "class_not_found");
	CHECK(d.root().member("message").asString() == "Unknown class: \"X\"");
}

TEST_CASE("Derived CIS events: new_leader, top_n and vip_passing (V-PST-6)")
{
	WsSubscription s;
	WsClientMessage m = parse("{\"op\":\"subscribe\",\"controls\":[\"150\"],"
		"\"types\":[\"new_leader\",\"top_n\"],\"top_n\":5}");
	CHECK(m.typeMask == 0);
	CHECK(m.derivedMask == ((1u << WS_DERIVED_NEW_LEADER) | (1u << WS_DERIVED_TOP_N)));
	CHECK(m.topN == 5);
	applyWsMessage(s, m);
	CHECK(s.topN == 5);
	// Only derived events were asked for: the passing itself is not sent,
	// but the buffer query still reads passings.
	EventQuery q = wsResumeQuery(s, 0, 10);
	CHECK(q.typeMask == (1u << EVENT_PASSING));

	PassingsContext c;
	c.classNames = names();
	Event e = ev(EVENT_PASSING, 1, 2, 150, 1);
	e.seq = 60;
	e.rank = 1;
	std::vector<std::string> out;
	CHECK_FALSE(wsMatches(s, e));
	wsMessagesFor(s, e, c, out);
	REQUIRE(out.size() == 2);
	JsonDocument d;
	REQUIRE(d.parse(out[0]));
	CHECK(d.root().member("type").asString() == "new_leader");
	CHECK(d.root().member("derived_from").asString() == "passing");
	long long n = 0;
	CHECK(d.root().member("seq").asInteger(n));
	CHECK(n == 60);
	REQUIRE(d.parse(out[1]));
	CHECK(d.root().member("type").asString() == "top_n");
	CHECK(d.root().member("top_n").asInteger(n));
	CHECK(n == 5);

	// Rank 5 is in the top 5 but not a new leader; rank 6 gives nothing.
	out.clear();
	e.rank = 5;
	wsMessagesFor(s, e, c, out);
	CHECK(out.size() == 1);
	out.clear();
	e.rank = 6;
	wsMessagesFor(s, e, c, out);
	CHECK(out.empty());
	// The point filter applies: another control gives nothing.
	out.clear();
	Event o = ev(EVENT_PASSING, 1, 3, 151, 1);
	o.rank = 1;
	wsMessagesFor(s, o, c, out);
	CHECK(out.empty());
	// Only passings give derived events.
	out.clear();
	Event k = ev(EVENT_CORRECTION, 1, 2, 150, 1);
	k.rank = 1;
	wsMessagesFor(s, k, c, out);
	CHECK(out.empty());

	// vip_passing together with the passing itself; default N 3.
	WsSubscription v;
	applyWsMessage(v, parse("{\"op\":\"subscribe\",\"types\":[\"passing\",\"vip_passing\"]}"));
	CHECK(v.topN == WS_TOP_N_DEFAULT);
	Event p = ev(EVENT_PASSING, 2, EVENT_POINT_FINISH, 0);
	p.rank = 9;
	p.vip = 2;
	out.clear();
	wsMessagesFor(v, p, c, out);
	REQUIRE(out.size() == 2);
	REQUIRE(d.parse(out[0]));
	CHECK(d.root().member("type").asString() == "passing");
	REQUIRE(d.parse(out[1]));
	CHECK(d.root().member("type").asString() == "vip_passing");
	CHECK(d.root().member("vip").asInteger(n));
	CHECK(n == 2);
	p.vip = 0;
	out.clear();
	wsMessagesFor(v, p, c, out);
	CHECK(out.size() == 1);

	// The acknowledgement lists the derived types and N.
	REQUIRE(d.parse(wsSubscribedMessage(s, m, names(), 60)));
	CHECK(d.root().member("types").size() == 2);
	CHECK(d.root().member("types").at(0).asString() == "new_leader");
	CHECK(d.root().member("top_n").asInteger(n));
	CHECK(n == 5);

	// Unsubscribing the derived types ends the subscription.
	applyWsMessage(s, parse("{\"op\":\"unsubscribe\",\"types\":[\"new_leader\",\"top_n\"]}"));
	CHECK(s.derivedMask == 0);
	CHECK(s.active);
	applyWsMessage(s, parse("{\"op\":\"unsubscribe\"}"));
	CHECK_FALSE(s.active);

	CHECK(parseError("{\"op\":\"subscribe\",\"types\":[\"top_n\"],\"top_n\":0}") == "invalid_parameter");
	CHECK(parseError("{\"op\":\"subscribe\",\"types\":[\"top_n\"],\"top_n\":51}") == "invalid_parameter");
	CHECK(parseError("{\"op\":\"unsubscribe\",\"top_n\":3}") == "invalid_parameter");
	CHECK(parseError("{\"op\":\"subscribe\",\"types\":[\"leader\"]}") == "invalid_parameter");
}
