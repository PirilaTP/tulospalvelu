// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// REST API adapter of the individual competition (HkKisaWin, phase 1).
// Copies the needed fields of the globals under tall_CriticalSection and
// builds the JSON outside the lock (V-SUO-1); the rules are in
// Tp/RestModel.cpp. Phase 1 copies on every request; the read models and
// change counters (V-VM-*) come in phase 2. GUI only (V-ARK-7).

#ifdef _BORLAND_
#include <vcl.h>
#endif
#include <stdio.h>
#include <string>
#include <vector>
#include "HkDeclare.h"
#include "BuildNo.h"
#include "RestApp.h"
#include "RestLock.h"
#include "RestModel.h"

using namespace rest;

namespace {

// Same rule as onMukana in HkIx.cpp: a competitor absent from the stage
// (P) is not counted in the result service mode, unless POISSAMUKAAN or
// the class's combined points include absent competitors.
bool countedInStage(kilptietue &kilp, int i_pv)
{
	if (ToimintaTila != 2)
		return true;
	return kilp.tark(i_pv) != L'P' || kilpparam.poissamukaan >= 4 ||
		(i_pv == k_pv && kilpparam.poissamukaan > 0 &&
		(Sarjat[kilp.Sarja()].pistekaava[k_pv].yhtpiston & 6) == 6);
}

// kilpparam.kilplaji / alalaji letters as in Hk/HkXml.cpp (Dis, Sub).
const wchar_t SPORT_LETTERS[] = L"SHJUAMNPB";
const char *const SPORT_NAMES[] = { "orienteering", "skiing", "running", "swimming", "biathlon",
	"ski_jumping", "naval_pentathlon", "pentathlon", "biathlon_orienteering" };
const wchar_t SUB_LETTERS[] = L"RSPMAEDNIOLUFCHWT";
const char *const SUB_NAMES[] = { "regular", "sprint", "pursuit", "mass_start", "pair", "event",
	"rounds", "naval", "military", "obstacle", "life_saving", "utility_swim", "seamanship",
	"cross_country", "shooting", "swimming", "throwing" };

const char *letterName(wchar_t c, const wchar_t *letters, const char *const *names)
{
	if (!c)
		return "";
	const wchar_t *p = wcschr(letters, c);
	return p ? names[p - letters] : "";
}

// Date of the stage: pvparam.Date, or today when not set.
void stageDate(int pv, int &y, int &m, int &d)
{
	int dn = pvparam[pv].Date;
	if (dn > 1 && dn < 73110) {
		y = yDateNo(dn);
		m = mDateNo(dn);
		d = dDateNo(dn);
		return;
	}
	SYSTEMTIME st;
	GetLocalTime(&st);
	y = st.wYear;
	m = st.wMonth;
	d = st.wDay;
}

// Clock time of a stored time (ms from hour t0, TMAALI0 = not set). Taken
// modulo 24 h on the stage date, as the program shows it (aikatowstr_s).
LocalTime clockTime(int pv, long t)
{
	if (t == TMAALI0)
		return LocalTime();
	long long ms = ((long long)t + (long long)t0 * TUNTI) % VRK;
	if (ms < 0)
		ms += VRK;
	int y, m, d;
	stageDate(pv, y, m, d);
	return LocalTime::at(y, m, d, ms);
}

struct ClassSnap {
	ClassInfo info;
	std::vector<SplitDef> defs;
	std::vector<CourseDef> courses;
};

// Copies the classes (and combinations) of the active stage. Caller holds
// tall_CriticalSection.
void copyClasses(std::vector<ClassSnap> &out, std::vector<ClassCombination> &combos)
{
	int pv = k_pv;
	int n = sarjaluku + nsarjayhd;
	out.resize(n);
	for (int srj = 0; srj < n; srj++) {
		sarjatietue &s = Sarjat[srj];
		ClassSnap &c = out[srj];
		c.info.id = srj + 1;
		c.info.name = utf8FromWide(s.sarjanimi);
		c.info.longName = utf8FromWide(s.psarjanimi);
		c.info.distance = utf8FromWide(s.matka[pv]);
		c.info.firstStart = clockTime(pv, s.enslahto[pv]);
		if (s.luonne[pv] == 2)
			c.info.startType = "pursuit";
		else if (s.lahtovali[pv] == 0)
			c.info.startType = "mass";
		else
			c.info.startType = "interval";
		c.info.hiddenResults = s.piilotatulos;
		c.info.entries = nilm[srj];
		int nva = s.valuku[pv];
		if (nva < 0)
			nva = 0;
		if (nva > VALUKU)
			nva = VALUKU;
		for (int i = 0; i < nva; i++) {
			SplitDef d;
			d.code = s.va_koodi[pv][i];
			d.name = utf8FromWide(s.va_matka[pv][i]);
			d.visibility = s.va_piilota[pv][i];
			c.defs.push_back(d);
		}
		if (rata && nrata > 0 && srj < sarjaluku) {
			ratatp *rt = haerata_sarja(srj, pv);
			if (rt) {
				CourseDef cd;
				for (int k = 0; k < rt->rastiluku && k < MAXNRASTI; k++) {
					cd.codes.push_back(rt->rastikoodi[k]);
					cd.distancesM.push_back(rt->matka[k]);
				}
				// Course length (ratapit). viitmatka is only the last leg
				// to the finish; use it to complete the length when the
				// course has no ratapit (as UnitRadat.cpp does).
				if (rt->ratapit > 0)
					cd.finishM = rt->ratapit;
				else if (rt->rastiluku <= 0)
					cd.finishM = rt->viitmatka;
				else if (rt->rastiluku <= MAXNRASTI && rt->matka[rt->rastiluku - 1] > 0)
					cd.finishM = rt->matka[rt->rastiluku - 1] + rt->viitmatka;
				c.courses.push_back(cd);
			}
		}
	}
	combos.clear();
	for (int i = 0; i < nsarjayhd; i++) {
		ClassCombination k;
		k.name = utf8FromWide(Sarjat[sarjaluku + i].sarjanimi);
		for (int srj = 0; srj < sarjaluku; srj++)
			if (yhdsarjat[i][srj])
				k.classes.push_back(utf8FromWide(Sarjat[srj].sarjanimi));
		combos.push_back(k);
	}
	out.resize(sarjaluku);   // combinations are listed separately
}

class HkData : public DataProvider {
public:
	HkData() : commentatorMinLevel(1), started(false) {}
	bool ready() { return started && !vaiheenvaihto; }
	int stage() { return k_pv + 1; }
	// No change counter before the read models of phase 2 (V-VM-1).
	long long dataVersion() { return 0; }
	SourceInfo source()
	{
		// Phase 1: the data are the program's own; network freshness
		// (V-VKA-3) needs the connection hooks of a later batch.
		SourceInfo s;
		s.mode = "local";
		s.lastUpdateMs = restNowMs();
		return s;
	}
	HandlerResult handle(RouteId id, const RouteMatch &m, const HttpRequest &req, RoleSet roles,
		JsonWriter &out);

