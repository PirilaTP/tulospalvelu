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
	return true;
}
