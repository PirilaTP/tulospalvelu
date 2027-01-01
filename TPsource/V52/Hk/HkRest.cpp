// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// REST API adapter of the individual competition (HkKisaWin, phase 1).
// Copies the needed fields of the globals under tall_CriticalSection and
// builds the JSON outside the lock (V-SUO-1); the rules are in
// Tp/RestModel.cpp. Phase 1 copies on every request; the read models
// come in phase 2. GUI only (V-ARK-7).
//
// Phase 2, batch 2: the change hooks restTallennus, restMuutos and
// restSarjaMuutos (declared in HkDeclare.h, empty in HkConsole/HkCons0.cpp)
// feed the change counters and the event log (Tp/RestChanges.h).

#ifdef _BORLAND_
#include <vcl.h>
#endif
#include <stdio.h>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include "HkDeclare.h"
#include "BuildNo.h"
#include "RestApp.h"
#include "RestLock.h"
#include <process.h>
#include "HkSeuranta.h"
#include "RestChanges.h"
#include "RestModel.h"
#include "RestReadModel.h"
#include "RestStandings.h"
#include "RestCompetitors.h"
#include "RestCis.h"
#include "RestPassings.h"
#include "RestSafety.h"
#include "RestDocs.h"
#include "RestResultDocs.h"
#include "HkRestDoc.h"
#include "RestDocJson.h"
#include "RestLinkProbe.h"
#include "UnitSakkoKierr.h"

using namespace rest;

// Globals of the print code (they are not in a header).
extern wchar_t tulostus_lisateksti_tul[201];   // extra text of the list
extern wchar_t piirinimi[][41];                // district names of the print dialog
extern int piiriluku;

