// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestApp.h.

#include "RestStandings.h"

#include <algorithm>
#include <stdio.h>
#include "RestCis.h"
#include "RestRank.h"

namespace rest {

namespace {

const long long DAY_MS = 86400000LL;

char upper(char c)
{
	return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
}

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

std::string clockIso(const ClassModel &m, long long clockMs, int utcOffsetMin)
{
	if (clockMs < 0 || m.year <= 0)
		return std::string();
	return rest::isoLocalTime(LocalTime::at(m.year, m.month, m.day, clockMs), utcOffsetMin);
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

bool hasAnyTime(const ModelRow &r)
{
	for (size_t i = 0; i < r.points.size(); i++)
		if (r.points[i].timeMs >= 0)
			return true;
	return false;
}

struct BibLess {
	const ClassModel *m;
	bool operator()(int a, int b) const { return m->rows[a].bib < m->rows[b].bib; }
};

struct StartLess {
	const ClassModel *m;
	bool operator()(int a, int b) const
	{
		long long sa = m->rows[a].startClockMs, sb = m->rows[b].startClockMs;
		if (sa != sb)
			return sa < sb;
		return m->rows[a].bib < m->rows[b].bib;
	}
};

// Leg times (time at the point minus time at the previous visible point)
// and their ranks among the rows ranked at the point (split_mode=leg).
struct LegTimes {
	std::vector<long long> ms;   // per row, -1 = none
	std::vector<int> rank;       // per row, 0 = none
	long long best;              // fastest ranked leg time, -1 = none
};

LegTimes legTimes(const ClassModel &m, const VisiblePoints &v, size_t k)
{
	LegTimes lt;
	lt.ms.assign(m.rows.size(), -1);
	int mp = v.modelPoint[k];
	std::vector<bool> valid(m.rows.size(), false);
	for (size_t r = 0; r < m.rows.size(); r++) {
		const ModelRow &row = m.rows[r];
		long long t = row.points[mp].timeMs;
		long long prev = 0;   // from the start for the first point
		if (k > 0)
			prev = row.points[v.modelPoint[k - 1]].timeMs;
		if (t >= 0 && prev >= 0 && t >= prev) {
			lt.ms[r] = t - prev;
			valid[r] = row.points[mp].rankKey >= 0;
		}
	}
	rest::rankValues(lt.ms, valid, lt.rank, 0);
	lt.best = -1;
	for (size_t r = 0; r < lt.ms.size(); r++)
		if (lt.rank[r] == 1)
			lt.best = lt.ms[r];
	return lt;
}

} // namespace

StatusGroup statusGroup(char st)
{
	switch (upper(st)) {
	case 'H':
	case 'M':
		return STATUS_GROUP_DSQ;
	case 'K':
	case 'O':
	case 'X':
		return STATUS_GROUP_DNF;
	case 'P':
	case 'V':
	case 'E':
	case 'B':
		return STATUS_GROUP_DNS;
	default:
		return STATUS_GROUP_RUNNING;
	}
}

const char *iofStatus(char st, bool hasFinishTime)
{
	char c = upper(st);
	switch (c) {
	case 'H': return "Disqualified";
	case 'K': return "DidNotFinish";
	case 'E':
	case 'B': return "DidNotStart";
	case 'P':
	case 'V': return "DidNotEnter";
	case 'M': return "MissingPunch";
	case 'O': return "OverTime";
	case 'X': return "NotCompeting";
	default: break;
	}
	if (!hasFinishTime)
		return "Active";
	return c == 'T' ? "OK" : "Finished";
}

std::string formatDuration(long long ms, int decimals, bool withSign)
{
	std::string sign;
	if (ms < 0) {
		if (!withSign)
			return std::string();
		sign = "-";
		ms = -ms;
	} else if (withSign)
		sign = "+";
	if (decimals < 0)
		decimals = 0;
	if (decimals > 3)
		decimals = 3;
	long long s = ms / 1000;
	int frac = (int)(ms % 1000);
	char b[40];
	if (s >= 3600)
		sprintf(b, "%d:%02d:%02d", (int)(s / 3600), (int)(s / 60 % 60), (int)(s % 60));
	else
		sprintf(b, "%d:%02d", (int)(s / 60), (int)(s % 60));
	std::string out = sign + b;
	if (decimals > 0) {
		char f[8];
		sprintf(f, ".%03d", frac);
		out += std::string(f, 1 + decimals);
	}
	return out;
}

bool resolvePoint(const std::string &id, const std::vector<SplitPoint> &splits, int pointCount,
	PointRef &out)
{
	out = PointRef();
	out.id = id;
	if (id == "start") {
		out.modelPoint = POINT_START;
		return true;
	}
	if (id == "dnf") {
		out.modelPoint = POINT_DNF;
		return true;
	}
	for (size_t i = 0; i < splits.size(); i++) {
		if (splits[i].point != id)
			continue;
		out.index = splits[i].index;
		out.name = splits[i].name;
		out.modelPoint = splits[i].index >= pointCount ? 0 : splits[i].index;
		return true;
	}
	return false;
}

bool parseStandingsQuery(const HttpRequest &req, StandingsQuery &q, std::string &message)
{
	q = StandingsQuery();
	const std::string *p = req.param("point");
	if (p) {
		if (p->empty()) {
			message = "point must not be empty.";
			return false;
		}
		q.point = *p;
	}
	p = req.param("upcoming");
	if (p) {
		if (*p == "true")
			q.upcoming = true;
		else if (*p != "false") {
			message = "upcoming must be true or false.";
			return false;
		}
		if (q.upcoming && q.point != "start") {
			message = "upcoming=true needs point=start.";
			return false;
		}
	}
	p = req.param("include");
	if (p) {
		std::vector<std::string> items = splitList(*p);
		for (size_t i = 0; i < items.size(); i++) {
			if (items[i] == "dnf")
				q.includeDnf = true;
			else if (items[i] == "dsq")
				q.includeDsq = true;
			else if (items[i] == "dns")
				q.includeDns = true;
			else {
				message = "include takes dnf, dsq and dns.";
				return false;
			}
		}
	}
	p = req.param("splits");
	if (p) {
		if (*p == "all")
			q.splitsAll = true;
		else {
			q.splits = splitList(*p);
			if (q.splits.empty()) {
				message = "splits must be all or a list of point ids.";
				return false;
			}
		}
	}
	p = req.param("split_mode");
	if (p) {
		if (*p == "leg")
			q.splitModeLeg = true;
		else if (*p != "cumulative") {
			message = "split_mode must be cumulative or leg.";
			return false;
		}
	}
	p = req.param("order");
	if (p) {
		if (*p == "smart")
			q.smart = true;
		else if (*p != "rank") {
			message = "order must be rank or smart.";
			return false;
		}
		if (q.smart && q.point != "finish") {
			message = "order=smart needs point=finish.";
			return false;
		}
	}
	p = req.param("heat");
	if (p) {
		int h = 0;
		bool ok = !p->empty() && p->size() <= 4;
		for (size_t i = 0; ok && i < p->size(); i++) {
			if ((*p)[i] < '0' || (*p)[i] > '9')
				ok = false;
			else
				h = h * 10 + ((*p)[i] - '0');
		}
		if (!ok || h < 1) {
			message = "heat must be a positive number.";
			return false;
		}
		q.heat = h;
	}
	return true;
}

int writeStandings(JsonWriter &w, const ClassModel &m, const StandingsQuery &q,
	const StandingsContext &c, std::string &errCode, std::string &errMsg)
{
	VisiblePoints v = visiblePointsOf(m, c.visibilityLimit);
	PointRef pt;
	if (!resolvePoint(q.point, v.splits, m.pointCount, pt)) {
		errCode = "point_not_found";
		errMsg = "Unknown or hidden point: " + q.point;
		return 404;
	}

	// Split columns (V-SRJ-4), as positions in v.
	std::vector<size_t> cols;
	if (q.splitsAll) {
		for (size_t i = 0; i < v.splits.size(); i++)
			cols.push_back(i);
	} else {
		for (size_t s = 0; s < q.splits.size(); s++) {
			size_t i = 0;
			while (i < v.splits.size() && v.splits[i].point != q.splits[s])
				i++;
			if (i == v.splits.size()) {
				errCode = "point_not_found";
				errMsg = "Unknown or hidden point in splits: " + q.splits[s];
				return 404;
			}
			cols.push_back(i);
		}
	}
	std::vector<LegTimes> legs;
	if (q.splitModeLeg)
		for (size_t i = 0; i < cols.size(); i++)
			legs.push_back(legTimes(m, v, cols[i]));

	// Rows of the answer, in order.
	std::vector<int> rows;
	long long nowLocalMs = msOfDay(c.nowMs + (long long)c.utcOffsetMin * 60000LL);
	if (q.smart) {
		rows = smartOrder(m, v, nowLocalMs);
	} else if (pt.modelPoint >= 0) {
		if (pt.modelPoint < (int)m.order.size())
			rows = m.order[pt.modelPoint];
		std::vector<int> extra;
		for (size_t r = 0; r < m.rows.size(); r++) {
			const ModelRow &row = m.rows[r];
			if (!row.counted || row.rank.empty() || row.rank[pt.modelPoint] > 0)
				continue;
			StatusGroup g = statusGroup(row.status);
			if ((g == STATUS_GROUP_DNF && q.includeDnf) || (g == STATUS_GROUP_DSQ && q.includeDsq) ||
				(g == STATUS_GROUP_DNS && q.includeDns))
				extra.push_back((int)r);
		}
		BibLess less;
		less.m = &m;
		std::sort(extra.begin(), extra.end(), less);
		rows.insert(rows.end(), extra.begin(), extra.end());
	} else if (pt.modelPoint == POINT_DNF) {
		for (size_t r = 0; r < m.rows.size(); r++) {
			StatusGroup g = statusGroup(m.rows[r].status);
			if (m.rows[r].counted && (g == STATUS_GROUP_DNF || g == STATUS_GROUP_DSQ))
				rows.push_back((int)r);
		}
		BibLess less;
		less.m = &m;
		std::sort(rows.begin(), rows.end(), less);
	} else {
		long long nowLocal = msOfDay(c.nowMs + (long long)c.utcOffsetMin * 60000LL);
		for (size_t r = 0; r < m.rows.size(); r++) {
			const ModelRow &row = m.rows[r];
			if (!row.counted || row.startClockMs < 0)
				continue;
			if (q.upcoming && (statusGroup(row.status) != STATUS_GROUP_RUNNING ||
				hasAnyTime(row) || row.startClockMs < nowLocal))
				continue;
			rows.push_back((int)r);
		}
		StartLess less;
		less.m = &m;
		std::sort(rows.begin(), rows.end(), less);
	}
	if (q.heat > 0) {
		std::vector<int> kept;
		for (size_t i = 0; i < rows.size(); i++)
			if (m.rows[rows[i]].extra.heat == q.heat)
				kept.push_back(rows[i]);
		rows.swap(kept);
	}
	ArrivalEstimator estimator(m, v, c.minSamples, c.relay);

	w.key("class").beginObject().field("id", m.classIdx + 1).field("name", m.className).endObject();
	if (c.relay)
		w.field("leg", m.leg + 1);
	w.key("point").beginObject().field("point", pt.id);
	if (pt.index > 0)
		w.field("index", pt.index);
	else
		w.fieldNull("index");
	fieldText(w, "name", pt.name);
	w.endObject();
	w.field("count", (int)rows.size());
	w.field("order", q.smart ? "smart" : "rank");
	if (q.heat > 0)
		w.field("heat", q.heat);

	long long nowLocal = msOfDay(c.nowMs + (long long)c.utcOffsetMin * 60000LL);
	int mp = pt.modelPoint;
	w.key("rows").beginArray();
	for (size_t i = 0; i < rows.size(); i++) {
		const ModelRow &row = m.rows[rows[i]];
		w.beginObject();
		int rank = mp >= 0 && mp < (int)row.rank.size() ? row.rank[mp] : 0;
		if (rank > 0)
			w.field("rank", rank);
		else
			w.fieldNull("rank");
		w.field("bib", row.bib);
		fieldText(w, "first_name", row.firstName);
		fieldText(w, "last_name", row.lastName);
		w.field("name", row.name);
		fieldText(w, "club", row.club);
		fieldText(w, "club_short", row.clubShort);
		fieldText(w, "country", row.country);
		if (c.relay) {
			w.key("team").beginObject();
			fieldText(w, "name", row.teamName);
			w.field("number", row.teamNo);
			w.endObject();
		}
		fieldText(w, "start_time", clockIso(m, row.startClockMs, c.utcOffsetMin));

		long long t = -1, gap = -1, clock = -1;
		if (mp >= 0 && mp < (int)row.points.size()) {
			t = row.points[mp].timeMs;
			clock = row.points[mp].clockMs;
			if (rank > 0)
				gap = row.gapMs[mp];
		}
		fieldMs(w, "time_ms", t);
		fieldText(w, "time", t >= 0 ? formatDuration(t, m.timeDecimals, false) : std::string());
		fieldMs(w, "behind_ms", gap);
		fieldText(w, "behind", gap >= 0 ? formatDuration(gap, m.timeDecimals, true) : std::string());
		bool finished = !row.points.empty() && row.points[0].timeMs >= 0;
		w.field("status", iofStatus(row.status, finished));
		w.field("status_code", std::string(1, row.status ? row.status : '-'));
		if (t >= 0 && clock >= 0) {
			long long age = nowLocal - clock;
			if (age < 0)
				age += DAY_MS;
			w.field("result_age_s", age / 1000);
		} else
			w.fieldNull("result_age_s");

		// The furthest visible point with a time (V-SRJ-5).
		int last = -1;
		for (size_t k = 0; k < v.splits.size(); k++)
			if (row.points[v.modelPoint[k]].timeMs >= 0)
				last = (int)k;
		if (last >= 0) {
			int lp = v.modelPoint[last];
			w.key("last_passed").beginObject()
				.field("point", v.splits[last].point)
				.field("index", v.splits[last].index)
				.field("time_ms", row.points[lp].timeMs)
				.field("time", formatDuration(row.points[lp].timeMs, m.timeDecimals, false));
			if (row.rank[lp] > 0)
				w.field("rank", row.rank[lp]);
			else
				w.fieldNull("rank");
			w.endObject();
		} else
			w.fieldNull("last_passed");

		if (!cols.empty()) {
			w.key("splits").beginArray();
			for (size_t s = 0; s < cols.size(); s++) {
				int sp = v.modelPoint[cols[s]];
				long long st = row.points[sp].timeMs;
				int srank = row.rank[sp];
				long long sgap = srank > 0 ? row.gapMs[sp] : -1;
				if (q.splitModeLeg) {
					st = legs[s].ms[rows[i]];
					srank = legs[s].rank[rows[i]];
					sgap = (srank > 0 && legs[s].best >= 0) ? st - legs[s].best : -1;
				}
				w.beginObject()
					.field("point", v.splits[cols[s]].point)
					.field("index", v.splits[cols[s]].index);
				fieldMs(w, "time_ms", st);
				fieldText(w, "time", st >= 0 ? formatDuration(st, m.timeDecimals, false) : std::string());
				if (srank > 0)
					w.field("rank", srank);
				else
					w.fieldNull("rank");
				fieldMs(w, "behind_ms", sgap);
				w.endObject();
			}
			w.endArray();
		}
		writeRowExtra(w, m, row, c.relay);
		if (q.smart) {
			if (onCourse(m, rows[i], nowLocal))
				writeExpected(w, m, v, estimator.next(rows[i]), c.utcOffsetMin);
			else
				w.fieldNull("expected");
		}
		w.endObject();
	}
	w.endArray();
	return 200;
}

} // namespace rest
