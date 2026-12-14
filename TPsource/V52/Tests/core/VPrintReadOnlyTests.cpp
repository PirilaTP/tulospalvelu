// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// V-TST-4 (a), relay: the result list pipeline in read-only mode
// (tulostusparamtp::vainluku, V-TLS-2) does not change KILP.DAT or the
// records in memory. The production tulostasarja writes an HTML team list
// of one class. The fixture clears the leg ranks (ostiet[].ossija) that
// teejarj stores in memory, so ossijat() has ranks to store: in the normal
// run it changes the records in memory (PUTREC), from where the next save
// of the team would write them to KILP.DAT. The relay print path has no
// save and no send of its own. The control runs the same list without the
// flag and must see the change in memory. The list text of both runs must
// be the same.

#include "../doctest.h"
#include "../fixtures/TpCore.h"
#include "VDeclare.h"
#include "../fixtures/VFixture.h"
#include "PrintReadOnly.h"
#include <process.h>
#include <stdio.h>
#include <string>

int luesarjat(void);   // Juk/vSarjat.cpp
void htmlalku(wchar_t *wtitle, wchar_t *wheader, int frame, tulostusparamtp *tulprm);
void htmlloppu(tulostusparamtp *tulprm);

namespace {

struct TeamSpec {
	int bib;
	const char *club;
	long finish[3];   // leg finish, seconds after the mass start
};

// Class H21 of data/juk/vtst3_kilpsrj.xml: mass start, 3 legs.
const TeamSpec TEAMS[] = {
	{ 1, "OK A", { 1000, 2000, 3000 } },
	{ 2, "OK B", { 1010, 1990, 2950 } },
	{ 3, "OK C", { 990,  2050, 3100 } },
	{ 4, "OK D", { 1050, 2010, 2900 } },
};
const int NTEAMS = (int)(sizeof(TEAMS) / sizeof(TEAMS[0]));

tulostusparamtp g_prm;   // static: the relay parameters are large

void fixture()
{
	REQUIRE(tp::sandboxOk());
	tpv::initBase();
	REQUIRE(tp::fileSize("KilpSrj.xml") > 0);
	wcscpy(sarjaxmlfname, L"KilpSrj.xml");
	REQUIRE(luesarjat() == 0);
	tpv::computeRecordSizes();
	REQUIRE(sarjaluku == 1);
	REQUIRE(Sarjat[0].ntosuus == 3);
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
			sprintf(k.ostiet[os].nimi, "Juoksija|%d-%d", t.bib, os + 1);
			k.ostiet[os].keskhyl = '-';
			k.ostiet[os].va[0].aika = base + t.finish[os] * SEK;
			k.ostiet[os].va[1].aika = TMAALI0;
			k.ostiet[os].va[2].aika = TMAALI0;
		}
		char buf[KILPRECSIZE];
		DATAREF d = 0;
		addrec(&datf2, &d, k.pack(buf));
		REQUIRE(d == (DATAREF)(i + 1));
	}
	REQUIRE(teejarj() == 0);
	// teejarj ranks the legs in memory; clear them so that the print has
	// ranks to store.
	for (int d = 1; d <= NTEAMS; d++) {
		kilptietue k;
		GETREC(&k, d);
		for (int os = 0; os < 3; os++)
			k.ostiet[os].ossija = 0;
		PUTREC(&k, d);
	}
}

std::string readFile(const char *name)
{
	std::string s;
	FILE *f = fopen(name, "rb");
	if (!f)
		return s;
	char b[4096];
	size_t n;
	while ((n = fread(b, 1, sizeof(b), f)) > 0)
		s.append(b, n);
	fclose(f);
	return s;
}

struct State {
	std::string file;   // KILP.DAT bytes
	std::string mem;    // kilparr: the packed records in memory
	int ranks;          // sum of the stored leg ranks
};

State snapshot()
{
	State s;
	s.file = readFile(dataf2name);
	s.mem = std::string(kilparr, (size_t)datf2.numrec * kilpparam.kilprecsize);
	s.ranks = 0;
	for (int d = 1; d <= NTEAMS; d++) {
		kilptietue k;
		k.unpack(kilparr + d * kilpparam.kilprecsize);
		for (int os = 0; os < 3; os++)
			s.ranks += k.ostiet[os].ossija;
	}
	return s;
}

std::string printList(const wchar_t *name, bool readOnly, int osuus)
{
	g_prm.nollaa();
	g_prm.kohde = L'H';
	g_prm.merkit = L'A';
	g_prm.vainluku = readOnly;
	g_prm.viimos = L'K';
	g_prm.osuus = osuus;
	g_prm.lstf = openprfile((wchar_t *)name, -1, 1, 0, (char *)&g_prm.merkit, 0);
	REQUIRE(g_prm.lstf != NULL);
	htmlalku(0, 0, 1, &g_prm);
	INT srj = 0, l = 0, sv = 0;
	EnterCriticalSection(&print_CriticalSection);
	EnterCriticalSection(&tall_CriticalSection);
	int r = tulostasarja(&srj, &g_prm, &l, &sv, TRUE);
	LeaveCriticalSection(&tall_CriticalSection);
	LeaveCriticalSection(&print_CriticalSection);
	htmlloppu(&g_prm);
	closeprfile(g_prm.lstf);
	tp::info(tp::fmt("tulostasarja returned %d", r));
	char n8[300];
	wcstombs(n8, name, sizeof(n8));
	return readFile(n8);
}