namespace {

// Created by hkRestStart before the API answers and never deleted: the
// save path may call the hooks from any thread until the program ends, so
// hkRestStop only detaches them (the memory goes with the process).
ChangeTracker *volatile hkChanges = 0;
EventLog *volatile hkEventLog = 0;

// Phase 5 batch 3 (V-SYO-3b): the start times set through the API, and
// the save that HkData::enter is doing now. The save path calls
// restTallennus in the saving thread, so the thread id tells an API save
// from a save of the program that runs at the same time in another thread
// (some saves of the program take no tall_CriticalSection, H-010).
StartSources *volatile hkStartSources = 0;
volatile DWORD hkApiSaveThread = 0;
volatile int hkApiSaveRecord = 0;

// Stored clock time (TMAALI0 = none) as ms of the day, -1 = none.
long long clockOfDay(long t)
{
	if (t == TMAALI0)
		return -1;
	return msOfDay((long long)t + (long long)t0 * TUNTI);
}

// Highlight class 0..3 of record d from the VIP lines of korostus<pv>.lst
// (lueKorRajat, Hk/HkInit.cpp); 0 if the list was not read. Under
// tall_CriticalSection (V-SRJ-12, V-PST-6).
int hkVip(int d)
{
	if (!vipLaji || d < 0 || d > maxrec)
		return 0;
	int v = (int)vipLaji[d];
	return v >= 0 && v <= 3 ? v : 0;
}

// Common fields of an event about competitor d (new record values).
void fillCompetitor(Event &e, kilptietue &k, int d, long long now)
{
	clearEvent(e);
	e.recordedAtMs = now;
	e.classId = k.Sarja() + 1;
	e.leg = 0;
	e.bib = k.id();
	e.record = d;
	e.status = (char)k.tark();
	wchar_t nb[LSNIMI + LENIMI + 4];
	k.nimi(nb, LSNIMI + LENIMI + 2, false);
	setEventTextW(e.name, sizeof(e.name), nb);
	setEventTextW(e.club, sizeof(e.club), k.seura);
	setEventTextW(e.country, sizeof(e.country), k.maa);
	e.badge = (int)k.Badge(k_pv, 0);
	e.vip = (char)hkVip(d);
}

// Pass of the code of split point piste (1-based) on the class's split
// list, as in the point ids {code}.{n} (Tp/RestModel.cpp buildSplits).
int occurrenceOf(int srj, int piste)
{
	int code = Sarjat[srj].va_koodi[k_pv][piste - 1];
	int n = 1;
	for (int j = 1; j < piste; j++)
		if (Sarjat[srj].va_koodi[k_pv][j - 1] == code)
			n++;
	return n > 127 ? 0 : n;
}

// The start that counts in the active stage: the actual start (a start
// gate or punch), else the drawn one. With a start gate the drawn start
// alone is also a start time, before the competitor has started.
long startOf(kilptietue &k)
{
	long t = k.p_aika(-1);
	return t == TMAALI0 ? (long)k.pv[k_pv].tlahto : t;
}

// Events of one save, from the stored record o and the new record n
// (V-VM-17, V-PST-5). Runs under kilpdat_CriticalSection: only compares
// fields of the two records, no look-ups.
void publishEvents(EventLog &log, int d, kilptietue &o, kilptietue &n, long long now)
{
	Event e;
	int srj = n.Sarja();
	bool sameClass = o.Sarja() == srj;

	if (!sameClass || o.id() != n.id() || wcscmp(o.sukunimi, n.sukunimi) ||
		wcscmp(o.etunimi, n.etunimi) || wcscmp(o.seura, n.seura) || wcscmp(o.maa, n.maa) ||
		o.Badge(k_pv, 0) != n.Badge(k_pv, 0) || o.Badge(k_pv, 1) != n.Badge(k_pv, 1)) {
		fillCompetitor(e, n, d, now);
		e.type = EVENT_COMPETITOR_UPDATE;
		log.publish(e);
	}
	// After a class change the points of the two classes do not match;
	// the competitor_update event and the read model tell the rest.
	if (!sameClass || srj < 0 || srj >= sarjaluku)
		return;

	long os = startOf(o), ns = startOf(n);
	TimeChange c = classifyTime(os == TMAALI0 ? NO_TIME : os, ns == TMAALI0 ? NO_TIME : ns);
	if (c != TIME_SAME) {
		fillCompetitor(e, n, d, now);
		e.type = EVENT_START_CHANGE;
		e.point = EVENT_POINT_START;
		e.clockMs = clockOfDay(ns);
		e.cleared = c == TIME_CLEARED;
		// Where the start came from (phase 5 batch 3, V-SYO-3b).
		StartSources *ss = hkStartSources;
		if (ss) {
			if (hkApiSaveThread == GetCurrentThreadId() && hkApiSaveRecord == d) {
				e.origin |= EVENT_ORIGIN_API;
				ss->noteApi(d, k_pv, ns);
			}
			else if (ss->takeApi(d, k_pv, os)) {
				e.origin |= EVENT_ORIGIN_PREVIOUS_API;
				StartOverride ov;
				ov.atMs = now;
				ov.bib = n.id();
				ov.apiMs = clockOfDay(os);
				ov.newMs = clockOfDay(ns);
				ss->addOverride(ov);
			}
		}
		log.publish(e);
	}

	// Splits in order, then the finish. Time 0 means "no time" here.
	int nva = Sarjat[srj].valuku[k_pv];
	if (nva < 0)
		nva = 0;
	if (nva > VALUKU)
		nva = VALUKU;
	for (int i = 1; i <= nva + 1; i++) {
		int piste = i <= nva ? i : 0;
		long ot = o.p_aika(piste), nt = n.p_aika(piste);
		c = classifyTime(ot ? ot : NO_TIME, nt ? nt : NO_TIME);
		int type = timeEventType(c);
		if (type < 0)
			continue;
		fillCompetitor(e, n, d, now);
		e.type = type;
		e.point = piste;
		e.controlCode = piste ? Sarjat[srj].va_koodi[k_pv][piste - 1] : 0;
		if (piste && e.controlCode > 0)
			e.occurrence = (char)occurrenceOf(srj, piste);
		if (nt) {
			e.timeMs = nt;
			e.clockMs = clockOfDay(n.maali(piste));
			e.rank = n.p_sija(piste);
		}
		e.cleared = c == TIME_CLEARED;
		// A stored time at a split point with a code is also a punch,
		// published first (V-WS-6, V-WS-6a; decision 4 of 10.4).
		if (piste && e.controlCode > 0 && c != TIME_CLEARED) {
			Event p = e;
			p.type = EVENT_PUNCH;
			log.publish(p);
		}
		log.publish(e);
	}

	if (statusEventNeeded((char)o.tark(), (char)n.tark())) {
		fillCompetitor(e, n, d, now);
		e.type = EVENT_STATUS;
		e.point = EVENT_POINT_FINISH;
		log.publish(e);
	}
	if (wcscmp(o.pv[k_pv].asakot, n.pv[k_pv].asakot) || o.pv[k_pv].sakko != n.pv[k_pv].sakko) {
		fillCompetitor(e, n, d, now);
		e.type = EVENT_PENALTY;
		e.point = EVENT_POINT_FINISH;
		// The shootings and the one that changed (phase 5 batch 5).
		int ns = Sarjat[srj].lsak[k_pv], changed = 0, which = 0;
		if (ns > LSAKKO)
			ns = LSAKKO;
		if (ns > (int)sizeof(e.shootings) - 1)
			ns = (int)sizeof(e.shootings) - 1;
		for (int i = 0; i < ns; i++) {
			wchar_t a = o.pv[k_pv].asakot[i], b = n.pv[k_pv].asakot[i];
			e.shootings[i] = b >= L'0' && b <= L'9' ? (char)b : '-';
			if (a != b) {
				changed++;
				which = i + 1;
			}
		}
		e.shooting = (char)(changed == 1 ? which : 0);
		log.publish(e);
	}
}

// ---------------------------------------------------------------------
// Read models (phase 2, batch 3; V-VM-2, V-VM-4, V-VM-15, V-SUO-1).

// Reads the records for the store and the loader. Lock order as in the
// program: tall_CriticalSection, then kilpdat_CriticalSection.
//
// copyClass holds the locks only while it copies the records of the class
// with kilptietue::operator= (field copies into arrays that already exist,
// no allocation; V-SUO-1). The copies are constructed before the locks are
// taken (the constructors allocate the stage and split arrays), and the
// rows of HkSeuranta are computed on them after the locks are released.
// Those read the record, Sarjat, pvparam, kilpparam and k_pv only; a stage
// change during the computation discards the build. The load test measured
// 9-14 ms of lock time for 3000 competitors with the result stream when the
// rows were computed under the lock (doc/rest-api-toteutus.md 9.12).
void classDefs(int srj, int pv, std::vector<SplitDef> &defs, std::vector<CourseDef> &courses);
void stageDate(int pv, int &y, int &m, int &d);

// Record copies for one build; several builds can run at the same time.
class RecordCopies {
public:
	explicit RecordCopies(size_t n) : k(n ? new kilptietue[n] : 0) {}
	~RecordCopies() { delete[] k; }
	kilptietue *k;
private:
	RecordCopies(const RecordCopies &);
	RecordCopies &operator=(const RecordCopies &);
};

class HkSource : public ClassSource, public RecordProbe {
public:
	bool copyClass(int classIdx, int leg, const std::vector<int> &records, ClassModel &m,
		long long &lockMs)
	{
		(void)leg;
		std::vector<ModelRow> &rows = m.rows;
		rows.reserve(records.size());
		RecordCopies copies(records.size());
		std::vector<int> recs;
		recs.reserve(records.size());
		rest::CsGuard lk1(&tall_CriticalSection);
		if (vaiheenvaihto) {
			lk1.release();
			return false;
		}
		long long t = restNowMs();
		if (classIdx >= sarjaluku) {
			lk1.release();
			return false;
		}
		m.pointCount = hkSeurantaPisteet(classIdx);
		m.className = utf8FromWide(Sarjat[classIdx].sarjanimi);
		m.distance = utf8FromWide(Sarjat[classIdx].matka[k_pv]);
		classDefs(classIdx, k_pv, m.splitDefs, m.courses);
		m.splitDefs.resize(m.pointCount - 1);
		stageDate(k_pv, m.year, m.month, m.day);
		int laika = (int)pvparam[k_pv].laika;
		m.timeDecimals = laika > 9 ? (laika - 9 > 3 ? 3 : laika - 9) : 0;
		int stage = k_pv;
		m.pursuit = Sarjat[classIdx].luonne[k_pv] == 2;
		m.hasTotals = kilpparam.n_pv_akt > 1 && k_pv > Sarjat[classIdx].enspv &&
			!Sarjat[classIdx].pisteytulos();
		std::vector<int> vips;
		vips.reserve(records.size());
		rest::CsGuard lk2(&kilpdat_CriticalSection);
		for (size_t i = 0; i < records.size(); i++) {
			int d = records[i];
			if (d < 1 || d >= nrec)
				continue;
			if (hkSeurantaSarja(kilparr[d]) != classIdx)
				continue;
			copies.k[recs.size()] = kilparr[d];
			recs.push_back(d);
			vips.push_back(hkVip(d));
		}
		lk2.release();
		lockMs = restNowMs() - t;
		lk1.release();

		// Outside the locks: the rows from the copies.
		for (size_t i = 0; i < recs.size(); i++) {
			rows.push_back(ModelRow());
			hkSeurantaRivi(copies.k[i], recs[i], rows.back());
			rows.back().extra.vip = vips[i];
		}
		if (vaiheenvaihto || k_pv != stage)
			return false;   // the rows may mix two stages
		return true;
	}
	int recordCount()
	{
		rest::CsGuard lk3(&tall_CriticalSection);
		int n = nrec;
		lk3.release();
		return n;
	}
	int classOf(int d)
	{
		int srj = -1;
		rest::CsGuard lk4(&tall_CriticalSection);
		rest::CsGuard lk5(&kilpdat_CriticalSection);
		if (d >= 1 && d < nrec && !vaiheenvaihto)
			srj = hkSeurantaSarja(kilparr[d]);
		lk5.release();
		lk4.release();
		return srj;
	}
	bool busy() { return vaiheenvaihto; }
};

long long storeClock() { return restNowMs(); }

// Created with the tracker, never deleted (see hkChanges).
HkSource *hkSource = 0;
ModelStore *hkStore = 0;
ModelLoader *hkLoader = 0;
HANDLE hkLoaderThread = 0;
volatile long hkLoaderStop = 0;

// ---------------------------------------------------------------------
// Read model of the whole competition (phase 3, batch 3; V-VM-5).

SnapshotSlot *hkRoster = 0;        // created with the tracker, never deleted
SpinLock hkRosterLock;             // guards hkRosterStats
RosterStats hkRosterStats;
long long hkRosterIntervalMs = 1000;   // cache.snapshot_interval_ms at start
long long hkRosterVersion = -1;    // loader thread only
long long hkRosterStartMs = 0;     // loader thread only

void rosterFailed()
{
	SpinGuard g(hkRosterLock);
	hkRosterStats.failures++;
	hkRosterStats.lastFailed = true;
}

// Copies every record under the program's locks into copies constructed
// before (kilptietue::operator=, as copyClass), with the card-read flag of
// the emit index; the rows and the class entries are built after the locks
// are released. Sarjat, pvparam and the courses are read without the lock
// as in the class models (decision 74). A stage change during the build
// discards it.
bool buildRoster(long long version)
{
	long long t0 = restNowMs();
	rest::CsGuard lk6(&tall_CriticalSection);
	int n = nrec;
	lk6.release();
	if (n < 1)
		n = 1;
	RecordCopies copies((size_t)n);
	std::vector<int> recs;
	std::vector<char> cardRead;
	recs.reserve(n);
	cardRead.reserve(n);

	rest::CsGuard lk7(&tall_CriticalSection);
	if (vaiheenvaihto) {
		lk7.release();
		return false;
	}
	long long t = restNowMs();
	int stage = k_pv;
	rest::CsGuard lk8(&kilpdat_CriticalSection);
	int lim = nrec < n ? nrec : n;
	for (int d = 1; d < lim; d++) {
		if (hkSeurantaSarja(kilparr[d]) < 0)
			continue;
		copies.k[recs.size()] = kilparr[d];
		cardRead.push_back(emitjarr[0] && emitjarr[0][d] >= 0 ? 1 : 0);
		recs.push_back(d);
	}
	lk8.release();
	long long lockMs = restNowMs() - t;
	lk7.release();

	RosterModel *m = new RosterModel;
	m->relay = false;
	m->stage = stage + 1;
	stageDate(stage, m->year, m->month, m->day);
	m->zeroClockMs = clockOfDay(0);   // the safety clock's anchor (review of #116, R2)
	int laika = (int)pvparam[stage].laika;
	m->timeDecimals = laika > 9 ? (laika - 9 > 3 ? 3 : laika - 9) : 0;
	for (int srj = 0; srj < sarjaluku; srj++) {
		m->classes.push_back(RosterClass());
		RosterClass &c = m->classes.back();
		hkTilanneSarja(srj, c);
		classDefs(srj, stage, c.splitDefs, c.courses);
		if ((int)c.splitDefs.size() > c.splits)
			c.splitDefs.resize(c.splits);
	}
	m->rows.resize(recs.size());
	for (size_t i = 0; i < recs.size(); i++)
		hkTilanneRivi(copies.k[i], recs[i], cardRead[i] != 0, m->rows[i]);
	finishRoster(*m);
	if (vaiheenvaihto || k_pv != stage) {
		m->release();
		return false;
	}
	long long now = restNowMs();
	m->version = version;
	m->builtAtMs = now;
	m->buildMs = now - t0;
	m->lockMs = lockMs;
	m->setBuilt(version, now);
	long long rows = (long long)m->rows.size();
	hkRoster->publish(m);

	SpinGuard g(hkRosterLock);
	RosterStats &s = hkRosterStats;
	s.builds++;
	s.lastFailed = false;
	s.rows = rows;
	s.version = version;
	s.lastBuildMs = now - t0;
	if (s.lastBuildMs > s.maxBuildMs)
		s.maxBuildMs = s.lastBuildMs;
	s.lastLockMs = lockMs;
	if (lockMs > s.maxLockMs)
		s.maxLockMs = lockMs;
	return true;
}

// After each loader round: a new model when the competition has changed,
// at most once per cache.snapshot_interval_ms (V-VM-5), and only after the
// initial load.
void maybeBuildRoster()
{
	ChangeTracker *ch = hkChanges;
	if (!hkRoster || !ch || !hkLoader || !hkLoader->ready() || vaiheenvaihto)
		return;
	long long v = ch->version(), now = restNowMs();
	if (!rosterDue(v, hkRosterVersion, now, hkRosterStartMs, hkRosterIntervalMs))
		return;
	hkRosterStartMs = now;
	if (buildRoster(v))
		hkRosterVersion = v;
	else
		rosterFailed();
}

// A failed round of the loader (out of memory or similar) is logged, the
// first time and then every 200th (about every 10 s), so that a repeating
// failure does not fill the log (review of #113, finding 1).
void loaderFailed(const char *what)
{
	static long failures = 0;
	failures++;
	if (failures == 1 || failures % 200 == 0) {
		char n[32];
		sprintf(n, "%ld", failures);
		restApiLog(std::string("error loader exception ") + what + " failures=" + n);
	}
}

// Background thread of the loader (V-VM-15): initial load, the changed
// records every 50 ms, and a full scan after a stage change.
unsigned __stdcall loaderThread(void *)
{
	while (!atomicLoad(&hkLoaderStop)) {
		try {
			hkLoader->runOnce(*hkSource);
			restApiCheckConfig();   // V-AUT-4
			maybeBuildRoster();
		} catch (std::exception &e) {
			loaderFailed(e.what());   // try again on the next round
		} catch (...) {
			loaderFailed("unknown exception");
		}
		sleepMs(50);
	}
	return 0;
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

// Split points (va_koodi, va_matka, va_piilota) and courses of class srj
// in stage pv. Caller holds tall_CriticalSection.
void classDefs(int srj, int pv, std::vector<SplitDef> &defs, std::vector<CourseDef> &courses)
{
	sarjatietue &s = Sarjat[srj];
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
		defs.push_back(d);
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
			courses.push_back(cd);
		}
	}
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
		classDefs(srj, pv, c.defs, c.courses);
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
	HkData() : commentatorMinLevel(1), started(false), modelRow(-1) {}
	// After the initial load of the read models (V-VM-15, V-VKA-2).
	bool ready() { return started && hkLoader && hkLoader->ready() && !vaiheenvaihto; }
	int stage() { return k_pv + 1; }
	// Change counter of the whole competition (V-VM-1, V-API-10).
	long long dataVersion()
	{
		ChangeTracker *ch = hkChanges;
		return ch ? ch->version() : 0;
	}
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
	PrepareResult prepare(RouteId id, const RouteMatch &m, const HttpRequest &req, RoleSet roles);
	void done() { model = SnapshotRef(); }
	void writeApiStats(JsonWriter &out);
	// Data transfer links (phase 5: V-STA-4, V-VKA-1, decision 151).
	bool links(std::vector<LinkSample> &out, LinkContext &ctx)
	{
		restprobe::links(out);
		ctx.ownStage = k_pv + 1;
		ctx.ownRecords = datf2.numrec;
		return true;
	}
	EntryOutcome enter(const EntryRequest &r);
	HandlerResult penaltyList(std::vector<PenaltyRow> &rows, int &store);
	bool queryEvents(const EventQuery &q, EventQueryResult &out)
	{
		EventLog *log = hkEventLog;
		if (!log)
			return false;
		out = log->query(q);
		return true;
	}
	void eventContext(PassingsContext &c);
	HandlerResult prepareDocument(RouteId id, const ResultDocQuery &q, RoleSet roles, ResultDocSpec &spec,
		std::string &version, std::vector<std::string> &classNames);

