// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// See VSeuranta.h.

#ifdef _BORLAND_
#include <vcl.h>
#endif
#include <string>
#include "VDeclare.h"
#include "VSeuranta.h"
#include "RestChanges.h"

using rest::ModelPoint;
using rest::ModelRow;

namespace {

long long clockOfDay(long t)
{
	if (t == TMAALI0)
		return -1;
	return rest::msOfDay((long long)t + (long long)t0 * TUNTI);
}

std::string utf8(const wchar_t *s)
{
	char b[256];
	rest::setEventTextW(b, sizeof(b), s);
	return b;
}

} // namespace

int vSeurantaSarja(kilptietue &kilp)
{
	if (kilp.kilpstatus)
		return -1;
	return (kilp.sarja >= 0 && kilp.sarja < sarjaluku) ? kilp.sarja : -1;
}

int vSeurantaPisteet(int srj, int yos)
{
	if (srj < 0 || srj >= sarjaluku || yos < 0 || yos >= Sarjat[srj].ntosuus)
		return 0;
	int nva = Sarjat[srj].valuku[yos];
	if (nva < 0)
		nva = 0;
	if (nva > VAIKALUKU)
		nva = VAIKALUKU;
	return 1 + nva;
}

bool vSeurantaRivi(kilptietue &kilp, int d, int yos, ModelRow &row)
{
	int srj = kilp.sarja;
	int np = vSeurantaPisteet(srj, yos);
	if (np == 0)
		return false;
	int os = Sarjat[srj].aosuus[yos] + 1;   // first runner of the leg
	if (os < 0 || os >= Sarjat[srj].osuusluku || os >= MAXOSUUSLUKU)
		return false;

	wchar_t b[LSEURA + OSNIMIL + 8];
	row.record = d;
	row.bib = kilp.kilpno;
	row.leg = yos + 1;
	row.runner = os;
	row.status = kilp.tTark(yos);
	row.counted = true;
	kilp.Nimi(b, OSNIMIL + 1, os);
	row.name = utf8(b);
	kilp.EtuNimi(b, OSNIMIL + 1, os);
	row.firstName = utf8(b);
	kilp.SukuNimi(b, OSNIMIL + 1, os);
	row.lastName = utf8(b);
	kilp.Joukkue(b, LSEURA + 5);
	row.teamName = utf8(b);
	row.teamNo = kilp.joukkue;
	kilp.Seura(b, LSEURA);
	row.club = utf8(b);
	wchar_t m[8];
	m[0] = 0;
	kilp.Maa(m);
	m[3] = 0;
	row.country = utf8(m);
	row.textId.clear();
	row.iofId = 0;   // relay runners have no IOF id (V-KLP-8)
	row.nationalId = kilp.ostiet[os].lisno;
	row.startClockMs = clockOfDay(kilp.Lahto(os));

	row.points.assign(np, ModelPoint());
	for (int va = 0; va < np; va++) {
		ModelPoint &p = row.points[va];
		long t = kilp.Tulos(os, va);
		p.timeMs = t ? t : -1;
		p.clockMs = clockOfDay(kilp.Maali(os, va));
		// The condition of addjarjarr (Juk/VIx.cpp) for a ranked entry.
		__int64 tl = jtulos(&kilp, yos, va);
		if (tl && (tl < kilpparam.jtulosaskel ||
			(kilpparam.rogaining && tl < 72LL * TUNTI * 30001LL)))
			p.rankKey = (long long)tl;
	}

	// Phase 6 row fields (V-SRJ-9, V-SRJ-10, V-SRJ-11). The relay has no
	// subclass, heat, personal best, target or draw group; vip is set by
	// the caller (vipLaji).
	rest::RowExtra &x = row.extra;
	wchar_t w[HAJONTA + LARVO + 24];
	x.course = utf8(ansitowcs(w, kilp.ostiet[os].hajonta, HAJONTA + 1));
	x.title = utf8(ansitowcs(w, kilp.ostiet[os].arvo, LARVO + 1));
	long lt = kilp.osTulos(os, 0);   // 0 unless accepted
	x.legTimeMs = lt > 0 ? (long long)lt : -1;
	x.legRanked = lt > 0;
	int ns = Sarjat[srj].paikat[os];   // shootings (as vPenaltyFacts, Juk/VRest.cpp)
	if (ns > LSAKOT)
		ns = LSAKOT;
	for (int i = 0; i < ns; i++) {
		char c = kilp.ostiet[os].ampsakot[i];
		x.shootings += c >= '0' && c <= '9' ? c : '-';
	}
	return true;
}

