// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestApp.h.

#include "RestCis.h"

#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include "RestStandings.h"

namespace rest {

namespace {

const long long DAY_MS = 86400000LL;

void fieldText(JsonWriter &w, const char *k, const std::string &s)
{
	if (s.empty())
		w.fieldNull(k);
	else
		w.field(k, s);
}

void fieldMs(JsonWriter &w, const char *k, long long ms)
{
	if (ms < 0)
		w.fieldNull(k);
	else
		w.field(k, ms);
}

void fieldRank(JsonWriter &w, const char *k, int rank)
{
	if (rank > 0)
		w.field(k, rank);
	else
		w.fieldNull(k);
}

// "time_ms" and "time" of a duration (null for -1).
void fieldTime(JsonWriter &w, const ClassModel &m, const char *msKey, const char *textKey, long long ms)
{
	fieldMs(w, msKey, ms);
	fieldText(w, textKey, ms >= 0 ? rest::formatDuration(ms, m.timeDecimals, false) : std::string());
}

void fieldGap(JsonWriter &w, const ClassModel &m, const char *msKey, const char *textKey, long long ms)
{
	fieldMs(w, msKey, ms);
	fieldText(w, textKey, ms >= 0 ? rest::formatDuration(ms, m.timeDecimals, true) : std::string());
}

std::string clockIso(const ClassModel &m, long long clockMs, int utcOffsetMin)
{
	if (clockMs < 0 || m.year <= 0)
		return std::string();
	return rest::isoLocalTime(rest::LocalTime::at(m.year, m.month, m.day, clockMs), utcOffsetMin);
}

long long wrapDay(long long ms)
{
	ms %= DAY_MS;
	return ms < 0 ? ms + DAY_MS : ms;
}

// Signed difference a - b of two clock times of the day, in -12 h..12 h.
long long clockDiff(long long a, long long b)
{
	long long d = wrapDay(a - b);
	return d > DAY_MS / 2 ? d - DAY_MS : d;
}

long long nowLocal(const CisContext &c)
{
	return rest::msOfDay(c.nowMs + (long long)c.utcOffsetMin * 60000LL);
}

// Time between two visible positions of a row; fromPos -1 = the start.
// In a relay the times are team times, so a leg from the start is taken
// from the runner's start clock and the clock time at the point. -1 if not
// known.
long long legElapsed(const ModelRow &r, const VisiblePoints &v, int fromPos, int toPos, bool relay)
{
	const ModelPoint &to = r.points[v.modelPoint[toPos]];
	if (fromPos >= 0) {
		long long a = r.points[v.modelPoint[fromPos]].timeMs;
		if (a < 0 || to.timeMs < 0 || to.timeMs < a)
			return -1;
		return to.timeMs - a;
	}
	if (!relay)
		return to.timeMs;
	if (to.clockMs < 0 || r.startClockMs < 0)
		return -1;
	return wrapDay(to.clockMs - r.startClockMs);
}

bool running(const ModelRow &r)
{
	return rest::statusGroup(r.status) == STATUS_GROUP_RUNNING;
}

struct StartLess {
	const ClassModel *m;
	bool operator()(int a, int b) const
	{
		long long sa = m->rows[a].startClockMs, sb = m->rows[b].startClockMs;
		if (sa < 0)
			sa = DAY_MS;   // unknown start last
		if (sb < 0)
			sb = DAY_MS;
		if (sa != sb)
			return sa < sb;
		return m->rows[a].bib < m->rows[b].bib;
	}
};

// Class, leg and identity fields of a row in the multi-class answers.
void writeIdentity(JsonWriter &w, const ClassModel &m, const ModelRow &row, bool relay)
{
	w.field("class", m.className);
	if (relay)
		w.field("leg", m.leg + 1);
	w.field("bib", row.bib);
	w.field("name", row.name);
	fieldText(w, "club", row.club);
	if (relay) {
		w.key("team").beginObject();
		fieldText(w, "name", row.teamName);
		w.field("number", row.teamNo);
		w.endObject();
	}
}

void writeLastPassed(JsonWriter &w, const ClassModel &m, const VisiblePoints &v, const ModelRow &row,
	int pos)
{
	if (pos < 0) {
		w.fieldNull("last_passed");
		return;
	}
	long long t = row.points[v.modelPoint[pos]].timeMs;
	w.key("last_passed").beginObject()
		.field("point", v.splits[pos].point)
		.field("index", v.splits[pos].index);
	fieldTime(w, m, "time_ms", "time", t);
	w.endObject();
}

std::vector<std::string> splitList(const std::string &s)
{
	std::vector<std::string> out;
	size_t pos = 0;
	while (pos <= s.size()) {
		size_t c = s.find(',', pos);
		if (c == std::string::npos)
			c = s.size();
		std::string item = s.substr(pos, c - pos);
		if (!item.empty())
			out.push_back(item);
		pos = c + 1;
	}
	return out;
}

bool parseInt(const std::string &s, long long min, long long max, long long &out)
{
	if (s.empty() || s.size() > 9)
		return false;
	long long v = 0;
	for (size_t i = 0; i < s.size(); i++) {
		if (s[i] < '0' || s[i] > '9')
			return false;
		v = v * 10 + (s[i] - '0');
	}
	if (v < min || v > max)
		return false;
	out = v;
	return true;
}

std::string codeText(int code)
{
	char b[16];
	sprintf(b, "%d", code);
	return b;
}

bool wanted(const ControlQuery &q, int classIdx)
{
	return q.classIdx.empty() ||
		std::find(q.classIdx.begin(), q.classIdx.end(), classIdx) != q.classIdx.end();
}

// Positions of the code's passes among the visible split points (the
// finish is not a control).
std::vector<int> codePositions(const VisiblePoints &v, int code)
{
	std::vector<int> out;
	std::string c = codeText(code);
	for (size_t k = 0; k < v.splits.size(); k++)
		if (v.modelPoint[k] != 0 && v.splits[k].code == c)
			out.push_back((int)k);
	return out;
}

} // namespace

// ---------------------------------------------------------------------

VisiblePoints visiblePointsOf(const ClassModel &m, int limit)
{
	VisiblePoints v;
	v.splits = buildSplits(m.splitDefs, m.courses, m.distance, limit);
	for (size_t i = 0; i < v.splits.size(); i++) {
		int idx = v.splits[i].index;
		v.modelPoint.push_back(idx >= m.pointCount ? 0 : idx);
	}
	return v;
}

int lastPassedPos(const ClassModel &m, const VisiblePoints &v, int row)
{
	const ModelRow &r = m.rows[row];
	int last = -1;
	for (size_t k = 0; k < v.splits.size(); k++) {
		int mp = v.modelPoint[k];
		if (mp < (int)r.points.size() && r.points[mp].timeMs >= 0)
			last = (int)k;
	}
	return last;
}

bool onCourse(const ClassModel &m, int row, long long nowLocalMs)
{
	const ModelRow &r = m.rows[row];
	if (!r.counted || !running(r) || r.points.empty() || r.points[0].timeMs >= 0)
		return false;
	for (size_t i = 1; i < r.points.size(); i++)
		if (r.points[i].timeMs >= 0)
			return true;
	return r.startClockMs >= 0 && r.startClockMs <= nowLocalMs;
}

std::vector<int> smartOrder(const ClassModel &m, const VisiblePoints &v, long long nowLocalMs)
{
	(void)nowLocalMs;
	size_t n = m.rows.size();
	std::vector<int> out;
	std::vector<bool> placed(n, false);
	if (!m.order.empty()) {
		for (size_t i = 0; i < m.order[0].size(); i++) {
			int r = m.order[0][i];
			if (m.rows[r].counted) {
				out.push_back(r);
				placed[r] = true;
			}
		}
	}
	std::vector<int> last(n, -1);
	for (size_t r = 0; r < n; r++)
		last[r] = lastPassedPos(m, v, (int)r);
	for (int k = (int)v.splits.size() - 1; k >= 0; k--) {
		int mp = v.modelPoint[k];
		if (mp <= 0 || mp >= (int)m.order.size())
			continue;
		const std::vector<int> &ranked = m.order[mp];
		for (size_t i = 0; i < ranked.size(); i++) {
			int r = ranked[i];
			const ModelRow &row = m.rows[r];
			if (placed[r] || last[r] != k || !row.counted || !running(row))
				continue;
			int rank = row.rank[mp];
			size_t j = 0;
			while (j < out.size()) {
				int o = m.rows[out[j]].rank[mp];
				if (o > 0 && o > rank)
					break;
				j++;
			}
			out.insert(out.begin() + j, r);
			placed[r] = true;
		}
	}
	std::vector<int> rest;
	for (size_t r = 0; r < n; r++) {
		const ModelRow &row = m.rows[r];
		if (!placed[r] && row.counted && running(row))
			rest.push_back((int)r);
	}
	StartLess less;
	less.m = &m;
	std::sort(rest.begin(), rest.end(), less);
	out.insert(out.end(), rest.begin(), rest.end());
	return out;
}

// ---------------------------------------------------------------------

ArrivalEstimator::ArrivalEstimator(const ClassModel &m, const VisiblePoints &v, int minSamples, bool relay)
	: m_(m), v_(v), minSamples_(minSamples > 0 ? minSamples : 1), relay_(relay), paceReady_(false)
{
}

long long ArrivalEstimator::elapsed(const ModelRow &r, int fromPos, int toPos) const
{
	return legElapsed(r, v_, fromPos, toPos, relay_);
}

Estimate ArrivalEstimator::pair(int fromPos, int toPos) const
{
	std::pair<int, int> key(fromPos, toPos);
	std::map<std::pair<int, int>, Estimate>::const_iterator it = cache_.find(key);
	if (it != cache_.end())
		return it->second;
	int mpTo = v_.modelPoint[toPos];
	long dTo = v_.splits[toPos].distanceM;
	long dFrom = fromPos < 0 ? 0 : v_.splits[fromPos].distanceM;
	long dist = (dTo >= 0 && dFrom >= 0 && dTo > dFrom) ? dTo - dFrom : 0;
	int mpFrom = fromPos < 0 ? -1 : v_.modelPoint[fromPos];
	std::vector<long long> legs;
	for (size_t r = 0; r < m_.rows.size(); r++) {
		const ModelRow &row = m_.rows[r];
		if (row.points[mpTo].rankKey < 0 || (mpFrom >= 0 && row.points[mpFrom].rankKey < 0))
			continue;   // an accepted time at both points
		long long leg = elapsed(row, fromPos, toPos);
		if (leg > 0)
			legs.push_back(leg);
	}
	if (!paceReady_) {
		// Pace of the class: each row's time from the start to its furthest
		// accepted visible point with a known distance.
		for (size_t r = 0; r < m_.rows.size(); r++) {
			const ModelRow &row = m_.rows[r];
			for (int k = (int)v_.splits.size() - 1; k >= 0; k--) {
				if (row.points[v_.modelPoint[k]].rankKey < 0 || v_.splits[k].distanceM <= 0)
					continue;
				long long whole = elapsed(row, -1, k);
				if (whole > 0)
					pace_.push_back(PaceSample(whole, v_.splits[k].distanceM));
				break;
			}
		}
		paceReady_ = true;
	}
	std::vector<PaceSample> &pace = pace_;
	Estimate e = estimateLeg(legs, minSamples_, pace, dist);
	cache_[key] = e;
	return e;
}

ArrivalEstimate ArrivalEstimator::at(int row, int toPos) const
{
	ArrivalEstimate a;
	if (toPos < 0 || toPos >= (int)v_.splits.size())
		return a;
	const ModelRow &r = m_.rows[row];
	int mpTo = v_.modelPoint[toPos];
	if (mpTo >= (int)r.points.size() || r.points[mpTo].timeMs >= 0)
		return a;
	int from = -1;
	for (int k = 0; k < toPos; k++)
		if (r.points[v_.modelPoint[k]].timeMs >= 0)
			from = k;
	a.fromPos = from;
	a.toPos = toPos;
	a.estimate = pair(from, toPos);
	if (a.estimate.duration < 0)
		return a;
	a.valid = true;
	a.durationMs = a.estimate.duration;
	const ModelPoint *fp = from >= 0 ? &r.points[v_.modelPoint[from]] : 0;
	if (fp)
		a.timeMs = fp->timeMs + a.durationMs;
	else if (!relay_)
		a.timeMs = a.durationMs;
	if (fp && fp->clockMs >= 0)
		a.clockMs = wrapDay(fp->clockMs + a.durationMs);
	else if (!fp && r.startClockMs >= 0)
		a.clockMs = wrapDay(r.startClockMs + a.durationMs);
	else if (!relay_ && r.startClockMs >= 0 && a.timeMs >= 0)
		a.clockMs = wrapDay(r.startClockMs + a.timeMs);
	if (a.timeMs >= 0) {
		std::map<int, std::vector<long long> >::iterator it = sortedTimes_.find(mpTo);
		if (it == sortedTimes_.end()) {
			std::vector<long long> t;
			for (size_t i = 0; i < m_.rows.size(); i++) {
				const ModelRow &o = m_.rows[i];
				if (mpTo < (int)o.points.size() && o.points[mpTo].rankKey >= 0 && o.points[mpTo].timeMs >= 0)
					t.push_back(o.points[mpTo].timeMs);
			}
			std::sort(t.begin(), t.end());
			it = sortedTimes_.insert(std::make_pair(mpTo, t)).first;
		}
		a.virtualRank = virtualRank(it->second, a.timeMs);
	}
	return a;
}

ArrivalEstimate ArrivalEstimator::next(int row) const
{
	int last = lastPassedPos(m_, v_, row);
	return at(row, last + 1);
}

void writeExpected(JsonWriter &w, const ClassModel &m, const VisiblePoints &v,
	const ArrivalEstimate &e, int utcOffsetMin)
{
	if (e.toPos < 0) {
		w.fieldNull("expected");
		return;
	}
	w.key("expected").beginObject()
		.field("point", v.splits[e.toPos].point)
		.field("index", v.splits[e.toPos].index)
		.field("from", e.fromPos >= 0 ? v.splits[e.fromPos].point : std::string("start"));
	fieldTime(w, m, "time_ms", "time", e.timeMs);
	fieldMs(w, "duration_ms", e.durationMs);
	fieldText(w, "clock_time", clockIso(m, e.clockMs, utcOffsetMin));
	fieldRank(w, "rank", e.virtualRank);
	w.field("estimate_method", estimateMethodName(e.estimate.method));
	w.field("estimate_samples", e.estimate.samples);
	w.endObject();
}

// ---------------------------------------------------------------------

void writeRowExtra(JsonWriter &w, const ClassModel &m, const ModelRow &row, bool relay)
{
	const RowExtra &x = row.extra;
	fieldText(w, "subclass", x.subclass);
	if (x.heat > 0)
		w.field("heat", x.heat);
	else
		w.fieldNull("heat");
	fieldText(w, "course", x.course);
	w.field("vip", x.vip);
	if (!x.shootings.empty()) {
		int total = 0;
		w.key("shootings").beginObject();
		w.key("misses").beginArray();
		for (size_t i = 0; i < x.shootings.size(); i++) {
			char c = x.shootings[i];
			if (c >= '0' && c <= '9') {
				w.value(c - '0');
				total += c - '0';
			} else
				w.null();
		}
		w.endArray();
		w.field("total", total);
		w.endObject();
	} else
		w.fieldNull("shootings");
	fieldMs(w, "points", x.points);
	if (m.hasTotals) {
		w.key("total").beginObject();
		fieldTime(w, m, "time_ms", "time", x.totalMs);
		fieldRank(w, "rank", row.totalRank);
		fieldGap(w, m, "behind_ms", "behind", row.totalRank > 0 ? row.totalGapMs : -1);
		w.endObject();
	}
	if (m.pursuit)
		fieldGap(w, m, "start_behind_ms", "start_behind", x.pursuitBehindMs);
	if (relay) {
		w.key("leg_result").beginObject();
		fieldTime(w, m, "time_ms", "time", x.legTimeMs);
		fieldRank(w, "rank", row.legRank);
		fieldGap(w, m, "behind_ms", "behind", row.legRank > 0 ? row.legGapMs : -1);
		w.endObject();
	}
}

void writeCompetitorExtra(JsonWriter &w, const ClassModel &m, const ModelRow &row)
{
	const RowExtra &x = row.extra;
	fieldTime(w, m, "personal_best_ms", "personal_best", x.personalBestMs);
	fieldTime(w, m, "target_ms", "target", x.targetMs);
	if (!x.ranking.empty() || x.drawGroup > 0) {
		w.key("ranking").beginObject();
		w.key("points").beginArray();
		for (size_t i = 0; i < x.ranking.size(); i++)
			w.value(x.ranking[i]);
		w.endArray();
		if (x.drawGroup > 0)
			w.field("draw_group", x.drawGroup);
		else
			w.fieldNull("draw_group");
		w.endObject();
	} else
		w.fieldNull("ranking");
	fieldText(w, "title", x.title);
}

// ---------------------------------------------------------------------

bool parseControlQuery(const std::string &code, const HttpRequest &req,
	const std::vector<std::string> &classNames, bool expected, ControlQuery &q, int &status,
	std::string &errCode, std::string &message)
{
	q = ControlQuery();
	long long v;
	if (!parseInt(code, 1, 999999, v)) {
		status = 400;
		errCode = "invalid_parameter";
		message = "The control code must be a number 1..999999.";
		return false;
	}
	q.code = (int)v;
	const std::string *p = req.param("classes");
	if (p) {
		std::vector<std::string> items = splitList(*p);
		if (items.empty()) {
			status = 400;
			errCode = "invalid_parameter";
			message = "classes must list class names or ids.";
			return false;
		}
		for (size_t i = 0; i < items.size(); i++) {
			int idx = findClass(classNames, items[i]);
			if (idx < 0) {
				status = 404;
				errCode = "class_not_found";
				message = "Unknown class: " + items[i];
				return false;
			}
			q.classIdx.push_back(idx);
		}
	}
	p = req.param("window_s");
	if (p) {
		if (!expected || !parseInt(*p, 1, 86400, v)) {
			status = 400;
			errCode = "invalid_parameter";
			message = expected ? "window_s must be 1..86400." : "window_s is only for expected.";
			return false;
		}
		q.windowS = v;
	}
	return true;
}

namespace {

struct Approaching {
	const ClassModel *m;
	int row;
	int last;
	ArrivalEstimate e;
	VisiblePoints v;
	long long aheadMs;      // expected clock - now; only with e.valid and a clock
	bool timed;
};

struct ApproachLess {
	bool operator()(const Approaching &a, const Approaching &b) const
	{
		if (a.timed != b.timed)
			return a.timed;
		if (a.timed && a.aheadMs != b.aheadMs)
			return a.aheadMs < b.aheadMs;
		if (a.m->classIdx != b.m->classIdx)
			return a.m->classIdx < b.m->classIdx;
		if (a.m->leg != b.m->leg)
			return a.m->leg < b.m->leg;
		return a.m->rows[a.row].bib < b.m->rows[b.row].bib;
	}
};

} // namespace

void writeControlExpected(JsonWriter &w, const std::vector<const ClassModel *> &models,
	const ControlQuery &q, const CisContext &c)
{
	long long now = nowLocal(c);
	std::vector<Approaching> items;
	for (size_t i = 0; i < models.size(); i++) {
		const ClassModel &m = *models[i];
		if (!wanted(q, m.classIdx))
			continue;
		VisiblePoints v = visiblePointsOf(m, c.visibilityLimit);
		std::vector<int> pos = codePositions(v, q.code);
		if (pos.empty())
			continue;
		ArrivalEstimator est(m, v, c.minSamples, c.relay);
		for (size_t r = 0; r < m.rows.size(); r++) {
			if (!onCourse(m, (int)r, now))
				continue;
			int last = lastPassedPos(m, v, (int)r);
			for (size_t k = 0; k < pos.size(); k++) {
				if (last >= pos[k])
					continue;   // passed (or went past without a time)
				Approaching a;
				a.m = &m;
				a.row = (int)r;
				a.last = last;
				a.e = est.at((int)r, pos[k]);
				a.v = v;
				a.timed = a.e.valid && a.e.clockMs >= 0;
				a.aheadMs = a.timed ? clockDiff(a.e.clockMs, now) : 0;
				if (q.windowS < 0 || (a.timed && a.aheadMs <= q.windowS * 1000))
					items.push_back(a);
				break;
			}
		}
	}
	std::stable_sort(items.begin(), items.end(), ApproachLess());
	w.key("control").beginObject().field("code", q.code).endObject();
	if (q.windowS >= 0)
		w.field("window_s", q.windowS);
	else
		w.fieldNull("window_s");
	w.field("count", (int)items.size());
	w.key("rows").beginArray();
	for (size_t i = 0; i < items.size(); i++) {
		const Approaching &a = items[i];
		const ModelRow &row = a.m->rows[a.row];
		w.beginObject();
		writeIdentity(w, *a.m, row, c.relay);
		fieldText(w, "start_time", clockIso(*a.m, row.startClockMs, c.utcOffsetMin));
		writeLastPassed(w, *a.m, a.v, row, a.last);
		writeExpected(w, *a.m, a.v, a.e, c.utcOffsetMin);
		if (a.timed)
			w.field("expected_in_s", a.aheadMs / 1000);
		else
			w.fieldNull("expected_in_s");
		w.endObject();
	}
	w.endArray();
}

void writeControlBest(JsonWriter &w, const std::vector<const ClassModel *> &models,
	const ControlQuery &q, const CisContext &c)
{
	w.key("control").beginObject().field("code", q.code).endObject();
	w.key("classes").beginArray();
	for (size_t i = 0; i < models.size(); i++) {
		const ClassModel &m = *models[i];
		if (!wanted(q, m.classIdx))
			continue;
		VisiblePoints v = visiblePointsOf(m, c.visibilityLimit);
		std::vector<int> pos = codePositions(v, q.code);
		for (size_t k = 0; k < pos.size(); k++) {
			int p = pos[k];
			int mp = v.modelPoint[p];
			const std::vector<int> empty;
			const std::vector<int> &ord = mp < (int)m.order.size() ? m.order[mp] : empty;
			w.beginObject();
			w.field("class", m.className);
			if (c.relay)
				w.field("leg", m.leg + 1);
			w.field("point", v.splits[p].point).field("index", v.splits[p].index);
			fieldText(w, "name", v.splits[p].name);
			w.field("passed", (int)ord.size());
			long long best = ord.empty() ? -1 : m.rows[ord[0]].points[mp].timeMs;
			fieldTime(w, m, "best_time_ms", "best_time", best);
			w.key("leaders").beginArray();
			for (size_t j = 0; j < ord.size() && m.rows[ord[j]].rank[mp] == 1; j++) {
				const ModelRow &row = m.rows[ord[j]];
				w.beginObject().field("bib", row.bib).field("name", row.name);
				fieldText(w, "club", row.club);
				fieldTime(w, m, "time_ms", "time", row.points[mp].timeMs);
				w.endObject();
			}
			w.endArray();
			// Best leg from the previous visible point (or the start).
			int from = p - 1;
			int bestRow = -1;
			long long bestLeg = -1;
			for (size_t j = 0; j < ord.size(); j++) {
				long long leg = legElapsed(m.rows[ord[j]], v, from, p, c.relay);
				if (leg > 0 && (bestLeg < 0 || leg < bestLeg ||
					(leg == bestLeg && m.rows[ord[j]].bib < m.rows[bestRow].bib))) {
					bestLeg = leg;
					bestRow = ord[j];
				}
			}
			if (bestRow >= 0) {
				const ModelRow &row = m.rows[bestRow];
				w.key("best_leg").beginObject()
					.field("from", from >= 0 ? v.splits[from].point : std::string("start"));
				fieldTime(w, m, "time_ms", "time", bestLeg);
				w.field("bib", row.bib).field("name", row.name);
				fieldText(w, "club", row.club);
				w.endObject();
			} else
				w.fieldNull("best_leg");
			w.endObject();
		}
	}
	w.endArray();
}

bool controlUsed(const std::vector<const ClassModel *> &models, const ControlQuery &q, int visibilityLimit)
{
	for (size_t i = 0; i < models.size(); i++) {
		if (!wanted(q, models[i]->classIdx))
			continue;
		if (!codePositions(visiblePointsOf(*models[i], visibilityLimit), q.code).empty())
			return true;
	}
	return false;
}

// ---------------------------------------------------------------------

bool parseCompareQuery(const HttpRequest &req, bool relay, int &bibA, int &bibB, int &leg,
	std::string &message)
{
	const std::string *p = req.param("bibs");
	std::vector<std::string> items;
	if (p)
		items = splitList(*p);
	long long a, b;
	if (items.size() != 2 || !parseInt(items[0], 1, 999999, a) || !parseInt(items[1], 1, 999999, b)) {
		message = "bibs must be two bib numbers: bibs=a,b.";
		return false;
	}
	if (a == b) {
		message = "bibs must be two different bib numbers.";
		return false;
	}
	bibA = (int)a;
	bibB = (int)b;
	leg = 0;
	p = req.param("leg");
	if (relay) {
		long long l;
		if (!p || !parseInt(*p, 1, 99, l)) {
			message = "In a relay leg=n (1..99) is required.";
			return false;
		}
		leg = (int)l;
	} else if (p) {
		message = "leg is only for relay competitions.";
		return false;
	}
	return true;
}

namespace {

void writeCompared(JsonWriter &w, const ClassModel &m, int r, bool relay)
{
	const ModelRow &row = m.rows[r];
	w.beginObject();
	writeIdentity(w, m, row, relay);
	bool finished = !row.points.empty() && row.points[0].timeMs >= 0;
	w.field("status", rest::iofStatus(row.status, finished));
	w.field("status_code", std::string(1, row.status ? row.status : '-'));
	long long t = finished ? row.points[0].timeMs : -1;
	fieldTime(w, m, "time_ms", "time", t);
	fieldRank(w, "rank", row.rank.empty() ? 0 : row.rank[0]);
	w.endObject();
}

} // namespace

void writeCompare(JsonWriter &w, const ClassModel &ma, int ra, const ClassModel &mb, int rb,
	const CisContext &c)
{
	VisiblePoints va = visiblePointsOf(ma, c.visibilityLimit);
	VisiblePoints vb = visiblePointsOf(mb, c.visibilityLimit);
	std::vector<std::pair<int, int> > common;
	for (size_t i = 0; i < va.splits.size(); i++)
		for (size_t j = 0; j < vb.splits.size(); j++)
			if (va.splits[i].point == vb.splits[j].point) {
				common.push_back(std::make_pair((int)i, (int)j));
				break;
			}
	const ModelRow &a = ma.rows[ra];
	const ModelRow &b = mb.rows[rb];
	w.key("competitors").beginArray();
	writeCompared(w, ma, ra, c.relay);
	writeCompared(w, mb, rb, c.relay);
	w.endArray();
	w.field("same_class", ma.classIdx == mb.classIdx && ma.leg == mb.leg);
	w.field("common_points", (int)common.size());
	w.key("points").beginArray();
	for (size_t k = 0; k < common.size(); k++) {
		int pa = common[k].first, pb = common[k].second;
		long long ta = a.points[va.modelPoint[pa]].timeMs;
		long long tb = b.points[vb.modelPoint[pb]].timeMs;
		long long la = legElapsed(a, va, k > 0 ? common[k - 1].first : -1, pa, c.relay);
		long long lb = legElapsed(b, vb, k > 0 ? common[k - 1].second : -1, pb, c.relay);
		w.beginObject()
			.field("point", va.splits[pa].point)
			.field("from", k > 0 ? va.splits[common[k - 1].first].point : std::string("start"));
		fieldText(w, "name", va.splits[pa].name);
		w.key("time_ms").beginArray();
		if (ta >= 0) w.value(ta); else w.null();
		if (tb >= 0) w.value(tb); else w.null();
		w.endArray();
		w.key("rank").beginArray();
		int rka = a.rank.empty() ? 0 : a.rank[va.modelPoint[pa]];
		int rkb = b.rank.empty() ? 0 : b.rank[vb.modelPoint[pb]];
		if (rka > 0) w.value(rka); else w.null();
		if (rkb > 0) w.value(rkb); else w.null();
		w.endArray();
		if (ta >= 0 && tb >= 0) {
			w.field("diff_ms", tb - ta);
			w.field("diff", formatDuration(tb - ta, ma.timeDecimals, true));
		} else {
			w.fieldNull("diff_ms");
			w.fieldNull("diff");
		}
		w.key("leg_ms").beginArray();
		if (la >= 0) w.value(la); else w.null();
		if (lb >= 0) w.value(lb); else w.null();
		w.endArray();
		if (la >= 0 && lb >= 0) {
			w.field("leg_diff_ms", lb - la);
			w.field("leg_diff", formatDuration(lb - la, ma.timeDecimals, true));
		} else {
			w.fieldNull("leg_diff_ms");
			w.fieldNull("leg_diff");
		}
		w.endObject();
	}
	w.endArray();
}

} // namespace rest