	int commentatorMinLevel;
	volatile bool started;
	SnapshotRef model;   // between prepare() and done(); requests are serialised
	int modelRow;
};

// ---------------------------------------------------------------------
// Data entry (phase 5, batch 2; V-VKA-4, V-ARK-6).

// ETag of a record from its stored form (kilptietue::pack, V-SYO-5): any
// change from any source changes it. buf is allocated by the caller
// outside the locks, kilpparam.kilprecsize bytes or more.
std::string hkRecordEtag(kilptietue &k, std::string &buf)
{
	memset(&buf[0], 0, buf.size());
	k.pack(&buf[0]);
	return recordEtag(buf.substr(0, (size_t)kilpparam.kilprecsize));
}

// The facts of decideDns from competitor record d in the active stage.
DnsFacts hkDnsFacts(kilptietue &k, int d)
{
	DnsFacts f;
	f.status = (char)k.tark(k_pv);
	f.finish = k.p_aika(0) != 0;
	int srj = k.Sarja();
	int nva = srj >= 0 && srj < sarjaluku ? Sarjat[srj].valuku[k_pv] : 0;
	if (nva > VALUKU)
		nva = VALUKU;
	for (int i = 1; i <= nva && !f.splits; i++)
		f.splits = k.p_aika(i) != 0;
	// An actual start differs from the drawn one only with a start gate or
	// a start punch (hiihtolahto, SI-2); without it tallenna copies the
	// drawn time to va[0].
	INT32 actual = k.pv[k_pv].va[0].vatulos;
	f.started = pvparam[k_pv].hiihtolahto > 0 && actual != TMAALI0 && actual != k.pv[k_pv].tlahto;
	f.cardRead = emitjarr[0] && emitjarr[0][d] >= 0;
	return f;
}

// Start time of competitor d for the answer (batch 3). Under
// tall_CriticalSection.
EntryStart hkStartInfo(kilptietue &k, int d)
{
	EntryStart s;
	int srj = k.Sarja();
	s.interval = srj >= 0 && srj < sarjaluku && Sarjat[srj].lahtovali[k_pv] != 0 &&
		Sarjat[srj].luonne[k_pv] != 2;
	s.gate = pvparam[k_pv].hiihtolahto > 0;
	s.drawnMs = clockOfDay(k.pv[k_pv].tlahto);
	s.actualMs = clockOfDay(k.pv[k_pv].va[0].vatulos);
	StartSources *ss = hkStartSources;
	s.api = ss && ss->isApi(d, k_pv, startOf(k));
	return s;
}

// PUT .../start-time on record k (read by GETREC) under
// tall_CriticalSection (V-SYO-3, -3a, -4). Finish and split times are
// stored from the start: they are shifted so that their clock times stay,
// as TFormKilpailijatiedot does for the finish time.
void hkEnterStart(const EntryRequest &r, kilptietue &k, int d, std::string &buf, EntryOutcome &o)
{
	EntryStart before = hkStartInfo(k, d);
	o.start = before;
	o.start.previousMs = before.drawnMs;
	o.oldValue = formatClockTime(before.drawnMs);
	o.newValue = o.oldValue;
	if (r.action == ENTRY_READ)
		return;
	EntryCheck im = checkIfMatch(r.hasIfMatch ? &r.ifMatch : 0, o.etag, true);
	if (!im.ok()) {
		o.check = im;
		return;
	}
	kilppvtp &p = k.pv[k_pv];
	StartFacts f;
	f.status = (char)k.tark(k_pv);
	f.interval = before.interval;
	f.gate = before.gate;
	f.hasDrawn = p.tlahto != TMAALI0;
	f.drawn = p.tlahto;
	f.hasActual = p.va[0].vatulos != TMAALI0;
	f.actual = p.va[0].vatulos;
	int srj = k.Sarja();
	int nva = srj >= 0 && srj < sarjaluku ? Sarjat[srj].valuku[k_pv] : 0;
	if (nva < 0)
		nva = 0;
	if (nva > VALUKU)
		nva = VALUKU;
	// va[1] is the finish, va[2..nva+1] the splits; 0 = no time.
	for (int i = 1; i <= nva + 1; i++) {
		long t = p.va[i].vatulos;
		if (t != 0 && (!f.hasTimes || t < f.minTime)) {
			f.hasTimes = true;
			f.minTime = t;
		}
	}
	long ns = NORMKELLO((long)(r.startMs - (long long)t0 * TUNTI));
	StartDecision sd = decideStart(f, ns, r.force, 24L * TUNTI);
	o.check = sd.check;
	if (!sd.change)
		return;
	k.tall_lajat_pv(ns, k_pv, sd.setActual);
	if (sd.shift) {
		for (int i = 1; i <= nva + 1; i++)
			if (p.va[i].vatulos != 0)
				p.va[i].vatulos -= sd.shift;
	}
	hkApiSaveRecord = d;
	hkApiSaveThread = GetCurrentThreadId();
	k.tallenna(d, 0, -1, 0, 0);
	hkApiSaveThread = 0;
	hkApiSaveRecord = 0;
	k.GETREC(d);
	o.etag = hkRecordEtag(k, buf);
	o.status = std::string(1, (char)k.tark(k_pv));
	o.start = hkStartInfo(k, d);
	o.start.previousMs = before.drawnMs;
	o.newValue = formatClockTime(o.start.drawnMs);
	o.changed = o.start.drawnMs != before.drawnMs || o.start.actualMs != before.actualMs;
	if (k.pv[k_pv].tlahto != ns)
		o.check = EntryCheck::fail(500, "not_saved", "The program did not store the change.");
}

// Another competitor than own that has card c in the active stage
// (0 = none). With emitfl the program's card index (bdg2kno) knows it;
// without emitfl the index is not kept and the records are scanned. Under
// tall_CriticalSection.
static int hkCardHolder(long long c, int own)
{
	if (emitfl) {
		int h = bdg2kno((INT32)c);
		return h == own ? 0 : h;
	}
	int h = 0;
	int slots = kilpparam.kaksibadge ? 2 : 1;
	rest::CsGuard lk33(&kilpdat_CriticalSection);
	for (int d = 1; d < nrec && !h; d++) {
		kilptietue &x = kilparr[d];
		if (x.id() == own || hkSeurantaSarja(x) < 0)
			continue;
		for (int s = 0; s < slots && !h; s++)
			if (x.Badge(k_pv, s) == c)
				h = x.id();
	}
	lk33.release();
	return h;
}

// "2045678", "2045678 L" (rental) or "" (no card): audit values.
static std::string hkCardText(long long card, bool rental)
{
	if (!card)
		return std::string();
	char tmp[24];
	sprintf(tmp, "%ld", (long)card);
	return std::string(tmp) + (rental ? " L" : "");
}

// PUT .../badge on record k under tall_CriticalSection (V-SYO-13..15).
// The card is set from the first stage, at or after the active one, that
// has no result and no decided status, to the last stage
// (HkConsole/HkKilp.cpp:970-973 copies from the active stage on); with all
// stages decided, the last one.
// The program keeps the card index only for the active stage: tallenna
// updates it (addbadge/rembadge) when the active stage changes.
void hkEnterBadge(const EntryRequest &r, kilptietue &k, int d, std::string &buf, EntryOutcome &o)
{
	int slot = r.slot;
	int last = kilpparam.n_pv_akt - 1;
	if (last < k_pv)
		last = k_pv;
	int first = k_pv;
	while (first < last && (k.tulos_pv(first) != 0 || k.tark(first) != L'-'))
		first++;
	kilppvtp &p = k.pv[first];
	EntryBadge &b = o.badge;
	b.previousCard = p.badge[slot];
	b.previousRental = p.laina[slot] == L'L';
	b.card = b.previousCard;
	b.rental = b.previousRental;
	o.oldValue = hkCardText(b.previousCard, b.previousRental);
	o.newValue = o.oldValue;
	EntryCheck im = checkIfMatch(r.hasIfMatch ? &r.ifMatch : 0, o.etag, false);
	if (!im.ok()) {
		o.check = im;
		return;
	}
	BadgeFacts f;
	f.slotAllowed = slot == 0 || kilpparam.kaksibadge != 0;
	f.current = b.previousCard;
	f.currentRental = b.previousRental;
	if (f.slotAllowed && r.card != f.current) {
		// The same card in both slots of the active stage is refused, the
		// holder being the competitor itself. The card of an earlier stage
		// may be used again.
		if (first == k_pv && kilpparam.kaksibadge && k.pv[k_pv].badge[1 - slot] == r.card)
			f.holder = k.id();
		else
			f.holder = hkCardHolder(r.card, k.id());
	}
	// A readout belongs to the active stage: it matters only when the
	// change includes the active stage.
	f.readout = first == k_pv && ((emitjarr[0] && emitjarr[0][d] >= 0) ||
		(emitjarr[1] && emitjarr[1][d] >= 0));
	BadgeDecision bd = decideBadge(f, r.card, r.rental, r.force);
	o.check = bd.check;
	if (!bd.change) {
		b.holder = f.holder;
		return;
	}
	bool rental = r.rental < 0 ? b.previousRental : r.rental == 1;
	for (int i = first; i <= last; i++) {
		k.pv[i].badge[slot] = (INT32)r.card;
		k.pv[i].laina[slot] = rental ? L'L' : 0;
	}
	k.tallenna(d, 0, -1, 0, 0);
	k.GETREC(d);
	o.etag = hkRecordEtag(k, buf);
	o.status = std::string(1, (char)k.tark(k_pv));
	b.card = k.pv[first].badge[slot];
	b.rental = k.pv[first].laina[slot] == L'L';
	b.readoutKept = bd.readoutKept;
	for (int i = first; i <= last; i++)
		b.stages.push_back(i + 1);
	o.newValue = hkCardText(b.card, b.rental);
	o.changed = o.newValue != o.oldValue;
	if (b.card != r.card || b.rental != rental)
		o.check = EntryCheck::fail(500, "not_saved", "The program did not store the change.");
}

