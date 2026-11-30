// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// REST API adapter of the relay (ViestiWin, phase 1). Same pattern as
// Hk/HkRest.cpp: copy under tall_CriticalSection, JSON outside the lock
// (V-SUO-1). Legs are numbered 1..ntosuus (V-API-11). Course distances
// are not used: relay courses depend on the team (haerata(kilp, osuus),
// forking), so the split distances come from the va_matka texts.
// GUI only (V-ARK-7).
//
// Phase 2, batch 2: the change hooks restTallennus, restMuutos and
// restSarjaMuutos (VDeclare.h, #ifndef _CONSOLE at the call sites) feed
// the change counters per class and leg and the event log
// (Tp/RestChanges.h).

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
#include <process.h>
#include "RestChanges.h"
#include "RestModel.h"
#include "RestReadModel.h"
#include "VSeuranta.h"

using namespace rest;

namespace {

// Never deleted; see Hk/HkRest.cpp.
ChangeTracker *volatile vChanges = 0;
EventLog *volatile vEventLog = 0;

long long clockOfDay(long t)
{
	if (t == TMAALI0)
		return -1;
	return msOfDay((long long)t + (long long)t0 * TUNTI);
}

// Common fields of an event about team record d; os = runner index
// (ostiet) or -1 for the team.
void fillTeam(Event &e, kilptietue &k, int d, int os, long long now)
{
	clearEvent(e);
	e.recordedAtMs = now;
	e.classId = k.sarja + 1;
	e.bib = k.kilpno;
	e.record = d;
	wchar_t b[LSEURA + OSNIMIL + 8];
	if (os >= 0) {
		e.leg = Sarjat[k.sarja].yosuus[os] + 1;
		e.status = k.Tark(os, 0);
		k.Nimi(b, OSNIMIL + 1, os);
		setEventTextW(e.name, sizeof(e.name), b);
	}
	// Team events (os < 0) have no status: Tark(-1) would read
	// ostiet[-1] before it handles the team case.
	k.Joukkue(b, LSEURA + 5);
	setEventTextW(e.club, sizeof(e.club), b);
	wchar_t m[8];
	m[0] = 0;
	k.Maa(m);
	m[3] = 0;
	setEventTextW(e.country, sizeof(e.country), m);
}

// Events of one save (V-VM-17, V-PST-5), stored team o against new team
// n. Runs in tallenna under tall_CriticalSection; compares the two
// records only. Ranks are not known at this point in the relay (tallenna
// does not call haesija), so rank stays 0 (null).
void publishEvents(EventLog &log, int d, kilptietue &o, kilptietue &n, long long now)
{
	Event e;
	int srj = n.sarja;
	bool sameClass = o.sarja == srj;

	if (!sameClass || o.kilpno != n.kilpno || o.joukkue != n.joukkue || strcmp(o.seura, n.seura) ||
		strcmp(o.maa, n.maa) || strcmp(o.joukknimi, n.joukknimi)) {
		fillTeam(e, n, d, -1, now);
		e.type = EVENT_COMPETITOR_UPDATE;
		log.publish(e);
	}
	if (!sameClass || srj < 0 || srj >= sarjaluku)
		return;

	int nos = Sarjat[srj].osuusluku;
	if (nos > MAXOSUUSLUKU)
		nos = MAXOSUUSLUKU;
	for (int os = 0; os < nos; os++) {
		osrec &ro = o.ostiet[os], &rn = n.ostiet[os];
		if (ro == rn)
			continue;
		int yos = Sarjat[srj].yosuus[os];
		if (strcmp(ro.nimi, rn.nimi) || strcmp(ro.osseura, rn.osseura) ||
			ro.badge[0] != rn.badge[0] || ro.badge[1] != rn.badge[1]) {
			fillTeam(e, n, d, os, now);
			e.type = EVENT_COMPETITOR_UPDATE;
			log.publish(e);
		}

		long os0 = ro.Maali(-1), ns0 = rn.Maali(-1);
		TimeChange c = classifyTime(os0 == TMAALI0 ? NO_TIME : os0, ns0 == TMAALI0 ? NO_TIME : ns0);
		if (c != TIME_SAME) {
			fillTeam(e, n, d, os, now);
			e.type = EVENT_START_CHANGE;
			e.point = EVENT_POINT_START;
			e.clockMs = clockOfDay(ns0);
			e.cleared = c == TIME_CLEARED;
			log.publish(e);
		}

		// Splits in order, then the finish of the leg.
		int nva = Sarjat[srj].valuku[yos];
		if (nva < 0)
			nva = 0;
		if (nva > VAIKALUKU)
			nva = VAIKALUKU;
		for (int i = 1; i <= nva + 1; i++) {
			int va = i <= nva ? i : 0;
			long ot = ro.Maali(va), nt = rn.Maali(va);
			c = classifyTime(ot == TMAALI0 ? NO_TIME : ot, nt == TMAALI0 ? NO_TIME : nt);
			int type = timeEventType(c);
			if (type < 0)
				continue;
			fillTeam(e, n, d, os, now);
			e.type = type;
			e.point = va;
			e.controlCode = va ? Sarjat[srj].va_koodi[yos][va - 1] : 0;
			if (nt != TMAALI0) {
				long tls = n.Tulos(os, va);
				e.timeMs = tls ? tls : -1;
				e.clockMs = clockOfDay(nt);
			}
			e.cleared = c == TIME_CLEARED;
			log.publish(e);
		}

		if (statusEventNeeded(ro.keskhyl, rn.keskhyl)) {
			fillTeam(e, n, d, os, now);
			e.type = EVENT_STATUS;
			e.point = EVENT_POINT_FINISH;
			log.publish(e);
		}
		if (strcmp(ro.ampsakot, rn.ampsakot) || ro.sakko != rn.sakko) {
			fillTeam(e, n, d, os, now);
			e.type = EVENT_PENALTY;
			e.point = EVENT_POINT_FINISH;
			log.publish(e);
		}
	}
}

// ---------------------------------------------------------------------
// Read models (phase 2, batch 3; V-VM-2, V-VM-4, V-VM-15, V-SUO-1).

// Reads the team records for the store and the loader under
// tall_CriticalSection and kilpdat_CriticalSection (the program's lock
// order). A model slot is a class and a leg (yosuus, 0-based).
class VSource : public ClassSource, public RecordProbe {
public:
	bool copyRows(int classIdx, int leg, const std::vector<int> &records,
		std::vector<ModelRow> &rows, int &pointCount, long long &lockMs)
	{
		rows.reserve(records.size());
		kilptietue k;
		EnterCriticalSection(&tall_CriticalSection);
		long long t = restNowMs();
		EnterCriticalSection(&kilpdat_CriticalSection);
		pointCount = vSeurantaPisteet(classIdx, leg);
		int n = (int)datf2.numrec;
		for (size_t i = 0; pointCount > 0 && i < records.size(); i++) {
			int d = records[i];
			if (d < 1 || d >= n)
				continue;
			GETREC(&k, d);
			if (vSeurantaSarja(k) != classIdx)
				continue;
			rows.push_back(ModelRow());
			if (!vSeurantaRivi(k, d, leg, rows.back()))
				rows.pop_back();
		}
		LeaveCriticalSection(&kilpdat_CriticalSection);
		lockMs = restNowMs() - t;
		LeaveCriticalSection(&tall_CriticalSection);
		if (pointCount <= 0)
			pointCount = 1;   // no such leg: an empty model
		return true;
	}
	int recordCount()
	{
		EnterCriticalSection(&tall_CriticalSection);
		int n = (int)datf2.numrec;
		LeaveCriticalSection(&tall_CriticalSection);
		return n;
	}
	// Loader thread only: probe_ is not shared.
	int classOf(int d)
	{
		int srj = -1;
		EnterCriticalSection(&tall_CriticalSection);
		EnterCriticalSection(&kilpdat_CriticalSection);
		if (d >= 1 && d < (int)datf2.numrec) {
			GETREC(&probe_, d);
			srj = vSeurantaSarja(probe_);
		}
		LeaveCriticalSection(&kilpdat_CriticalSection);
		LeaveCriticalSection(&tall_CriticalSection);
		return srj;
	}
	bool busy() { return false; }   // the relay has no stages
private:
	kilptietue probe_;
};

long long storeClock() { return restNowMs(); }

// Never deleted (see vChanges).
VSource *vSource = 0;
ModelStore *vStore = 0;
ModelLoader *vLoader = 0;
HANDLE vLoaderThread = 0;
volatile long vLoaderStop = 0;

// Background thread of the loader (V-VM-15).
unsigned __stdcall loaderThread(void *)
{
	while (!atomicLoad(&vLoaderStop)) {
		try {
			vLoader->runOnce(*vSource);
		} catch (...) {
		}
		sleepMs(50);
	}
	return 0;
}

// Marks the changed legs of team d (all legs when the team data or the
// class changed).
void trackTeam(ChangeTracker &ch, int d, kilptietue &o, kilptietue &n, long long now)
{
	int srj = n.sarja;
	if (o.sarja != srj) {
		ch.recordChanged(d, o.sarja, -1, now);
		ch.recordChanged(d, srj, -1, now);
		return;
	}
	if (o.vert0(n) != 0 || srj < 0 || srj >= sarjaluku) {
		ch.recordChanged(d, srj, -1, now);
		return;
	}
	bool any = false;
	int nos = Sarjat[srj].osuusluku;
	if (nos > MAXOSUUSLUKU)
		nos = MAXOSUUSLUKU;
	for (int os = 0; os < nos; os++) {
		if (!(o.ostiet[os] == n.ostiet[os])) {
			ch.recordChanged(d, srj, Sarjat[srj].yosuus[os], now);
			any = true;
		}
	}
	if (!any)
		ch.recordChanged(d, srj, -1, now);
}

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
	// After the initial load of the read models (V-VM-15, V-VKA-2).
	bool ready() { return started && vLoader && vLoader->ready(); }
	int stage() { return 1; }
	long long dataVersion()   // V-VM-1, V-API-10
	{
		ChangeTracker *ch = vChanges;
		return ch ? ch->version() : 0;
	}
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
		EnterCriticalSection(&tall_CriticalSection);
		c.name = utf8FromWide(kilpailu);
		int y, mo, d;
		if (competitionDate(y, mo, d)) {
			char b[16];
			sprintf(b, "%04d-%02d-%02d", y, mo, d);
			c.date = b;
		}
		c.sport = sportName(kilpparam.kilplaji);
		LeaveCriticalSection(&tall_CriticalSection);
		writeCompetition(out, c, RestService::isoTime(restNowMs(), utcOff));
		return HandlerResult();
	}

	if (id == R_V1_CLASSES || id == R_V1_CLASS_SPLITS || id == R_V1_CLASS_LEG_SPLITS
		|| id == R_V1_CONTROLS) {
		std::vector<ClassSnap> cls;
		std::vector<ClassCombination> combos;
		EnterCriticalSection(&tall_CriticalSection);
		copyClasses(cls, combos);
		LeaveCriticalSection(&tall_CriticalSection);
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
		EnterCriticalSection(&tall_CriticalSection);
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
		LeaveCriticalSection(&tall_CriticalSection);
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
	if (!vChanges) {
		ChangeTracker *ch = new ChangeTracker(MAXSARJALUKU, MAXOSUUSLUKU, maxrec + 1);
		ch->markAllDirty();   // initial load (V-VM-15, batch 3)
		vEventLog = new EventLog((size_t)restApiEventsBufferSize());
		CacheConfig cc = restApiCacheConfig();
		StoreConfig sc;
		sc.minIntervalMs = cc.rebuildMinIntervalMs;
		sc.staleMaxMs = cc.staleMaxMs;
		vSource = new VSource;
		vStore = new ModelStore(*ch, MAXSARJALUKU, MAXOSUUSLUKU, maxrec + 1, sc, storeClock);
		vLoader = new ModelLoader(*vStore, *ch);
		vChanges = ch;
	}
	if (!vLoaderThread) {
		vLoaderStop = 0;
		vLoaderThread = (HANDLE)_beginthreadex(0, 64 * 1024, loaderThread, 0, 0, 0);
	}
	vData->started = true;
}

