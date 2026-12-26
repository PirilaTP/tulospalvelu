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
	void add(int rule)
	{
		if (rule == CHANGEOVER_BEFORE_START)
			before++;
		else if (rule == CHANGEOVER_WAITING)
			waiting++;
		else if (rule == CHANGEOVER_FINISHED_UNCHECKED)
			finished++;
	}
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

namespace {

// The counts of the summary (V-TUR-1, V-TUR-6), shared by JSON and CSV.
struct SummaryData {
	Counts total;
	std::vector<Counts> bySlot;
	std::map<std::string, Counts> byCourse, byStart;
	std::map<std::string, long long> lastSeen;
	std::set<int> teamsInForest;
};

void summaryData(const RosterModel &m, const SafetyContext &c, SummaryData &d)
{
	SafetyClock now = safetyClock(m, c);
	d.bySlot.assign(m.classes.size(), Counts());
	for (size_t i = 0; i < m.rows.size(); i++) {
		const RosterRow &r = m.rows[i];
		RowSafety s = rest::assessRow(r, classOf(m, r), now, c.params);
		d.total.add(s);
		if (r.slot >= 0)
			d.bySlot[r.slot].add(s);
		d.byCourse[r.course].add(s);
		d.byStart[r.startPlace].add(s);
		if (s.state == SAFETY_IN_FOREST) {
			d.lastSeen[lastCodeKey(r)]++;
			d.teamsInForest.insert(r.bib);
		}
	}
}

// One row of the in-forest list (V-TUR-2) after the filters.
struct ForestItem {
	size_t row;
	RowSafety s;
	long distanceM;           // -1 = unknown or no split yet
	long long expectedMs;     // expected finish, ms of day; -1 = none
};

bool collectInForest(const RosterModel &m, const SafetyContext &c, const HttpRequest &req,
	std::vector<ForestItem> &items, int &status, std::string &errCode, std::string &message)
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
		if (r.slot >= 0 && r.resultMs > 0 && rest::isRunningStatus(r.status))
			results[r.slot].push_back(r.resultMs);
	}
	std::vector<long long> medians(m.classes.size());
	for (size_t i = 0; i < medians.size(); i++)
		medians[i] = median(results[i]);

	items.clear();
	for (size_t i = 0; i < m.rows.size(); i++) {
		const RosterRow &r = m.rows[i];
		const RosterClass *rc = classOf(m, r);
		ForestItem it;
		it.row = i;
		it.s = rest::assessRow(r, rc, now, c.params);
		if (it.s.state != SAFETY_IN_FOREST)
			continue;
		if (classIdx >= 0 && r.classIdx != classIdx)
			continue;
		if (course && *course != r.course)
			continue;
		if (start && *start != r.startPlace)
			continue;
		if (last && *last != lastCodeKey(r))
			continue;
		it.distanceM = -1;
		if (r.lastSplit > 0 && rc) {
			if (!haveSplits[r.slot]) {
				splits[r.slot] = rest::buildSplits(rc->splitDefs, rc->courses, rc->distance, -1000000);
				haveSplits[r.slot] = 1;
			}
			const std::vector<SplitPoint> &sp = splits[r.slot];
			if (r.lastSplit - 1 < (int)sp.size())
				it.distanceM = sp[r.lastSplit - 1].distanceM;
		}
		long long med = r.slot >= 0 ? medians[r.slot] : -1;
		it.expectedMs = med > 0 && it.s.startClockMs >= 0 ? (it.s.startClockMs + med) % DAY_MS : -1;
		items.push_back(it);
	}
	status = 200;
	return true;
}

// The changeover estimate (V-TUR-10..15), shared by JSON and CSV.
struct ChangeoverData {
	ChangeoverSum total;
	std::vector<ChangeoverSum> bySlot;
	std::map<int, ChangeoverSum> byClass;
	std::vector<std::pair<size_t, int> > runners;
	bool list;
};

