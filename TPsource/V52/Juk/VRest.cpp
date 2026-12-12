// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// REST API adapter of the relay (ViestiWin, phase 1). Same pattern as
// Hk/HkRest.cpp: copy under tall_CriticalSection, JSON outside the lock
// (V-SUO-1). Legs are numbered 1..ntosuus (V-API-11). Course distances
// are not used: relay courses depend on the team (haerata(kilp, osuus),
// forking), so the split distances come from the va_matka texts.
// GUI only (V-ARK-7).

#ifdef _BORLAND_
#include <vcl.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include "VDeclare.h"
#include "BuildNo.h"
#include "RestApp.h"
#include "RestLock.h"
#include "RestModel.h"

using namespace rest;

namespace {

const wchar_t SPORT_LETTERS[] = L"SHJUAMNPB";
const char *const SPORT_NAMES[] = { "orienteering", "skiing", "running", "swimming", "biathlon",
	"ski_jumping", "naval_pentathlon", "pentathlon", "biathlon_orienteering" };

const char *sportName(wchar_t c)
{
	if (!c)
		return "";
	const wchar_t *p = wcschr(SPORT_LETTERS, c);
	return p ? SPORT_NAMES[p - SPORT_LETTERS] : "";
}

// Competition date from kilpparam.Date (text as entered), or today.
bool competitionDate(int &y, int &m, int &d)
{
	wchar_t b[16];
	wcsncpy(b, kilpparam.Date, 15);
	b[15] = 0;
	int dn = b[0] ? DateNoFromSt(b) : 0;
	if (dn > 1 && dn < 73110) {
		y = yDateNo(dn);
		m = mDateNo(dn);
		d = dDateNo(dn);
		return true;
	}
	SYSTEMTIME st;
	GetLocalTime(&st);
	y = st.wYear;
	m = st.wMonth;
	d = st.wDay;
	return false;
}

LocalTime clockTime(long t)
{
	if (t == TMAALI0)
		return LocalTime();
	long long ms = ((long long)t + (long long)t0 * TUNTI) % VRK;
	if (ms < 0)
		ms += VRK;
	int y, m, d;
	competitionDate(y, m, d);
	return LocalTime::at(y, m, d, ms);
}

struct ClassSnap {
	ClassInfo info;
	std::vector<std::vector<SplitDef> > legs;   // index = leg - 1
	std::vector<std::string> legDistance;
};

// Caller holds tall_CriticalSection.
void copyClasses(std::vector<ClassSnap> &out, std::vector<ClassCombination> &combos)
{
	wchar_t b[LPSARJA + 41];
	out.resize(sarjaluku);
	for (int srj = 0; srj < sarjaluku; srj++) {
		sarjatietue &s = Sarjat[srj];
		ClassSnap &c = out[srj];
		c.info.id = srj + 1;
		c.info.name = utf8FromWide(s.Sarjanimi(b, false));
		c.info.longName = s.psarjanimi[0] ? utf8FromWide(s.Sarjanimi(b, true)) : std::string();
		c.info.distance = utf8FromWide(s.Matka(0, b));
		c.info.firstStart = clockTime(s.lahto);
		c.info.startType = "mass";
		c.info.hiddenResults = s.piilotatulos;
		c.info.entries = nilm[srj];
		int nos = s.ntosuus;
		if (nos < 0)
			nos = 0;
		if (nos > MAXOSUUSLUKU)
			nos = MAXOSUUSLUKU;
		c.info.legs = nos;
		c.legs.resize(nos);
		c.legDistance.resize(nos);
		for (int os = 0; os < nos; os++) {
			c.info.massStarts.push_back(clockTime(s.ylahto[os]));
			c.legDistance[os] = utf8FromWide(s.Matka(os, b));
			int nva = s.valuku[os];
			if (nva < 0)
				nva = 0;
			if (nva > VAIKALUKU)
				nva = VAIKALUKU;
			for (int i = 0; i < nva; i++) {
				SplitDef d;
				d.code = s.va_koodi[os][i];
				d.name = utf8FromWide(s.vaMatka(os, i, b));
				d.visibility = s.va_piilota[os][i];
				c.legs[os].push_back(d);
			}
		}
	}
	combos.clear();
	for (int i = 0; i < nsarjayhd; i++) {
		ClassCombination k;
		k.name = utf8FromWide(Sarjat[sarjaluku + i].Sarjanimi(b, false));
		for (int srj = 0; srj < sarjaluku; srj++)
			if (yhdsarjat[i][srj])
				k.classes.push_back(utf8FromWide(Sarjat[srj].Sarjanimi(b, false)));
		combos.push_back(k);
	}
}

class VData : public DataProvider {
public:
	VData() : commentatorMinLevel(1), started(false) {}
	bool ready() { return started; }
	int stage() { return 1; }
	long long dataVersion() { return 0; }   // phase 2 (V-VM-1)
	SourceInfo source()
	{
		SourceInfo s;
		s.mode = "local";   // see Hk/HkRest.cpp
		s.lastUpdateMs = restNowMs();
		return s;
	}
	HandlerResult handle(RouteId id, const RouteMatch &m, const HttpRequest &req, RoleSet roles,
		JsonWriter &out);

