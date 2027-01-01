// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila

// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.

// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.

// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

#include "RestSubscribe.h"

#include <algorithm>
#include "RestJson.h"
#include "RestJsonReader.h"
#include "RestModel.h"
#include "RestService.h"

namespace rest {

namespace {

const size_t MAX_ITEMS = 200;   // per list in one message

bool fail(const char *code, const std::string &msg, std::string &errCode, std::string &message)
{
	errCode = code;
	message = msg;
	return false;
}

bool digits(const std::string &s, size_t a, size_t b, long long maxValue, long long &out)
{
	if (a >= b || b - a > 9)
		return false;
	out = 0;
	for (size_t i = a; i < b; i++) {
		if (s[i] < '0' || s[i] > '9')
			return false;
		out = out * 10 + (s[i] - '0');
	}
	return out >= 1 && out <= maxValue;
}

// long long to text without printf ("%lld" differs between the compilers).
std::string decimal(long long n)
{
	bool neg = n < 0;
	unsigned long long v = neg ? (unsigned long long)0 - (unsigned long long)n : (unsigned long long)n;
	char buf[24];
	int i = 23;
	buf[i] = 0;
	do {
		buf[--i] = (char)('0' + v % 10);
		v /= 10;
	} while (v);
	if (neg)
		buf[--i] = '-';
	return std::string(buf + i);
}

// Reads an array of strings (numbers are accepted for classes and codes).
bool stringList(const JsonRef &v, const char *name, std::vector<std::string> &out,
	std::string &errCode, std::string &message)
{
	out.clear();
	if (!v.exists())
		return true;
	if (!v.isArray())
		return fail("invalid_parameter", std::string(name) + " must be an array.", errCode, message);
	if (v.size() > MAX_ITEMS)
		return fail("invalid_parameter", std::string(name) + " has too many items.", errCode, message);
	for (size_t i = 0; i < v.size(); i++) {
		JsonRef item = v.at(i);
		long long n;
		if (item.isString()) {
			out.push_back(item.asString());
		} else if (item.asInteger(n) && n >= 0) {
			out.push_back(decimal(n));
		} else {
			return fail("invalid_parameter", std::string(name) + " must hold strings.", errCode,
				message);
		}
	}
	return true;
}

template <class T> void addUnique(std::vector<T> &v, const T &x)
{
	if (std::find(v.begin(), v.end(), x) == v.end())
		v.push_back(x);
}

template <class T> void removeAll(std::vector<T> &v, const T &x)
{
	v.erase(std::remove(v.begin(), v.end(), x), v.end());
}

void writeServerTime(JsonWriter &w, long long nowMs, int utcOffsetMin)
{
	w.field("server_time", RestService::isoTime(nowMs, utcOffsetMin));
}

} // namespace

bool parseWsPoint(const std::string &id, WsPoint &out)
{
	out = WsPoint();
	if (id == "start") {
		out.point = EVENT_POINT_START;
		return true;
	}
	if (id == "finish") {
		out.point = EVENT_POINT_FINISH;
		return true;
	}
	size_t dot = id.find('.');
	long long code, occ = 1;
	if (!digits(id, 0, dot == std::string::npos ? id.size() : dot, 9999, code))
		return false;
	if (dot != std::string::npos && !digits(id, dot + 1, id.size(), 99, occ))
		return false;
	if (dot != std::string::npos && occ < 2)
		return false;   // the first pass is written "{code}"
	out.point = 1;
	out.code = (int)code;
	out.occurrence = (int)occ;
	return true;
}

bool parseWsClientMessage(const std::string &text, const std::vector<std::string> &classNames,
	WsClientMessage &out, std::string &errCode, std::string &message)
{
	out = WsClientMessage();
	JsonDocument doc;
	if (!doc.parse(text))
		return fail("invalid_message", "Not valid JSON: " + doc.error(), errCode, message);
	JsonRef root = doc.root();
	if (!root.isObject())
		return fail("invalid_message", "A message must be a JSON object.", errCode, message);
	JsonRef id = root.member("id");
	if (id.exists()) {
		long long n;
		if (id.isString() && id.asString().size() <= 64)
			out.id = id.asString();
		else if (id.asInteger(n)) {
			out.id = decimal(n);
		} else
			return fail("invalid_parameter", "id must be a short string or an integer.", errCode,
				message);
	}
	std::string op = root.member("op").asString();
	if (op == "subscribe")
		out.op = WS_CLIENT_SUBSCRIBE;
	else if (op == "unsubscribe")
		out.op = WS_CLIENT_UNSUBSCRIBE;
	else if (op == "ping")
		out.op = WS_CLIENT_PING;
	else
		return fail("unknown_op", "op must be subscribe, unsubscribe or ping.", errCode, message);
	for (size_t i = 0; i < root.size(); i++) {
		const std::string &k = root.keyAt(i);
		if (k != "op" && k != "id" && k != "controls" && k != "classes" && k != "types" &&
			k != "since" && k != "top_n")
			return fail("invalid_parameter", "Unknown field: " + k, errCode, message);
	}
	if (out.op == WS_CLIENT_PING)
		return true;

	std::vector<std::string> items;
	if (!stringList(root.member("controls"), "controls", items, errCode, message))
		return false;
	for (size_t i = 0; i < items.size(); i++) {
		WsPoint p;
		if (!parseWsPoint(items[i], p))
			return fail("control_not_found", "Unknown control: " + items[i] +
				" (start, finish, {code} or {code}.{n}).", errCode, message);
		out.points.push_back(p);
		out.pointIds.push_back(items[i]);
	}
	if (!stringList(root.member("classes"), "classes", items, errCode, message))
		return false;
	for (size_t i = 0; i < items.size(); i++) {
		int idx = findClass(classNames, items[i]);
		if (idx < 0)
			return fail("class_not_found", "Unknown class: " + items[i], errCode, message);
		out.classIds.push_back(idx + 1);
	}
	if (!stringList(root.member("types"), "types", items, errCode, message))
		return false;
	for (size_t i = 0; i < items.size(); i++) {
		int t = eventTypeFromName(items[i]);
		if (t >= 0) {
			out.typeMask |= 1u << t;
			continue;
		}
		int d = wsDerivedFromName(items[i]);
		if (d < 0)
			return fail("invalid_parameter", "Unknown event type: " + items[i], errCode, message);
		out.derivedMask |= 1u << d;
	}
	JsonRef topN = root.member("top_n");
	if (topN.exists()) {
		long long n;
		if (out.op != WS_CLIENT_SUBSCRIBE || !topN.asInteger(n) || n < 1 || n > WS_TOP_N_MAX)
			return fail("invalid_parameter", "top_n must be 1..50 (subscribe only).", errCode, message);
		out.topN = (int)n;
	}
	JsonRef since = root.member("since");
	if (since.exists()) {
		if (out.op != WS_CLIENT_SUBSCRIBE)
			return fail("invalid_parameter", "since is only for subscribe.", errCode, message);
		long long n;
		if (!since.asInteger(n) || n < 0)
			return fail("invalid_parameter", "since must be a seq number.", errCode, message);
		out.hasSince = true;
		out.since = n;
	}
	return true;
}

void applyWsMessage(WsSubscription &s, const WsClientMessage &m)
{
	if (m.op == WS_CLIENT_SUBSCRIBE) {
		s.active = true;
		for (size_t i = 0; i < m.points.size(); i++) {
			if (std::find(s.points.begin(), s.points.end(), m.points[i]) == s.points.end()) {
				s.points.push_back(m.points[i]);
				s.pointIds.push_back(m.pointIds[i]);
			}
		}
		for (size_t i = 0; i < m.classIds.size(); i++)
			addUnique(s.classIds, m.classIds[i]);
		s.typeMask |= m.typeMask;
		s.derivedMask |= m.derivedMask;
		if (m.topN > 0)
			s.topN = m.topN;
	} else if (m.op == WS_CLIENT_UNSUBSCRIBE) {
		for (size_t i = 0; i < m.points.size(); i++) {
			for (size_t k = s.points.size(); k-- > 0;) {
				if (s.points[k] == m.points[i]) {
					s.points.erase(s.points.begin() + k);
					s.pointIds.erase(s.pointIds.begin() + k);
				}
			}
		}
		for (size_t i = 0; i < m.classIds.size(); i++)
			removeAll(s.classIds, m.classIds[i]);
		s.typeMask &= ~m.typeMask;
		s.derivedMask &= ~m.derivedMask;
		// unsubscribe without lists ends the subscription
		if (m.points.empty() && m.classIds.empty() && m.typeMask == 0 && m.derivedMask == 0)
			s = WsSubscription();
	}
}

namespace {

const char *const DERIVED_NAMES[WS_DERIVED_COUNT] = { "new_leader", "top_n", "vip_passing" };

// Class and point filters of the subscription.
bool wsWhereMatches(const WsSubscription &s, const Event &e);

} // namespace

int wsDerivedFromName(const std::string &name)
{
	for (int i = 0; i < WS_DERIVED_COUNT; i++)
		if (name == DERIVED_NAMES[i])
			return i;
	return -1;
}

const char *wsDerivedName(int d)
{
	return d >= 0 && d < WS_DERIVED_COUNT ? DERIVED_NAMES[d] : "";
}

bool wsMatches(const WsSubscription &s, const Event &e)
{
	if (!s.active)
		return false;
	if (s.typeMask == 0 && s.derivedMask != 0)
		return false;   // only derived events asked for
	if (s.typeMask && !(s.typeMask & (1u << e.type)))
		return false;
	return wsWhereMatches(s, e);
}

namespace {

bool wsWhereMatches(const WsSubscription &s, const Event &e)
{
	if (!s.classIds.empty() &&
		std::find(s.classIds.begin(), s.classIds.end(), e.classId) == s.classIds.end())
		return false;
	if (s.points.empty())
		return true;
	for (size_t i = 0; i < s.points.size(); i++) {
		const WsPoint &p = s.points[i];
		if (p.point == EVENT_POINT_START || p.point == EVENT_POINT_FINISH) {
			if (e.point == p.point)
				return true;
		} else if (e.point > 0 && e.controlCode == p.code &&
			(e.occurrence == 0 || e.occurrence == p.occurrence)) {
			return true;
		}
	}
	return false;
}

} // namespace

EventQuery wsResumeQuery(const WsSubscription &s, long long since, size_t limit)
{
	EventQuery q;
	q.since = since;
	q.limit = limit;
	q.newestFirst = false;
	q.controlCode = EVENT_CONTROL_ALL;
	q.classIds = s.classIds;
	q.typeMask = s.typeMask;
	if (s.derivedMask) {
		if (q.typeMask == 0)
			q.typeMask = 1u << EVENT_PASSING;   // derived events only
		else
			q.typeMask |= 1u << EVENT_PASSING;
	}
	return q;
}

std::string wsHelloMessage(const AppInfo &app, int stage, long long lastSeq, long long nowMs,
	int utcOffsetMin)
{
	JsonWriter w;
	w.beginObject();
	w.field("type", "hello");
	w.field("api_version", REST_API_VERSION);
	w.field("protocol", REST_WS_PROTOCOL);
	w.field("service", REST_SERVICE_NAME);
	w.field("application", app.application);
	w.field("domain", app.relay ? "relay" : "individual");
	w.field("app_version", app.appVersion);
	w.field("app_build", app.appBuild);
	w.field("stage", stage);
	w.field("last_seq", lastSeq);
	writeServerTime(w, nowMs, utcOffsetMin);
	w.endObject();
	return w.str();
}

std::string wsSubscribedMessage(const WsSubscription &s, const WsClientMessage &m,
	const std::vector<std::string> &classNames, long long lastSeq)
{
	JsonWriter w;
	w.beginObject();
	w.field("type", m.op == WS_CLIENT_UNSUBSCRIBE ? "unsubscribed" : "subscribed");
	if (!m.id.empty())
		w.field("id", m.id);
	else
		w.fieldNull("id");
	w.key("controls").beginArray();
	for (size_t i = 0; i < s.pointIds.size(); i++)
		w.value(s.pointIds[i]);
	w.endArray();
	w.key("classes").beginArray();
	for (size_t i = 0; i < s.classIds.size(); i++)
		if (s.classIds[i] >= 1 && s.classIds[i] <= (int)classNames.size())
			w.value(classNames[s.classIds[i] - 1]);
	w.endArray();
	w.key("types").beginArray();
	for (int t = 0; t < EVENT_TYPE_COUNT; t++)
		if (s.typeMask & (1u << t))
			w.value(eventTypeName(t));
	for (int d = 0; d < WS_DERIVED_COUNT; d++)
		if (s.derivedMask & (1u << d))
			w.value(wsDerivedName(d));
	w.endArray();
	if (s.derivedMask & (1u << WS_DERIVED_TOP_N))
		w.field("top_n", s.topN);
	w.field("active", s.active);
	w.field("last_seq", lastSeq);
	w.endObject();
	return w.str();
}

std::string wsEventMessage(const Event &e, const PassingsContext &c)
{
	JsonWriter w;
	w.beginObject();
	writeEventFields(w, e, c);   // "type" is the event type (V-WS-4)
	w.endObject();
	return w.str();
}

void wsMessagesFor(const WsSubscription &s, const Event &e, const PassingsContext &c,
	std::vector<std::string> &out)
{
	if (wsMatches(s, e))
		out.push_back(wsEventMessage(e, c));
	if (!s.active || !s.derivedMask || e.type != EVENT_PASSING || !wsWhereMatches(s, e))
		return;
	for (int d = 0; d < WS_DERIVED_COUNT; d++) {
		if (!(s.derivedMask & (1u << d)))
			continue;
		bool hit = (d == WS_DERIVED_NEW_LEADER && e.rank == 1) ||
			(d == WS_DERIVED_TOP_N && e.rank >= 1 && e.rank <= s.topN) ||
			(d == WS_DERIVED_VIP_PASSING && e.vip > 0);
		if (!hit)
			continue;
		JsonWriter w;
		w.beginObject();
		writeEventFields(w, e, c, wsDerivedName(d));
		w.field("derived_from", eventTypeName(e.type));
		if (d == WS_DERIVED_TOP_N)
			w.field("top_n", s.topN);
		w.field("vip", (int)e.vip);
		w.endObject();
		out.push_back(w.str());
	}
}

std::string wsGapMessage(long long since, long long oldestSeq, long long lastSeq)
{
	JsonWriter w;
	w.beginObject();
	w.field("type", "gap");
	w.field("since", since);
	w.field("oldest_seq", oldestSeq);
	w.field("last_seq", lastSeq);
	w.endObject();
	return w.str();
}

std::string wsPongMessage(const std::string &id, long long nowMs, int utcOffsetMin)
{
	JsonWriter w;
	w.beginObject();
	w.field("type", "pong");
	if (!id.empty())
		w.field("id", id);
	else
		w.fieldNull("id");
	writeServerTime(w, nowMs, utcOffsetMin);
	w.endObject();
	return w.str();
}

std::string wsErrorMessage(const std::string &code, const std::string &message, const std::string &id)
{
	JsonWriter w;
	w.beginObject();
	w.field("type", "error");
	w.field("error", code);
	w.field("message", message);
	if (!id.empty())
		w.field("id", id);
	else
		w.fieldNull("id");
	w.endObject();
	return w.str();
}

} // namespace rest