bool changeoverData(const RosterModel &m, const SafetyContext &c, const HttpRequest &req, ChangeoverData &d,
	int &status, std::string &errCode, std::string &message)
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
	d.list = false;
	p = req.param("list");
	if (p) {
		if (*p == "true")
			d.list = true;
		else if (*p != "false")
			return fail(400, "invalid_parameter", "list must be true or false.", status, errCode, message);
	}
	SafetyClock now = safetyClock(m, c);
	d.bySlot.assign(m.classes.size(), ChangeoverSum());
	for (size_t i = 0; i < m.rows.size(); i++) {
		const RosterRow &r = m.rows[i];
		if (classIdx >= 0 && r.classIdx != classIdx)
			continue;
		if (leg && r.leg != leg)
			continue;
		const RosterClass *rc = classOf(m, r);
		int rule = rest::changeoverRule(r, rc, now);
		if (rule == CHANGEOVER_NONE)
			continue;
		ChangeoverSum &a = d.byClass[r.classIdx];
		ChangeoverSum *b = r.slot >= 0 ? &d.bySlot[r.slot] : 0;
		d.total.add(rule);
		a.add(rule);
		if (b)
			b->add(rule);
		if (d.list)
			d.runners.push_back(std::make_pair(i, rule));
	}
	status = 200;
	return true;
}

const char *const CHANGEOVER_RULES[] = { "", "before_start", "waiting_for_handover", "finished_unchecked" };

// Clock time of the day as hh:mm:ss (CSV); "" when unknown.
std::string clockText(long long ms)
{
	if (ms < 0)
		return std::string();
	long long s = (ms / 1000) % 86400;
	char b[16];
	sprintf(b, "%02d:%02d:%02d", (int)(s / 3600), (int)(s / 60 % 60), (int)(s % 60));
	return b;
}

// RFC 4180 style CSV with a BOM (spreadsheets read it as UTF-8) and CRLF.
// A text cell that a spreadsheet would read as a formula (starts with =, +,
// -, @, tab or CR) gets an apostrophe in front (review of PR #118, finding
// 4); numbers are written as they are.
class Csv {
public:
	explicit Csv(char sep) : sep_(sep), first_(true), s_("\xEF\xBB\xBF") {}
	Csv &cell(const std::string &v)
	{
		if (!v.empty() && std::string("=+-@\t\r").find(v[0]) != std::string::npos)
			return put("'" + v);
		return put(v);
	}
	Csv &cell(long long v) { return put(itos(v)); }
	Csv &cell(bool v) { return put(std::string(v ? "true" : "false")); }
	void end()
	{
		s_ += "\r\n";
		first_ = true;
	}
	const std::string &str() const { return s_; }
private:
	Csv &put(const std::string &v)
	{
		if (!first_)
			s_ += sep_;
		first_ = false;
		bool quote = v.find_first_of(std::string(1, sep_) + "\"\r\n") != std::string::npos;
		if (!quote) {
			s_ += v;
			return *this;
		}
		s_ += '"';
		for (size_t i = 0; i < v.size(); i++) {
			if (v[i] == '"')
				s_ += '"';
			s_ += v[i];
		}
		s_ += '"';
		return *this;
	}
	char sep_;
	bool first_;
	std::string s_;
};

void countCells(Csv &csv, const Counts &k)
{
	csv.cell(k.registered).cell(k.startPassed).cell(k.dns).cell(k.inForest).cell(k.finished).cell(k.dnf)
		.cell(k.dsq).cell(k.uncertain).cell(k.overdue);
}

std::string summaryCsv(const RosterModel &m, const SafetyContext &c, char sep)
{
	SummaryData d;
	summaryData(m, c, d);
	Csv csv(sep);
	csv.cell(std::string("group")).cell(std::string("name")).cell(std::string("leg"))
		.cell(std::string("registered")).cell(std::string("start_passed")).cell(std::string("dns"))
		.cell(std::string("in_forest")).cell(std::string("finished")).cell(std::string("dnf"))
		.cell(std::string("dsq")).cell(std::string("uncertain")).cell(std::string("overdue"));
	csv.end();
	csv.cell(std::string("total")).cell(std::string()).cell(std::string());
	countCells(csv, d.total);
	csv.end();
	for (size_t i = 0; i < m.classes.size(); i++) {
		if (m.classes[i].rows == 0)
			continue;
		csv.cell(std::string("class")).cell(m.classes[i].name);
		if (m.relay)
			csv.cell((long long)m.classes[i].leg);
		else
			csv.cell(std::string());
		countCells(csv, d.bySlot[i]);
		csv.end();
	}
	for (std::map<std::string, Counts>::const_iterator it = d.byCourse.begin(); it != d.byCourse.end(); ++it) {
		csv.cell(std::string("course")).cell(it->first).cell(std::string());
		countCells(csv, it->second);
		csv.end();
	}
	for (std::map<std::string, Counts>::const_iterator it = d.byStart.begin(); it != d.byStart.end(); ++it) {
		csv.cell(std::string("start")).cell(it->first).cell(std::string());
		countCells(csv, it->second);
		csv.end();
	}
	// The last seen point of those in the forest: the count in in_forest.
	for (std::map<std::string, long long>::const_iterator it = d.lastSeen.begin(); it != d.lastSeen.end(); ++it) {
		Counts k;
		k.inForest = it->second;
		csv.cell(std::string("last_seen")).cell(it->first).cell(std::string());
		csv.cell(std::string()).cell(std::string()).cell(std::string()).cell(k.inForest);
		for (int i = 0; i < 5; i++)
			csv.cell(std::string());
		csv.end();
	}
	return csv.str();
}