// Shooting penalties of record k in the active stage (batch 5). Under
// tall_CriticalSection.
static PenaltyFacts hkPenaltyFacts(kilptietue &k)
{
	PenaltyFacts f;
	int srj = k.Sarja();
	int laji = pvparam[k_pv].asakkolaji;
	if (laji == 0)
		f.support = PENALTIES_NOT_USED;
	else if (laji != 1 || kilpparam.maxasakko > 9 || kilpparam.kilplaji == L'P')
		f.support = PENALTIES_UNSUPPORTED;
	f.maxMisses = kilpparam.maxasakko < 0 ? 0 : kilpparam.maxasakko;
	f.count = srj >= 0 && srj < sarjaluku ? Sarjat[srj].lsak[k_pv] : 0;
	if (f.count > LSAKKO)
		f.count = LSAKKO;
	if (f.count < 0)
		f.count = 0;
	for (int i = 0; i < f.count; i++) {
		wchar_t c = k.pv[k_pv].asakot[i];
		f.current += c >= L'0' && c <= L'9' ? (char)c : '-';
	}
	return f;
}

// GET and PUT .../penalties[/{n}] on record k under tall_CriticalSection
// (V-SYO-16..18). tall_asakot stores the table and moves the result and
// the split times by the change of the penalty time, as the shooting
// range message does (Hk/HkSak.cpp, tall_sak); tallenna sends it on.
void hkEnterPenalties(const EntryRequest &r, kilptietue &k, int d, std::string &buf, EntryOutcome &o)
{
	PenaltyFacts f = hkPenaltyFacts(k);
	EntryPenalties &p = o.penalties;
	p.support = f.support;
	p.maxMisses = f.maxMisses;
	p.previous = f.current;
	p.shootings = f.current;
	if (r.action == ENTRY_READ) {
		if (f.support != PENALTIES_OK || f.count <= 0)
			o.check = decidePenalties(f, 0, std::string()).check;
		return;
	}
	EntryCheck im = checkIfMatch(r.hasIfMatch ? &r.ifMatch : 0, o.etag, r.shooting == 0);
	if (!im.ok()) {
		o.check = im;
		return;
	}
	PenaltyDecision pd = decidePenalties(f, r.shooting, r.shootings);
	o.check = pd.check;
	if (!pd.change)
		return;
	wchar_t ws[LSAKKO + 1];
	int n = 0;
	for (; n < f.count && n < (int)pd.shootings.size(); n++)
		ws[n] = (wchar_t)(unsigned char)pd.shootings[n];
	ws[n] = 0;
	k.tall_asakot(ws);
	k.tallenna(d, 0, -1, 0, 0);
	k.GETREC(d);
	o.etag = hkRecordEtag(k, buf);
	o.status = std::string(1, (char)k.tark(k_pv));
	p.shootings = hkPenaltyFacts(k).current;
	o.changed = p.shootings != p.previous;
	if (p.shootings != pd.shootings)
		o.check = EntryCheck::fail(500, "not_saved", "The program did not store the change.");
}

// GET and POST .../penalty-laps on record k under tall_CriticalSection
// (batch 7, V-SYO-26..28). The record has no field for the laps in the
// individual competition (H-183): they go to the lap log of this computer
// (lapLog*, cbHk/UnitSakkoKierr.cpp), which the penalty loop window shows
// and counts. Nothing is saved in the record or sent to other computers.
static void hkEnterLaps(const EntryRequest &r, kilptietue &k, EntryOutcome &o)
{
	PenaltyFacts f = hkPenaltyFacts(k);
	EntryPenalties &p = o.penalties;
	p.support = f.support;
	p.maxMisses = f.maxMisses;
	p.previous = f.current;
	p.shootings = f.current;
	o.laps.store = LAPS_LOCAL_LOG;
	o.laps.previous = o.laps.skied = lapLogCount(r.bib);
	if (r.action == ENTRY_READ) {
		if (f.support != PENALTIES_OK || f.count <= 0)
			o.check = decidePenaltyLaps(f, 0, 0).check;
		return;
	}
	EntryCheck im = checkIfMatch(r.hasIfMatch ? &r.ifMatch : 0, o.etag, false);
	if (!im.ok()) {
		o.check = im;
		return;
	}
	LapDecision ld = decidePenaltyLaps(f, o.laps.skied, r.laps);
	o.check = ld.check;
	if (!ld.change)
		return;
	wchar_t nb[40];
	int n = lapLogAdd(r.bib, r.laps, k.nimi(nb, 30, false));
	if (n == -2) {
		// The lap log could not be stored; it is as before (third review of #126).
		o.check = EntryCheck::fail(500, "not_saved", "The program did not store the change.");
		return;
	}
	if (n < 0) {
		// The window took laps off in between.
		o.laps.skied = lapLogCount(r.bib);
		o.check = EntryCheck::fail(422, "invalid_laps",
			"Fewer laps have been recorded than the request takes off.");
		return;
	}
	o.laps.skied = n;
	o.changed = n != o.laps.previous;
}

// GET /api/v1/penalties (batch 7, V-SYO-29): the records are copied under
// the locks and the rows made outside them, as in HkSource::copyClass.
HandlerResult HkData::penaltyList(std::vector<PenaltyRow> &rows, int &store)
{
	store = LAPS_LOCAL_LOG;
	std::vector<int> bibs;
	lapLogBibs(bibs);
	std::map<int, int> laps;
	for (size_t i = 0; i < bibs.size(); i++)
		laps[bibs[i]]++;
	rest::CsGuard lk40(&tall_CriticalSection);
	int n = nrec;
	lk40.release();
	RecordCopies copies(n > 0 ? (size_t)n : 0);
	int count = 0;
	rest::CsGuard lk41(&tall_CriticalSection);
	if (vaiheenvaihto) {
		lk41.release();
		return HandlerResult::fail(503, "not_ready", "The stage is being changed.");
	}
	int stage = k_pv;
	rest::CsGuard lk42(&kilpdat_CriticalSection);
	for (int d = 1; d < nrec && count < n; d++)
		if (hkSeurantaSarja(kilparr[d]) >= 0)
			copies.k[count++] = kilparr[d];
	lk42.release();
	lk41.release();

	std::map<int, size_t> order;
	std::vector<PenaltyRow> all;
	all.reserve((size_t)count);
	for (int i = 0; i < count; i++) {
		kilptietue &k = copies.k[i];
		PenaltyFacts f = hkPenaltyFacts(k);
		if (f.support != PENALTIES_OK || f.count <= 0)
			continue;
		PenaltyRow row;
		wchar_t nb[LSNIMI + LENIMI + 4];
		row.bib = k.id();
		row.name = utf8FromWide(k.nimi(nb, LSNIMI + LENIMI + 2, false));
		int srj = k.Sarja();
		row.className = srj >= 0 && srj < sarjaluku ? utf8FromWide(Sarjat[srj].sarjanimi) : std::string();
		row.status = std::string(1, (char)k.tark(k_pv));
		row.shootings = f.current;
		std::map<int, int>::const_iterator it = laps.find(row.bib);
		row.skied = it == laps.end() ? 0 : it->second;
		order[row.bib] = all.size();
		all.push_back(row);
	}
	if (vaiheenvaihto || k_pv != stage)
		return HandlerResult::fail(503, "not_ready", "The stage is being changed.");
	rows.clear();
	rows.reserve(all.size());
	for (std::map<int, size_t>::const_iterator it = order.begin(); it != order.end(); ++it)
		rows.push_back(all[it->second]);
	return HandlerResult();
}

// Lock -> GETREC -> state and If-Match -> set_tark -> tallenna (kielto -1:
// no dialogs, the change is sent as a change of this computer).
// The objects that allocate are made before the lock (V-SUO-1).
EntryOutcome HkData::enter(const EntryRequest &r)
{
	EntryOutcome o;
	if (r.op != ENTRY_DNS && r.op != ENTRY_START_TIME && r.op != ENTRY_BADGE && r.op != ENTRY_PENALTIES &&
		r.op != ENTRY_PENALTY_LAPS) {
		o.check = EntryCheck::fail(501, "not_implemented", "This operation is not implemented yet.");
		return o;
	}
	kilptietue k;
	wchar_t nb[LSNIMI + LENIMI + 4];
	std::string buf((size_t)kilpparam.kilprecsize + 64, '\0');

	rest::CsGuard lk30(&tall_CriticalSection);
	if (vaiheenvaihto) {
		lk30.release();
		o.check = EntryCheck::fail(503, "not_ready", "The stage is being changed.");
		return o;
	}
	int d = 0, srj = -1;
	if (r.bib >= minkilpno && r.bib <= maxkilpno)
		d = getpos(r.bib);
	if (d > 0 && d < nrec) {
		rest::CsGuard lk31(&kilpdat_CriticalSection);
		srj = hkSeurantaSarja(kilparr[d]);
		lk31.release();
	}
	if (srj < 0) {
		lk30.release();
		o.check = EntryCheck::fail(404, "competitor_not_found", "Unknown competitor.");
		return o;
	}
	k.GETREC(d);
	o.found = true;
	o.etag = hkRecordEtag(k, buf);
	k.nimi(nb, LSNIMI + LENIMI + 2, false);
	o.name = utf8FromWide(nb);
	if (r.op == ENTRY_START_TIME) {
		o.status = std::string(1, (char)k.tark(k_pv));
		hkEnterStart(r, k, d, buf, o);
		lk30.release();
		return o;
	}
	if (r.op == ENTRY_BADGE) {
		o.status = std::string(1, (char)k.tark(k_pv));
		hkEnterBadge(r, k, d, buf, o);
		lk30.release();
		return o;
	}
	if (r.op == ENTRY_PENALTIES) {
		o.status = std::string(1, (char)k.tark(k_pv));
		hkEnterPenalties(r, k, d, buf, o);
		lk30.release();
		return o;
	}
	if (r.op == ENTRY_PENALTY_LAPS) {
		o.status = std::string(1, (char)k.tark(k_pv));
		hkEnterLaps(r, k, o);
		lk30.release();
		return o;
	}
	DnsFacts f = hkDnsFacts(k, d);
	o.status = std::string(1, f.status);
	o.oldValue = o.status;
	o.newValue = o.status;
	EntryCheck im = checkIfMatch(r.hasIfMatch ? &r.ifMatch : 0, o.etag, false);
	if (!im.ok()) {
		lk30.release();
		o.check = im;
		o.message = im.message;
		return o;
	}
	DnsDecision dd = decideDns(r.action, f, r.force);
	o.check = dd.check;
	o.message = dd.message;
	if (!dd.change) {
		lk30.release();
		return o;
	}
	k.set_tark((wchar_t)dd.newStatus, k_pv);
	k.tallenna(d, 0, -1, 0, 0);
	k.GETREC(d);
	o.status = std::string(1, (char)k.tark(k_pv));
	o.newValue = o.status;
	o.etag = hkRecordEtag(k, buf);
	lk30.release();
	o.changed = o.newValue != o.oldValue;
	if (o.newValue[0] != dd.newStatus) {
		o.check = EntryCheck::fail(500, "not_saved", "The program did not store the change.");
		o.message = o.check.message;
	}
	return o;
}