	int commentatorMinLevel;
	volatile bool started;
};

HandlerResult VData::handle(RouteId id, const RouteMatch &m, const HttpRequest &req, RoleSet roles,
	JsonWriter &out)
{
	int limit = 9;
	if (id == R_V1_CLASS_SPLITS || id == R_V1_CLASS_LEG_SPLITS || id == R_V1_CONTROLS) {
		if (!visibilityLimit(roles, commentatorMinLevel, req.param("min_level"), limit))
			return HandlerResult::fail(400, "invalid_parameter", "min_level must be 0..10.");
	}
	int utcOff = restUtcOffsetMinutes();

	if (id == R_V1_COMPETITION) {
		CompetitionInfo c;
		c.relay = true;
		rest::CsGuard lk1(&tall_CriticalSection);
		c.name = utf8FromWide(kilpailu);
		int y, mo, d;
		if (competitionDate(y, mo, d)) {
			char b[16];
			sprintf(b, "%04d-%02d-%02d", y, mo, d);
			c.date = b;
		}
		c.sport = sportName(kilpparam.kilplaji);
		lk1.release();
		writeCompetition(out, c, RestService::isoTime(restNowMs(), utcOff));
		return HandlerResult();
	}

	if (id == R_V1_CLASSES || id == R_V1_CLASS_SPLITS || id == R_V1_CLASS_LEG_SPLITS
		|| id == R_V1_CONTROLS) {
		std::vector<ClassSnap> cls;
		std::vector<ClassCombination> combos;
		rest::CsGuard lk2(&tall_CriticalSection);
		copyClasses(cls, combos);
		lk2.release();
		std::vector<CourseDef> noCourses;

		if (id == R_V1_CLASSES) {
			std::vector<ClassInfo> info;
			for (size_t i = 0; i < cls.size(); i++)
				info.push_back(cls[i].info);
			writeClasses(out, info, combos, utcOff);
			return HandlerResult();
		}
		if (id == R_V1_CONTROLS) {
			std::vector<std::pair<int, ControlUse> > uses;
			for (size_t i = 0; i < cls.size(); i++)
				for (size_t os = 0; os < cls[i].legs.size(); os++)
					addControlUses(cls[i].info.name, (int)os + 1, buildSplits(cls[i].legs[os],
						noCourses, cls[i].legDistance[os], limit), uses);
			writeControls(out, uses);
			return HandlerResult();
		}
		std::vector<std::string> names;
		for (size_t i = 0; i < cls.size(); i++)
			names.push_back(cls[i].info.name);
		const std::string *key = m.param("class");
		int i = key ? findClass(names, *key) : -1;
		if (i < 0)
			return HandlerResult::fail(404, "class_not_found", "Unknown class.");
		int leg = 1;
		if (id == R_V1_CLASS_LEG_SPLITS) {
			const std::string *l = m.param("leg");
			// Digits only, at most three: "1abc", "+1" or "" is not a leg.
			leg = 0;
			if (l && !l->empty() && l->size() <= 3)
				for (size_t k = 0; k < l->size(); k++) {
					char ch = (*l)[k];
					if (ch < '0' || ch > '9') {
						leg = 0;
						break;
					}
					leg = leg * 10 + (ch - '0');
				}
			if (leg < 1 || leg > (int)cls[i].legs.size())
				return HandlerResult::fail(404, "leg_not_found", "Unknown leg.");
		}
		if (cls[i].legs.empty())
			return HandlerResult::fail(404, "leg_not_found", "The class has no legs.");
		writeSplits(out, cls[i].info.name, leg, buildSplits(cls[i].legs[leg - 1], noCourses,
			cls[i].legDistance[leg - 1], limit));
		return HandlerResult();
	}

	if (id == R_V1_STATUS) {
		// Relay counters are kept per leg by the program (ViestiWin
		// Seuranta form); H-139 concerns only the individual competition.
		// Teams: the row without a leg is the last leg of the class.
		std::vector<ClassStatusInfo> rows;
		StatusCounts totals;
		std::string cards;
		wchar_t b[LPSARJA + 1];
		rest::CsGuard lk3(&tall_CriticalSection);
		if (kilpparam.badgelaji == L'E')
			cards = "emit";
		else if (kilpparam.badgelaji == L'I')
			cards = "sportident";
		for (int srj = 0; srj < sarjaluku; srj++) {
			std::string name = utf8FromWide(Sarjat[srj].Sarjanimi(b, false));
			int nos = Sarjat[srj].ntosuus;
			if (nos > MAXOSUUSLUKU)
				nos = MAXOSUUSLUKU;
			std::vector<ClassStatusInfo> legs;
			for (int os = 0; os < nos; os++) {
				ClassStatusInfo r;
				r.className = name;
				r.leg = os + 1;
				r.counts.registered = nilm[srj];
				r.counts.results = ntulos[srj][os][0];
				r.counts.dnf = nkesk[srj][os];
				r.counts.dsq = nhyl[srj][os];
				r.counts.dns = neil[srj][os];
				int rest = r.counts.registered - r.counts.results - r.counts.dnf - r.counts.dsq
					- r.counts.dns;
				r.counts.open = rest > 0 ? rest : 0;
				legs.push_back(r);
			}
			ClassStatusInfo team;
			team.className = name;
			if (!legs.empty())
				team.counts = legs.back().counts;
			else
				team.counts.registered = team.counts.open = nilm[srj];
			totals.add(team.counts);
			rows.push_back(team);
			rows.insert(rows.end(), legs.begin(), legs.end());
		}
		lk3.release();
		writeStatus(out, cards, totals, rows);
		return HandlerResult();
	}

	// R_V1_STATUS_CONNECTIONS: next batch (V-STA-4).
	return HandlerResult::fail(503, "not_available", "Not implemented in this version.");
}

VData *vData = 0;

} // namespace

// Called from TFormMain (ViestiWin/UnitMain.cpp) after the data are loaded.
void vRestStart(void)
{
	if (!restApiRequested() || vData)
		return;
	vData = new VData;
	AppInfo app;
	app.application = "ViestiWin";
	app.relay = true;
	app.appVersion = utf8FromWide(VERSIOKDI);
	app.appBuild = utf8FromWide(BUILD);
#ifdef SPORTIDENT
	app.sportident = true;
#endif
	app.startedAtMs = restNowMs();
	std::wstring err;
	if (!restApiStart(vData, app, err)) {
		restApiStop();
		delete vData;
		vData = 0;
		writeerror_w(const_cast<wchar_t *>(err.c_str()), 0, true);
		return;
	}
	vData->commentatorMinLevel = restApiCommentatorMinLevel();
	vData->started = true;
}

// Called from TFormMain::FormCloseQuery before lopetus1().
void vRestStop(void)
{
	// If the server could not stop its threads, the data provider stays in
	// memory for them (review of #113, finding 3).
	if (restApiStop())
		delete vData;
	vData = 0;
}
