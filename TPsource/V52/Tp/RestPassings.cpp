// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestApp.h.

#include "RestPassings.h"

#include <stdlib.h>
#include "RestEntry.h"
#include "RestModel.h"
#include "RestService.h"
#include "RestStandings.h"

namespace rest {

namespace {

// Non-negative decimal number of at most maxDigits digits.
bool parseNumber(const std::string &s, size_t maxDigits, long long &out)
{
	if (s.empty() || s.size() > maxDigits)
		return false;
	out = 0;
	for (size_t i = 0; i < s.size(); i++) {
		if (s[i] < '0' || s[i] > '9')
			return false;
		out = out * 10 + (s[i] - '0');
	}
	return true;
}

std::vector<std::string> commaList(const std::string &s)
{
	std::vector<std::string> out;
	size_t pos = 0;
	while (pos <= s.size()) {
		size_t c = s.find(',', pos);
		if (c == std::string::npos)
			c = s.size();
		if (c > pos)
			out.push_back(s.substr(pos, c - pos));
		pos = c + 1;
	}
	return out;
}

bool fail(int st, const char *code, const std::string &msg, int &status, std::string &errCode,
	std::string &message)
{
	status = st;
	errCode = code;
	message = msg;
	return false;
}

} // namespace

bool parsePassingsQuery(const std::string &code, const HttpRequest &req,
	const std::vector<std::string> &classNames, EventQuery &q, int &status, std::string &errCode,
	std::string &message)
{
	q = EventQuery();
	q.newestFirst = true;
	q.limit = 50;
	q.typeMask = (1u << EVENT_PASSING) | (1u << EVENT_CORRECTION);
	long long n;
	if (code == "all")
		q.controlCode = EVENT_CONTROL_ALL;
	else if (code == "finish")
		q.controlCode = EVENT_CONTROL_FINISH;
	else if (parseNumber(code, 4, n) && n > 0)
		q.controlCode = (int)n;
	else
		return fail(400, "invalid_parameter", "code must be all, finish or a control code.", status,
			errCode, message);

	const std::string *p = req.param("since");
	if (p) {
		if (!parseNumber(*p, 18, n))
			return fail(400, "invalid_parameter", "since must be a seq number.", status, errCode,
				message);
		q.since = n;
	}
	p = req.param("limit");
	if (p) {
		if (!parseNumber(*p, 3, n) || n < 1 || n > 500)
			return fail(400, "invalid_parameter", "limit must be 1..500.", status, errCode, message);
		q.limit = (size_t)n;
	}
	p = req.param("classes");
	if (p) {
		std::vector<std::string> items = commaList(*p);
		for (size_t i = 0; i < items.size(); i++) {
			int idx = rest::findClass(classNames, items[i]);
			if (idx < 0)
				return fail(404, "class_not_found", "Unknown class: " + items[i], status, errCode,
					message);
			q.classIds.push_back(idx + 1);
		}
	}
	p = req.param("types");
	if (p) {
		q.typeMask = 0;
		std::vector<std::string> items = commaList(*p);
		for (size_t i = 0; i < items.size(); i++) {
			int t = rest::eventTypeFromName(items[i]);
			if (t < 0)
				return fail(400, "invalid_parameter", "Unknown event type: " + items[i], status,
					errCode, message);
			q.typeMask |= 1u << t;
		}
		if (q.typeMask == 0)
			return fail(400, "invalid_parameter", "types must not be empty.", status, errCode,
				message);
	}
	status = 200;
	return true;
}

void writePassings(JsonWriter &w, const std::string &code, const EventQueryResult &r,
	const PassingsContext &c)
{
	w.field("control", code);
	w.field("last_seq", r.lastSeq);
	w.field("gap", r.gap);
	w.field("more", r.more);
	w.key("passings").beginArray();
	for (size_t i = 0; i < r.events.size(); i++) {
		w.beginObject();
		writeEventFields(w, r.events[i], c);
		w.endObject();
	}
	w.endArray();
}

void writeEventFields(JsonWriter &w, const Event &e, const PassingsContext &c, const char *typeName)
{
	w.field("seq", e.seq);
	w.field("type", typeName ? typeName : eventTypeName(e.type));
	w.field("recorded_at", RestService::isoTime(e.recordedAtMs, c.utcOffsetMin));
	if (e.classId >= 1 && e.classId <= (int)c.classNames.size())
		w.field("class", c.classNames[e.classId - 1]);
	else
		w.fieldNull("class");
	if (c.relay)
		w.field("leg", e.leg);
	w.field("bib", e.bib);
	w.field("name", std::string(e.name));
	if (e.club[0])
		w.field("club", std::string(e.club));
	else
		w.fieldNull("club");
	if (e.country[0])
		w.field("country", std::string(e.country));
	else
		w.fieldNull("country");
	if (e.point == EVENT_POINT_START)
		w.field("point", "start");
	else if (e.point == EVENT_POINT_FINISH)
		w.field("point", "finish");
	else
		w.field("point", "split");
	if (e.point > 0)
		w.field("index", e.point);
	else
		w.fieldNull("index");
	if (e.controlCode > 0)
		w.field("control_code", e.controlCode);
	else
		w.fieldNull("control_code");
	if (e.timeMs >= 0) {
		w.field("time_ms", e.timeMs);
		w.field("time", formatDuration(e.timeMs, c.timeDecimals, false));
	} else {
		w.fieldNull("time_ms");
		w.fieldNull("time");
	}
	if (e.clockMs >= 0 && c.year > 0)
		w.field("clock_time", isoLocalTime(LocalTime::at(c.year, c.month, c.day, e.clockMs),
			c.utcOffsetMin));
	else
		w.fieldNull("clock_time");
	if (e.rank > 0)
		w.field("rank", e.rank);
	else
		w.fieldNull("rank");
	if (e.gapMs >= 0)
		w.field("behind_ms", e.gapMs);
	else
		w.fieldNull("behind_ms");
	char st = e.status ? e.status : '-';
	w.field("status", iofStatus(st, e.point == EVENT_POINT_FINISH && e.timeMs >= 0));
	w.field("status_code", std::string(1, st));
	w.field("cleared", e.cleared != 0);
	if (e.type == EVENT_START_CHANGE) {
		// Where the start came from (phase 5 batch 3, V-SYO-3b).
		w.field("source", (e.origin & EVENT_ORIGIN_API) ? "api" : "program");
		if (e.origin & EVENT_ORIGIN_PREVIOUS_API)
			w.field("previous_source", "api");
		else
			w.fieldNull("previous_source");
	}
	if (e.type == EVENT_PENALTY) {
		// The shootings after the change (phase 5 batch 5, V-SYO-16).
		size_t len = 0;
		while (len < sizeof(e.shootings) && e.shootings[len])
			len++;
		std::string s(e.shootings, len);
		w.key("shootings");
		writePenaltyArray(w, s);
		size_t i = (size_t)e.shooting;
		if (i >= 1 && i <= s.size()) {
			w.field("shooting", (int)i);
			if (s[i - 1] >= '0' && s[i - 1] <= '9')
				w.field("misses", s[i - 1] - '0');
			else
				w.fieldNull("misses");
		} else {
			w.fieldNull("shooting");
			w.fieldNull("misses");
		}
		w.field("penalty_total", penaltyTotal(s));
	}
	if (c.showCard) {
		if (e.badge > 0)
			w.field("card", e.badge);
		else
			w.fieldNull("card");
	}
}

} // namespace rest