// Class names, date and decimals of the events (passings, WebSocket).
void HkData::eventContext(PassingsContext &c)
{
	rest::CsGuard lk9(&tall_CriticalSection);
	c.classNames.clear();
	for (int srj = 0; srj < sarjaluku; srj++)
		c.classNames.push_back(utf8FromWide(Sarjat[srj].sarjanimi));
	stageDate(k_pv, c.year, c.month, c.day);
	int laika = (int)pvparam[k_pv].laika;
	c.timeDecimals = laika > 9 ? (laika - 9 > 3 ? 3 : laika - 9) : 0;
	lk9.release();
	c.relay = false;
}

// Read model and event statistics for GET /api/v1/status/api (V-VM-10).
void HkData::writeApiStats(JsonWriter &out)
{
	ChangeTracker *ch = hkChanges;
	if (hkStore) {
		StoreStats st = hkStore->stats();
		out.key("read_models").beginObject()
			.field("builds", st.builds)
			.field("failures", st.failures)
			.field("stale_answers", st.staleAnswers)
			.field("waits", st.waits)
			.field("build_ms_avg", st.builds ? st.totalBuildMs / st.builds : 0LL)
			.field("build_ms_max", st.maxBuildMs)
			.field("lock_ms_avg", st.builds ? st.totalLockMs / st.builds : 0LL)
			.field("lock_ms_max", st.maxLockMs)
			.field("data_version", ch ? (long long)ch->version() : 0LL)
			.field("full_loads", hkLoader ? hkLoader->fullScans() : 0LL)
			.endObject();
	}
	EventLog *log = hkEventLog;
	if (log)
		out.key("events").beginObject()
			.field("last_seq", log->lastSeq())
			.field("capacity", (long long)log->capacity())
			.endObject();
	if (hkRoster) {
		RosterStats rs;
		{
			SpinGuard g(hkRosterLock);
			rs = hkRosterStats;
		}
		writeRosterStats(out, rs);
	}
}

// Takes the read model of the class for the standings (V-VM-4).
PrepareResult HkData::prepare(RouteId id, const RouteMatch &m, const HttpRequest &req, RoleSet roles)
{
	(void)req;
	(void)roles;
	PrepareResult p;
	model = SnapshotRef();
	modelRow = -1;
	if (id == R_V1_COMPETITOR) {
		// bib -> record -> class, under the lock (V-KLP-1).
		long long bib = 0;
		const std::string *b = m.param("bib");
		if (!b || b->empty() || b->size() > 6)
			bib = -1;
		for (size_t k = 0; bib >= 0 && k < b->size(); k++)
			bib = ((*b)[k] >= '0' && (*b)[k] <= '9') ? bib * 10 + ((*b)[k] - '0') : -1000000;
		int d = 0, srj = -1;
		rest::CsGuard lk10(&tall_CriticalSection);
		if (bib >= minkilpno && bib <= maxkilpno && !vaiheenvaihto)
			d = getpos((int)bib);
		if (d > 0 && d < nrec) {
			rest::CsGuard lk11(&kilpdat_CriticalSection);
			srj = hkSeurantaSarja(kilparr[d]);
			lk11.release();
		}
		lk10.release();
		if (srj < 0) {
			p.result = HandlerResult::fail(404, "competitor_not_found", "Unknown competitor.");
			return p;
		}
		if (hkStore && hkSource)
			model = hkStore->get(srj, 0, *hkSource);
		if (!model.empty())
			modelRow = findRow(*model.as<ClassModel>(), d);
		if (modelRow < 0) {
			model = SnapshotRef();
			p.result = HandlerResult::fail(503, "not_ready", "The competitor is not in the read model yet.");
			return p;
		}
		p.dataVersion = model.get()->version();
		p.cacheable = true;
		p.clockDependent = true;   // running time (V-VM-8)
		return p;
	}
	if (id != R_V1_CLASS_STANDINGS)
		return p;
	std::vector<std::string> names;
	rest::CsGuard lk12(&tall_CriticalSection);
	for (int srj = 0; srj < sarjaluku; srj++)
		names.push_back(utf8FromWide(Sarjat[srj].sarjanimi));
	lk12.release();
	const std::string *key = m.param("class");
	int i = key ? findClass(names, *key) : -1;
	if (i < 0) {
		p.result = HandlerResult::fail(404, "class_not_found", "Unknown class.");
		return p;
	}
	if (hkStore && hkSource)
		model = hkStore->get(i, 0, *hkSource);
	if (model.empty()) {
		p.result = HandlerResult::fail(503, "not_ready", "The class could not be read now.");
		return p;
	}
	p.dataVersion = model.get()->version();
	p.cacheable = true;
	p.clockDependent = true;   // result_age_s (V-VM-8)
	return p;
}