	int commentatorMinLevel;
	volatile bool started;
};

HandlerResult HkData::handle(RouteId id, const RouteMatch &m, const HttpRequest &req, RoleSet roles,
	JsonWriter &out)
{
	int limit = 9;
	if (id == R_V1_CLASS_SPLITS || id == R_V1_CONTROLS) {
		if (!visibilityLimit(roles, commentatorMinLevel, req.param("min_level"), limit))
			return HandlerResult::fail(400, "invalid_parameter", "min_level must be 0..10.");
	}
	int utcOff = restUtcOffsetMinutes();

	if (id == R_V1_COMPETITION) {
		CompetitionInfo c;
		rest::CsGuard lk1(&tall_CriticalSection);
		c.name = utf8FromWide(kilpailu);
		int y, mo, d;
		if (pvparam[k_pv].Date > 1 && pvparam[k_pv].Date < 73110) {
			stageDate(k_pv, y, mo, d);
			char b[16];
			sprintf(b, "%04d-%02d-%02d", y, mo, d);
			c.date = b;
		}
		c.sport = letterName(kilpparam.kilplaji, SPORT_LETTERS, SPORT_NAMES);
		c.subSport = letterName(kilpparam.alalaji, SUB_LETTERS, SUB_NAMES);
		c.stages = kilpparam.n_pv_akt > 0 ? kilpparam.n_pv_akt : 1;
		c.activeStage = k_pv + 1;
		lk1.release();
		writeCompetition(out, c, RestService::isoTime(restNowMs(), utcOff));
		return HandlerResult();
	}

	if (id == R_V1_CLASSES || id == R_V1_CLASS_SPLITS || id == R_V1_CONTROLS) {
		std::vector<ClassSnap> cls;
		std::vector<ClassCombination> combos;
		rest::CsGuard lk2(&tall_CriticalSection);
		copyClasses(cls, combos);
		lk2.release();

		if (id == R_V1_CLASSES) {
			std::vector<ClassInfo> info;
			for (size_t i = 0; i < cls.size(); i++)
				info.push_back(cls[i].info);
			writeClasses(out, info, combos, utcOff);
			return HandlerResult();
		}
		if (id == R_V1_CLASS_SPLITS) {
			std::vector<std::string> names;
			for (size_t i = 0; i < cls.size(); i++)
				names.push_back(cls[i].info.name);
			const std::string *key = m.param("class");
			int i = key ? findClass(names, *key) : -1;
			if (i < 0)
				return HandlerResult::fail(404, "class_not_found", "Unknown class.");
			writeSplits(out, cls[i].info.name, 0,
				buildSplits(cls[i].defs, cls[i].courses, cls[i].info.distance, limit));
			return HandlerResult();
		}
		std::vector<std::pair<int, ControlUse> > uses;
		for (size_t i = 0; i < cls.size(); i++)
			addControlUses(cls[i].info.name, 0,
				buildSplits(cls[i].defs, cls[i].courses, cls[i].info.distance, limit), uses);
		writeControls(out, uses);
		return HandlerResult();
	}

	if (id == R_V1_STATUS) {
		// Counted from the records, not copied from nilm/ntulos: the global
		// counters have an open defect (H-139, V-STA-1). The lock is held
		// for one record at a time (V-SUO-1, as V-VM-15).
		std::vector<std::string> names;
		std::string cards;
		int n, pv;
		rest::CsGuard lk3(&tall_CriticalSection);
		n = nrec;
		pv = k_pv;
		for (int srj = 0; srj < sarjaluku; srj++)
			names.push_back(utf8FromWide(Sarjat[srj].sarjanimi));
		if (kilpparam.badgelaji == L'E')
			cards = "emit";
		else if (kilpparam.badgelaji == L'I')
			cards = "sportident";
		lk3.release();

		std::vector<ClassStatusInfo> byClass(names.size());
		for (size_t i = 0; i < names.size(); i++)
			byClass[i].className = names[i];
		kilptietue kilp;
		for (int d = 1; d < n; d++) {
			rest::CsGuard lk4(&tall_CriticalSection);
			bool stageChanged = vaiheenvaihto || k_pv != pv;
			int srj = -1;
			wchar_t st = 0;
			bool finish = false;
			if (!stageChanged && d < nrec) {
				kilp.GETREC(d);
				if (!kilp.kilpstatus && countedInStage(kilp, pv)) {
					srj = kilp.Sarja();
					st = kilp.tark();
					finish = kilp.p_aika(0, 1) != 0;
				}
			}
			lk4.release();
			if (stageChanged)
				return HandlerResult::fail(503, "not_ready", "Stage change in progress.");
			if (srj >= 0 && srj < (int)byClass.size())
				countCompetitor(byClass[srj].counts, st, finish);
		}
		StatusCounts totals;
		for (size_t i = 0; i < byClass.size(); i++)
			totals.add(byClass[i].counts);
		writeStatus(out, cards, totals, byClass);
		return HandlerResult();
	}

	// R_V1_STATUS_CONNECTIONS: next batch (V-STA-4).
	return HandlerResult::fail(503, "not_available", "Not implemented in this version.");
}

HkData *hkData = 0;

} // namespace

// Called from TFormMain::Initialisoi after the data are loaded.
void hkRestStart(void)
{
	if (!restApiRequested() || hkData)
		return;
	hkData = new HkData;
	AppInfo app;
	app.application = "HkKisaWin";
	app.relay = false;
	app.appVersion = utf8FromWide(VERSIOKDI);
	app.appBuild = utf8FromWide(BUILD);
#ifdef SPORTIDENT
	app.sportident = true;
#endif
	app.startedAtMs = restNowMs();
	std::wstring err;
	if (!restApiStart(hkData, app, err)) {
		restApiStop();
		delete hkData;
		hkData = 0;
		writeerror_w(const_cast<wchar_t *>(err.c_str()), 0, true);
		return;
	}
	hkData->commentatorMinLevel = restApiCommentatorMinLevel();
	hkData->started = true;
}

// Called from TFormMain::FormCloseQuery before lopetus1().
void hkRestStop(void)
{
	// If the server could not stop its threads, the data provider stays in
	// memory for them (review of #113, finding 3).
	if (restApiStop())
		delete hkData;
	hkData = 0;
}