std::string lastSeenCsv(const RosterModel &m, const SafetyContext &c, char sep)
{
	SummaryData d;
	summaryData(m, c, d);
	Csv csv(sep);
	csv.cell(std::string("code")).cell(std::string("count"));
	csv.end();
	for (std::map<std::string, long long>::const_iterator it = d.lastSeen.begin(); it != d.lastSeen.end(); ++it) {
		csv.cell(it->first).cell(it->second);
		csv.end();
	}
	return csv.str();
}

std::string inForestCsv(const RosterModel &m, const std::vector<ForestItem> &items, char sep)
{
	Csv csv(sep);
	static const char *const HEAD[] = { "bib", "leg", "name", "club", "class", "course", "start_place",
		"start_time", "running_time", "last_code", "last_index", "last_time", "distance_m", "expected_finish",
		"card", "overdue", "limit_source", "uncertain", "uncertain_reason", "status_code", 0 };
	for (int i = 0; HEAD[i]; i++)
		if (m.relay || std::string(HEAD[i]) != "leg")
			csv.cell(std::string(HEAD[i]));
	csv.end();
	for (size_t k = 0; k < items.size(); k++) {
		const ForestItem &it = items[k];
		const RosterRow &r = m.rows[it.row];
		const RosterClass *rc = classOf(m, r);
		csv.cell((long long)r.bib);
		if (m.relay)
			csv.cell((long long)r.leg);
		csv.cell(r.name).cell(r.club).cell(rc ? rc->name : std::string()).cell(r.course).cell(r.startPlace);
		csv.cell(clockText(it.s.startClockMs))
			.cell(it.s.runningMs >= 0 ? rest::formatDuration(it.s.runningMs, 0, false) : std::string());
		if (r.lastSplit > 0) {
			csv.cell(r.lastCode > 0 ? itos(r.lastCode) : std::string()).cell((long long)r.lastSplit)
				.cell(clockText(r.lastClockMs));
			csv.cell(it.distanceM >= 0 ? itos(it.distanceM) : std::string());
		}
		else
			csv.cell(std::string()).cell(std::string()).cell(std::string()).cell(std::string());
		csv.cell(clockText(it.expectedMs));
		csv.cell(r.card > 0 ? itos(r.card) : std::string());
		csv.cell(it.s.overdue).cell(std::string(it.s.limitSource ? it.s.limitSource : ""));
		csv.cell(it.s.uncertain).cell(std::string(it.s.uncertainReason ? it.s.uncertainReason : ""));
		csv.cell(std::string(1, r.status));
		csv.end();
	}
	return csv.str();
}

std::string changeoverCsv(const RosterModel &m, const ChangeoverData &d, char sep)
{
	Csv csv(sep);
	if (d.list) {
		csv.cell(std::string("bib")).cell(std::string("leg")).cell(std::string("class"))
			.cell(std::string("name")).cell(std::string("club")).cell(std::string("reason"));
		csv.end();
		for (size_t k = 0; k < d.runners.size(); k++) {
			const RosterRow &r = m.rows[d.runners[k].first];
			const RosterClass *rc = classOf(m, r);
			csv.cell((long long)r.bib).cell((long long)r.leg).cell(rc ? rc->name : std::string())
				.cell(r.name).cell(r.club).cell(std::string(CHANGEOVER_RULES[d.runners[k].second]));
			csv.end();
		}
		return csv.str();
	}
	csv.cell(std::string("class")).cell(std::string("leg")).cell(std::string("waiting_before_start"))
		.cell(std::string("waiting_for_handover")).cell(std::string("finished_unchecked"))
		.cell(std::string("total"));
	csv.end();
	for (size_t i = 0; i < m.classes.size(); i++) {
		const ChangeoverSum &s = d.bySlot[i];
		if (s.total() == 0)
			continue;
		csv.cell(m.classes[i].name).cell((long long)m.classes[i].leg).cell(s.before).cell(s.waiting)
			.cell(s.finished).cell(s.total());
		csv.end();
	}
	return csv.str();
}

