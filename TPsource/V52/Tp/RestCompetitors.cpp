// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestApp.h.

#include "RestCompetitors.h"
#include "RestCis.h"

#include "RestModel.h"
#include "RestRank.h"
#include "RestStandings.h"

namespace rest {

namespace {

void text(JsonWriter &w, const char *k, const std::string &s)
{
	if (s.empty())
		w.fieldNull(k);
	else
		w.field(k, s);
}

std::string clockIso(const ClassModel &m, long long clockMs, int utcOffsetMin)
{
	if (clockMs < 0 || m.year <= 0)
		return std::string();
	return rest::isoLocalTime(LocalTime::at(m.year, m.month, m.day, clockMs), utcOffsetMin);
}

std::string lower(const std::string &s)
{
	std::string out(s);
	for (size_t i = 0; i < out.size(); i++)
		if (out[i] >= 'A' && out[i] <= 'Z')
			out[i] = (char)(out[i] - 'A' + 'a');
	return out;
}

bool number(const std::string &s, long long &out)
{
	if (s.empty() || s.size() > 18)
		return false;
	out = 0;
	for (size_t i = 0; i < s.size(); i++) {
		if (s[i] < '0' || s[i] > '9')
			return false;
		out = out * 10 + (s[i] - '0');
	}
	return out > 0;
}

void identity(JsonWriter &w, const ClassModel &m, const ModelRow &r, const CompetitorContext &c)
{
	w.key("class").beginObject().field("id", m.classIdx + 1).field("name", m.className).endObject();
	if (c.relay)
		w.field("leg", m.leg + 1);
	w.field("bib", r.bib);
	text(w, "first_name", r.firstName);
	text(w, "last_name", r.lastName);
	w.field("name", r.name);
	text(w, "club", r.club);
	text(w, "club_short", r.clubShort);
	text(w, "country", r.country);
	if (c.relay) {
		w.key("team").beginObject();
		text(w, "name", r.teamName);
		w.field("number", r.teamNo);
		w.endObject();
	}
	if (c.showIds) {
		// V-KLP-2: a field only when the value exists; the relay has no
		// IOF id, given as null (V-KLP-8).
		w.key("ids").beginObject();
		if (c.relay)
			w.fieldNull("iof");
		else if (r.iofId > 0)
			w.field("iof", r.iofId);
		if (r.nationalId > 0)
			w.field("national", r.nationalId);
		if (!r.textId.empty())
			w.field("text", r.textId);
		w.endObject();
	}
	if (c.background)
		text(w, "background_url", c.backgroundUrl);   // V-KLP-4
	bool finished = !r.points.empty() && r.points[0].timeMs >= 0;
	w.field("status", iofStatus(r.status, finished));
	w.field("status_code", std::string(1, r.status ? r.status : '-'));
}

// Time, rank and gap at model point p.
void pointFields(JsonWriter &w, const ClassModel &m, const ModelRow &r, int p)
{
	long long t = r.points[p].timeMs;
	if (t >= 0) {
		w.field("time_ms", t);
		w.field("time", formatDuration(t, m.timeDecimals, false));
	} else {
		w.fieldNull("time_ms");
		w.fieldNull("time");
	}
	int rank = r.rank[p];
	if (rank > 0) {
		w.field("rank", rank);
		w.field("behind_ms", r.gapMs[p]);
		w.field("behind", formatDuration(r.gapMs[p], m.timeDecimals, true));
	} else {
		w.fieldNull("rank");
		w.fieldNull("behind_ms");
		w.fieldNull("behind");
	}
}

} // namespace

int findRow(const ClassModel &m, int record)
{
	for (size_t i = 0; i < m.rows.size(); i++)
		if (m.rows[i].record == record)
			return (int)i;
	return -1;
}

void writeCompetitorDetail(JsonWriter &w, const ClassModel &m, int row, const CompetitorContext &c)
{
	const ModelRow &r = m.rows[row];
	identity(w, m, r, c);
	text(w, "start_time", clockIso(m, r.startClockMs, c.utcOffsetMin));

	std::vector<SplitPoint> splits = rest::buildSplits(m.splitDefs, m.courses, m.distance,
		c.visibilityLimit);
	w.key("splits").beginArray();
	for (size_t i = 0; i < splits.size(); i++) {
		int p = splits[i].index >= m.pointCount ? 0 : splits[i].index;
		w.beginObject().field("point", splits[i].point).field("index", splits[i].index);
		text(w, "name", splits[i].name);
		pointFields(w, m, r, p);
		text(w, "clock_time", clockIso(m, r.points[p].clockMs, c.utcOffsetMin));
		w.endObject();
	}
	w.endArray();

	w.key("result").beginObject();
	pointFields(w, m, r, 0);
	w.endObject();

	// Phase 6: row fields (V-SRJ-9..12) and background (V-KLP-5, V-KLP-6).
	writeRowExtra(w, m, r, c.relay);
	writeCompetitorExtra(w, m, r);

	// On the course: started, no finish time, no outcome (V-KLP-1).
	long long nowLocal = msOfDay(c.nowMs + (long long)c.utcOffsetMin * 60000LL);
	if (r.points[0].timeMs < 0 && statusGroup(r.status) == STATUS_GROUP_RUNNING &&
		r.startClockMs >= 0 && r.startClockMs <= nowLocal) {
		long long elapsed = nowLocal - r.startClockMs;
		std::vector<long long> finished;
		if (!m.order.empty())
			for (size_t i = 0; i < m.order[0].size(); i++)
				finished.push_back(m.rows[m.order[0][i]].points[0].timeMs);
		w.key("running").beginObject()
			.field("elapsed_ms", elapsed)
			.field("elapsed", formatDuration(elapsed, 0, false))
			.field("virtual_rank", rest::virtualRank(finished, elapsed))
			.endObject();
	} else
		w.fieldNull("running");
	if (onCourse(m, row, nowLocal)) {
		VisiblePoints v = visiblePointsOf(m, c.visibilityLimit);
		ArrivalEstimator est(m, v, c.minSamples, c.relay);
		writeExpected(w, m, v, est.next(row), c.utcOffsetMin);
	} else
		w.fieldNull("expected");
}

void writeTeamLeg(JsonWriter &w, const ClassModel &m, int row, const CompetitorContext &c)
{
	const ModelRow &r = m.rows[row];
	w.field("leg", m.leg + 1);
	w.key("runner").beginObject();
	text(w, "first_name", r.firstName);
	text(w, "last_name", r.lastName);
	w.field("name", r.name);
	if (c.showIds) {
		w.key("ids").beginObject().fieldNull("iof");
		if (r.nationalId > 0)
			w.field("national", r.nationalId);
		w.endObject();
	}
	w.endObject();
	bool finished = !r.points.empty() && r.points[0].timeMs >= 0;
	w.field("status", iofStatus(r.status, finished));
	w.field("status_code", std::string(1, r.status ? r.status : '-'));
	pointFields(w, m, r, 0);
}

bool parseCompetitorSearch(const HttpRequest &req, CompetitorSearch &s, std::string &message)
{
	s = CompetitorSearch();
	bool any = false;
	const std::string *p = req.param("iof_id");
	if (p) {
		if (!number(*p, s.iofId)) {
			message = "iof_id must be a positive number.";
			return false;
		}
		any = true;
	}
	p = req.param("national_id");
	if (p) {
		if (!number(*p, s.nationalId)) {
			message = "national_id must be a positive number.";
			return false;
		}
		any = true;
	}
	p = req.param("text_id");
	if (p) {
		if (p->empty()) {
			message = "text_id must not be empty.";
			return false;
		}
		s.textId = *p;
		any = true;
	}
	p = req.param("name");
	if (p) {
		if (p->size() < 2) {
			message = "name needs at least 2 characters.";
			return false;
		}
		s.name = lower(*p);
		any = true;
	}
	if (!any) {
		message = "Give iof_id, national_id, text_id or name.";
		return false;
	}
	return true;
}

bool searchMatches(const ModelRow &r, const CompetitorSearch &s)
{
	if (s.iofId > 0 && r.iofId != s.iofId)
		return false;
	if (s.nationalId > 0 && r.nationalId != s.nationalId)
		return false;
	if (!s.textId.empty() && r.textId != s.textId)
		return false;
	if (!s.name.empty() && lower(r.name).find(s.name) == std::string::npos)
		return false;
	return true;
}

void writeSearchHit(JsonWriter &w, const ClassModel &m, int row, const CompetitorContext &c)
{
	identity(w, m, m.rows[row], c);
}

} // namespace rest
