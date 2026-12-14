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

#include "RestSafety.h"

#include <algorithm>
#include <map>
#include <set>
#include <stdio.h>
#include <stdlib.h>
#include "RestChanges.h"
#include "RestModel.h"
#include "RestStandings.h"

namespace rest {

namespace {

const long long DAY_MS = 24LL * 3600 * 1000;
const long long HALF_DAY_MS = 12LL * 3600 * 1000;

// Days since 1970-01-01 for a civil date (as in RestModel.cpp).
long daysFromCivil(long y, long m, long d)
{
	y -= m <= 2;
	long era = (y >= 0 ? y : y - 399) / 400;
	long yoe = y - era * 400;
	long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + doe - 719468;
}

struct Counts {
	long long registered, startPassed, dns, inForest, finished, dnf, dsq, uncertain, overdue;
	Counts() : registered(0), startPassed(0), dns(0), inForest(0), finished(0), dnf(0), dsq(0),
		uncertain(0), overdue(0) {}
	void add(const RowSafety &s)
	{
		if (s.state == SAFETY_NOT_COUNTED)
			return;
		registered++;
		if (s.startPassed)
			startPassed++;
		if (s.state == SAFETY_DNS)
			dns++;
		else if (s.state == SAFETY_IN_FOREST)
			inForest++;
		else if (s.state == SAFETY_FINISHED)
			finished++;
		else if (s.state == SAFETY_DNF)
			dnf++;
		else if (s.state == SAFETY_DSQ)
			dsq++;
		if (s.uncertain)
			uncertain++;
		if (s.overdue)
			overdue++;
	}
	void write(JsonWriter &w) const
	{
		w.field("registered", registered).field("start_passed", startPassed).field("dns", dns)
			.field("in_forest", inForest).field("finished", finished).field("dnf", dnf)
			.field("dsq", dsq).field("uncertain", uncertain).field("overdue", overdue);
	}
};

std::string itos(long long v)
{
	char b[24];
	int i = 23;
	b[i] = 0;
	bool neg = v < 0;
	unsigned long long u = neg ? (unsigned long long)0 - (unsigned long long)v : (unsigned long long)v;
	do {
		b[--i] = (char)('0' + u % 10);
		u /= 10;
	} while (u);
	if (neg)
		b[--i] = '-';
	return std::string(b + i);
}

bool fail(int st, const char *code, const std::string &msg, int &status, std::string &errCode,
	std::string &message)
{
	status = st;
	errCode = code;
	message = msg;
	return false;
}

void writeClock(JsonWriter &w, const char *key, const RosterModel &m, long long ms, int utcOffsetMin)
{
	if (ms < 0 || m.year <= 0)
		w.fieldNull(key);
	else
		w.field(key, rest::isoLocalTime(LocalTime::at(m.year, m.month, m.day, ms), utcOffsetMin));
}

void writeEnvelope(JsonWriter &w, const SafetyContext &c)
{
	w.field("stale", c.stale);
	char factor[32];
	sprintf(factor, "%.2f", c.params.leaderFactor);
	w.key("limits").beginObject()
		.field("max_time_min", c.params.maxTimeMs / 60000)
		.key("leader_factor").raw(factor)
		.field("start_grace_min", c.params.startGraceMs / 60000)
		.endObject();
}

std::string lastCodeKey(const RosterRow &r)
{
	if (r.lastSplit <= 0)
		return "start";
	return r.lastCode > 0 ? itos(r.lastCode) : "va" + itos(r.lastSplit);
}

const RosterClass *classOf(const RosterModel &m, const RosterRow &r)
{
	return r.slot >= 0 && r.slot < (int)m.classes.size() ? &m.classes[r.slot] : 0;
}

bool classFilter(const RosterModel &m, const HttpRequest &req, int &classIdx, int &status,
	std::string &errCode, std::string &message)
{
	classIdx = -1;
	const std::string *p = req.param("class");
	if (!p)
		return true;
	std::vector<std::string> names;
	for (size_t i = 0; i < m.classes.size(); i++) {
		int idx = m.classes[i].classIdx;
		if (idx < 0)
			continue;
		if ((int)names.size() <= idx)
			names.resize(idx + 1);
		names[idx] = m.classes[i].name;
	}
	classIdx = rest::findClass(names, *p);
	if (classIdx < 0)
		return fail(404, "class_not_found", "Unknown class: " + *p, status, errCode, message);
	return true;
}

struct ChangeoverSum {
	long long before, waiting, finished;
	ChangeoverSum() : before(0), waiting(0), finished(0) {}
	long long total() const { return before + waiting + finished; }
};

// Median of the finished results of a slot (expected finish, V-ARV-1 style).
long long median(std::vector<long long> v)
{
	if (v.empty())
		return -1;
	std::sort(v.begin(), v.end());
	return v[v.size() / 2];
}

} // namespace

bool safetyParams(const SafetyConfig &cfg, bool cardsRead, const HttpRequest &req,
	SafetyParams &out, std::string &message)
{
	out = SafetyParams();
	out.maxTimeMs = (long long)cfg.maxTimeMin * 60000;
	out.leaderFactor = cfg.leaderFactor;
	out.startGraceMs = (long long)cfg.startGraceMin * 60000;
	out.cardsRead = cardsRead;
	const std::string *p = req.param("max_time_min");
	if (p) {
		char *end = 0;
		long v = strtol(p->c_str(), &end, 10);
		if (p->empty() || *end || v < 1 || v > 1440) {
			message = "max_time_min must be 1..1440.";
			return false;
		}
		out.maxTimeMs = (long long)v * 60000;
	}
	p = req.param("leader_factor");
	if (p) {
		char *end = 0;
		double v = strtod(p->c_str(), &end);
		if (p->empty() || *end || !(v >= 1.0 && v <= 10.0)) {
			message = "leader_factor must be 1.0..10.0.";
			return false;
		}
		out.leaderFactor = v;
	}
	return true;
}

long long clockDiff(long long laterMs, long long earlierMs)
{
	long long d = laterMs - earlierMs;
	if (d < -HALF_DAY_MS)
		d += DAY_MS;
	else if (d > HALF_DAY_MS)
		d -= DAY_MS;
	return d;
}

long long SafetyContext::nowClockMs() const
{
	long long t = (nowMs + (long long)utcOffsetMin * 60000) % DAY_MS;
	return t < 0 ? t + DAY_MS : t;
}

long long SafetyClock::since(long long clockMs) const
{
	if (!anchored)
		return clockDiff(nowClockMs, clockMs);
	long long rel = (clockMs - zeroClockMs) % DAY_MS;
	if (rel < 0)
		rel += DAY_MS;
	return nowSinceZeroMs - rel;
}

bool safetyStale(const RosterModel &m, long long currentVersion, bool lastBuildFailed,
	long long nowMs, int staleS)
{
	if (lastBuildFailed)
		return true;
	return currentVersion != m.version && staleS > 0 && nowMs - m.builtAtMs > (long long)staleS * 1000;
}

SafetyClock safetyClock(const RosterModel &m, const SafetyContext &c)
{
	SafetyClock k(c.nowClockMs());
	if (m.year > 0 && m.month >= 1 && m.month <= 12 && m.day >= 1 && m.day <= 31 &&
		m.zeroClockMs >= 0 && m.zeroClockMs < DAY_MS) {
		long long localNow = c.nowMs + (long long)c.utcOffsetMin * 60000;
		long long zero = (long long)daysFromCivil(m.year, m.month, m.day) * DAY_MS + m.zeroClockMs;
		k.anchored = true;
		k.zeroClockMs = m.zeroClockMs;
		k.nowSinceZeroMs = localNow - zero;
	}
	return k;
}

RowSafety assessRow(const RosterRow &r, const RosterClass *c, const SafetyClock &now,
	const SafetyParams &p)
{
	RowSafety s;
	char st = r.status;
	if (!r.counted || st == 'P' || st == 'V') {
		s.state = SAFETY_NOT_COUNTED;
		return s;
	}
	long long start = r.startClockMs;
	// A relay runner without an own start has started in the leg's mass
	// start once it has passed (V-TUR-14).
	if (start < 0 && r.legStartClockMs >= 0)
		start = r.legStartClockMs;
	s.startClockMs = start;
	s.startPassed = start >= 0 && now.since(start) >= 0;

	if (st == 'E') {
		s.state = SAFETY_DNS;
	} else if (st == 'K') {
		s.state = SAFETY_DNF;
	} else if (st == 'H') {
		s.state = SAFETY_DSQ;
	} else if (r.finishClockMs >= 0 || r.resultMs > 0) {
		s.state = SAFETY_FINISHED;
		if (p.cardsRead && !r.cardRead) {   // V-TUR-4 b
			s.uncertain = true;
			s.uncertainReason = "card_not_read";
		}
	} else if (start < 0 && r.leg < 1 && !now.beforeZero()) {
		// No start time at all, e.g. a punch start not read yet: counted in
		// the forest like the program's Maastossa window (decision 142).
		s.state = SAFETY_IN_FOREST;
		s.uncertain = true;
		s.uncertainReason = "start_unknown";
	} else if (s.startPassed) {
		s.state = SAFETY_IN_FOREST;
		s.runningMs = now.since(start);
		if (r.splitsDone == 0 && s.runningMs > p.startGraceMs) {   // V-TUR-4 a
			s.uncertain = true;
			s.uncertainReason = "no_observation";
		}
		// V-TUR-3: the first limit reached, i.e. the smallest.
		if (c && c->timeLimitMs > 0) {
			s.limitMs = c->timeLimitMs;
			s.limitSource = "class_limit";
		}
		if (p.maxTimeMs > 0 && (s.limitMs < 0 || p.maxTimeMs < s.limitMs)) {
			s.limitMs = p.maxTimeMs;
			s.limitSource = "max_time";
		}
		if (c && c->leaderMs > 0 && p.leaderFactor > 0) {
			long long l = (long long)(c->leaderMs * p.leaderFactor);
			if (s.limitMs < 0 || l < s.limitMs) {
				s.limitMs = l;
				s.limitSource = "leader";
			}
		}
		s.overdue = s.limitMs > 0 && s.runningMs > s.limitMs;
	} else {
		s.state = SAFETY_NOT_STARTED;
	}
	return s;
}

int changeoverRule(const RosterRow &r, const RosterClass *c, const SafetyClock &now)
{
	if (r.leg < 1)
		return CHANGEOVER_NONE;
	if (r.status == '-' && r.finishClockMs >= 0)
		return CHANGEOVER_FINISHED_UNCHECKED;          // V-TUR-13
	if (r.status != '-' || !c)
		return CHANGEOVER_NONE;
	if (c->classStartClockMs >= 0 && now.since(c->classStartClockMs) < 0)
		return CHANGEOVER_BEFORE_START;                // V-TUR-11
	if (r.leg >= 2 && r.prevLegStatus == '-' &&
		!(r.legStartClockMs >= 0 && now.since(r.legStartClockMs) >= 0))
		return CHANGEOVER_WAITING;                     // V-TUR-12, V-TUR-14
	return CHANGEOVER_NONE;
}

// --------------------------------------------------------------- writers

void writeSafetySummary(JsonWriter &w, const RosterModel &m, const SafetyContext &c)
{
	SafetyClock now = safetyClock(m, c);
	Counts total;
	std::vector<Counts> bySlot(m.classes.size());
	std::map<std::string, Counts> byCourse, byStart;
	std::map<std::string, long long> lastSeen;
	std::set<int> teamsInForest;
	for (size_t i = 0; i < m.rows.size(); i++) {
		const RosterRow &r = m.rows[i];
		RowSafety s = assessRow(r, classOf(m, r), now, c.params);
		total.add(s);
		if (r.slot >= 0)
			bySlot[r.slot].add(s);
		byCourse[r.course].add(s);
		byStart[r.startPlace].add(s);
		if (s.state == SAFETY_IN_FOREST) {
			lastSeen[lastCodeKey(r)]++;
			teamsInForest.insert(r.bib);
		}
	}
	writeEnvelope(w, c);
	w.key("totals").beginObject();
	total.write(w);
	if (m.relay)
		w.field("teams_in_forest", (long long)teamsInForest.size());
	w.endObject();
	w.key("by_class").beginArray();
	for (size_t i = 0; i < m.classes.size(); i++) {
		const RosterClass &rc = m.classes[i];
		if (rc.rows == 0)
			continue;
		w.beginObject().field("class", rc.name);
		if (m.relay)
			w.field("leg", rc.leg);
		bySlot[i].write(w);
		w.endObject();
	}
	w.endArray();
	w.key("by_course").beginArray();
	for (std::map<std::string, Counts>::const_iterator it = byCourse.begin(); it != byCourse.end(); ++it) {
		w.beginObject();
		if (it->first.empty())
			w.fieldNull("course");
		else
			w.field("course", it->first);
		it->second.write(w);
		w.endObject();
	}
	w.endArray();
	w.key("by_start").beginArray();
	for (std::map<std::string, Counts>::const_iterator it = byStart.begin(); it != byStart.end(); ++it) {
		w.beginObject();
		if (it->first.empty())
			w.fieldNull("start");
		else
			w.field("start", it->first);
		it->second.write(w);
		w.endObject();
	}
	w.endArray();
	w.key("by_last_seen").beginArray();
	for (std::map<std::string, long long>::const_iterator it = lastSeen.begin(); it != lastSeen.end(); ++it)
		w.beginObject().field("code", it->first).field("count", it->second).endObject();
	w.endArray();
}

void writeLastSeen(JsonWriter &w, const RosterModel &m, const SafetyContext &c)
{
	SafetyClock now = safetyClock(m, c);
	std::map<std::string, long long> lastSeen;
	long long total = 0;
	for (size_t i = 0; i < m.rows.size(); i++) {
		const RosterRow &r = m.rows[i];
		if (assessRow(r, classOf(m, r), now, c.params).state != SAFETY_IN_FOREST)
			continue;
		lastSeen[lastCodeKey(r)]++;
		total++;
	}
	writeEnvelope(w, c);
	w.field("in_forest", total);
	w.key("by_last_seen").beginArray();
	for (std::map<std::string, long long>::const_iterator it = lastSeen.begin(); it != lastSeen.end(); ++it)
		w.beginObject().field("code", it->first).field("count", it->second).endObject();
	w.endArray();
}

bool writeInForest(JsonWriter &w, const RosterModel &m, const SafetyContext &c,
	const HttpRequest &req, int &status, std::string &errCode, std::string &message)
{
	int classIdx;
	if (!classFilter(m, req, classIdx, status, errCode, message))
		return false;
	const std::string *course = req.param("course");
	const std::string *start = req.param("start");
	const std::string *last = req.param("last_code");
	SafetyClock now = safetyClock(m, c);

	// Per slot, on first use: split points with distances and the median
	// finish result (expected finish).
	std::vector<std::vector<SplitPoint> > splits(m.classes.size());
	std::vector<char> haveSplits(m.classes.size(), 0);
	std::vector<std::vector<long long> > results(m.classes.size());
	for (size_t i = 0; i < m.rows.size(); i++) {
		const RosterRow &r = m.rows[i];
		if (r.slot >= 0 && r.resultMs > 0 && isRunningStatus(r.status))
			results[r.slot].push_back(r.resultMs);
	}
	std::vector<long long> medians(m.classes.size());
	for (size_t i = 0; i < medians.size(); i++)
		medians[i] = median(results[i]);

	writeEnvelope(w, c);
	w.key("competitors").beginArray();
	long long count = 0;
	for (size_t i = 0; i < m.rows.size(); i++) {
		const RosterRow &r = m.rows[i];
		const RosterClass *rc = classOf(m, r);
		RowSafety s = assessRow(r, rc, now, c.params);
		if (s.state != SAFETY_IN_FOREST)
			continue;
		if (classIdx >= 0 && r.classIdx != classIdx)
			continue;
		if (course && *course != r.course)
			continue;
		if (start && *start != r.startPlace)
			continue;
		if (last && *last != lastCodeKey(r))
			continue;
		count++;
		w.beginObject();
		w.field("bib", r.bib);
		if (m.relay)
			w.field("leg", r.leg);
		w.field("name", r.name);
		w.field("club", r.club);
		w.field("class", rc ? rc->name : std::string());
		if (r.course.empty())
			w.fieldNull("course");
		else
			w.field("course", r.course);
		if (r.startPlace.empty())
			w.fieldNull("start_place");
		else
			w.field("start_place", r.startPlace);
		writeClock(w, "start_time", m, s.startClockMs, c.utcOffsetMin);
		if (s.runningMs >= 0) {
			w.field("running_ms", s.runningMs);
			w.field("running_time", formatDuration(s.runningMs, 0, false));
		} else {
			w.fieldNull("running_ms");   // start unknown (decision 142)
			w.fieldNull("running_time");
		}
		if (r.lastSplit > 0) {
			w.key("last_seen").beginObject();
			if (r.lastCode > 0)
				w.field("control_code", r.lastCode);
			else
				w.fieldNull("control_code");
			w.field("index", r.lastSplit);
			writeClock(w, "time", m, r.lastClockMs, c.utcOffsetMin);
			long dist = -1;
			if (rc) {
				if (!haveSplits[r.slot]) {
					splits[r.slot] = buildSplits(rc->splitDefs, rc->courses, rc->distance, -1000000);
					haveSplits[r.slot] = 1;
				}
				const std::vector<SplitPoint> &sp = splits[r.slot];
				if (r.lastSplit - 1 < (int)sp.size())
					dist = sp[r.lastSplit - 1].distanceM;
			}
			if (dist >= 0)
				w.field("distance_m", (long long)dist);
			else
				w.fieldNull("distance_m");
			w.endObject();
		} else {
			w.fieldNull("last_seen");
		}
		long long med = r.slot >= 0 ? medians[r.slot] : -1;
		writeClock(w, "expected_finish", m,
			med > 0 && s.startClockMs >= 0 ? (s.startClockMs + med) % (24LL * 3600 * 1000) : -1,
			c.utcOffsetMin);
		if (r.card > 0)
			w.field("card", r.card);
		else
			w.fieldNull("card");
		w.field("overdue", s.overdue);
		if (s.limitMs > 0) {
			w.field("limit_ms", s.limitMs);
			w.field("limit_source", s.limitSource);
		} else {
			w.fieldNull("limit_ms");
			w.fieldNull("limit_source");
		}
		w.field("uncertain", s.uncertain);
		if (s.uncertainReason)
			w.field("uncertain_reason", s.uncertainReason);
		else
			w.fieldNull("uncertain_reason");
		w.field("status_code", std::string(1, r.status));
		w.endObject();
	}
	w.endArray();
	w.field("count", count);
	status = 200;
	return true;
}

bool writeChangeover(JsonWriter &w, const RosterModel &m, const SafetyContext &c,
	const HttpRequest &req, int &status, std::string &errCode, std::string &message)
{
	int classIdx;
	if (!classFilter(m, req, classIdx, status, errCode, message))
		return false;
	int leg = 0;
	const std::string *p = req.param("leg");
	if (p) {
		char *end = 0;
		long v = strtol(p->c_str(), &end, 10);
		if (p->empty() || *end || v < 1 || v > 99)
			return fail(400, "invalid_parameter", "leg must be a leg number.", status, errCode, message);
		leg = (int)v;
	}
	bool list = false;
	p = req.param("list");
	if (p) {
		if (*p == "true")
			list = true;
		else if (*p != "false")
			return fail(400, "invalid_parameter", "list must be true or false.", status, errCode, message);
	}
	SafetyClock now = safetyClock(m, c);

	ChangeoverSum total;
	std::vector<ChangeoverSum> bySlot(m.classes.size());
	std::map<int, ChangeoverSum> byClass;
	std::vector<std::pair<size_t, int> > runners;
	for (size_t i = 0; i < m.rows.size(); i++) {
		const RosterRow &r = m.rows[i];
		if (classIdx >= 0 && r.classIdx != classIdx)
			continue;
		if (leg && r.leg != leg)
			continue;
		const RosterClass *rc = classOf(m, r);
		int rule = changeoverRule(r, rc, now);
		if (rule == CHANGEOVER_NONE)
			continue;
		ChangeoverSum &a = byClass[r.classIdx];
		ChangeoverSum *b = r.slot >= 0 ? &bySlot[r.slot] : 0;
		if (rule == CHANGEOVER_BEFORE_START) {
			total.before++;
			a.before++;
			if (b)
				b->before++;
		} else if (rule == CHANGEOVER_WAITING) {
			total.waiting++;
			a.waiting++;
			if (b)
				b->waiting++;
		} else {
			total.finished++;
			a.finished++;
			if (b)
				b->finished++;
		}
		if (list)
			runners.push_back(std::make_pair(i, rule));
	}

	writeEnvelope(w, c);
	w.key("total").beginObject()
		.field("waiting_before_start", total.before)
		.field("waiting_for_handover", total.waiting)
		.field("finished_unchecked", total.finished)
		.field("total", total.total())
		.endObject();
	w.key("by_class").beginArray();
	for (std::map<int, ChangeoverSum>::const_iterator it = byClass.begin(); it != byClass.end(); ++it) {
		const RosterClass *rc = 0;
		for (size_t i = 0; i < m.classes.size() && !rc; i++)
			if (m.classes[i].classIdx == it->first)
				rc = &m.classes[i];
		bool before = rc && rc->classStartClockMs >= 0 && now.since(rc->classStartClockMs) < 0;
		w.beginObject()
			.field("class", rc ? rc->name : std::string())
			.field("phase", before ? "before_start" : "after_start")
			.field("waiting_before_start", it->second.before)
			.field("waiting_for_handover", it->second.waiting)
			.field("finished_unchecked", it->second.finished)
			.field("total", it->second.total())
			.endObject();
	}
	w.endArray();
	w.key("by_leg").beginArray();
	for (size_t i = 0; i < m.classes.size(); i++) {
		if (bySlot[i].total() == 0)
			continue;
		w.beginObject()
			.field("class", m.classes[i].name)
			.field("leg", m.classes[i].leg)
			.field("waiting_before_start", bySlot[i].before)
			.field("waiting_for_handover", bySlot[i].waiting)
			.field("finished_unchecked", bySlot[i].finished)
			.endObject();
	}
	w.endArray();
	if (list) {
		static const char *const RULES[] = { "", "before_start", "waiting_for_handover", "finished_unchecked" };
		w.key("runners").beginArray();
		for (size_t k = 0; k < runners.size(); k++) {
			const RosterRow &r = m.rows[runners[k].first];
			const RosterClass *rc = classOf(m, r);
			w.beginObject()
				.field("bib", r.bib)
				.field("leg", r.leg)
				.field("class", rc ? rc->name : std::string())
				.field("name", r.name)
				.field("club", r.club)
				.field("reason", RULES[runners[k].second])
				.endObject();
		}
		w.endArray();
	}
	status = 200;
	return true;
}

HandlerResult handleSafety(RouteId id, const HttpRequest &req, const RosterModel *m,
	const SafetyContext &c, JsonWriter &out)
{
	if (!m)
		return HandlerResult::fail(503, "not_ready", "The competition model is not built yet.");
	int status = 200;
	std::string code, message;
	switch (id) {
	case R_V1_SAFETY_SUMMARY:
		writeSafetySummary(out, *m, c);
		return HandlerResult();
	case R_V1_SAFETY_LAST_SEEN:
		writeLastSeen(out, *m, c);
		return HandlerResult();
	case R_V1_SAFETY_IN_FOREST:
		if (!writeInForest(out, *m, c, req, status, code, message))
			return HandlerResult::fail(status, code.c_str(), message);
		return HandlerResult();
	case R_V1_SAFETY_CHANGEOVER:
		if (!m->relay)
			return HandlerResult::fail(400, "relay_only", "The changeover area exists only in relays.");
		if (!writeChangeover(out, *m, c, req, status, code, message))
			return HandlerResult::fail(status, code.c_str(), message);
		return HandlerResult();
	default:
		return HandlerResult::fail(404, "not_found", "Unknown path.");
	}
}

} // namespace rest
