// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// See HkSeuranta.h.

#ifdef _BORLAND_
#include <vcl.h>
#endif
#include <string>
#include "HkDeclare.h"
#include "HkSeuranta.h"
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
	// Fixed buffers: the fields are short (LSNIMI, LSEURA, LWRKOODI).
	char b[256];
	rest::setEventTextW(b, sizeof(b), s);
	return b;
}

} // namespace

bool hkSeurantaMukana(kilptietue &kilp, int i_pv)
{
	if (ToimintaTila != 2)
		return true;
	return kilp.tark(i_pv) != L'P' || kilpparam.poissamukaan >= 4 ||
		(i_pv == k_pv && kilpparam.poissamukaan > 0 &&
		(Sarjat[kilp.Sarja()].pistekaava[k_pv].yhtpiston & 6) == 6);
}

int hkSeurantaSarja(kilptietue &kilp)
{
	if (kilp.kilpstatus)
		return -1;
	int srj = kilp.Sarja();
	return (srj >= 0 && srj < sarjaluku) ? srj : -1;
}

int hkSeurantaPisteet(int srj)
{
	if (srj < 0 || srj >= sarjaluku)
		return 1;
	int nva = Sarjat[srj].valuku[k_pv];
	if (nva < 0)
		nva = 0;
	if (nva > VALUKU)
		nva = VALUKU;
	return 1 + nva;
}

void hkSeurantaRivi(kilptietue &kilp, int d, ModelRow &row)
{
	wchar_t nb[LSNIMI + LENIMI + 4];

	row.record = d;
	row.bib = kilp.id();
	row.leg = 0;
	row.runner = -1;
	row.status = (char)kilp.tark();
	row.counted = hkSeurantaMukana(kilp, k_pv);
	kilp.nimi(nb, LSNIMI + LENIMI + 2, false);
	row.name = utf8(nb);
	row.firstName = utf8(kilp.etunimi);
	row.lastName = utf8(kilp.sukunimi);
	row.club = utf8(kilp.seura);
	row.clubShort = utf8(kilp.seuralyh);
	row.country = utf8(kilp.maa);
	row.textId = utf8(kilp.wrkoodi);
	row.nationalId = kilp.lisno[0];
	row.iofId = kilp.lisno[1];
	row.startClockMs = clockOfDay(kilp.p_aika(-1));

	int np = hkSeurantaPisteet(kilp.Sarja());
	row.points.assign(np, ModelPoint());
	// Ranked as in addjarjarr (Hk/HkIx.cpp): finish by
	// tulos_pv(k_pv, true, 2) when tulos_pv(k_pv, true, 1) is set; a split
	// by pyoristatls(tulos2(piste, 1), 2) for accepted competitors. The
	// rounds variant (alalaji D, ranked by points) is not reproduced.
	bool ranked = row.counted;
	for (int i = 0; i < np; i++) {
		ModelPoint &p = row.points[i];
		long t = kilp.p_aika(i);
		p.timeMs = t ? t : -1;
		p.clockMs = t ? clockOfDay(kilp.maali(i)) : -1;
		if (!ranked)
			continue;
		if (i == 0) {
			if (kilp.tulos_pv(k_pv, true, 1) != 0)
				p.rankKey = kilp.tulos_pv(k_pv, true, 2);
		} else if (kilp.hyv()) {
			long k = kilp.tulos2(i, 1);
			if (k != 0)
				p.rankKey = pyoristatls(k, 2);
		}
	}
}