HandlerResult HkData::handle(RouteId id, const RouteMatch &m, const HttpRequest &req, RoleSet roles,
	JsonWriter &out)
{
	int limit = 9;
	if (id == R_V1_CLASS_SPLITS || id == R_V1_CONTROLS) {
		if (!visibilityLimit(roles, restApiCommentatorMinLevel(), req.param("min_level"), limit))
			return HandlerResult::fail(400, "invalid_parameter", "min_level must be 0..10.");
	}
	int utcOff = restUtcOffsetMinutes();

	if (id == R_V1_SAFETY_SUMMARY || id == R_V1_SAFETY_IN_FOREST || id == R_V1_SAFETY_LAST_SEEN ||
		id == R_V1_SAFETY_CHANGEOVER || id == R_V1_SAFETY_HISTORY) {
		// Safety picture from the competition model (V-TUR-*, V-VM-5).
		SafetyContext sc;
		sc.nowMs = restNowMs();
		sc.utcOffsetMin = utcOff;
		SafetyConfig cfg = restApiSafetyConfig();
		std::string msg;
		bool cards = kilpparam.badgelaji == L'E' || kilpparam.badgelaji == L'I';
		if (!safetyParams(cfg, cards, req, sc.params, msg))
			return HandlerResult::fail(400, "invalid_parameter", msg);
		// History (V-TUR-8): when the dnf and dsq were recorded.
		EventQueryResult statusEvents;
		EventLog *log = hkEventLog;
		if (id == R_V1_SAFETY_HISTORY && log) {
			EventQuery q;
			q.limit = 0;
			q.newestFirst = false;
			q.typeMask = 1u << EVENT_STATUS;
			statusEvents = log->query(q);
			sc.statusEvents = &statusEvents.events;
		}
		SnapshotRef r = hkRoster ? hkRoster->acquire() : SnapshotRef();
		const RosterModel *rm = r.empty() ? 0 : r.as<RosterModel>();
		if (rm) {
			// V-TUR-9 (decision 143): from the model's own freshness; the
			// link to the main computer comes later (V-VKA-3).
			bool failed;
			{
				SpinGuard g(hkRosterLock);
				failed = hkRosterStats.lastFailed;
			}
			ChangeTracker *ch = hkChanges;
			sc.stale = safetyStale(*rm, ch ? (long long)ch->version() : rm->version, failed, sc.nowMs,
				cfg.staleS);
		}
		return handleSafety(id, req, rm, sc, out);
	}

	if (id == R_V1_CLASS_STANDINGS) {
		if (!visibilityLimit(roles, restApiCommentatorMinLevel(), req.param("min_level"), limit))
			return HandlerResult::fail(400, "invalid_parameter", "min_level must be 0..10.");
		StandingsQuery q;
		std::string msg;
		if (!parseStandingsQuery(req, q, msg))
			return HandlerResult::fail(400, "invalid_parameter", msg);
		if (model.empty())
			return HandlerResult::fail(503, "not_ready", "The class could not be read now.");
		StandingsContext c;
		c.nowMs = restNowMs();
		c.utcOffsetMin = utcOff;
		c.visibilityLimit = limit;
		c.minSamples = restApiEstimateMinSamples();
		std::string code;
		int st = writeStandings(out, *model.as<ClassModel>(), q, c, code, msg);
		if (st != 200)
			return HandlerResult::fail(st, code.c_str(), msg);
		return HandlerResult();
	}

	if (id == R_V1_COMPETITOR) {
		if (!visibilityLimit(roles, restApiCommentatorMinLevel(), req.param("min_level"), limit))
			return HandlerResult::fail(400, "invalid_parameter", "min_level must be 0..10.");
		if (model.empty() || modelRow < 0)
			return HandlerResult::fail(503, "not_ready", "The competitor could not be read now.");
		CompetitorContext c;
		c.nowMs = restNowMs();
		c.utcOffsetMin = utcOff;
		c.visibilityLimit = limit;
		c.minSamples = restApiEstimateMinSamples();
		c.showIds = (roles & ROLE_COMMENTATOR) != 0;
		{
			// Background link of the program's "Tietoa" button (V-KLP-4).
			const ModelRow &mr = model.as<ClassModel>()->rows[modelRow];
			c.background = true;
			c.backgroundUrl = restApiBackgroundUrl(mr.nationalId, mr.iofId, mr.country);
		}
		writeCompetitorDetail(out, *model.as<ClassModel>(), modelRow, c);
		return HandlerResult();
	}

	if (id == R_V1_COMPETITORS) {
		CompetitorSearch q;
		std::string msg;
		if (!parseCompetitorSearch(req, q, msg))
			return HandlerResult::fail(400, "invalid_parameter", msg);
		int n;
		rest::CsGuard lk13(&tall_CriticalSection);
		n = sarjaluku;
		lk13.release();
		CompetitorContext c;
		c.nowMs = restNowMs();
		c.utcOffsetMin = utcOff;
		c.showIds = true;   // commentator route
		const int MAX_HITS = 100;
		int count = 0;
		bool more = false;
		out.key("competitors").beginArray();
		for (int srj = 0; srj < n && !more && hkStore && hkSource; srj++) {
			SnapshotRef r = hkStore->get(srj, 0, *hkSource);
			if (r.empty())
				continue;
			const ClassModel &cm = *r.as<ClassModel>();
			for (size_t i = 0; i < cm.rows.size(); i++) {
				if (!searchMatches(cm.rows[i], q))
					continue;
				if (count == MAX_HITS) {
					more = true;
					break;
				}
				out.beginObject();
				writeSearchHit(out, cm, (int)i, c);
				out.endObject();
				count++;
			}
		}
		out.endArray();
		out.field("count", count);
		out.field("more", more);
		return HandlerResult();
	}

	if (id == R_V1_CONTROL_PASSINGS) {
		PassingsContext c;
		eventContext(c);
		c.utcOffsetMin = utcOff;
		const std::string *code = m.param("code");
		EventQuery q;
		int st;
		std::string ecode, msg;
		if (!parsePassingsQuery(code ? *code : std::string(), req, c.classNames, q, st, ecode, msg))
			return HandlerResult::fail(st, ecode.c_str(), msg);
		EventLog *log = hkEventLog;
		if (!log)
			return HandlerResult::fail(503, "not_ready", "The event log is not running.");
		writePassings(out, *code, log->query(q), c);
		return HandlerResult();
	}

	if (id == R_V1_CONTROL_EXPECTED || id == R_V1_CONTROL_BEST) {
		// Approaching competitors and the best at a control (V-PST-7, V-PST-8).
		if (!visibilityLimit(roles, restApiCommentatorMinLevel(), req.param("min_level"), limit))
			return HandlerResult::fail(400, "invalid_parameter", "min_level must be 0..10.");
		std::vector<std::string> names;
		rest::CsGuard lk16(&tall_CriticalSection);
		for (int srj = 0; srj < sarjaluku; srj++)
			names.push_back(utf8FromWide(Sarjat[srj].sarjanimi));
		lk16.release();
		const std::string *code = m.param("code");
		ControlQuery q;
		int st;
		std::string ecode, msg;
		if (!parseControlQuery(code ? *code : std::string(), req, names, id == R_V1_CONTROL_EXPECTED, q,
			st, ecode, msg))
			return HandlerResult::fail(st, ecode.c_str(), msg);
		std::vector<SnapshotRef> refs;
		std::vector<const ClassModel *> models;
		for (int srj = 0; srj < (int)names.size() && hkStore && hkSource; srj++) {
			if (!q.classIdx.empty() &&
				std::find(q.classIdx.begin(), q.classIdx.end(), srj) == q.classIdx.end())
				continue;
			SnapshotRef r = hkStore->get(srj, 0, *hkSource);
			if (r.empty())
				return HandlerResult::fail(503, "not_ready", "The classes could not be read now.");
			refs.push_back(r);
			models.push_back(r.as<ClassModel>());
		}
		if (!controlUsed(models, q, limit))
			return HandlerResult::fail(404, "control_not_found", "No visible split point has this code.");
		CisContext c;
		c.nowMs = restNowMs();
		c.utcOffsetMin = utcOff;
		c.visibilityLimit = limit;
		c.minSamples = restApiEstimateMinSamples();
		if (id == R_V1_CONTROL_EXPECTED)
			writeControlExpected(out, models, q, c);
		else
			writeControlBest(out, models, q, c);
		return HandlerResult();
	}

	if (id == R_V1_COMPETITORS_COMPARE) {
		// Split comparison of two competitors (V-KLP-7).
		if (!visibilityLimit(roles, restApiCommentatorMinLevel(), req.param("min_level"), limit))
			return HandlerResult::fail(400, "invalid_parameter", "min_level must be 0..10.");
		int bib[2], leg;
		std::string msg;
		if (!parseCompareQuery(req, false, bib[0], bib[1], leg, msg))
			return HandlerResult::fail(400, "invalid_parameter", msg);
		int d[2] = { 0, 0 }, srj[2] = { -1, -1 };
		rest::CsGuard lk17(&tall_CriticalSection);
		for (int i = 0; i < 2 && !vaiheenvaihto; i++) {
			if (bib[i] >= minkilpno && bib[i] <= maxkilpno)
				d[i] = getpos(bib[i]);
			if (d[i] > 0 && d[i] < nrec) {
				rest::CsGuard lk18(&kilpdat_CriticalSection);
				srj[i] = hkSeurantaSarja(kilparr[d[i]]);
				lk18.release();
			}
		}
		lk17.release();
		if (srj[0] < 0 || srj[1] < 0)
			return HandlerResult::fail(404, "competitor_not_found", "Unknown competitor.");
		SnapshotRef r[2];
		int row[2] = { -1, -1 };
		for (int i = 0; i < 2 && hkStore && hkSource; i++) {
			r[i] = hkStore->get(srj[i], 0, *hkSource);
			if (!r[i].empty())
				row[i] = findRow(*r[i].as<ClassModel>(), d[i]);
		}
		if (row[0] < 0 || row[1] < 0)
			return HandlerResult::fail(503, "not_ready", "The competitors are not in the read model yet.");
		CisContext c;
		c.nowMs = restNowMs();
		c.utcOffsetMin = utcOff;
		c.visibilityLimit = limit;
		writeCompare(out, *r[0].as<ClassModel>(), row[0], *r[1].as<ClassModel>(), row[1], c);
		return HandlerResult();
	}

	if (id == R_V1_COMPETITION) {
		CompetitionInfo c;
		rest::CsGuard lk14(&tall_CriticalSection);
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
		lk14.release();
		writeCompetition(out, c, RestService::isoTime(restNowMs(), utcOff));
		return HandlerResult();
	}

	if (id == R_V1_CLASSES || id == R_V1_CLASS_SPLITS || id == R_V1_CONTROLS) {
		std::vector<ClassSnap> cls;
		std::vector<ClassCombination> combos;
		rest::CsGuard lk15(&tall_CriticalSection);
		copyClasses(cls, combos);
		lk15.release();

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
		rest::CsGuard lk16(&tall_CriticalSection);
		n = nrec;
		pv = k_pv;
		for (int srj = 0; srj < sarjaluku; srj++)
			names.push_back(utf8FromWide(Sarjat[srj].sarjanimi));
		if (kilpparam.badgelaji == L'E')
			cards = "emit";
		else if (kilpparam.badgelaji == L'I')
			cards = "sportident";
		lk16.release();

		std::vector<ClassStatusInfo> byClass(names.size());
		for (size_t i = 0; i < names.size(); i++)
			byClass[i].className = names[i];
		kilptietue kilp;
		for (int d = 1; d < n; d++) {
			rest::CsGuard lk17(&tall_CriticalSection);
			bool stageChanged = vaiheenvaihto || k_pv != pv;
			int srj = -1;
			wchar_t st = 0;
			bool finish = false;
			if (!stageChanged && d < nrec) {
				kilp.GETREC(d);
				if (!kilp.kilpstatus && hkSeurantaMukana(kilp, pv)) {
					srj = kilp.Sarja();
					st = kilp.tark();
					finish = kilp.p_aika(0, 1) != 0;
				}
			}
			lk17.release();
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

	// R_V1_STATUS_CONNECTIONS is answered by the service (links()).
	return HandlerResult::fail(503, "not_available", "Not implemented in this version.");
}


// ------------------------------------------------------------ result lists
//
// Phase 4 (requirements 5.11): HTML result lists from the program's print
// pipeline (Hk/HkRestDoc.cpp), built by the document worker (RestApp).

// Modification time of a file, -1 if it does not exist.
long long fileMtime(const std::string &path)
{
	WIN32_FILE_ATTRIBUTE_DATA a;
	if (!GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &a))
		return -1;
	return ((long long)a.ftLastWriteTime.dwHighDateTime << 32) | (long long)a.ftLastWriteTime.dwLowDateTime;
}

// Format version (V-TVM-3): the page head and foot files of the HTML print
// (htmlalku, htmlloppu); the format settings themselves are hashed.
FormatVersion hkFormatFiles(fileMtime, 30000);

// Version of a document's inputs (V-TVM-2): the classes (members of a
// combination), the format and the stage. The class counters are read
// without a lock; Sarjat and yhdsarjat under tall_CriticalSection.
std::string hkDocVersion(const std::vector<int> &classes)
{
	ChangeTracker *ch = hkChanges;
	std::vector<std::pair<int, long long> > v;
	for (size_t i = 0; i < classes.size(); i++) {
		int srj = classes[i];
		if (srj < sarjaluku) {
			v.push_back(std::make_pair(srj, ch ? (long long)ch->classVersion(srj) : 0LL));
			continue;
		}
		int yhd = srj - sarjaluku;
		for (int m = 0; m < sarjaluku; m++)
			if (yhd >= 0 && yhd < nsarjayhd && yhdsarjat[yhd][m])
				v.push_back(std::make_pair(m, ch ? (long long)ch->classVersion(m) : 0LL));
	}
	long long fmt = (hkFormatFiles.current(restNowMs()) << 32) ^ (long long)hkHtmlFormatHash() ^
		((long long)hkPrintFormatHash() << 16);
	return docVersion(v, fmt, k_pv);
}

struct DocLockCtx {
	std::vector<int> classes;
	std::string before;
	std::string after;
	std::string title;       // competition name and extra text, read under the lock (JSON)
	std::string text;
};

// Under both locks before and after the capture (V-TVM-13).
void docOnLock(void *ctx, bool after)
{
	DocLockCtx *c = (DocLockCtx *)ctx;
	(after ? c->after : c->before) = hkDocVersion(c->classes);
	if (!after) {
		c->title = utf8FromWide(kilpailu);
		c->text = utf8FromWide(tulostus_lisateksti_tul);
	}
}

// JSON list of the HK (V-TLS-52): a split column names its control code.
// pointLabel is called by the pipeline, under tall_CriticalSection.
class HkJsonSink : public DocJsonSink {
public:
	HkJsonSink() : DocJsonSink(hkDocFields()) { setMaxPoint(kilpparam.valuku); }
	std::string pointLabel(int srj, int point) const
	{
		if (point > kilpparam.valuku || srj < 0 || srj >= sarjaluku)
			return DocJsonSink::pointLabel(srj, point);
		std::vector<SplitDef> defs;
		std::vector<CourseDef> courses;
		classDefs(srj, k_pv, defs, courses);
		if (point < 1 || point > (int)defs.size())
			return DocJsonSink::pointLabel(srj, point);
		char b[16];
		sprintf(b, "%d", defs[point - 1].code);
		return b;
	}
};

volatile long hkDocSeq = 0;

class HkDocBuilder : public DocBuilder {
public:
	DocBuildResult build(const DocJob &job)
	{
		ResultDocSpec s;
		if (!ResultDocSpec::decode(job.spec, s) || (s.format != DOC_HTML && s.format != DOC_JSON &&
			s.format != DOC_IOF && s.format != DOC_PDF))
			return DocBuildResult::fail(500, "internal_error", "Unknown document.");
		if (s.format == DOC_IOF)
			return buildIof(s);
		if (s.format == DOC_PDF)
			return buildPdf(s);
		// JSON: the same pipeline run; the sink gets the structured copy and
		// the HTML of the run is dropped (V-TLS-51).
		bool json = s.format == DOC_JSON;
		HkJsonSink sink;
		HkDocParams p;
		p.classes = s.classes;
		p.piste = s.point;
		p.fromRank = s.fromRank;
		p.toRank = s.toRank;
		p.mobile = s.mobile;
		p.fragment = json || s.fragment;
		p.restricted = s.restricted;
		p.language = s.language;
		// Selection letters of the HK print dialog ("ILTPHKAE-GDSJX").
		static const wchar_t SEL[] = { L'L', L'T', L'K', L'H', L'E', L'A', L'T' };
		p.rajaus = (s.select >= 0 && s.select <= SEL_UNCHECKED) ? SEL[s.select] : L'L';
		p.unchecked = s.select == SEL_UNCHECKED;
		for (size_t i = 0; i < s.clubs.size(); i++)
			p.clubs.push_back(wideFromUtf8(s.clubs[i]));
		p.districts = s.districts;
		p.sex = wideFromUtf8(s.sex);
		p.ageClasses = s.ageClasses;
		p.splitsAll = s.splitsAll;
		p.combined = s.combined;
		if (json)
			p.sink = &sink;
		std::string file = tempFile();
		std::wstring wfile(file.begin(), file.end());
		DocLockCtx ctx;
		ctx.classes = s.classes;
		std::string html, err;
		HkDocTimes t;
		if (!hkTulosHtml(p, wfile.c_str(), html, t, docOnLock, &ctx, err)) {
			restApiLog("error document " + err + " " + file);
			return DocBuildResult::fail(500, "document_failed", "The result list could not be made.");
		}
		SYSTEMTIME st;
		GetLocalTime(&st);
		DocBuildResult r;
		if (json) {
			DocJsonMeta m;
			m.title = ctx.title;
			if (!ctx.text.empty())
				m.texts.push_back(ctx.text);
			LocalTime lt;
			lt.valid = true;
			lt.year = st.wYear;
			lt.month = st.wMonth;
			lt.day = st.wDay;
			lt.msOfDay = ((st.wHour * 60LL + st.wMinute) * 60LL + st.wSecond) * 1000LL;
			m.generated = isoLocalTime(lt, restUtcOffsetMinutes());
			m.status = "preliminary";       // V-SRJ-13 is not in the program (decision 109)
			m.version = ctx.before;
			r.body = sink.json(m);
		}
		else
			r.body = addDocStatusLine(html, docStatusText(s.language, st.wYear, st.wMonth, st.wDay, st.wHour,
				st.wMinute, st.wSecond));
		r.contentType = resultDocContentType(s.format);
		r.version = ctx.before;
		r.changedDuringCapture = ctx.before != ctx.after;
		r.captureMs = t.captureMs;
		r.lockMs = t.lockMs;
		return r;
	}

private:
	// Temporary file in documents.temp_dir (V-TLS-31; ASCII path).
	static std::string tempFile(void)
	{
		std::string dir = restApiDocumentsConfig().tempDir;
		CreateDirectoryA(dir.c_str(), 0);
		char name[64];
		sprintf(name, "\\doc_%ld.tmp", atomicIncrement(&hkDocSeq));
		return dir + name;
	}

	// PDF through the program's printer pipeline (V-TLS-30 - V-TLS-34,
	// V-TVM-8): captured under the locks, replayed on the PDF printer
	// without them. A printer that fails: 503 pdf_unavailable (V-TLS-32).
	DocBuildResult buildPdf(const ResultDocSpec &s)
	{
		HkDocParams p;
		p.classes = s.classes;
		
		p.piste = s.point;
		p.fromRank = s.fromRank;
		p.toRank = s.toRank;
		p.restricted = s.restricted;
		p.language = s.language;
		static const wchar_t SEL[] = { L'L', L'T', L'K', L'H', L'E', L'A', L'T' };
		p.rajaus = (s.select >= 0 && s.select <= SEL_UNCHECKED) ? SEL[s.select] : L'L';
		p.unchecked = s.select == SEL_UNCHECKED;
		for (size_t i = 0; i < s.clubs.size(); i++)
			p.clubs.push_back(wideFromUtf8(s.clubs[i]));
		p.districts = s.districts;
		p.sex = wideFromUtf8(s.sex);
		p.ageClasses = s.ageClasses;
		p.splitsAll = s.splitsAll;
		p.combined = s.combined;
		p.pageBreak = s.pageBreak;
		std::string file = tempFile();
		std::wstring wfile(file.begin(), file.end());
		std::wstring printer = wideFromUtf8(restApiDocumentsConfig().pdfPrinter);
		DocLockCtx ctx;
		ctx.classes = s.classes;
		std::string pdf, err;
		HkDocTimes t;
		bool unavailable = false;
		if (!hkTulosPdf(p, printer.c_str(), wfile.c_str(), pdf, t, docOnLock, &ctx, err, unavailable)) {
			restApiLog("error document pdf " + err + " " + file);
			if (unavailable)
				return DocBuildResult::fail(503, "pdf_unavailable", "The PDF could not be made: " + err + ".");
			return DocBuildResult::fail(500, "document_failed", "The PDF could not be made.");
		}
		DocBuildResult r;
		r.body = pdf;
		r.contentType = resultDocContentType(DOC_PDF);
		r.version = ctx.before;
		r.changedDuringCapture = ctx.before != ctx.after;
		r.captureMs = t.captureMs;
		r.replayMs = t.replayMs;
		r.lockMs = t.lockMs;
		return r;
	}

	// IOF XML 3.0 of the whole competition (V-TLS-40 - V-TLS-42); the
	// status is Snapshot (V-TLS-41, decision 121).
	DocBuildResult buildIof(const ResultDocSpec &s)
	{
		HkIofParams p;
		p.classes = s.classes;
		p.noSplits = s.noSplits;
		p.splits = s.splits;
		p.restricted = s.restricted;
		std::string file = tempFile();
		std::wstring wfile(file.begin(), file.end());
		DocLockCtx ctx;
		ctx.classes = s.classes;
		std::string xml, err;
		HkDocTimes t;
		if (!hkTulosIof(p, wfile.c_str(), xml, t, docOnLock, &ctx, err)) {
			restApiLog("error document " + err + " " + file);
			return DocBuildResult::fail(500, "document_failed", "The IOF XML list could not be made.");
		}
		DocBuildResult r;
		r.body = xml;
		r.contentType = resultDocContentType(DOC_IOF);
		r.version = ctx.before;
		r.changedDuringCapture = ctx.before != ctx.after;
		r.captureMs = t.captureMs;
		r.lockMs = t.lockMs;
		return r;
	}
};

HkDocBuilder hkDocBuilder;

// Removes temporary files left by an earlier run (V-TLS-31).
void cleanDocTemp(void)
{
	std::string dir = restApiDocumentsConfig().tempDir;
	WIN32_FIND_DATAA fd;
	HANDLE h = FindFirstFileA((dir + "\\doc_*.tmp").c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE)
		return;
	do {
		DeleteFileA((dir + "\\" + fd.cFileName).c_str());
	} while (FindNextFileA(h, &fd));
	FindClose(h);
}

// A district given by number (1..piiriluku) or name (ASCII case ignored);
// 0 if unknown. Under tall_CriticalSection.
int findDistrict(const std::string &s)
{
	int n = 0;
	bool digits = !s.empty() && s.size() < 4;
	for (size_t i = 0; digits && i < s.size(); i++) {
		digits = s[i] >= '0' && s[i] <= '9';
		n = n * 10 + (s[i] - '0');
	}
	if (digits)
		return n >= 1 && n <= piiriluku ? n : 0;
	for (int i = 0; i < piiriluku; i++) {
		std::string a = utf8FromWide(piirinimi[i]);
		if (a.size() != s.size() || a.empty())
			continue;
		bool same = true;
		for (size_t k = 0; same && k < a.size(); k++) {
			char x = a[k], y = s[k];
			if (x >= 'A' && x <= 'Z')
				x = (char)(x - 'A' + 'a');
			if (y >= 'A' && y <= 'Z')
				y = (char)(y - 'A' + 'a');
			same = x == y;
		}
		if (same)
			return i + 1;
	}
	return 0;
}

std::string decimalStr(int v)
{
	char b[16];
	sprintf(b, "%d", v);
	return b;
}

// Age class codes of the print dialog: Y = 1, A = 2, else the age.
int ageClassCode(const std::string &s)
{
	if (s == "Y")
		return 1;
	if (s == "A")
		return 2;
	return atoi(s.c_str());
}

// Resolves a result list request (V-TLS-6, V-TLS-10).
HandlerResult HkData::prepareDocument(RouteId id, const ResultDocQuery &q, RoleSet roles, ResultDocSpec &spec,
	std::string &version, std::vector<std::string> &classNames)
{
	(void)id;
	bool full = (expandRoles(roles) & ROLE_COMMENTATOR) != 0;
	int limit = 9;
	visibilityLimit(roles, restApiCommentatorMinLevel(), 0, limit);
	int code = 0;
	for (size_t k = 0; k < q.point.size(); k++) {
		if (q.point[k] < '0' || q.point[k] > '9' || k > 5)
			return HandlerResult::fail(400, "invalid_parameter", "point must be finish or a control code.");
		code = code * 10 + (q.point[k] - '0');
	}
	spec = ResultDocSpec();
	spec.format = q.format;
	spec.fromRank = q.fromRank;
	spec.toRank = q.toRank;
	spec.mobile = q.mobile;
	spec.fragment = q.fragment;
	spec.restricted = !full;
	// Filters (V-TLS-10, batch 3c).
	if (q.startTimes)
		return HandlerResult::fail(400, "not_supported", "start_times is for relay lists.");
	if (q.legsAll)
		return HandlerResult::fail(400, "not_supported", "legs=all is for relay lists.");
	if (q.splitsAll && code)
		return HandlerResult::fail(400, "invalid_parameter", "splits=all and point exclude each other.");
	spec.select = q.select;
	spec.sex = q.sex;
	spec.splitsAll = q.splitsAll;
	spec.combined = q.combined;
	spec.pageBreak = q.pageBreak;
	spec.clubs = q.clubs;
	for (size_t i = 0; i < q.ageClasses.size(); i++)
		spec.ageClasses.push_back(ageClassCode(q.ageClasses[i]));
	classNames.clear();
	rest::CsGuard lk20(&tall_CriticalSection);
	if (vaiheenvaihto)
		return HandlerResult::fail(503, "not_ready", "Stage change in progress.");
	// One stage is loaded at a time: only the current one can be listed.
	if (q.stage && q.stage != k_pv + 1)
		return HandlerResult::fail(400, "stage_not_available", "Only the current stage (" + decimalStr(k_pv + 1) +
			") can be listed.");
	if (q.combined && k_pv == 0)
		return HandlerResult::fail(400, "invalid_parameter", "combined needs a stage after the first one.");
	if (q.format == DOC_IOF) {
		// The whole competition (V-TLS-40): every class with entries in the
		// program's order, without combinations. A class whose results are
		// hidden from the role is left out; a class with a split point hidden
		// from the role has no SplitTime (V-TLS-6).
		spec.splits = q.splits;
		for (int srj = 0; srj < sarjaluku; srj++) {
			if (!nilm[srj] || (Sarjat[srj].piilotatulos && !full))
				continue;
			spec.classes.push_back(srj);
			if (!q.splits)
				continue;
			std::vector<SplitDef> defs;
			std::vector<CourseDef> courses;
			classDefs(srj, k_pv, defs, courses);
			for (size_t k = 0; k < defs.size(); k++)
				if (defs[k].visibility < limit) {
					spec.noSplits.push_back(srj);
					break;
				}
		}
		version = hkDocVersion(spec.classes);
		lk20.release();
		return HandlerResult();
	}
	for (size_t i = 0; i < q.districts.size(); i++) {
		int d = findDistrict(q.districts[i]);
		if (!d)
			return HandlerResult::fail(404, "district_not_found", "Unknown district: " + q.districts[i]);
		spec.districts.push_back(d);
	}
	std::vector<std::string> names;
	for (int srj = 0; srj < sarjaluku + nsarjayhd; srj++)
		names.push_back(utf8FromWide(Sarjat[srj].sarjanimi));
	for (size_t i = 0; i < q.classes.size(); i++) {
		int srj = findClass(names, q.classes[i]);
		if (srj < 0)
			return HandlerResult::fail(404, "class_not_found", "Unknown class: " + q.classes[i]);
		if (Sarjat[srj].piilotatulos && !full)
			return HandlerResult::fail(403, "results_hidden", "The results of this class are not public.");
		if (q.splitsAll && srj < sarjaluku) {
			// All split columns: refused if the role may not see one (V-TLS-6).
			std::vector<SplitDef> defs;
			std::vector<CourseDef> courses;
			classDefs(srj, k_pv, defs, courses);
			for (size_t k = 0; k < defs.size(); k++)
				if (defs[k].visibility < limit)
					return HandlerResult::fail(403, "splits_hidden", "Some split points of the class are not public.");
		}
		if (code) {
			std::vector<SplitDef> defs;
			std::vector<CourseDef> courses;
			classDefs(srj, k_pv, defs, courses);
			int piste = 0;
			for (size_t k = 0; k < defs.size(); k++)
				if (defs[k].code == code && defs[k].visibility >= limit) {
					piste = (int)k + 1;
					break;
				}
			if (!piste)
				return HandlerResult::fail(404, "point_not_found", "The class has no such split point.");
			if (spec.point && spec.point != piste)
				return HandlerResult::fail(400, "invalid_parameter",
					"The split point is not the same split in all the classes.");
			spec.point = piste;
		}
		spec.classes.push_back(srj);
		classNames.push_back(names[srj]);
	}
	spec.language = q.lang.empty() ? lsttulparam.language : (q.lang == "en" ? 1 : 0);
	version = hkDocVersion(spec.classes);
	lk20.release();
	return HandlerResult();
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
	if (!restApiStart(hkData, app, err, &hkDocBuilder)) {
		restApiStop();
		delete hkData;
		hkData = 0;
		writeerror_w(const_cast<wchar_t *>(err.c_str()), 0, true);
		return;
	}
	hkData->commentatorMinLevel = restApiCommentatorMinLevel();
	{
		// Result lists: page head and foot files of the HTML print, checked at
		// most once per format_check_interval_s (V-TVM-3); old temporary files.
		DocumentsConfig dc = restApiDocumentsConfig();
		std::vector<std::string> files;
		files.push_back("HTMLALKY.TXT");
		files.push_back("HTMLLOPY.TXT");
		files.push_back("HTMLALKM.TXT");
		files.push_back("HTMLLOPM.TXT");
		hkFormatFiles.setFiles(files);
		hkFormatFiles.setInterval((long)dc.formatCheckIntervalS * 1000);
		cleanDocTemp();
	}
	if (!hkChanges) {
		// Record numbers 0..maxrec (PUTREC accepts d <= maxrec).
		ChangeTracker *ch = new ChangeTracker(MAXSARJALUKU, 1, maxrec + 1);
		ch->markAllDirty();   // initial load (V-VM-15, batch 3)
		hkEventLog = new EventLog((size_t)restApiEventsBufferSize());
		if (!hkStartSources)
			hkStartSources = new StartSources;
		CacheConfig cc = restApiCacheConfig();
		StoreConfig sc;
		sc.minIntervalMs = cc.rebuildMinIntervalMs;
		sc.staleMaxMs = cc.staleMaxMs;
		hkSource = new HkSource;
		hkStore = new ModelStore(*ch, MAXSARJALUKU, 1, maxrec + 1, sc, storeClock);
		hkLoader = new ModelLoader(*hkStore, *ch);
		hkRoster = new SnapshotSlot;
		hkRosterIntervalMs = cc.snapshotIntervalMs > 0 ? cc.snapshotIntervalMs : 1000;
		hkChanges = ch;
	}
	if (!hkLoaderThread) {
		hkLoaderStop = 0;
		hkLoaderThread = (HANDLE)_beginthreadex(0, 64 * 1024, loaderThread, 0, 0, 0);
	}
	hkData->started = true;
}

// Called from TFormMain::FormCloseQuery before lopetus1().
void hkRestStop(void)
{
	// The hooks stop here; the tracker and the log stay allocated (see
	// hkChanges).
	hkChanges = 0;
	hkEventLog = 0;
	// If the loader or the server threads do not end in time (they may wait
	// for a lock of the program), the data provider stays in memory for them
	// (review of #113, finding 3).
	bool safe = true;
	if (hkLoaderThread) {
		atomicExchange(&hkLoaderStop, 1);
		if (WaitForSingleObject(hkLoaderThread, 5000) != WAIT_OBJECT_0) {
			restApiLog("error loader did not stop");
			safe = false;
		}
		CloseHandle(hkLoaderThread);
		hkLoaderThread = 0;
	}
	if (!restApiStop())
		safe = false;
	if (safe)
		delete hkData;
	hkData = 0;
}

// Called from TFormMain after a stage change, when vaiheenvaihto is
// cleared (V-VM-16, decision 29): every version changes, every record is
// read again and the event buffer starts empty with seq continuing.
void hkRestStageChanged(void)
{
	ChangeTracker *ch = hkChanges;
	EventLog *log = hkEventLog;
	if (!ch)
		return;
	ch->classChanged(-1, restNowMs());
	ch->markAllDirty();
	if (log)
		log->reset();
	if (hkStartSources)
		hkStartSources->reset();
	restApiClearDocuments();   // result lists of the old stage
}

// Change hooks of the save path (HkDeclare.h, V-VM-13). They must never
// stop a save, so every failure (e.g. out of memory) is swallowed; at
// worst the read model misses a change until the next one.

// From kilptietue::PUTREC(d, 1) under kilpdat_CriticalSection, before the
// new record replaces the old one in kilparr.
void restTallennus(int d, kilptietue *vanha, kilptietue *uusi)
{
	ChangeTracker *ch = hkChanges;
	if (!ch || !uusi)
		return;
	try {
		long long now = restNowMs();
		ch->recordChanged(d, uusi->Sarja(), 0, now);
		if (vanha && vanha->Sarja() != uusi->Sarja())
			ch->recordChanged(d, vanha->Sarja(), 0, now);
		EventLog *log = hkEventLog;
		if (log && vanha && !vanha->kilpstatus && !uusi->kilpstatus)
			publishEvents(*log, d, *vanha, *uusi, now);
	} catch (...) {
	}
}

// Competitor added (addtall) or deleted (deltall).
void restMuutos(int d, int srj)
{
	ChangeTracker *ch = hkChanges;
	if (!ch)
		return;
	try {
		ch->recordChanged(d, srj, 0, restNowMs());
	} catch (...) {
	}
}

// Class data, split points or courses written (kirjsarjat, kirjEventXml).
void restSarjaMuutos(void)
{
	ChangeTracker *ch = hkChanges;
	if (ch)
		ch->classChanged(-1, restNowMs());
}