bool historyInterval(const HttpRequest &req, long long &intervalMs, int &status, std::string &errCode,
	std::string &message)
{
	intervalMs = 5 * 60000LL;
	const std::string *p = req.param("interval_min");
	if (p) {
		char *end = 0;
		long v = strtol(p->c_str(), &end, 10);
		if (p->empty() || *end || v < 1 || v > 60)
			return fail(400, "invalid_parameter", "interval_min must be 1..60.", status, errCode, message);
		intervalMs = v * 60000LL;
	}
	return true;
}

} // namespace

void writeSafetySummary(JsonWriter &w, const RosterModel &m, const SafetyContext &c)
{
	SummaryData d;
	summaryData(m, c, d);
	writeEnvelope(w, c);
	w.key("totals").beginObject();
	d.total.write(w);
	if (m.relay)
		w.field("teams_in_forest", (long long)d.teamsInForest.size());
	w.endObject();
	w.key("by_class").beginArray();
	for (size_t i = 0; i < m.classes.size(); i++) {
		const RosterClass &rc = m.classes[i];
		if (rc.rows == 0)
			continue;
		w.beginObject().field("class", rc.name);
		if (m.relay)
			w.field("leg", rc.leg);
		d.bySlot[i].write(w);
		w.endObject();
	}
	w.endArray();
	w.key("by_course").beginArray();
	for (std::map<std::string, Counts>::const_iterator it = d.byCourse.begin(); it != d.byCourse.end(); ++it) {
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
	for (std::map<std::string, Counts>::const_iterator it = d.byStart.begin(); it != d.byStart.end(); ++it) {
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
	for (std::map<std::string, long long>::const_iterator it = d.lastSeen.begin(); it != d.lastSeen.end(); ++it)
		w.beginObject().field("code", it->first).field("count", it->second).endObject();
	w.endArray();
}

void writeLastSeen(JsonWriter &w, const RosterModel &m, const SafetyContext &c)
{
	SummaryData d;
	summaryData(m, c, d);
	writeEnvelope(w, c);
	w.field("in_forest", d.total.inForest);
	w.key("by_last_seen").beginArray();
	for (std::map<std::string, long long>::const_iterator it = d.lastSeen.begin(); it != d.lastSeen.end(); ++it)
		w.beginObject().field("code", it->first).field("count", it->second).endObject();
	w.endArray();
}

bool writeInForest(JsonWriter &w, const RosterModel &m, const SafetyContext &c,
	const HttpRequest &req, int &status, std::string &errCode, std::string &message)
{
	std::vector<ForestItem> items;
	if (!collectInForest(m, c, req, items, status, errCode, message))
		return false;
	writeEnvelope(w, c);
	w.key("competitors").beginArray();
	for (size_t k = 0; k < items.size(); k++) {
		const ForestItem &it = items[k];
		const RosterRow &r = m.rows[it.row];
		const RosterClass *rc = classOf(m, r);
		const RowSafety &s = it.s;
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
			if (it.distanceM >= 0)
				w.field("distance_m", (long long)it.distanceM);
			else
				w.fieldNull("distance_m");
			w.endObject();
		} else {
			w.fieldNull("last_seen");
		}
		writeClock(w, "expected_finish", m, it.expectedMs, c.utcOffsetMin);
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
	w.field("count", (long long)items.size());
	status = 200;
	return true;
}

bool writeChangeover(JsonWriter &w, const RosterModel &m, const SafetyContext &c,
	const HttpRequest &req, int &status, std::string &errCode, std::string &message)
{
	ChangeoverData d;
	if (!changeoverData(m, c, req, d, status, errCode, message))
		return false;
	SafetyClock now = safetyClock(m, c);
	writeEnvelope(w, c);
	w.key("total").beginObject()
		.field("waiting_before_start", d.total.before)
		.field("waiting_for_handover", d.total.waiting)
		.field("finished_unchecked", d.total.finished)
		.field("total", d.total.total())
		.endObject();
	w.key("by_class").beginArray();
	for (std::map<int, ChangeoverSum>::const_iterator it = d.byClass.begin(); it != d.byClass.end(); ++it) {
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
		if (d.bySlot[i].total() == 0)
			continue;
		w.beginObject()
			.field("class", m.classes[i].name)
			.field("leg", m.classes[i].leg)
			.field("waiting_before_start", d.bySlot[i].before)
			.field("waiting_for_handover", d.bySlot[i].waiting)
			.field("finished_unchecked", d.bySlot[i].finished)
			.endObject();
	}
	w.endArray();
	if (d.list) {
		w.key("runners").beginArray();
		for (size_t k = 0; k < d.runners.size(); k++) {
			const RosterRow &r = m.rows[d.runners[k].first];
			const RosterClass *rc = classOf(m, r);
			w.beginObject()
				.field("bib", r.bib)
				.field("leg", r.leg)
				.field("class", rc ? rc->name : std::string())
				.field("name", r.name)
				.field("club", r.club)
				.field("reason", CHANGEOVER_RULES[d.runners[k].second])
				.endObject();
		}
		w.endArray();
	}
	status = 200;
	return true;
}

void safetyHistory(const RosterModel &m, const SafetyContext &c, long long intervalMs,
	std::vector<HistoryPoint> &points, long long &unknownExits)
{
	points.clear();
	unknownExits = 0;
	if (intervalMs <= 0)
		intervalMs = 5 * 60000LL;
	SafetyClock now = safetyClock(m, c);
	long long nowClock = now.nowClockMs;
	// The latest status event of each competitor or runner: when a dnf or
	// dsq was recorded (the program does not keep the time of a status).
	std::map<std::pair<int, int>, const Event *> lastStatus;
	if (c.statusEvents)
		for (size_t i = 0; i < c.statusEvents->size(); i++) {
			const Event &e = (*c.statusEvents)[i];
			if (e.type == EVENT_STATUS)
				lastStatus[std::make_pair(e.record, e.leg)] = &e;
		}
	// Times relative to now (<= 0), so that a night race over midnight works.
	std::vector<std::pair<long long, long long> > spans;   // start, exit (1 = still in the forest)
	long long first = 0;
	for (size_t i = 0; i < m.rows.size(); i++) {
		const RosterRow &r = m.rows[i];
		RowSafety s = assessRow(r, classOf(m, r), now, c.params);
		if (s.state == SAFETY_NOT_COUNTED || s.state == SAFETY_DNS || s.state == SAFETY_NOT_STARTED ||
			s.startClockMs < 0 || !s.startPassed)
			continue;
		long long start = -now.since(s.startClockMs);
		long long exit = 1;
		if (s.state == SAFETY_FINISHED) {
			long long f = r.finishClockMs >= 0 ? r.finishClockMs :
				(r.resultMs > 0 ? (s.startClockMs + r.resultMs) % DAY_MS : -1);
			exit = f >= 0 ? -now.since(f) : start;
		}
		else if (s.state == SAFETY_DNF || s.state == SAFETY_DSQ) {
			std::map<std::pair<int, int>, const Event *>::const_iterator it =
				lastStatus.find(std::make_pair(r.record, r.leg));
			long long t = -1;
			if (it != lastStatus.end() && (it->second->status == 'K' || it->second->status == 'H')) {
				const Event &e = *it->second;
				t = e.clockMs >= 0 ? e.clockMs :
					((e.recordedAtMs + (long long)c.utcOffsetMin * 60000) % DAY_MS + DAY_MS) % DAY_MS;
			}
			else {
				// Not in the buffer any more: the last observation, or the start.
				unknownExits++;
				t = r.lastClockMs >= 0 ? r.lastClockMs : s.startClockMs;
			}
			exit = -now.since(t);
		}
		if (exit != 1 && exit > 0)
			exit = 0;
		spans.push_back(std::make_pair(start, exit));
		if (start < first)
			first = start;
	}
	// Points from the first start to now, at most 1000 (the newest kept).
	long long steps = (-first + intervalMs - 1) / intervalMs;
	if (steps > 999)
		steps = 999;
	for (long long k = steps; k >= 0; k--) {
		long long t = -k * intervalMs;
		long long n = 0;
		for (size_t i = 0; i < spans.size(); i++)
			if (spans[i].first <= t && (spans[i].second == 1 || spans[i].second > t))
				n++;
		HistoryPoint p;
		p.clockMs = ((nowClock + t) % DAY_MS + DAY_MS) % DAY_MS;
		p.inForest = n;
		points.push_back(p);
	}
}

bool writeHistory(JsonWriter &w, const RosterModel &m, const SafetyContext &c, const HttpRequest &req,
	int &status, std::string &errCode, std::string &message)
{
	long long interval;
	if (!historyInterval(req, interval, status, errCode, message))
		return false;
	std::vector<HistoryPoint> pts;
	long long unknown = 0;
	safetyHistory(m, c, interval, pts, unknown);
	writeEnvelope(w, c);
	w.field("interval_min", interval / 60000);
	w.field("unknown_exits", unknown);
	w.key("points").beginArray();
	for (size_t i = 0; i < pts.size(); i++) {
		w.beginObject();
		writeClock(w, "time", m, pts[i].clockMs, c.utcOffsetMin);
		w.field("in_forest", pts[i].inForest);
		w.endObject();
	}
	w.endArray();
	status = 200;
	return true;
}

namespace {

HandlerResult csvResult(const std::string &body, const char *name)
{
	HandlerResult r;
	r.body = body;
	r.contentType = "text/csv; charset=utf-8";
	r.filename = name;
	return r;
}

} // namespace

HandlerResult handleSafety(RouteId id, const HttpRequest &req, const RosterModel *m,
	const SafetyContext &c, JsonWriter &out)
{
	// format=csv for the search organisation (V-TUR-7); the separator is
	// a semicolon (spreadsheets in Finnish), delimiter=comma for a comma.
	bool csv = false;
	char sep = ';';
	const std::string *f = req.param("format");
	if (f) {
		if (*f == "csv")
			csv = true;
		else if (*f != "json")
			return HandlerResult::fail(400, "invalid_parameter", "format must be json or csv.");
	}
	const std::string *dl = req.param("delimiter");
	if (dl) {
		if (*dl == "comma")
			sep = ',';
		else if (*dl != "semicolon")
			return HandlerResult::fail(400, "invalid_parameter", "delimiter must be semicolon or comma.");
	}
	if (!m)
		return HandlerResult::fail(503, "not_ready", "The competition model is not built yet.");
	int status = 200;
	std::string code, message;
	switch (id) {
	case R_V1_SAFETY_SUMMARY:
		if (csv)
			return csvResult(summaryCsv(*m, c, sep), "safety-summary.csv");
		writeSafetySummary(out, *m, c);
		return HandlerResult();
	case R_V1_SAFETY_LAST_SEEN:
		if (csv)
			return csvResult(lastSeenCsv(*m, c, sep), "safety-last-seen.csv");
		writeLastSeen(out, *m, c);
		return HandlerResult();
	case R_V1_SAFETY_IN_FOREST:
		if (csv) {
			std::vector<ForestItem> items;
			if (!collectInForest(*m, c, req, items, status, code, message))
				return HandlerResult::fail(status, code.c_str(), message);
			return csvResult(inForestCsv(*m, items, sep), "safety-in-forest.csv");
		}
		if (!writeInForest(out, *m, c, req, status, code, message))
			return HandlerResult::fail(status, code.c_str(), message);
		return HandlerResult();
	case R_V1_SAFETY_CHANGEOVER:
		if (!m->relay)
			return HandlerResult::fail(400, "relay_only", "The changeover area exists only in relays.");
		if (csv) {
			ChangeoverData d;
			if (!changeoverData(*m, c, req, d, status, code, message))
				return HandlerResult::fail(status, code.c_str(), message);
			return csvResult(changeoverCsv(*m, d, sep), "safety-changeover.csv");
		}
		if (!writeChangeover(out, *m, c, req, status, code, message))
			return HandlerResult::fail(status, code.c_str(), message);
		return HandlerResult();
	case R_V1_SAFETY_HISTORY: {
		if (csv) {
			long long interval;
			if (!historyInterval(req, interval, status, code, message))
				return HandlerResult::fail(status, code.c_str(), message);
			std::vector<HistoryPoint> pts;
			long long unknown = 0;
			safetyHistory(*m, c, interval, pts, unknown);
			Csv t(sep);
			t.cell(std::string("time")).cell(std::string("in_forest"));
			t.end();
			for (size_t i = 0; i < pts.size(); i++) {
				t.cell(clockText(pts[i].clockMs)).cell(pts[i].inForest);
				t.end();
			}
			return csvResult(t.str(), "safety-history.csv");
		}
		if (!writeHistory(out, *m, c, req, status, code, message))
			return HandlerResult::fail(status, code.c_str(), message);
		return HandlerResult();
	}
	default:
		return HandlerResult::fail(404, "not_found", "Unknown path.");
	}
}

} // namespace rest
