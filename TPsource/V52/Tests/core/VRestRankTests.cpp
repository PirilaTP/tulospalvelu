// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// V-TST-3 (relay): the ranks of the REST read model (Juk/VSeuranta.cpp +
// computeStandings in Tp/RestReadModel.cpp) are the same as the program's
// own ranks for the same team records. The program orders the records with
// the production teejarj (addjarjarr, Juk/VIx.cpp) and ranks every leg and
// point with merk_sijat (Juk/vApu.cpp), which walks the ordered list and
// gives equal team times the same rank. The test compares Sija() at the
// leg finish and both splits of all three legs, with a tie, a difference
// below the rounding, a disqualified leg with times, a dnf and a team
// still on the course.

#include "../doctest.h"
#include "../fixtures/TpCore.h"
#include "VDeclare.h"
#include "../fixtures/VFixture.h"
#include "VSeuranta.h"
#include "RestReadModel.h"

int luesarjat(void);   // Juk/vSarjat.cpp, declared only in Juk/VInit.cpp

namespace {

struct LegSpec {
	char tark;
	long split1;   // seconds after the mass start, 0 = none
	long split2;
	long finish;
};

struct TeamSpec {
	int bib;
	const char *club;
	LegSpec leg[3];
};

// Class H21 of data/juk/vtst3_kilpsrj.xml: mass start 10:00:00, 3 legs,
// 2 splits per leg. Times are clock times after the start, in seconds;
// a value with .2 is written as tenths below.
const TeamSpec TEAMS[] = {
	{ 1, "OK A", { { '-', 300, 600, 1000 }, { '-', 1300, 1600, 2000 }, { '-', 2300, 2600, 3000 } } },
	{ 2, "OK B", { { '-', 310, 590, 1000 }, { '-', 1290, 1610, 1990 }, { '-', 2290, 2610, 3000 } } },
	{ 3, "OK C", { { '-', 320, 620, 1100 }, { 'H', 1400, 1700, 2100 }, { '-', 2400, 2700, 3100 } } },
	{ 4, "OK D", { { '-', 330, 630, 1050 }, { '-', 1350, 1650, 0 },    { '-', 0, 0, 0 } } },
	{ 5, "OK E", { { 'K', 340, 0, 0 },      { '-', 0, 0, 0 },          { '-', 0, 0, 0 } } },
	{ 6, "OK F", { { '-', 305, 595, -1 },   { '-', 1295, 1595, 1995 }, { '-', 2295, 2595, 2990 } } },
};
const int NTEAMS = (int)(sizeof(TEAMS) / sizeof(TEAMS[0]));

// -1 in the table: 1000.2 s, a tenth-of-a-second difference.
long clockAt(long base, long secs)
{
	if (secs == 0)
		return TMAALI0;
	if (secs == -1)
		return base + 1000 * SEK + SEK / 5;
	return base + secs * SEK;
}

} // namespace

TEST_CASE("V-TST-3 relay read model ranks equal the program's ranks")
{
	REQUIRE(tp::sandboxOk());
	tpv::initBase();
	REQUIRE(tp::fileSize("KilpSrj.xml") > 0);
	wcscpy(sarjaxmlfname, L"KilpSrj.xml");
	REQUIRE(luesarjat() == 0);
	tpv::computeRecordSizes();
	REQUIRE(sarjaluku == 1);
	REQUIRE(Sarjat[0].ntosuus == 3);
	REQUIRE(Sarjat[0].osuusluku == 3);
	REQUIRE(Sarjat[0].valuku[0] == 2);
	REQUIRE(Sarjat[0].lahto != TMAALI0);
	emitfl = 0;
	sisaanluenta = 0;
	vaajat = 0;
	minkilpno = 1;
	maxkilpno = 200;
	REQUIRE(ToimintaTila == 2);
	REQUIRE(makefile(&datf2, dataf2name, kilpparam.kilprecsize) == 0);

	long base = Sarjat[0].lahto;
	for (int i = 0; i < NTEAMS; i++) {
		const TeamSpec &t = TEAMS[i];
		kilptietue k;
		k.nollaa();
		k.kilpno = (INT16)t.bib;
		k.sarja = 0;
		strcpy(k.seura, t.club);
		k.joukkue = 1;
		for (int os = 0; os < 3; os++) {
			sprintf(k.ostiet[os].nimi, "Juoksija %d-%d", t.bib, os + 1);
			if (i == 0) {
				strcpy(k.ostiet[os].hajonta, "AB");   // phase 6 fields (V-SRJ-11)
				strcpy(k.ostiet[os].arvo, "SM");
			}
			k.ostiet[os].keskhyl = t.leg[os].tark;
			k.ostiet[os].va[0].aika = clockAt(base, t.leg[os].finish);
			k.ostiet[os].va[1].aika = clockAt(base, t.leg[os].split1);
			k.ostiet[os].va[2].aika = clockAt(base, t.leg[os].split2);
		}
		char buf[KILPRECSIZE];
		DATAREF d = 0;
		addrec(&datf2, &d, k.pack(buf));
		REQUIRE(d == (DATAREF)(i + 1));
	}
	REQUIRE(teejarj() == 0);

	// The program's ranks: merk_sijat over every ordered list.
	for (int yos = 0; yos < 3; yos++)
		for (int va = 0; va <= 2; va++)
			merk_sijat(0, yos, va, 1);

	int compared = 0;
	for (int yos = 0; yos < 3; yos++) {
		rest::ClassModel m;
		m.pointCount = vSeurantaPisteet(0, yos);
		REQUIRE(m.pointCount == 3);
		for (int d = 1; d <= NTEAMS; d++) {
			kilptietue k;
			GETREC(&k, d);
			REQUIRE(vSeurantaSarja(k) == 0);
			m.rows.push_back(rest::ModelRow());
			REQUIRE(vSeurantaRivi(k, d, yos, m.rows.back()));
		}
		rest::computeStandings(m);
		CHECK(m.rows[0].name.find("Juoksija") != std::string::npos);
		CHECK(m.rows[0].firstName + m.rows[0].lastName != "");
		CHECK(m.rows[0].club == "OK A");
		CHECK(m.rows[0].teamNo == 1);
		CHECK(m.rows[0].teamName.find("OK A") == 0);
		for (int d = 1; d <= NTEAMS; d++) {
			kilptietue k;
			GETREC(&k, d);
			int os = Sarjat[0].aosuus[yos] + 1;
			const rest::ModelRow &r = m.rows[d - 1];
			for (int va = 0; va <= 2; va++) {
				int prog = k.Sija(os, va);
				tp::info(tp::fmt("team %d leg %d point %d: program %d model %d", k.kilpno, yos + 1, va,
					prog, r.rank[va]));
				CHECK(r.rank[va] == prog);
				if (prog > 0)
					compared++;
			}
			// Phase 6 (V-SRJ-9): the runner's own leg time as osTulos.
			long lt = k.osTulos(os, 0);
			CHECK(r.extra.legTimeMs == (lt > 0 ? (long long)lt : -1));
			CHECK(r.extra.legRanked == (lt > 0));
			if (lt > 0)
				CHECK(r.legRank > 0);
			CHECK(r.extra.course == (d == 1 ? "AB" : ""));
			CHECK(r.extra.title == (d == 1 ? "SM" : ""));
			CHECK(r.extra.heat == 0);
			CHECK(r.extra.subclass.empty());
		}
	}
	CHECK(compared >= 30);
}