std::string rows(const std::string &html)
{
	size_t a = html.find("<TABLE");
	if (a == std::string::npos)
		a = html.find("<table");
	size_t b = html.rfind("</TABLE>");
	if (b == std::string::npos)
		b = html.rfind("</table>");
	if (a == std::string::npos || b == std::string::npos || b < a)
		return html;
	return html.substr(a, b - a);
}

} // namespace

TEST_CASE("V-TST-4a relay result list in read-only mode changes nothing")
{
	fixture();
	State before = snapshot();
	REQUIRE(before.ranks == 0);

	std::string ro = printList(L"ro.html", true, 2);
	State afterRo = snapshot();
	CHECK(afterRo.file == before.file);
	CHECK(afterRo.mem == before.mem);
	CHECK(afterRo.ranks == 0);
	CHECK_FALSE(printReadOnly.engaged());
	CHECK(printReadOnly.entries() == 0);

	// Control: the same list without the flag stores the leg ranks in memory.
	std::string n = printList(L"n.html", false, 2);
	State afterN = snapshot();
	tp::info(tp::fmt("control: memory changed=%d, rank sum %d, KILP.DAT changed=%d",
		afterN.mem != before.mem ? 1 : 0, afterN.ranks, afterN.file != before.file ? 1 : 0));
	CHECK(afterN.mem != before.mem);
	CHECK(afterN.ranks > 0);

	CHECK(ro.size() > 0);
	CHECK(rows(ro) == rows(n));
	CHECK(rows(ro).find("OK A") != std::string::npos);
}

namespace {
struct OtherArg {
	int rank;
	bool active;
};
unsigned __stdcall otherThread(void *p)
{
	OtherArg *a = (OtherArg *) p;
	kilptietue k;
	GETREC(&k, 1);
	a->rank = k.ostiet[1].ossija;
	a->active = lukutila();
	return 0;
}
} // namespace

TEST_CASE("V-TLS-2 relay read-only ranks are seen only by the owning thread")
{
	fixture();
	kilptietue k0;
	k0.unpack(kilparr + 1 * kilpparam.kilprecsize);
	const int stored = k0.ostiet[1].ossija;
	{
		tp::PrintReadOnlyScope lt(printReadOnly, GetCurrentThreadId());
		REQUIRE(lt.ok());
		CHECK(lukutila());
		lukutilaSija(1, 1, stored + 5);
		kilptietue k;
		GETREC(&k, 1);
		CHECK(k.ostiet[1].ossija == stored + 5);
		CHECK(k.ostiet[0].ossija == k0.ostiet[0].ossija);

		OtherArg a = { -1, true };
		HANDLE h = (HANDLE) _beginthreadex(NULL, 0, otherThread, &a, 0, NULL);
		REQUIRE(h != 0);
		WaitForSingleObject(h, 10000);
		CloseHandle(h);
		CHECK(a.rank == stored);
		CHECK_FALSE(a.active);
	}
	CHECK_FALSE(lukutila());
	kilptietue k;
	GETREC(&k, 1);
	CHECK(k.ostiet[1].ossija == stored);
}

// Review of PR #118, finding 1b: htmlalku and htmlloppu kept the "header file
// was used" flag in one static variable. An output that began in between
// (the API and autofile run under different locks) reset it, and the first
// output got the default end instead of HTMLLOPY.TXT. The flag is now kept in
// tulostusparamtp. Two interleaved outputs: A uses the one-file header
// (yksihtml), B does not.
TEST_CASE("Relay HTML header flag is per output (review of PR #118 finding 1b)")
{
	fixture();
	FILE *f = fopen("HTMLALKY.TXT", "wb");
	REQUIRE(f != NULL);
	fputs("<!-- headerY -->\n", f);
	fclose(f);
	f = fopen("HTMLLOPY.TXT", "wb");
	REQUIRE(f != NULL);
	fputs("<!-- footerY -->\n", f);
	fclose(f);
	remove("HTMLALKM.TXT");

	tulostusparamtp a, b;
	a.kohde = b.kohde = L'H';
	a.merkit = b.merkit = L'A';
	a.yksihtml = true;
	a.lstf = openprfile((wchar_t *)L"hdrA.html", -1, 1, 0, (char *)&a.merkit, 0);
	b.lstf = openprfile((wchar_t *)L"hdrB.html", -1, 1, 0, (char *)&b.merkit, 0);
	REQUIRE(a.lstf != NULL);
	REQUIRE(b.lstf != NULL);
	htmlalku((wchar_t *)L"A", (wchar_t *)L"A", 0, &a);
	htmlalku((wchar_t *)L"B", (wchar_t *)L"B", 0, &b);
	htmlloppu(&b);
	htmlloppu(&a);
	closeprfile(a.lstf);
	closeprfile(b.lstf);
	std::string ha = readFile("hdrA.html");
	std::string hb = readFile("hdrB.html");
	remove("HTMLALKY.TXT");
	remove("HTMLLOPY.TXT");
	CHECK(ha.find("headerY") != std::string::npos);
	CHECK(ha.find("footerY") != std::string::npos);
	CHECK(hb.find("headerY") == std::string::npos);
	CHECK(hb.find("footerY") == std::string::npos);
	CHECK((hb.find("</BODY>") != std::string::npos || hb.find("</body>") != std::string::npos));
}