void vTilanneSarja(int srj, int yos, rest::RosterClass &c)
{
	wchar_t b[LPSARJA + 41];
	c.classIdx = srj;
	c.leg = yos + 1;
	c.name = utf8(Sarjat[srj].Sarjanimi(b, false));
	c.distance.clear();
	c.splits = vSeurantaPisteet(srj, yos) - 1;
	if (c.splits < 0)
		c.splits = 0;
	c.timeLimitMs = -1;   // the relay has no class time limit
	c.classStartClockMs = clockOfDay(Sarjat[srj].lahto);
	c.startArea = Sarjat[srj].lno > 0 ? Sarjat[srj].lno : 0;
	c.finishArea = Sarjat[srj].mno > 0 ? Sarjat[srj].mno : 0;
	c.hidden = false;
}

bool vTilanneRivi(kilptietue &kilp, int d, int os, bool cardRead, rest::RosterRow &row)
{
	int srj = kilp.sarja;
	if (srj < 0 || srj >= sarjaluku || os < 0 || os >= Sarjat[srj].osuusluku || os >= MAXOSUUSLUKU)
		return false;
	int yos = Sarjat[srj].yosuus[os];
	int np = vSeurantaPisteet(srj, yos);
	if (np == 0)
		return false;

	wchar_t b[LSEURA + OSNIMIL + 8];
	row.record = d;
	row.bib = kilp.kilpno;
	row.classIdx = srj;
	row.leg = yos + 1;
	row.runner = os;
	row.status = (char)kilp.Tark(os, 0);
	row.counted = true;
	kilp.Nimi(b, OSNIMIL + 1, os);
	row.name = utf8(b);
	kilp.Joukkue(b, LSEURA + 5);
	row.club = utf8(b);
	wchar_t m[8];
	m[0] = 0;
	kilp.Maa(m);
	m[3] = 0;
	row.country = utf8(m);

	ratatp *rt = haerata(&kilp, os);
	row.course = rt ? utf8(rt->tunnus) : std::string();
	wchar_t lp[32];
	lp[0] = 0;
	if (Sarjat[srj].lno > 0)
		swprintf(lp, 32, L"%d", Sarjat[srj].lno);
	if (rt && rt->lahto[0]) {
		if (lp[0])
			wcscat(lp, L" ");
		wcsncat(lp, rt->lahto, 6);
	}
	row.startPlace = utf8(lp);

	row.startClockMs = clockOfDay(kilp.Lahto(os));
	row.startFromClass = false;
	row.legStartClockMs = Sarjat[srj].ylahto[os] != TMAALI0 ? clockOfDay(Sarjat[srj].ylahto[os]) : -1;
	row.prevLegStatus = yos > 0 ? (char)kilp.tTark(yos - 1) : 0;

	long fin = kilp.Maali(os, 0);
	row.finishClockMs = clockOfDay(fin);
	long t = fin != TMAALI0 ? kilp.osTulos(os, 0, false) : 0;
	row.resultMs = t > 0 ? t : -1;

	row.splitsDone = 0;
	row.lastSplit = 0;
	row.lastCode = 0;
	row.lastClockMs = -1;
	for (int va = 1; va < np; va++) {
		long ma = kilp.Maali(os, va);
		if (ma == TMAALI0 || ma == 0)
			continue;
		row.splitsDone++;
		row.lastSplit = va;
		row.lastCode = Sarjat[srj].va_koodi[yos][va - 1];
		row.lastClockMs = clockOfDay(ma);
	}
	row.card = (int)kilp.ostiet[os].badge[0];
	row.cardRead = cardRead;
	return true;
}
