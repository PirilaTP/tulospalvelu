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
#include <string.h>
#include <string>
#include <vector>
#include <algorithm>
#include "VDeclare.h"
#include "BuildNo.h"
#include "RestApp.h"
#include "RestLock.h"
#include <process.h>
#include "RestChanges.h"
#include "RestModel.h"
#include "RestReadModel.h"
#include "RestStandings.h"
#include "RestCompetitors.h"
#include "RestCis.h"
#include "RestPassings.h"
#include "RestSafety.h"
#include "VSeuranta.h"
#include "RestDocs.h"
#include "RestResultDocs.h"
#include "VRestDoc.h"
#include "RestDocJson.h"
#include "RestLinkProbe.h"

using namespace rest;

// Globals of the print code (they are not in a header).
extern wchar_t tulostus_lisateksti_tul[201];   // extra text of the list
extern wchar_t *piirinimi[];                // district names of the print dialog
extern int piiriluku;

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

// Highlight class 0..3 of team record d from the VIP lines of korostus.lst
// (lueKorRajat, Juk/VInit.cpp); 0 if the list was not read. Under
// tall_CriticalSection (V-SRJ-12, V-PST-6).
int vVip(int d)
{
	if (!vipLaji || d < 0 || d > maxrec)
		return 0;
	int v = (int)vipLaji[d];
	return v >= 0 && v <= 3 ? v : 0;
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
	e.vip = (char)vVip(d);
	wchar_t b[LSEURA + OSNIMIL + 8];
	if (os >= 0) {
		e.leg = Sarjat[k.sarja].yosuus[os] + 1;
		e.status = k.Tark(os, 0);
		e.badge = (int)k.ostiet[os].badge[0];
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

// Pass of the code of split point va (1-based) of leg yos, as in the
// point ids {code}.{n} (Tp/RestModel.cpp buildSplits).
int occurrenceOf(int srj, int yos, int va)
{
	int code = Sarjat[srj].va_koodi[yos][va - 1];
	int n = 1;
	for (int j = 1; j < va; j++)
		if (Sarjat[srj].va_koodi[yos][j - 1] == code)
			n++;
	return n > 127 ? 0 : n;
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
		if (strcmp(ro.nimi, rn.nimi) || strcmp(ro.osseura, rn.osseura) || ro.lisno != rn.lisno ||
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
			if (va && e.controlCode > 0)
				e.occurrence = (char)occurrenceOf(srj, yos, va);
			if (nt != TMAALI0) {
				long tls = n.Tulos(os, va);
				e.timeMs = tls ? tls : -1;
				e.clockMs = clockOfDay(nt);
			}
			e.cleared = c == TIME_CLEARED;
			// A stored split time with a code is also a punch (V-WS-6, V-WS-6a).
			if (va && e.controlCode > 0 && c != TIME_CLEARED) {
				Event p = e;
				p.type = EVENT_PUNCH;
				log.publish(p);
			}
			log.publish(e);
		}

		if (statusEventNeeded(ro.keskhyl, rn.keskhyl)) {
			fillTeam(e, n, d, os, now);
			e.type = EVENT_STATUS;
			e.point = EVENT_POINT_FINISH;
			log.publish(e);
		}
		// Shootings only: ampsakot[LSAKOT] is the lap counter (H-186).
		if (strncmp(ro.ampsakot, rn.ampsakot, LSAKOT) || ro.sakko != rn.sakko) {
			fillTeam(e, n, d, os, now);
			e.type = EVENT_PENALTY;
			e.point = EVENT_POINT_FINISH;
			// The shootings and the one that changed (phase 5 batch 5).
			int ns = Sarjat[srj].paikat[os], changed = 0, which = 0;
			if (ns > LSAKOT)
				ns = LSAKOT;
			if (ns > (int)sizeof(e.shootings) - 1)
				ns = (int)sizeof(e.shootings) - 1;
			for (int i = 0; i < ns; i++) {
				char a = ro.ampsakot[i], b = rn.ampsakot[i];
				e.shootings[i] = b >= '0' && b <= '9' ? b : '-';
				if (a != b) {
					changed++;
					which = i + 1;
				}
			}
			e.shooting = (char)(changed == 1 ? which : 0);
			log.publish(e);
		}
	}
}

// ---------------------------------------------------------------------
// Read models (phase 2, batch 3; V-VM-2, V-VM-4, V-VM-15, V-SUO-1).

// Reads the team records for the store and the loader under
// tall_CriticalSection and kilpdat_CriticalSection (the program's lock
// order). A model slot is a class and a leg (yosuus, 0-based).
//
// copyClass holds the locks only while it copies the packed records of the
// class (kilparr, one memcpy each, V-SUO-1) into a buffer allocated before
// the locks are taken (kilprecsize is fixed after start-up; an allocation
// of megabytes under the lock took up to 44 ms with the result stream,
// 9.12); unpacking and the fields and
// ranking keys of VSeuranta are computed on the copy after the locks are
// released. Those read the record, Sarjat and kilpparam only. The load test
// measured 10-20 ms of lock time for 3000 teams when everything was done
// under the lock (doc/rest-api-toteutus.md 9.10, 9.11).
bool competitionDate(int &y, int &m, int &d);

class VSource : public ClassSource, public RecordProbe {
public:
	bool copyClass(int classIdx, int leg, const std::vector<int> &records, ClassModel &m,
		long long &lockMs)
	{
		std::vector<ModelRow> &rows = m.rows;
		int &pointCount = m.pointCount;
		rows.reserve(records.size());
		wchar_t b[LPSARJA + 41];
		int size = kilpparam.kilprecsize;
		std::vector<char> raw(size > 0 ? records.size() * (size_t)size : 0);
		std::vector<int> recs;
		recs.reserve(records.size());
		std::vector<int> vips;
		vips.reserve(records.size());
		rest::CsGuard lk1(&tall_CriticalSection);
		long long t = restNowMs();
		if (classIdx >= sarjaluku) {
			lk1.release();
			return false;
		}
		pointCount = vSeurantaPisteet(classIdx, leg);
		sarjatietue &s = Sarjat[classIdx];
		m.className = utf8FromWide(s.Sarjanimi(b, false));
		competitionDate(m.year, m.month, m.day);
		int laika = (int)kilpparam.laika;
		m.timeDecimals = laika > 9 ? (laika - 9 > 3 ? 3 : laika - 9) : 0;
		if (pointCount > 0) {
			m.distance = utf8FromWide(s.Matka(leg, b));
			for (int i = 0; i < pointCount - 1; i++) {
				SplitDef d;
				d.code = s.va_koodi[leg][i];
				d.name = utf8FromWide(s.vaMatka(leg, i, b));
				d.visibility = s.va_piilota[leg][i];
				m.splitDefs.push_back(d);
			}
		}
		if (pointCount > 0 && size > 0) {
			rest::CsGuard lk2(&kilpdat_CriticalSection);
			int n = (int)datf2.numrec;
			for (size_t i = 0; i < records.size(); i++) {
				int d = records[i];
				if (d < 1 || d >= n)
					continue;
				memcpy(&raw[recs.size() * (size_t)size], kilparr + (size_t)d * size, size);
				recs.push_back(d);
				vips.push_back(vVip(d));
			}
			lk2.release();
		}
		lockMs = restNowMs() - t;
		lk1.release();

		// Outside the locks: unpack the copies and build the rows.
		kilptietue k;
		for (size_t i = 0; i < recs.size(); i++) {
			k.unpack(&raw[i * (size_t)size]);
			if (vSeurantaSarja(k) != classIdx)
				continue;
			rows.push_back(ModelRow());
			if (!vSeurantaRivi(k, recs[i], leg, rows.back()))
				rows.pop_back();
			else
				rows.back().extra.vip = vips[i];
		}
		if (pointCount <= 0)
			pointCount = 1;   // no such leg: an empty model
		return true;
	}
	int recordCount()
	{
		rest::CsGuard lk3(&tall_CriticalSection);
		int n = (int)datf2.numrec;
		lk3.release();
		return n;
	}
	// Loader thread only: probe_ is not shared.
	int classOf(int d)
	{
		int srj = -1;
		rest::CsGuard lk4(&tall_CriticalSection);
		rest::CsGuard lk5(&kilpdat_CriticalSection);
		if (d >= 1 && d < (int)datf2.numrec) {
			GETREC(&probe_, d);
			srj = vSeurantaSarja(probe_);
		}
		lk5.release();
		lk4.release();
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

// ---------------------------------------------------------------------
// Read model of the whole competition (phase 3, batch 3; V-VM-5).

SnapshotSlot *vRoster = 0;         // created with the tracker, never deleted
SpinLock vRosterLock;              // guards vRosterStats
RosterStats vRosterStats;
long long vRosterIntervalMs = 1000;    // cache.snapshot_interval_ms at start
long long vRosterVersion = -1;     // loader thread only
long long vRosterStartMs = 0;      // loader thread only

void rosterFailed()
{
	SpinGuard g(vRosterLock);
	vRosterStats.failures++;
	vRosterStats.lastFailed = true;
}

// Class entry of class srj, leg yos, with its split points (as copyClass).
void rosterLeg(int srj, int yos, RosterClass &c)
{
	wchar_t b[LPSARJA + 41];
	sarjatietue &s = Sarjat[srj];
	vTilanneSarja(srj, yos, c);
	c.distance = utf8FromWide(s.Matka(yos, b));
	for (int i = 0; i < c.splits; i++) {
		SplitDef d;
		d.code = s.va_koodi[yos][i];
		d.name = utf8FromWide(s.vaMatka(yos, i, b));
		d.visibility = s.va_piilota[yos][i];
		c.splitDefs.push_back(d);
	}
}

// Copies the packed team records under the program's locks into a buffer
// allocated before (one memcpy, as copyClass), with the card-read flags of
// the runners (emit index, one bit per runner); unpacks and builds the rows
// of every runner after the locks are released.
bool buildRoster(long long version)
{
	long long t0 = restNowMs();
	int size = kilpparam.kilprecsize;
	rest::CsGuard lk6(&tall_CriticalSection);
	int n = (int)datf2.numrec;
	lk6.release();
	if (size <= 0 || n < 1)
		return false;
	std::vector<char> raw((size_t)n * (size_t)size);
	std::vector<unsigned long> cardRead((size_t)n, 0);

	rest::CsGuard lk7(&tall_CriticalSection);
	long long t = restNowMs();
	rest::CsGuard lk8(&kilpdat_CriticalSection);
	int lim = (int)datf2.numrec < n ? (int)datf2.numrec : n;
	if (lim > 1)
		memcpy(&raw[(size_t)size], kilparr + (size_t)size, (size_t)(lim - 1) * (size_t)size);
	for (int d = 1; d < lim; d++) {
		unsigned long bits = 0;
		for (int os = 0; os < MAXOSUUSLUKU && os < 32; os++)
			if (emitjarr[os] && emitjarr[os][d] >= 0)
				bits |= 1UL << os;
		cardRead[d] = bits;
	}
	lk8.release();
	long long lockMs = restNowMs() - t;
	lk7.release();

	RosterModel *m = new RosterModel;
	m->relay = true;
	m->stage = 1;
	competitionDate(m->year, m->month, m->day);
	m->zeroClockMs = clockOfDay(0);   // the safety clock's anchor (review of #116, R2)
	int laika = (int)kilpparam.laika;
	m->timeDecimals = laika > 9 ? (laika - 9 > 3 ? 3 : laika - 9) : 0;
	for (int srj = 0; srj < sarjaluku; srj++) {
		for (int yos = 0; yos < Sarjat[srj].ntosuus && yos < MAXOSUUSLUKU; yos++) {
			m->classes.push_back(RosterClass());
			rosterLeg(srj, yos, m->classes.back());
		}
	}
	kilptietue k;
	for (int d = 1; d < lim; d++) {
		k.unpack(&raw[(size_t)d * (size_t)size]);
		int srj = vSeurantaSarja(k);
		if (srj < 0)
			continue;
		int nos = Sarjat[srj].osuusluku;
		for (int os = 0; os < nos && os < MAXOSUUSLUKU; os++) {
			m->rows.push_back(RosterRow());
			bool read = os < 32 && (cardRead[d] & (1UL << os)) != 0;
			if (!vTilanneRivi(k, d, os, read, m->rows.back()))
				m->rows.pop_back();
		}
	}
	finishRoster(*m);
	long long now = restNowMs();
	m->version = version;
	m->builtAtMs = now;
	m->buildMs = now - t0;
	m->lockMs = lockMs;
	m->setBuilt(version, now);
	long long rows = (long long)m->rows.size();
	vRoster->publish(m);

	SpinGuard g(vRosterLock);
	RosterStats &s = vRosterStats;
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

// After each loader round (V-VM-5), only after the initial load.
void maybeBuildRoster()
{
	ChangeTracker *ch = vChanges;
	if (!vRoster || !ch || !vLoader || !vLoader->ready())
		return;
	long long v = ch->version(), now = restNowMs();
	if (!rosterDue(v, vRosterVersion, now, vRosterStartMs, vRosterIntervalMs))
		return;
	vRosterStartMs = now;
	if (buildRoster(v))
		vRosterVersion = v;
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

// Background thread of the loader (V-VM-15).
unsigned __stdcall loaderThread(void *)
{
	while (!atomicLoad(&vLoaderStop)) {
		try {
			vLoader->runOnce(*vSource);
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
	VData() : commentatorMinLevel(1), started(false), modelRow(-1) {}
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
	PrepareResult prepare(RouteId id, const RouteMatch &m, const HttpRequest &req, RoleSet roles);
	void done() { model = SnapshotRef(); }
	void writeApiStats(JsonWriter &out);
	// Data transfer links (phase 5: V-STA-4, V-VKA-1, decision 151). The
	// relay has no stages: its opening message always gives 0.
	bool links(std::vector<LinkSample> &out, LinkContext &ctx)
	{
		restprobe::links(out);
		ctx.ownStage = 0;
		ctx.ownRecords = datf2.numrec;
		return true;
	}
	EntryOutcome enter(const EntryRequest &r);
	HandlerResult penaltyList(std::vector<PenaltyRow> &rows, int &store);
	bool queryEvents(const EventQuery &q, EventQueryResult &out)
	{
		EventLog *log = vEventLog;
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

// Leg number from the path: digits only, at most three ("1abc", "+1" or ""
// is not a leg). 0 if invalid.
int parseLeg(const std::string *l)
{
	int leg = 0;
	if (!l || l->empty() || l->size() > 3)
		return 0;
	for (size_t k = 0; k < l->size(); k++) {
		char ch = (*l)[k];
		if (ch < '0' || ch > '9')
			return 0;
		leg = leg * 10 + (ch - '0');
	}
	return leg;
}

// Team record and class of a bib from the path; d = 0 if unknown.
void findTeam(const std::string *b, int &d, int &srj, int &legs)
{
	d = 0;
	srj = -1;
	legs = 0;
	if (!b || b->empty() || b->size() > 5)
		return;
	int bib = 0;
	for (size_t k = 0; k < b->size(); k++) {
		if ((*b)[k] < '0' || (*b)[k] > '9')
			return;
		bib = bib * 10 + ((*b)[k] - '0');
	}
	kilptietue k;
	rest::CsGuard lk9(&tall_CriticalSection);
	if (bib >= minkilpno && bib <= maxkilpno)
		d = getpos(bib);
	if (d > 0 && d < (int)datf2.numrec) {
		rest::CsGuard lk10(&kilpdat_CriticalSection);
		GETREC(&k, d);
		lk10.release();
		srj = vSeurantaSarja(k);
		if (srj >= 0)
			legs = Sarjat[srj].ntosuus;
	}
	lk9.release();
	if (srj < 0)
		d = 0;
	if (legs > MAXOSUUSLUKU)
		legs = MAXOSUUSLUKU;
}

// ---------------------------------------------------------------------
// Data entry (phase 5, batch 2; V-VKA-4, V-ARK-6).

// The facts of decideDns from runner os (leg yos) of team record d. A
// relay leg has no start of its own to compare: the runner starts at the
// changeover.
DnsFacts vDnsFacts(kilptietue &k, int d, int os, int yos)
{
	DnsFacts f;
	f.status = k.ostiet[os].keskhyl;
	f.finish = k.Maali(os, 0) != TMAALI0;
	int nva = Sarjat[k.sarja].valuku[yos];
	if (nva > VAIKALUKU)
		nva = VAIKALUKU;
	for (int va = 1; va <= nva && !f.splits; va++)
		f.splits = k.Maali(os, va) != TMAALI0;
	f.started = false;
	f.cardRead = emitjarr[os] && emitjarr[os][d] >= 0;
	return f;
}

// Lock -> GETREC -> state and If-Match -> SetTark -> Tallenna (kielto -1:
// no dialogs, the change is sent as a change of this computer). The ETag
// is taken from the packed record in kilparr (V-SYO-5). The objects that
// allocate are made before the lock (V-SUO-1).
// "2045678", "2045678 L" (rental) or "" (no card): audit values.
static std::string vCardText(long long card, bool rental)
{
	if (!card)
		return std::string();
	char tmp[24];
	sprintf(tmp, "%ld", (long)card);
	return std::string(tmp) + (rental ? " L" : "");
}

// Team and leg (1-based) that has card c, other than leg os of team own
// (holder 0 = none). With emitfl the program's card index (bdg2kno) gives
// the team; without it the index is not kept and the records are read.
// Under tall_CriticalSection; x is a work record of the caller.
static int vCardHolder(long long c, int own, int os, kilptietue &x, int &holderLeg)
{
	holderLeg = 0;
	int slots = kilpparam.kaksibadge ? 2 : 1;
	int from = 1, to = (int)datf2.numrec;
	if (emitfl) {
		int toinen = -1;
		int h = bdg2kno((INT32)c, &toinen);
		if (!h)
			return 0;
		from = h >= minkilpno && h <= maxkilpno ? getpos(h) : 0;
		if (from <= 0)
			return 0;
		to = from + 1;
	}
	for (int d = from; d < to; d++) {
		rest::CsGuard lk34(&kilpdat_CriticalSection);
		GETREC(&x, d);
		lk34.release();
		int srj = vSeurantaSarja(x);
		if (srj < 0)
			continue;
		for (int i = 0; i < Sarjat[srj].osuusluku && i < MAXOSUUSLUKU; i++) {
			if (x.kilpno == own && i == os)
				continue;
			for (int s = 0; s < slots; s++)
				if (x.ostiet[i].badge[s] == c) {
					holderLeg = Sarjat[srj].yosuus[i] + 1;
					return x.kilpno;
				}
		}
	}
	return 0;
}

// PUT /api/v1/teams/{bib}/legs/{leg}/badge on record k under
// tall_CriticalSection (V-SYO-13..15). Kilptietue::Tallenna updates the
// card index (rembadge/addbadge) like a change in the program.
static void vEnterBadge(const EntryRequest &r, kilptietue &k, int d, int os, std::string &buf,
	kilptietue &work, EntryOutcome &o)
{
	int slot = r.slot;
	osrec &p = k.ostiet[os];
	EntryBadge &b = o.badge;
	b.previousCard = p.badge[slot];
	b.previousRental = p.laina[slot] == 'L';
	b.card = b.previousCard;
	b.rental = b.previousRental;
	o.oldValue = vCardText(b.previousCard, b.previousRental);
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
		if (kilpparam.kaksibadge && p.badge[1 - slot] == r.card) {
			f.holder = k.kilpno;
			f.holderLeg = Sarjat[k.sarja].yosuus[os] + 1;
		}
		else
			f.holder = vCardHolder(r.card, k.kilpno, os, work, f.holderLeg);
	}
	f.readout = emitjarr[os] && emitjarr[os][d] >= 0;
	BadgeDecision bd = decideBadge(f, r.card, r.rental, r.force);
	o.check = bd.check;
	if (!bd.change) {
		b.holder = f.holder;
		b.holderLeg = f.holderLeg;
		return;
	}
	bool rental = r.rental < 0 ? b.previousRental : r.rental == 1;
	p.badge[slot] = (INT32)r.card;
	k.setLaina(os, rental, slot);
	k.Tallenna(d, 0, -1, 0, 0);
	int size = kilpparam.kilprecsize;
	rest::CsGuard lk35(&kilpdat_CriticalSection);
	GETREC(&k, d);
	memcpy(&buf[0], kilparr + (size_t)d * (size_t)size, (size_t)size);
	lk35.release();
	o.etag = recordEtag(buf);
	o.status = std::string(1, k.ostiet[os].keskhyl);
	b.card = k.ostiet[os].badge[slot];
	b.rental = k.ostiet[os].laina[slot] == 'L';
	b.readoutKept = bd.readoutKept;
	o.newValue = vCardText(b.card, b.rental);
	o.changed = o.newValue != o.oldValue;
	if (b.card != r.card || b.rental != rental)
		o.check = EntryCheck::fail(500, "not_saved", "The program did not store the change.");
}

// Shooting penalties of leg os (batch 5): Sarjat[].paikat[os] shootings,
// '0'..'9' or '-' each in ampsakot. ampsakot[LSAKOT] is the counter of
// the penalty loop window (UnitSakkoKierr) and is not touched.
static PenaltyFacts vPenaltyFacts(kilptietue &k, int os)
{
	PenaltyFacts f;
	f.maxMisses = 9;
	f.count = Sarjat[k.sarja].paikat[os];
	if (f.count > LSAKOT)
		f.count = LSAKOT;
	if (f.count <= 0) {
		f.count = 0;
		f.support = PENALTIES_NOT_USED;
	}
	for (int i = 0; i < f.count; i++) {
		char c = k.ostiet[os].ampsakot[i];
		f.current += c >= '0' && c <= '9' ? c : '-';
	}
	return f;
}

// GET and PUT .../legs/{leg}/penalties[/{n}] under tall_CriticalSection
// (V-SYO-16..18). The penalty time is not stored: the program counts it
// from the misses (kilptietue::SakkoAika, amptsak x ASakkoLkm).
static void vEnterPenalties(const EntryRequest &r, kilptietue &k, int d, int os, std::string &buf,
	EntryOutcome &o)
{
	PenaltyFacts f = vPenaltyFacts(k, os);
	EntryPenalties &p = o.penalties;
	p.support = f.support;
	p.maxMisses = f.maxMisses;
	p.previous = f.current;
	p.shootings = f.current;
	if (r.action == ENTRY_READ) {
		if (f.support != PENALTIES_OK)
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
	for (int i = 0; i < f.count && i < (int)pd.shootings.size(); i++)
		k.ostiet[os].ampsakot[i] = pd.shootings[i];
	k.Tallenna(d, 0, -1, 0, 0);
	int size = kilpparam.kilprecsize;
	rest::CsGuard lk36(&kilpdat_CriticalSection);
	GETREC(&k, d);
	memcpy(&buf[0], kilparr + (size_t)d * (size_t)size, (size_t)size);
	lk36.release();
	o.etag = recordEtag(buf);
	o.status = std::string(1, k.ostiet[os].keskhyl);
	p.shootings = vPenaltyFacts(k, os).current;
	o.changed = p.shootings != p.previous;
	if (p.shootings != pd.shootings)
		o.check = EntryCheck::fail(500, "not_saved", "The program did not store the change.");
}

// Penalty laps of leg os (batch 7): the counter of the penalty loop window
// in ampsakot[LSAKOT] (ViestiWin/UnitSakkoKierr.cpp). The window counts
// with char arithmetic, so a cancel below zero leaves 255 or -1 depending
// on the signedness of char: read it as signed.
static int vLapCount(const kilptietue &k, int os)
{
	int v = (unsigned char)k.ostiet[os].ampsakot[LSAKOT];
	return v > 127 ? v - 256 : v;
}

// GET and POST .../legs/{leg}/penalty-laps under tall_CriticalSection
// (batch 7, V-SYO-26..28). The counter is part of the record: Tallenna
// saves it and sends it to the other computers like the window's entry.
static void vEnterLaps(const EntryRequest &r, kilptietue &k, int d, int os, std::string &buf,
	EntryOutcome &o)
{
	PenaltyFacts f = vPenaltyFacts(k, os);
	EntryPenalties &p = o.penalties;
	p.support = f.support;
	p.maxMisses = f.maxMisses;
	p.previous = f.current;
	p.shootings = f.current;
	o.laps.store = LAPS_RECORD;
	o.laps.previous = o.laps.skied = vLapCount(k, os);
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
	k.ostiet[os].ampsakot[LSAKOT] = (char)ld.skied;
	k.Tallenna(d, 0, -1, 0, 0);
	int size = kilpparam.kilprecsize;
	rest::CsGuard lk38(&kilpdat_CriticalSection);
	GETREC(&k, d);
	memcpy(&buf[0], kilparr + (size_t)d * (size_t)size, (size_t)size);
	lk38.release();
	o.etag = recordEtag(buf);
	o.status = std::string(1, k.ostiet[os].keskhyl);
	o.laps.skied = vLapCount(k, os);
	o.changed = o.laps.skied != o.laps.previous;
	if (o.laps.skied != ld.skied)
		o.check = EntryCheck::fail(500, "not_saved", "The program did not store the change.");
}

// Runner of leg os as the program shows it (batch 6).
static RunnerInfo vRunnerInfo(osrec &r)
{
	RunnerInfo i;
	wchar_t b[OSNIMIL + 2];
	i.lastName = utf8FromWide(r.SukuNimi(b, OSNIMIL, ' '));
	i.firstName = utf8FromWide(r.EtuNimi(b, OSNIMIL, ' '));
	size_t n = 0;
	while (n < sizeof(r.osseura) && r.osseura[n])
		n++;
	i.club = std::string(r.osseura, n);   // UTF-8 (osrec::OsSeura)
	i.license = r.lisno > 0 ? r.lisno : 0;
	return i;
}

// PUT /api/v1/teams/{bib}/legs/{leg}/runner under tall_CriticalSection
// (V-SYO-19..21). The name is written in the form of osrec::setNimi
// ("Last|First", cp1252 or UTF-8 by kilpparam.chars) after runnerName has
// checked that it fits as such; a part the request does not give keeps
// its stored bytes. Any status is allowed (V-SYO-21).
static void vEnterRunner(const EntryRequest &r, kilptietue &k, int d, int os, std::string &buf,
	EntryOutcome &o)
{
	osrec &p = k.ostiet[os];
	o.runner.before = vRunnerInfo(p);
	o.runner.after = o.runner.before;
	EntryCheck im = checkIfMatch(r.hasIfMatch ? &r.ifMatch : 0, o.etag, false);
	if (!im.ok()) {
		o.check = im;
		return;
	}
	char raw[OSNIMIL + 1];
	memcpy(raw, p.nimi, OSNIMIL);
	raw[OSNIMIL] = 0;
	char *bar = strchr(raw, '|');
	std::string rawLast = bar ? std::string(raw, (size_t)(bar - raw)) : std::string(raw);
	std::string rawFirst = bar ? std::string(bar + 1) : std::string();
	std::string stored;
	EntryCheck nc = runnerName(r.hasLastName ? r.lastName : rawLast, !r.hasLastName,
		r.hasFirstName ? r.firstName : rawFirst, !r.hasFirstName, kilpparam.chars == '8', OSNIMIL, stored);
	if (!nc.ok()) {
		o.check = nc;
		return;
	}
	std::string club = r.hasClub ? r.club : o.runner.before.club;
	INT32 lisno = r.hasLicense ? (INT32)r.license : p.lisno;
	bool same = stored == std::string(raw) && club == o.runner.before.club && lisno == p.lisno;
	if (same)
		return;
	memset(p.nimi, 0, sizeof(p.nimi));
	memcpy(p.nimi, stored.data(), stored.size());
	memset(p.osseura, 0, sizeof(p.osseura));
	memcpy(p.osseura, club.data(), club.size() < sizeof(p.osseura) - 1 ? club.size() : sizeof(p.osseura) - 1);
	p.lisno = lisno;
	k.Tallenna(d, 0, -1, 0, 0);
	int size = kilpparam.kilprecsize;
	rest::CsGuard lk37(&kilpdat_CriticalSection);
	GETREC(&k, d);
	memcpy(&buf[0], kilparr + (size_t)d * (size_t)size, (size_t)size);
	lk37.release();
	o.etag = recordEtag(buf);
	o.status = std::string(1, k.ostiet[os].keskhyl);
	o.runner.after = vRunnerInfo(k.ostiet[os]);
	o.changed = true;
	if (strncmp(k.ostiet[os].nimi, stored.c_str(), OSNIMIL) || k.ostiet[os].lisno != lisno ||
		o.runner.after.club != club)
		o.check = EntryCheck::fail(500, "not_saved", "The program did not store the change.");
}

// GET /api/v1/penalties (batch 7, V-SYO-29): one row per runner of a leg
// with shootings. The packed records are copied under the locks and
// unpacked outside them, as in VSource::copyClass.
HandlerResult VData::penaltyList(std::vector<PenaltyRow> &rows, int &store)
{
	store = LAPS_RECORD;
	int size = kilpparam.kilprecsize;
	rest::CsGuard lk40(&tall_CriticalSection);
	int n = (int)datf2.numrec;
	lk40.release();
	if (size <= 0 || n <= 1)
		return HandlerResult();
	std::vector<char> raw((size_t)n * (size_t)size);
	int count = 0;
	rest::CsGuard lk41(&tall_CriticalSection);
	rest::CsGuard lk42(&kilpdat_CriticalSection);
	for (int d = 1; d < (int)datf2.numrec && d < n; d++) {
		memcpy(&raw[(size_t)count * (size_t)size], kilparr + (size_t)d * (size_t)size, (size_t)size);
		count++;
	}
	lk42.release();
	lk41.release();

	std::vector<PenaltyRow> all;
	std::vector<std::pair<long long, size_t> > order;
	kilptietue k;
	wchar_t b[LPSARJA + OSNIMIL + 8];
	for (int i = 0; i < count; i++) {
		k.unpack(&raw[(size_t)i * (size_t)size]);
		int srj = vSeurantaSarja(k);
		if (srj < 0)
			continue;
		for (int os = 0; os < Sarjat[srj].osuusluku && os < MAXOSUUSLUKU; os++) {
			PenaltyFacts f = vPenaltyFacts(k, os);
			if (f.support != PENALTIES_OK || f.count <= 0)
				continue;
			PenaltyRow row;
			row.bib = k.kilpno;
			row.leg = Sarjat[srj].yosuus[os] + 1;
			k.Nimi(b, OSNIMIL + 1, os);
			row.name = utf8FromWide(b);
			row.className = utf8FromWide(Sarjat[srj].Sarjanimi(b, false));
			row.status = std::string(1, k.ostiet[os].keskhyl);
			row.shootings = f.current;
			row.skied = vLapCount(k, os);
			order.push_back(std::make_pair((long long)row.bib * 1000 + os, all.size()));
			all.push_back(row);
		}
	}
	std::sort(order.begin(), order.end());
	rows.clear();
	rows.reserve(all.size());
	for (size_t i = 0; i < order.size(); i++)
		rows.push_back(all[order[i].second]);
	return HandlerResult();
}

EntryOutcome VData::enter(const EntryRequest &r)
{
	EntryOutcome o;
	if (r.op != ENTRY_DNS && r.op != ENTRY_BADGE && r.op != ENTRY_PENALTIES && r.op != ENTRY_RUNNER &&
		r.op != ENTRY_PENALTY_LAPS) {
		o.check = EntryCheck::fail(501, "not_implemented", "This operation is not implemented yet.");
		return o;
	}
	kilptietue k, work;
	wchar_t b[OSNIMIL + 8];
	int size = kilpparam.kilprecsize;
	std::string buf(size > 0 ? (size_t)size : 1, '\0');

	rest::CsGuard lk30(&tall_CriticalSection);
	int d = 0, srj = -1;
	if (r.bib >= minkilpno && r.bib <= maxkilpno)
		d = getpos(r.bib);
	if (d > 0 && d < (int)datf2.numrec && size > 0) {
		rest::CsGuard lk31(&kilpdat_CriticalSection);
		GETREC(&k, d);
		memcpy(&buf[0], kilparr + (size_t)d * (size_t)size, (size_t)size);
		lk31.release();
		srj = vSeurantaSarja(k);
	}
	if (srj < 0) {
		lk30.release();
		o.check = EntryCheck::fail(404, "team_not_found", "Unknown team.");
		return o;
	}
	int legs = Sarjat[srj].ntosuus;
	if (r.leg < 1 || r.leg > legs || r.leg > MAXOSUUSLUKU) {
		lk30.release();
		o.check = EntryCheck::fail(404, "leg_not_found", "Unknown leg.");
		return o;
	}
	int yos = r.leg - 1;
	if (Sarjat[srj].nosuus[yos] > 1) {
		lk30.release();
		o.check = EntryCheck::fail(422, "parallel_leg",
			"The leg has several runners; enter it in the program.");
		return o;
	}
	int os = Sarjat[srj].aosuus[yos] + 1;
	if (os < 0 || os >= Sarjat[srj].osuusluku || os >= MAXOSUUSLUKU) {
		lk30.release();
		o.check = EntryCheck::fail(404, "leg_not_found", "Unknown leg.");
		return o;
	}
	o.found = true;
	o.etag = recordEtag(buf);
	k.Nimi(b, OSNIMIL + 1, os);
	o.name = utf8FromWide(b);
	if (r.op == ENTRY_BADGE) {
		o.status = std::string(1, k.ostiet[os].keskhyl);
		vEnterBadge(r, k, d, os, buf, work, o);
		lk30.release();
		return o;
	}
	if (r.op == ENTRY_PENALTIES) {
		o.status = std::string(1, k.ostiet[os].keskhyl);
		vEnterPenalties(r, k, d, os, buf, o);
		lk30.release();
		return o;
	}
	if (r.op == ENTRY_PENALTY_LAPS) {
		o.status = std::string(1, k.ostiet[os].keskhyl);
		vEnterLaps(r, k, d, os, buf, o);
		lk30.release();
		return o;
	}
	if (r.op == ENTRY_RUNNER) {
		o.status = std::string(1, k.ostiet[os].keskhyl);
		vEnterRunner(r, k, d, os, buf, o);
		if (o.changed) {
			k.Nimi(b, OSNIMIL + 1, os);
			o.name = utf8FromWide(b);
		}
		lk30.release();
		return o;
	}
	DnsFacts f = vDnsFacts(k, d, os, yos);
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
	k.SetTark(os, dd.newStatus);
	k.Tallenna(d, 0, -1, 0, 0);
	rest::CsGuard lk32(&kilpdat_CriticalSection);
	GETREC(&k, d);
	memcpy(&buf[0], kilparr + (size_t)d * (size_t)size, (size_t)size);
	lk32.release();
	lk30.release();
	o.status = std::string(1, k.ostiet[os].keskhyl);
	o.newValue = o.status;
	o.etag = recordEtag(buf);
	o.changed = o.newValue != o.oldValue;
	if (o.newValue[0] != dd.newStatus) {
		o.check = EntryCheck::fail(500, "not_saved", "The program did not store the change.");
		o.message = o.check.message;
	}
	return o;
}

// Class names, date and decimals of the events (passings, WebSocket).
void VData::eventContext(PassingsContext &c)
{
	wchar_t b[LPSARJA + 41];
	rest::CsGuard lk11(&tall_CriticalSection);
	c.classNames.clear();
	for (int srj = 0; srj < sarjaluku; srj++)
		c.classNames.push_back(utf8FromWide(Sarjat[srj].Sarjanimi(b, false)));
	competitionDate(c.year, c.month, c.day);
	int laika = (int)kilpparam.laika;
	c.timeDecimals = laika > 9 ? (laika - 9 > 3 ? 3 : laika - 9) : 0;
	lk11.release();
	c.relay = true;
}

// Read model and event statistics for GET /api/v1/status/api (V-VM-10).
void VData::writeApiStats(JsonWriter &out)
{
	ChangeTracker *ch = vChanges;
	if (vStore) {
		StoreStats st = vStore->stats();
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
			.field("full_loads", vLoader ? vLoader->fullScans() : 0LL)
			.endObject();
	}
	EventLog *log = vEventLog;
	if (log)
		out.key("events").beginObject()
			.field("last_seq", log->lastSeq())
			.field("capacity", (long long)log->capacity())
			.endObject();
	if (vRoster) {
		RosterStats rs;
		{
			SpinGuard g(vRosterLock);
			rs = vRosterStats;
		}
		writeRosterStats(out, rs);
	}
}

// Takes the read model of the class and leg for the standings (V-VM-4).
// The class path without a leg is the last leg (the team result).
PrepareResult VData::prepare(RouteId id, const RouteMatch &m, const HttpRequest &req, RoleSet roles)
{
	(void)req;
	(void)roles;
	PrepareResult p;
	model = SnapshotRef();
	modelRow = -1;
	if (id == R_V1_TEAM_LEG) {
		int d, srj, legs;
		findTeam(m.param("bib"), d, srj, legs);
		if (d == 0) {
			p.result = HandlerResult::fail(404, "team_not_found", "Unknown team.");
			return p;
		}
		int leg = parseLeg(m.param("leg"));
		if (leg < 1 || leg > legs) {
			p.result = HandlerResult::fail(404, "leg_not_found", "Unknown leg.");
			return p;
		}
		if (vStore && vSource)
			model = vStore->get(srj, leg - 1, *vSource);
		if (!model.empty())
			modelRow = findRow(*model.as<ClassModel>(), d);
		if (modelRow < 0) {
			model = SnapshotRef();
			p.result = HandlerResult::fail(503, "not_ready", "The team is not in the read model yet.");
			return p;
		}
		p.dataVersion = model.get()->version();
		p.cacheable = true;
		p.clockDependent = true;   // running time (V-VM-8)
		return p;
	}
	if (id != R_V1_CLASS_STANDINGS && id != R_V1_CLASS_LEG_STANDINGS)
		return p;
	wchar_t b[LPSARJA + 41];
	std::vector<std::string> names;
	std::vector<int> legs;
	rest::CsGuard lk12(&tall_CriticalSection);
	for (int srj = 0; srj < sarjaluku; srj++) {
		names.push_back(utf8FromWide(Sarjat[srj].Sarjanimi(b, false)));
		legs.push_back(Sarjat[srj].ntosuus);
	}
	lk12.release();
	const std::string *key = m.param("class");
	int i = key ? findClass(names, *key) : -1;
	if (i < 0) {
		p.result = HandlerResult::fail(404, "class_not_found", "Unknown class.");
		return p;
	}
	int leg = legs[i];
	if (id == R_V1_CLASS_LEG_STANDINGS)
		leg = parseLeg(m.param("leg"));
	if (leg < 1 || leg > legs[i] || leg > MAXOSUUSLUKU) {
		p.result = HandlerResult::fail(404, "leg_not_found", "Unknown leg.");
		return p;
	}
	if (vStore && vSource)
		model = vStore->get(i, leg - 1, *vSource);
	if (model.empty()) {
		p.result = HandlerResult::fail(503, "not_ready", "The class could not be read now.");
		return p;
	}
	p.dataVersion = model.get()->version();
	p.cacheable = true;
	p.clockDependent = true;   // result_age_s (V-VM-8)
	return p;
}

HandlerResult VData::handle(RouteId id, const RouteMatch &m, const HttpRequest &req, RoleSet roles,
	JsonWriter &out)
{
	int limit = 9;
	if (id == R_V1_CLASS_SPLITS || id == R_V1_CLASS_LEG_SPLITS || id == R_V1_CONTROLS) {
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
		EventLog *log = vEventLog;
		if (id == R_V1_SAFETY_HISTORY && log) {
			EventQuery q;
			q.limit = 0;
			q.newestFirst = false;
			q.typeMask = 1u << EVENT_STATUS;
			statusEvents = log->query(q);
			sc.statusEvents = &statusEvents.events;
		}
		SnapshotRef r = vRoster ? vRoster->acquire() : SnapshotRef();
		const RosterModel *rm = r.empty() ? 0 : r.as<RosterModel>();
		if (rm) {
			// V-TUR-9 (decision 143): from the model's own freshness; the
			// link to the main computer comes later (V-VKA-3).
			bool failed;
			{
				SpinGuard g(vRosterLock);
				failed = vRosterStats.lastFailed;
			}
			ChangeTracker *ch = vChanges;
			sc.stale = safetyStale(*rm, ch ? (long long)ch->version() : rm->version, failed, sc.nowMs,
				cfg.staleS);
		}
		return handleSafety(id, req, rm, sc, out);
	}

	if (id == R_V1_CLASS_STANDINGS || id == R_V1_CLASS_LEG_STANDINGS) {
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
		c.relay = true;
		c.minSamples = restApiEstimateMinSamples();
		std::string code;
		int st = writeStandings(out, *model.as<ClassModel>(), q, c, code, msg);
		if (st != 200)
			return HandlerResult::fail(st, code.c_str(), msg);
		return HandlerResult();
	}

	if (id == R_V1_TEAM_LEG) {
		if (!visibilityLimit(roles, restApiCommentatorMinLevel(), req.param("min_level"), limit))
			return HandlerResult::fail(400, "invalid_parameter", "min_level must be 0..10.");
		if (model.empty() || modelRow < 0)
			return HandlerResult::fail(503, "not_ready", "The team could not be read now.");
		CompetitorContext c;
		c.nowMs = restNowMs();
		c.utcOffsetMin = utcOff;
		c.visibilityLimit = limit;
		c.relay = true;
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

	if (id == R_V1_TEAM) {
		int d, srj, legs;
		findTeam(m.param("bib"), d, srj, legs);
		if (d == 0)
			return HandlerResult::fail(404, "team_not_found", "Unknown team.");
		CompetitorContext c;
		c.nowMs = restNowMs();
		c.utcOffsetMin = utcOff;
		c.relay = true;
		c.showIds = (roles & ROLE_COMMENTATOR) != 0;
		bool head = false;
		for (int leg = 0; leg < legs && vStore && vSource; leg++) {
			SnapshotRef r = vStore->get(srj, leg, *vSource);
			if (r.empty())
				return HandlerResult::fail(503, "not_ready", "The team could not be read now.");
			const ClassModel &cm = *r.as<ClassModel>();
			int row = findRow(cm, d);
			if (row < 0)
				return HandlerResult::fail(503, "not_ready", "The team is not in the read model yet.");
			const ModelRow &mr = cm.rows[row];
			if (!head) {
				out.key("class").beginObject().field("id", srj + 1).field("name", cm.className)
					.endObject();
				out.field("bib", mr.bib);
				out.key("team").beginObject();
				if (mr.teamName.empty())
					out.fieldNull("name");
				else
					out.field("name", mr.teamName);
				out.field("number", mr.teamNo).endObject();
				if (mr.club.empty())
					out.fieldNull("club");
				else
					out.field("club", mr.club);
				if (mr.country.empty())
					out.fieldNull("country");
				else
					out.field("country", mr.country);
				out.key("legs").beginArray();
				head = true;
			}
			out.beginObject();
			writeTeamLeg(out, cm, row, c);
			out.endObject();
		}
		if (!head)
			return HandlerResult::fail(503, "not_ready", "The team could not be read now.");
		out.endArray();
		return HandlerResult();
	}

	if (id == R_V1_COMPETITORS) {
		CompetitorSearch q;
		std::string msg;
		if (!parseCompetitorSearch(req, q, msg))
			return HandlerResult::fail(400, "invalid_parameter", msg);
		std::vector<int> legCount;
		rest::CsGuard lk13(&tall_CriticalSection);
		for (int srj = 0; srj < sarjaluku; srj++)
			legCount.push_back(Sarjat[srj].ntosuus > MAXOSUUSLUKU ? MAXOSUUSLUKU : Sarjat[srj].ntosuus);
		lk13.release();
		CompetitorContext c;
		c.nowMs = restNowMs();
		c.utcOffsetMin = utcOff;
		c.relay = true;
		c.showIds = true;   // commentator route
		const int MAX_HITS = 100;
		int count = 0;
		bool more = false;
		out.key("competitors").beginArray();
		for (int srj = 0; srj < (int)legCount.size() && !more && vStore && vSource; srj++) {
			for (int leg = 0; leg < legCount[srj] && !more; leg++) {
				SnapshotRef r = vStore->get(srj, leg, *vSource);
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
		}
		out.endArray();
		out.field("count", count);
		out.field("more", more);
		return HandlerResult();
	}

	if (id == R_V1_CONTROL_EXPECTED || id == R_V1_CONTROL_BEST) {
		// Approaching runners and the best at a control, every leg of the
		// classes (V-PST-7, V-PST-8).
		if (!visibilityLimit(roles, restApiCommentatorMinLevel(), req.param("min_level"), limit))
			return HandlerResult::fail(400, "invalid_parameter", "min_level must be 0..10.");
		wchar_t nb[LPSARJA + 41];
		std::vector<std::string> names;
		std::vector<int> legCount;
		rest::CsGuard lk16(&tall_CriticalSection);
		for (int srj = 0; srj < sarjaluku; srj++) {
			names.push_back(utf8FromWide(Sarjat[srj].Sarjanimi(nb, false)));
			legCount.push_back(Sarjat[srj].ntosuus > MAXOSUUSLUKU ? MAXOSUUSLUKU : Sarjat[srj].ntosuus);
		}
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
		for (int srj = 0; srj < (int)names.size() && vStore && vSource; srj++) {
			if (!q.classIdx.empty() &&
				std::find(q.classIdx.begin(), q.classIdx.end(), srj) == q.classIdx.end())
				continue;
			for (int leg = 0; leg < legCount[srj]; leg++) {
				SnapshotRef r = vStore->get(srj, leg, *vSource);
				if (r.empty())
					return HandlerResult::fail(503, "not_ready", "The classes could not be read now.");
				refs.push_back(r);
				models.push_back(r.as<ClassModel>());
			}
		}
		if (!controlUsed(models, q, limit))
			return HandlerResult::fail(404, "control_not_found", "No visible split point has this code.");
		CisContext c;
		c.nowMs = restNowMs();
		c.utcOffsetMin = utcOff;
		c.visibilityLimit = limit;
		c.relay = true;
		c.minSamples = restApiEstimateMinSamples();
		if (id == R_V1_CONTROL_EXPECTED)
			writeControlExpected(out, models, q, c);
		else
			writeControlBest(out, models, q, c);
		return HandlerResult();
	}

	if (id == R_V1_COMPETITORS_COMPARE) {
		// Split comparison of the runners of two teams on one leg (V-KLP-7).
		if (!visibilityLimit(roles, restApiCommentatorMinLevel(), req.param("min_level"), limit))
			return HandlerResult::fail(400, "invalid_parameter", "min_level must be 0..10.");
		int bib[2], leg;
		std::string msg;
		if (!parseCompareQuery(req, true, bib[0], bib[1], leg, msg))
			return HandlerResult::fail(400, "invalid_parameter", msg);
		SnapshotRef r[2];
		int row[2] = { -1, -1 };
		for (int i = 0; i < 2; i++) {
			char nb[16];
			sprintf(nb, "%d", bib[i]);
			std::string s(nb);
			int d, srj, legs;
			findTeam(&s, d, srj, legs);
			if (d == 0)
				return HandlerResult::fail(404, "team_not_found", "Unknown team.");
			if (leg > legs || leg > MAXOSUUSLUKU)
				return HandlerResult::fail(404, "leg_not_found", "Unknown leg.");
			if (vStore && vSource)
				r[i] = vStore->get(srj, leg - 1, *vSource);
			if (!r[i].empty())
				row[i] = findRow(*r[i].as<ClassModel>(), d);
		}
		if (row[0] < 0 || row[1] < 0)
			return HandlerResult::fail(503, "not_ready", "The teams are not in the read model yet.");
		CisContext c;
		c.nowMs = restNowMs();
		c.utcOffsetMin = utcOff;
		c.visibilityLimit = limit;
		c.relay = true;
		writeCompare(out, *r[0].as<ClassModel>(), row[0], *r[1].as<ClassModel>(), row[1], c);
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
		EventLog *log = vEventLog;
		if (!log)
			return HandlerResult::fail(503, "not_ready", "The event log is not running.");
		writePassings(out, *code, log->query(q), c);
		return HandlerResult();
	}

	if (id == R_V1_COMPETITION) {
		CompetitionInfo c;
		c.relay = true;
		rest::CsGuard lk14(&tall_CriticalSection);
		c.name = utf8FromWide(kilpailu);
		int y, mo, d;
		if (competitionDate(y, mo, d)) {
			char b[16];
			sprintf(b, "%04d-%02d-%02d", y, mo, d);
			c.date = b;
		}
		c.sport = sportName(kilpparam.kilplaji);
		lk14.release();
		writeCompetition(out, c, RestService::isoTime(restNowMs(), utcOff));
		return HandlerResult();
	}

	if (id == R_V1_CLASSES || id == R_V1_CLASS_SPLITS || id == R_V1_CLASS_LEG_SPLITS
		|| id == R_V1_CONTROLS) {
		std::vector<ClassSnap> cls;
		std::vector<ClassCombination> combos;
		rest::CsGuard lk15(&tall_CriticalSection);
		copyClasses(cls, combos);
		lk15.release();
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
			leg = parseLeg(m.param("leg"));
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
		rest::CsGuard lk16(&tall_CriticalSection);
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
		lk16.release();
		writeStatus(out, cards, totals, rows);
		return HandlerResult();
	}

	// R_V1_STATUS_CONNECTIONS is answered by the service (links()).
	return HandlerResult::fail(503, "not_available", "Not implemented in this version.");
}


// ------------------------------------------------------------ result lists
//
// Phase 4 (requirements 5.11): HTML result lists from the program's print
// pipeline (Juk/VRestDoc.cpp), built by the document worker (RestApp).

long long fileMtime(const std::string &path)
{
	WIN32_FILE_ATTRIBUTE_DATA a;
	if (!GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &a))
		return -1;
	return ((long long)a.ftLastWriteTime.dwHighDateTime << 32) | (long long)a.ftLastWriteTime.dwLowDateTime;
}

// Format version (V-TVM-3): page head and foot files; the format settings
// are hashed (vHtmlFormatHash).
FormatVersion vFormatFiles(fileMtime, 30000);

// Version of a document's inputs (V-TVM-2): the class counters (all legs),
// the format.
std::string vDocVersion(const std::vector<int> &classes)
{
	ChangeTracker *ch = vChanges;
	std::vector<std::pair<int, long long> > v;
	for (size_t i = 0; i < classes.size(); i++)
		v.push_back(std::make_pair(classes[i], ch ? (long long)ch->classVersion(classes[i]) : 0LL));
	long long fmt = (vFormatFiles.current(restNowMs()) << 32) ^ (long long)vHtmlFormatHash() ^
		((long long)vPrintFormatHash() << 16);
	return docVersion(v, fmt, 0);
}

struct DocLockCtx {
	std::vector<int> classes;
	std::string before;
	std::string after;
	std::string title;       // competition name and extra text, read under the lock (JSON)
	std::string text;
};

void docOnLock(void *ctx, bool after)
{
	DocLockCtx *c = (DocLockCtx *)ctx;
	(after ? c->after : c->before) = vDocVersion(c->classes);
	if (!after) {
		c->title = utf8FromWide(kilpailu);
		c->text = utf8FromWide(tulostus_lisateksti_tul);
	}
}

volatile long vDocSeq = 0;

class VDocBuilder : public DocBuilder {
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
		// JSON: see Hk/HkRest.cpp (V-TLS-51).
		bool json = s.format == DOC_JSON;
		DocJsonSink sink(vDocFields());
		VDocParams p;
		p.classes = s.classes;
		p.leg = s.leg;
		p.piste = s.point;
		p.fromRank = s.fromRank;
		p.toRank = s.toRank;
		p.fragment = json || s.fragment;
		p.restricted = s.restricted;
		p.language = s.language;
		// Selection letters of the relay print dialog ("ILHPYKAE-GDSRZM").
		static const wchar_t SEL[] = { L'L', L'H', L'K', L'Y', L'E', L'A', L'T' };
		p.rajaus = (s.select >= 0 && s.select <= SEL_UNCHECKED) ? SEL[s.select] : L'L';
		p.unchecked = s.select == SEL_UNCHECKED;
		for (size_t i = 0; i < s.clubs.size(); i++)
			p.clubs.push_back(wideFromUtf8(s.clubs[i]));
		p.districts = s.districts;
		p.startTimes = s.startTimes;
		p.legsAll = s.legsAll;
		if (json)
			p.sink = &sink;
		std::string file = tempFile();
		std::wstring wfile(file.begin(), file.end());
		DocLockCtx ctx;
		ctx.classes = s.classes;
		std::string html, err;
		VDocTimes t;
		if (!vTulosHtml(p, wfile.c_str(), html, t, docOnLock, &ctx, err)) {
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
			m.leg = s.leg >= 0 ? s.leg + 1 : 0;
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
		sprintf(name, "\\doc_%ld.tmp", atomicIncrement(&vDocSeq));
		return dir + name;
	}

	// PDF through the program's printer pipeline (V-TLS-30 - V-TLS-34,
	// V-TVM-8): captured under the locks, replayed on the PDF printer
	// without them. A printer that fails: 503 pdf_unavailable (V-TLS-32).
	DocBuildResult buildPdf(const ResultDocSpec &s)
	{
		VDocParams p;
		p.classes = s.classes;
		p.leg = s.leg;
		p.piste = s.point;
		p.fromRank = s.fromRank;
		p.toRank = s.toRank;
		p.restricted = s.restricted;
		p.language = s.language;
		static const wchar_t SEL[] = { L'L', L'H', L'K', L'Y', L'E', L'A', L'T' };
		p.rajaus = (s.select >= 0 && s.select <= SEL_UNCHECKED) ? SEL[s.select] : L'L';
		p.unchecked = s.select == SEL_UNCHECKED;
		for (size_t i = 0; i < s.clubs.size(); i++)
			p.clubs.push_back(wideFromUtf8(s.clubs[i]));
		p.districts = s.districts;
		p.startTimes = s.startTimes;
		p.pageBreak = s.pageBreak;
		std::string file = tempFile();
		std::wstring wfile(file.begin(), file.end());
		std::wstring printer = wideFromUtf8(restApiDocumentsConfig().pdfPrinter);
		DocLockCtx ctx;
		ctx.classes = s.classes;
		std::string pdf, err;
		VDocTimes t;
		bool unavailable = false;
		if (!vTulosPdf(p, printer.c_str(), wfile.c_str(), pdf, t, docOnLock, &ctx, err, unavailable)) {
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

	// IOF XML 3.0 of the whole competition, TeamResult (V-TLS-40 -
	// V-TLS-42); the status is Snapshot (V-TLS-41, decision 121).
	DocBuildResult buildIof(const ResultDocSpec &s)
	{
		VIofParams p;
		p.classes = s.classes;
		p.noSplits = s.noSplits;
		p.splits = s.splits;
		p.restricted = s.restricted;
		std::string file = tempFile();
		std::wstring wfile(file.begin(), file.end());
		DocLockCtx ctx;
		ctx.classes = s.classes;
		std::string xml, err;
		VDocTimes t;
		if (!vTulosIof(p, wfile.c_str(), xml, t, docOnLock, &ctx, err)) {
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

VDocBuilder vDocBuilder;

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

// Resolves a result list request (V-TLS-6, V-TLS-10, V-TLS-11). Relay
// lists: team results or the results of one leg, at the finish.
// A district given by number (1..piiriluku) or name (ASCII case ignored);
// 0 if unknown.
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
		std::string a = piirinimi[i] ? utf8FromWide(piirinimi[i]) : std::string();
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

HandlerResult VData::prepareDocument(RouteId id, const ResultDocQuery &q, RoleSet roles, ResultDocSpec &spec,
	std::string &version, std::vector<std::string> &classNames)
{
	bool full = (expandRoles(roles) & ROLE_COMMENTATOR) != 0;
	if (q.mobile)
		return HandlerResult::fail(400, "not_supported", "style=mobile is for the individual competition only.");
	if (!q.point.empty())
		return HandlerResult::fail(400, "not_supported", "point is not supported for relay lists yet.");
	int leg = 0;
	if (resultDocRouteLeg(id)) {
		leg = parseLeg(&q.leg);
		if (leg <= 0)
			return HandlerResult::fail(400, "invalid_parameter", "leg must be 1..99.");
	}
	spec = ResultDocSpec();
	spec.format = q.format;
	spec.leg = leg - 1;
	spec.fromRank = q.fromRank;
	spec.toRank = q.toRank;
	spec.fragment = q.fragment;
	spec.restricted = !full;
	// Filters (V-TLS-10, V-TLS-11; batch 3c).
	if (!q.sex.empty() || !q.ageClasses.empty())
		return HandlerResult::fail(400, "not_supported", "sex and age_class are for the individual competition.");
	if (q.splitsAll)
		return HandlerResult::fail(400, "not_supported", "splits=all is for the individual competition.");
	if (q.combined)
		return HandlerResult::fail(400, "not_supported", "combined is for multi-stage individual competitions.");
	if (q.stage > 1)
		return HandlerResult::fail(400, "stage_not_available", "A relay has one stage.");
	if (q.legsAll && q.format != DOC_HTML)
		return HandlerResult::fail(400, "not_supported", "legs=all is available as HTML only.");
	spec.select = q.select;
	spec.startTimes = q.startTimes;
	spec.legsAll = q.legsAll;
	spec.pageBreak = q.pageBreak;
	spec.clubs = q.clubs;
	classNames.clear();
	rest::CsGuard lk20(&tall_CriticalSection);
	if (q.format == DOC_IOF) {
		// The whole competition (V-TLS-40): every class with entries, without
		// combinations. A class whose results are hidden from the role is
		// left out; a class with a split point hidden from the role on any
		// leg has no SplitTime (V-TLS-6).
		int limit = 9;
		visibilityLimit(roles, restApiCommentatorMinLevel(), 0, limit);
		spec.splits = q.splits;
		for (int srj = 0; srj < sarjaluku; srj++) {
			sarjatietue &s = Sarjat[srj];
			if (!nilm[srj] || (s.piilotatulos && !full))
				continue;
			spec.classes.push_back(srj);
			bool hidden = false;
			for (int os = 0; q.splits && !hidden && os < s.ntosuus && os < MAXOSUUSLUKU; os++)
				for (int i = 0; i < s.valuku[os] && i < VAIKALUKU; i++)
					if (s.va_piilota[os][i] < limit) {
						hidden = true;
						break;
					}
			if (hidden)
				spec.noSplits.push_back(srj);
		}
		version = vDocVersion(spec.classes);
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
	wchar_t nb[LPSARJA + 41];
	for (int srj = 0; srj < sarjaluku; srj++)
		names.push_back(utf8FromWide(Sarjat[srj].Sarjanimi(nb, false)));
	for (size_t i = 0; i < q.classes.size(); i++) {
		int srj = findClass(names, q.classes[i]);
		if (srj < 0)
			return HandlerResult::fail(404, "class_not_found", "Unknown class: " + q.classes[i]);
		if (Sarjat[srj].piilotatulos && !full)
			return HandlerResult::fail(403, "results_hidden", "The results of this class are not public.");
		if (leg > Sarjat[srj].ntosuus)
			return HandlerResult::fail(404, "leg_not_found", "The class has no such leg.");
		spec.classes.push_back(srj);
		classNames.push_back(names[srj]);
	}
	spec.language = q.lang.empty() ? lsttulparam.language : (q.lang == "en" ? 1 : 0);
	version = vDocVersion(spec.classes);
	lk20.release();
	return HandlerResult();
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
	if (!restApiStart(vData, app, err, &vDocBuilder)) {
		restApiStop();
		delete vData;
		vData = 0;
		writeerror_w(const_cast<wchar_t *>(err.c_str()), 0, true);
		return;
	}
	vData->commentatorMinLevel = restApiCommentatorMinLevel();
	{
		// Result lists (V-TVM-3, V-TLS-31): see Hk/HkRest.cpp.
		DocumentsConfig dc = restApiDocumentsConfig();
		std::vector<std::string> files;
		files.push_back("HTMLALKY.TXT");
		files.push_back("HTMLLOPY.TXT");
		files.push_back("HTMLALKM.TXT");
		files.push_back("HTMLLOPM.TXT");
		vFormatFiles.setFiles(files);
		vFormatFiles.setInterval((long)dc.formatCheckIntervalS * 1000);
		cleanDocTemp();
	}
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
		vRoster = new SnapshotSlot;
		vRosterIntervalMs = cc.snapshotIntervalMs > 0 ? cc.snapshotIntervalMs : 1000;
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
	// If the loader or the server threads do not end in time (they may wait
	// for a lock of the program), the data provider stays in memory for them
	// (review of #113, finding 3).
	bool safe = true;
	if (vLoaderThread) {
		atomicExchange(&vLoaderStop, 1);
		if (WaitForSingleObject(vLoaderThread, 5000) != WAIT_OBJECT_0) {
			restApiLog("error loader did not stop");
			safe = false;
		}
		CloseHandle(vLoaderThread);
		vLoaderThread = 0;
	}
	if (!restApiStop())
		safe = false;
	if (safe)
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
