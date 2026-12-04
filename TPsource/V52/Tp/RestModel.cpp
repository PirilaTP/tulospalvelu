// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestModel.h.

#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
#include "RestModel.h"
#include "RestHttp.h"

namespace rest {

static const long long DAY_MS = 24LL * 3600 * 1000;
static const int PUBLIC_LEVEL = 9;

static std::string num(long v)
{
	char b[24];
	sprintf(b, "%ld", v);
	return b;
}

bool visibilityLimit(RoleSet roles, int commentatorMinLevel, const std::string *minLevelParam,
	int &limit)
{
	RoleSet r = expandRoles(roles);
	if (r & ROLE_SAFETY)
		limit = 0;
	else if (r & ROLE_COMMENTATOR)
		limit = commentatorMinLevel;
	else
		limit = PUBLIC_LEVEL;
	if (!minLevelParam)
		return true;
	const std::string &s = *minLevelParam;
	if (s.empty() || s.size() > 2)
		return false;
	int v = 0;
	for (size_t i = 0; i < s.size(); i++) {
		if (s[i] < '0' || s[i] > '9')
			return false;
		v = v * 10 + (s[i] - '0');
	}
	if (v > 10)
		return false;
	if (v > limit)
		limit = v;   // only stricter
	return true;
}

bool parseDistanceText(const std::string &text, long &metres)
{
	size_t i = 0;
	while (i < text.size() && (text[i] < '0' || text[i] > '9'))
		i++;
	if (i == text.size())
		return false;
	double whole = 0, frac = 0, scale = 1;
	bool sep = false;
	for (; i < text.size(); i++) {
		char c = text[i];
		if (c >= '0' && c <= '9') {
			if (sep) {
				scale /= 10;
				frac += (c - '0') * scale;
			}
			else
				whole = whole * 10 + (c - '0');
		}
		else if ((c == '.' || c == ',') && !sep && i + 1 < text.size() && text[i + 1] >= '0'
			&& text[i + 1] <= '9')
			sep = true;
		else
			break;
	}
	double v = whole + frac;
	while (i < text.size() && text[i] == ' ')
		i++;
	bool km;
	if (i < text.size() && (text[i] == 'k' || text[i] == 'K'))
		km = true;
	else if (i < text.size() && (text[i] == 'm' || text[i] == 'M'))
		km = false;
	else
		km = v < 100;
	if (km)
		v *= 1000;
	metres = (long)(v + 0.5);
	return true;
}

// Position of the n-th occurrence (1-based) of code, or -1.
static int nthIndex(const std::vector<int> &codes, int code, int n)
{
	for (size_t i = 0; i < codes.size(); i++)
		if (codes[i] == code && --n == 0)
			return (int)i;
	return -1;
}

static void setRange(SplitPoint &p, long lo, long hi, const char *source)
{
	p.distanceMinM = lo;
	p.distanceMaxM = hi;
	p.distanceM = lo == hi ? lo : -1;
	p.distanceSource = source;
}

std::vector<SplitPoint> buildSplits(const std::vector<SplitDef> &defs,
	const std::vector<CourseDef> &courses, const std::string &classDistance, int visibilityLimit)
{
	std::vector<SplitPoint> out;
	std::vector<int> seen;   // codes of earlier points, for occurrences
	for (size_t i = 0; i < defs.size(); i++) {
		const SplitDef &d = defs[i];
		SplitPoint p;
		p.index = (int)i + 1;
		p.name = d.name;
		p.visibility = d.visibility;
		if (d.code > 0) {
			p.occurrence = (int)std::count(seen.begin(), seen.end(), d.code) + 1;
			seen.push_back(d.code);
			p.code = num(d.code);
			p.point = p.occurrence == 1 ? p.code : p.code + "." + num(p.occurrence);
		}
		else
			p.point = "va" + num(p.index);

		bool found = false;
		long lo = 0, hi = 0;
		if (d.code > 0) {
			for (size_t c = 0; c < courses.size(); c++) {
				int k = nthIndex(courses[c].codes, d.code, p.occurrence);
				if (k < 0 || (size_t)k >= courses[c].distancesM.size() || courses[c].distancesM[k] <= 0)
					continue;
				long m = courses[c].distancesM[k];
				if (!found || m < lo)
					lo = m;
				if (!found || m > hi)
					hi = m;
				found = true;
			}
		}
		long t;
		if (found)
			setRange(p, lo, hi, "course");
		else if (parseDistanceText(d.name, t))
			setRange(p, t, t, "text");

		if (d.visibility >= visibilityLimit)
			out.push_back(p);
	}

	SplitPoint f;
	f.index = (int)defs.size() + 1;
	f.code = "finish";
	f.point = "finish";
	bool found = false;
	long lo = 0, hi = 0, t;
	for (size_t c = 0; c < courses.size(); c++) {
		long m = courses[c].finishM;
		if (m <= 0)
			continue;
		if (!found || m < lo)
			lo = m;
		if (!found || m > hi)
			hi = m;
		found = true;
	}
	if (found)
		setRange(f, lo, hi, "course");
	else if (parseDistanceText(classDistance, t))
		setRange(f, t, t, "class");
	out.push_back(f);
	return out;
}

void addControlUses(const std::string &className, int leg, const std::vector<SplitPoint> &splits,
	std::vector<std::pair<int, ControlUse> > &uses)
{
	for (size_t i = 0; i < splits.size(); i++) {
		const SplitPoint &p = splits[i];
		int code = atoi(p.code.c_str());
		if (code <= 0)
			continue;
		ControlUse u;
		u.className = className;
		u.leg = leg;
		u.index = p.index;
		u.occurrence = p.occurrence;
		u.distanceM = p.distanceM;
		uses.push_back(std::make_pair(code, u));
	}
}

// Days since 1970-01-01 for a civil date and back (proleptic Gregorian).
static long daysFromCivil(long y, long m, long d)
{
	y -= m <= 2;
	long era = (y >= 0 ? y : y - 399) / 400;
	long yoe = y - era * 400;
	long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + doe - 719468;
}

static void civilFromDays(long z, long &y, long &m, long &d)
{
	z += 719468;
	long era = (z >= 0 ? z : z - 146096) / 146097;
	long doe = z - era * 146097;
	long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	y = yoe + era * 400;
	long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	long mp = (5 * doy + 2) / 153;
	d = doy - (153 * mp + 2) / 5 + 1;
	m = mp + (mp < 10 ? 3 : -9);
	y += m <= 2;
}

std::string isoLocalTime(const LocalTime &t, int utcOffsetMin)
{
	if (!t.valid)
		return "";
	long long ms = t.msOfDay;
	long dayShift = (long)(ms >= 0 ? ms / DAY_MS : -((-ms + DAY_MS - 1) / DAY_MS));
	ms -= (long long)dayShift * DAY_MS;
	long y, m, d;
	civilFromDays(daysFromCivil(t.year, t.month, t.day) + dayShift, y, m, d);
	long s = (long)(ms / 1000);
	int off = utcOffsetMin < 0 ? -utcOffsetMin : utcOffsetMin;
	char b[100];   // fits any long values, not only valid dates
	sprintf(b, "%04ld-%02ld-%02ldT%02ld:%02ld:%02ld%c%02d:%02d", y, m, d, s / 3600, (s / 60) % 60,
		s % 60, utcOffsetMin < 0 ? '-' : '+', off / 60, off % 60);
	return b;
}

static void fieldOrNull(JsonWriter &w, const char *k, const std::string &v)
{
	if (v.empty())
		w.fieldNull(k);
	else
		w.field(k, v);
}

static void fieldOrNull(JsonWriter &w, const char *k, long v)
{
	if (v < 0)
		w.fieldNull(k);
	else
		w.field(k, v);
}

void writeCompetition(JsonWriter &w, const CompetitionInfo &c, const std::string &serverTime)
{
	w.field("name", c.name);
	fieldOrNull(w, "date", c.date);
	fieldOrNull(w, "sport", c.sport);
	fieldOrNull(w, "sub_sport", c.subSport);
	w.field("kind", c.relay ? "relay" : "individual");
	w.field("stages", c.stages);
	w.field("active_stage", c.activeStage);
	w.field("server_time", serverTime);
	if (c.activeHeat > 0)
		w.field("active_heat", c.activeHeat);
	else
		w.fieldNull("active_heat");
}

void writeClasses(JsonWriter &w, const std::vector<ClassInfo> &classes,
	const std::vector<ClassCombination> &combinations, int utcOffsetMin)
{
	w.key("classes").beginArray();
	for (size_t i = 0; i < classes.size(); i++) {
		const ClassInfo &c = classes[i];
		w.beginObject();
		w.field("id", c.id);
		w.field("name", c.name);
		fieldOrNull(w, "long_name", c.longName);
		fieldOrNull(w, "distance", c.distance);
		fieldOrNull(w, "first_start", isoLocalTime(c.firstStart, utcOffsetMin));
		fieldOrNull(w, "start_type", c.startType);
		w.field("hidden_results", c.hiddenResults);
		w.field("entries", c.entries);
		if (c.legs > 0) {
			w.field("legs", c.legs);
			w.key("mass_starts").beginArray();
			for (size_t k = 0; k < c.massStarts.size(); k++) {
				std::string t = isoLocalTime(c.massStarts[k], utcOffsetMin);
				if (t.empty())
					w.null();
				else
					w.value(t);
			}
			w.endArray();
		}
		else {
			w.fieldNull("legs");
			w.fieldNull("mass_starts");
		}
		w.endObject();
	}
	w.endArray();
	w.key("combinations").beginArray();
	for (size_t i = 0; i < combinations.size(); i++) {
		w.beginObject();
		w.field("name", combinations[i].name);
		w.key("classes").beginArray();
		for (size_t k = 0; k < combinations[i].classes.size(); k++)
			w.value(combinations[i].classes[k]);
		w.endArray();
		w.endObject();
	}
	w.endArray();
}

void writeSplits(JsonWriter &w, const std::string &className, int leg,
	const std::vector<SplitPoint> &splits)
{
	w.field("class", className);
	if (leg > 0)
		w.field("leg", leg);
	w.key("splits").beginArray();
	for (size_t i = 0; i < splits.size(); i++) {
		const SplitPoint &p = splits[i];
		w.beginObject();
		w.field("index", p.index);
		w.field("code", p.code);
		w.field("occurrence", p.occurrence);
		w.field("point", p.point);
		fieldOrNull(w, "name", p.name);
		fieldOrNull(w, "distance_m", p.distanceM);
		fieldOrNull(w, "distance_min_m", p.distanceMinM);
		fieldOrNull(w, "distance_max_m", p.distanceMaxM);
		w.field("distance_source", p.distanceSource);
		w.field("visibility", p.visibility > 10 ? 10 : p.visibility);
		w.endObject();
	}
	w.endArray();
}

static bool byCode(const std::pair<int, ControlUse> &a, const std::pair<int, ControlUse> &b)
{
	return a.first < b.first;
}

void writeControls(JsonWriter &w, const std::vector<std::pair<int, ControlUse> > &uses)
{
	std::vector<std::pair<int, ControlUse> > s(uses);
	std::stable_sort(s.begin(), s.end(), byCode);
	w.key("controls").beginArray();
	for (size_t i = 0; i < s.size();) {
		int code = s[i].first;
		w.beginObject();
		w.field("code", num(code));
		w.fieldNull("x");
		w.fieldNull("y");
		w.key("used_in").beginArray();
		for (; i < s.size() && s[i].first == code; i++) {
			const ControlUse &u = s[i].second;
			w.beginObject();
			w.field("class", u.className);
			if (u.leg > 0)
				w.field("leg", u.leg);
			w.field("index", u.index);
			w.field("occurrence", u.occurrence);
			fieldOrNull(w, "distance_m", u.distanceM);
			w.endObject();
		}
		w.endArray();
		w.endObject();
	}
	w.endArray();
}

void StatusCounts::add(const StatusCounts &o)
{
	registered += o.registered;
	results += o.results;
	dnf += o.dnf;
	dsq += o.dsq;
	dns += o.dns;
	open += o.open;
}

void countCompetitor(StatusCounts &c, wchar_t status, bool hasFinishTime)
{
	if (status >= L'a' && status <= L'z')
		status = (wchar_t)(status - L'a' + L'A');
	c.registered++;
	switch (status) {
		case L'H':
		case L'M':
			c.dsq++;
			break;
		case L'K':
		case L'O':
		case L'X':
			c.dnf++;
			break;
		case L'P':
		case L'V':
		case L'E':
		case L'B':
			c.dns++;
			break;
		default:
			if (hasFinishTime)
				c.results++;
			else
				c.open++;
			break;
	}
}

static void writeCounts(JsonWriter &w, const StatusCounts &c)
{
	w.field("registered", c.registered);
	w.field("results", c.results);
	w.field("dnf", c.dnf);
	w.field("dsq", c.dsq);
	w.field("dns", c.dns);
	w.field("open", c.open);
	w.fieldNull("cards_presented");
	w.fieldNull("cards_read");
}

void writeStatus(JsonWriter &w, const std::string &cardSystem, const StatusCounts &totals,
	const std::vector<ClassStatusInfo> &byClass)
{
	fieldOrNull(w, "card_system", cardSystem);
	w.key("totals").beginObject();
	writeCounts(w, totals);
	w.endObject();
	w.key("by_class").beginArray();
	for (size_t i = 0; i < byClass.size(); i++) {
		w.beginObject();
		w.field("class", byClass[i].className);
		if (byClass[i].leg > 0)
			w.field("leg", byClass[i].leg);
		writeCounts(w, byClass[i].counts);
		w.endObject();
	}
	w.endArray();
}

// Index just after a JSON string starting at s[i] == '"', or npos.
static size_t skipString(const std::string &s, size_t i)
{
	for (i++; i < s.size(); i++) {
		if (s[i] == '\\')
			i++;
		else if (s[i] == '"')
			return i + 1;
	}
	return std::string::npos;
}

std::string jsonInfoVersion(const std::string &json)
{
	// Walks the top-level object: finds the key "info" at depth 1, then the
	// key "version" directly inside it (depth 2). Strings are skipped as a
	// whole, so the words inside descriptions do not match.
	int depth = 0;
	bool inInfo = false;
	for (size_t i = 0; i < json.size(); i++) {
		char c = json[i];
		if (c == '{' || c == '[')
			depth++;
		else if (c == '}' || c == ']') {
			depth--;
			if (inInfo && depth < 2)
				return "";
		}
		else if (c == '"') {
			size_t end = skipString(json, i);
			if (end == std::string::npos)
				return "";
			std::string text = json.substr(i + 1, end - i - 2);
			size_t j = end;
			while (j < json.size() && (json[j] == ' ' || json[j] == '\n' || json[j] == '\r' || json[j] == '\t'))
				j++;
			bool isKey = j < json.size() && json[j] == ':';
			if (isKey && depth == 1 && text == "info") {
				inInfo = true;
			}
			else if (isKey && inInfo && depth == 2 && text == "version") {
				j++;
				while (j < json.size() && (json[j] == ' ' || json[j] == '\n' || json[j] == '\r' || json[j] == '\t'))
					j++;
				if (j < json.size() && json[j] == '"') {
					size_t e = skipString(json, j);
					if (e != std::string::npos)
						return json.substr(j + 1, e - j - 2);
				}
				return "";
			}
			i = end - 1;
		}
	}
	return "";
}

int findClass(const std::vector<std::string> &names, const std::string &key)
{
	if (key.empty())
		return -1;
	for (size_t i = 0; i < names.size(); i++)
		if (names[i] == key)
			return (int)i;
	for (size_t i = 0; i < names.size(); i++)
		if (equalsIgnoreCase(names[i], key.c_str()))
			return (int)i;
	if (key.size() > 6)
		return -1;
	long id = 0;
	for (size_t i = 0; i < key.size(); i++) {
		if (key[i] < '0' || key[i] > '9')
			return -1;
		id = id * 10 + (key[i] - '0');
	}
	if (id >= 1 && id <= (long)names.size())
		return (int)id - 1;
	return -1;
}

} // namespace rest