// Called from TFormMain::FormCloseQuery before lopetus1().
void vRestStop(void)
{
	vChanges = 0;   // the hooks stop; memory stays (see vChanges)
	vEventLog = 0;
	if (vLoaderThread) {
		atomicExchange(&vLoaderStop, 1);
		WaitForSingleObject(vLoaderThread, 5000);
		CloseHandle(vLoaderThread);
		vLoaderThread = 0;
	}
	restApiStop();
	delete vData;
	vData = 0;
}

// Change hooks of the save path (VDeclare.h, V-VM-13). A failure never
// stops the save.

// From tallenna (Juk/vdat.cpp) under tall_CriticalSection, before the new
// record is stored.
void restTallennus(int d, kilptietue *vanha, kilptietue *uusi)
{
	ChangeTracker *ch = vChanges;
	if (!ch || !uusi)
		return;
	try {
		long long now = restNowMs();
		if (vanha)
			trackTeam(*ch, d, *vanha, *uusi, now);
		else
			ch->recordChanged(d, uusi->sarja, -1, now);
		EventLog *log = vEventLog;
		if (log && vanha && !vanha->kilpstatus && !uusi->kilpstatus)
			publishEvents(*log, d, *vanha, *uusi, now);
	} catch (...) {
	}
}

// Team added or deleted, or stored with kilptietue::putrec(d, true).
void restMuutos(int d, int srj)
{
	ChangeTracker *ch = vChanges;
	if (!ch)
		return;
	try {
		ch->recordChanged(d, srj, -1, restNowMs());
	} catch (...) {
	}
}

// Class data or split points written (kirjsarjat, kirjEventXml).
void restSarjaMuutos(void)
{
	ChangeTracker *ch = vChanges;
	if (ch)
		ch->classChanged(-1, restNowMs());
}
