// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// V-TST-3 (HK): the ranks of the REST read model (Hk/HkSeuranta.cpp +
// computeStandings in Tp/RestReadModel.cpp) are the same as the program's
// own ranks for the same records. The program orders the records with the
// production teejarj (addjarjarr, Hk/HkIx.cpp) and ranks them with
// merk_sijat (Hk/HkTls.cpp); the test compares kilptietue::p_sija at the
// finish and at both splits with the model, including a tie with
// different start times, a difference below the rounding, a disqualified
// competitor with a time, a dnf and one still on the course.

#include "../doctest.h"
#include "../fixtures/TpCore.h"
#include "HkDeclare.h"
#include "../fixtures/HkFixture.h"
#include "HkSeuranta.h"
#include "RestReadModel.h"

namespace {

struct Spec {
	int bib;
	const wchar_t *name;
	wchar_t tark;
	long start;     // clock time of the start
	long split1;    // elapsed times, 0 = none
	long split2;
	long finish;
};

const long S = SEK;
const long H = TUNTI;

// Bibs 1..9 of class H21 (the class of data/hk/run1_kilpsrj.xml).
const Spec SPECS[] = {
	{ 1, L"Aalto",  L'-', 10 * H,           600 * S, 1300 * S, 2400 * S },
	{ 2, L"Berg",   L'T', 10 * H + 60 * S,  590 * S, 1310 * S, 2300 * S },
	{ 3, L"Cede",   L'-', 10 * H + 120 * S, 600 * S, 1300 * S, 2400 * S },  // tie with 1, later start
	{ 4, L"Dahl",   L'-', 10 * H + 180 * S, 650 * S, 0,        0 },         // on the course
	{ 5, L"Eklo",   L'H', 10 * H + 240 * S, 580 * S, 1200 * S, 2200 * S },  // dsq with times
	{ 6, L"Fors",   L'K', 10 * H + 300 * S, 700 * S, 0,        0 },         // dnf
	{ 7, L"Gran",   L'-', 10 * H + 360 * S, 610 * S, 1290 * S, 2400 * S + S / 5 },  // 0.2 s
	{ 8, L"Hiet",   L'-', 10 * H + 420 * S, 0,       0,        0 },         // not started
	{ 9, L"Ilve",   L'-', 10 * H + 480 * S, 595 * S, 1305 * S, 2350 * S },
};
const int NSPECS = (int)(sizeof(SPECS) / sizeof(SPECS[0]));

} // namespace

TEST_CASE("V-TST-3 HK read model ranks equal the program's ranks")
{
	REQUIRE(tp::sandboxOk());
	tph::initBase();
	REQUIRE(tp::fileSize("KilpSrj.xml") > 0);
	wcscpy(sarjaxmlfname, L"KilpSrj.xml");
	REQUIRE(luesarjat() == 0);
	REQUIRE(sarjaluku == 1);
	REQUIRE(kilpparam.valuku == 2);
	luekentat(0);
	Sarjat[0].valuku[0] = 2;
	Sarjat[0].va_koodi[0][0] = 31;
	Sarjat[0].va_koodi[0][1] = 32;
	// Rounding as the program's defaults (Hk/HkInit.cpp: pyor[0] = 1,
	// others one second); the fixture leaves them 0.
	pvparam[0].pyor[0] = 1;
	for (int i = 1; i < 6; i++)
		pvparam[0].pyor[i] = SEK;
	k_pv = 0;
	emitfl = 0;
	maxyhteys = 0;
	loki = 0;
	minkilpno = 1;
	maxkilpno = 200;
	REQUIRE(ToimintaTila == 2);
	tph::makeEmptyKilpDat();

	for (int i = 0; i < NSPECS; i++) {
		const Spec &sp = SPECS[i];
		kilptietue x;
		x.nollaa();
		x.setIdAll(sp.bib);
		wcscpy(x.sukunimi, sp.name);
		wcscpy(x.etunimi, L"Testi");
		x.setSarjaAll(0);
		x.pv[0].tlahto = sp.start;
		x.pv[0].va[0].vatulos = sp.start;
		x.pv[0].va[1].vatulos = sp.finish;   // va[piste + 1], finish = piste 0
		x.pv[0].va[2].vatulos = sp.split1;
		x.pv[0].va[3].vatulos = sp.split2;
		x.set_tark(sp.tark, 0);
		char buf[KILPBUFSIZE];
		x.pack(buf);
		DATAREF d = 0;
		addrec(&datf2, &d, buf);
		REQUIRE(d == (DATAREF)(i + 1));
	}
	REQUIRE(teejarj(false) == 0);
	REQUIRE(nrec == NSPECS + 1);

	// The program's ranks: haesija for every point, as tallenna does after a
	// save (Hk/HkDat.cpp), read with p_sija. merk_sijat alone is not enough:
	// it stores a split rank only when the competitor also has a time at
	// the next point (its condition tulos2(piste + 1)), so a competitor
	// still on the course keeps rank 0 at the last split; that is logged.
	int prog[NSPECS + 1][3];
	for (int d = 1; d <= NSPECS; d++) {
		kilptietue k;
		k.GETREC(d);
		k.merk_sijat();
		int merk[3];
		for (int p = 0; p < 3; p++)
			merk[p] = k.p_sija(p);
		int keskeyta = 0;
		for (int p = 0; p < 3; p++) {
			haesija(&k, p, 0, &keskeyta);
			prog[d][p] = k.p_sija(p);
			if (merk[p] != prog[d][p])
				tp::info(tp::fmt("bib %d point %d: merk_sijat %d, haesija %d", k.id(), p, merk[p],
					prog[d][p]));
		}
	}

	// The read model from the same records.
	rest::ClassModel m;
	m.pointCount = hkSeurantaPisteet(0);
	REQUIRE(m.pointCount == 3);
	for (int d = 1; d <= NSPECS; d++) {
		REQUIRE(hkSeurantaSarja(kilparr[d]) == 0);
		m.rows.push_back(rest::ModelRow());
		hkSeurantaRivi(kilparr[d], d, m.rows.back());
	}
	rest::computeStandings(m);
	// Name parts (V-API-9).
	CHECK(m.rows[0].lastName == "Aalto");
	CHECK(m.rows[0].firstName == "Testi");

	int compared = 0;
	for (int d = 1; d <= NSPECS; d++) {
		const rest::ModelRow &r = m.rows[d - 1];
		for (int p = 0; p < 3; p++) {
			tp::info(tp::fmt("bib %d point %d: program %d model %d", r.bib, p, prog[d][p], r.rank[p]));
			CHECK(r.rank[p] == prog[d][p]);
			if (prog[d][p] > 0)
				compared++;
		}
	}
	// The ties really happened (otherwise the test would prove little).
	CHECK(prog[1][0] == prog[3][0]);
	tp::info(tp::fmt("0.2 s apart: bib 1 rank %d, bib 7 rank %d", prog[1][0], prog[7][0]));
	CHECK(compared >= 15);
}
