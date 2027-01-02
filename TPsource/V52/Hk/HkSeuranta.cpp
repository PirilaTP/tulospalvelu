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
	hkSeurantaLisat(kilp, row);
}

void hkSeurantaLisat(kilptietue &kilp, ModelRow &row)
{
	rest::RowExtra &x = row.extra;
	int srj = kilp.Sarja();
	kilppvtp &pv = kilp.pv[k_pv];

	// Subclass as the print code writes it (F_ALISRJ, Hk/HkTulostus.cpp).
	wchar_t as[16];
	as[0] = 0;
	if (kilp.sukup > L' ') {
		as[0] = kilp.sukup;
		as[1] = 0;
	}
	if (kilp.ikasarja == 1)
		wcscat(as, L"YL");
	else if (kilp.ikasarja == 2)
		wcscat(as, L"AV");
	else if (kilp.ikasarja > 0 && kilp.ikasarja < 100)
		swprintf(as + wcslen(as), L"%02d", (int)kilp.ikasarja);   // bcc32 form, as the print code
	x.subclass = utf8(as);
	x.heat = pv.era > 0 ? pv.era : 0;
	ratatp *rt = haerata(&kilp);
	x.course = rt ? utf8(rt->tunnus) : utf8(pv.rata);
	x.title = utf8(kilp.arvo);
	x.personalBestMs = pv.enn > 0 ? (long long)pv.enn : -1;
	x.targetMs = pv.tav > 0 ? (long long)pv.tav : -1;
	if (kilp.pisteet[0] || kilp.pisteet[1] || kilp.pisteet[2]) {
		for (int i = 0; i < 3; i++)
			x.ranking.push_back(kilp.pisteet[i]);
	}
	x.drawGroup = kilp.arvryhma > 0 ? kilp.arvryhma : 0;
	if (srj < 0 || srj >= sarjaluku)
		return;

	// Shooting penalties of biathlon type (asakkolaji 1): misses per
	// shooting, '-' = not recorded (as hkPenaltyFacts, Hk/HkRest.cpp).
	int ns = Sarjat[srj].lsak[k_pv];
	if (pvparam[k_pv].asakkolaji == 1 && ns > 0) {
		if (ns > LSAKKO)
			ns = LSAKKO;
		for (int i = 0; i < ns; i++) {
			wchar_t c = pv.asakot[i];
			x.shootings += c >= L'0' && c <= L'9' ? (char)c : '-';
		}
	}
	if (Sarjat[srj].pistetulos())
		x.points = pv.pvpisteet[0];
	// Multi-stage total (time based only; a points total is not a time).
	if (kilpparam.n_pv_akt > 1 && k_pv > Sarjat[srj].enspv && !Sarjat[srj].pisteytulos()) {
		long t = kilp.ytulos(k_pv);
		x.totalRanked = t > 0 && kilp.y_hyv(k_pv);
		x.totalMs = t > 0 ? (long long)t : -1;
	}
	// Pursuit: start behind the first start of the class.
	if (Sarjat[srj].luonne[k_pv] == 2) {
		long long first = clockOfDay(Sarjat[srj].enslahto[k_pv]);
		if (first >= 0 && row.startClockMs >= 0)
			x.pursuitBehindMs = rest::msOfDay(row.startClockMs - first);
	}
}

void hkTilanneSarja(int srj, rest::RosterClass &c)
{
	c.classIdx = srj;
	c.leg = 0;
	c.name = utf8(Sarjat[srj].sarjanimi);
	c.distance = utf8(Sarjat[srj].matka[k_pv]);
	c.splits = hkSeurantaPisteet(srj) - 1;
	c.timeLimitMs = Sarjat[srj].tul_raja[k_pv] > 0 ? (long long)Sarjat[srj].tul_raja[k_pv] * SEK : -1;
	c.classStartClockMs = clockOfDay(Sarjat[srj].enslahto[k_pv]);
	c.startArea = Sarjat[srj].lno[k_pv] > 0 ? Sarjat[srj].lno[k_pv] : 0;
	c.finishArea = Sarjat[srj].mno[k_pv] > 0 ? Sarjat[srj].mno[k_pv] : 0;
	c.hidden = Sarjat[srj].piilotatulos;
}

void hkTilanneRivi(kilptietue &kilp, int d, bool cardRead, rest::RosterRow &row)
{
	wchar_t nb[LSNIMI + LENIMI + 4];
	int srj = kilp.Sarja();

	row.record = d;
	row.bib = kilp.id();
	row.classIdx = srj;
	row.leg = 0;
	row.runner = -1;
	row.status = (char)kilp.tark();
	row.counted = hkSeurantaMukana(kilp, k_pv);
	kilp.nimi(nb, LSNIMI + LENIMI + 2, false);
	row.name = utf8(nb);
	row.club = utf8(kilp.seura);
	row.country = utf8(kilp.maa);

	ratatp *rt = haerata(&kilp);
	row.course = rt ? utf8(rt->tunnus) : std::string();
	wchar_t lp[32];
	lp[0] = 0;
	if (srj >= 0 && srj < sarjaluku && Sarjat[srj].lno[k_pv] > 0)
		swprintf(lp, 32, L"%d", Sarjat[srj].lno[k_pv]);
	if (rt && rt->lahto[0]) {
		if (lp[0])
			wcscat(lp, L" ");
		wcsncat(lp, rt->lahto, 6);
	}
	row.startPlace = utf8(lp);

	INT32 tl = kilp.TLahto(k_pv);
	row.startFromClass = false;
	if (tl == TMAALI0 && srj >= 0 && srj < sarjaluku) {
		tl = Sarjat[srj].enslahto[k_pv];
		row.startFromClass = true;
	}
	row.startClockMs = clockOfDay(tl);

	long f = kilp.p_aika(0);
	row.resultMs = f ? f : -1;
	row.finishClockMs = f ? clockOfDay(kilp.maali(0)) : -1;

	int nva = hkSeurantaPisteet(srj) - 1;
	row.splitsDone = 0;
	row.lastSplit = 0;
	row.lastCode = 0;
	row.lastClockMs = -1;
	for (int i = 1; i <= nva; i++) {
		if (!kilp.p_aika(i))
			continue;
		row.splitsDone++;
		row.lastSplit = i;
		row.lastCode = Sarjat[srj].va_koodi[k_pv][i - 1];
		row.lastClockMs = clockOfDay(kilp.maali(i));
	}
	row.card = (int)kilp.Badge(k_pv, 0);
	row.cardRead = cardRead;
}
