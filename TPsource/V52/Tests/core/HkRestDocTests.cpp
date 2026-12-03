// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// V-TST-4 (b), HK: the HTML result list of the REST API (hkTulosHtml,
// Hk/HkRestDoc.cpp) is the same as the program's own HTML file print with
// the same choices: htmlalku + tulostasarja + htmlloppu with the file
// format (filetulosmuot, fileflds), UTF-8, one page. The program's print
// runs in its normal mode after the API run, which stores the ranks, so
// both print the same ranks. Also: the API run changes nothing (V-TLS-2),
// the restricted columns are left out for the public (V-TLS-6), the rank
// range and the fragment.

#include "../doctest.h"
#include "../fixtures/TpCore.h"
#include "HkDeclare.h"
#include "HkMuotoilu.h"
#include "../fixtures/HkFixture.h"
#include "HkRestDoc.h"
#include <stdio.h>
#include <string>

void htmlalku(wchar_t *wtitle, wchar_t *wheader, int frame, tulostusparamtp *tulprm);
void htmlloppu(tulostusparamtp *tulprm);

namespace {

struct Spec {
	int bib;
	const wchar_t *name;
	const wchar_t *club;
	long start;
	long finish;
};

const long S = SEK;
const long H = TUNTI;

const Spec SPECS[] = {
	{ 1, L"Aalto", L"OK \x00c4\x00e4ni", 10 * H,           2400 * S },
	{ 2, L"Berg",  L"IF Berg",           10 * H + 60 * S,  2300 * S },
	{ 3, L"Cede",  L"OK A",              10 * H + 120 * S, 2350 * S },
	{ 4, L"Dahl",  L"OK B",              10 * H + 180 * S, 2200 * S },
	{ 5, L"Eklo",  L"OK C",              10 * H + 240 * S, 0 },
};
const int NSPECS = (int)(sizeof(SPECS) / sizeof(SPECS[0]));

void fixture()
{
	REQUIRE(tp::sandboxOk());
	tph::initBase();
	REQUIRE(tp::fileSize("KilpSrj.xml") > 0);
	wcscpy(sarjaxmlfname, L"KilpSrj.xml");
	REQUIRE(luesarjat() == 0);
	REQUIRE(sarjaluku == 1);
	luekentat(0);
	pvparam[0].pyor[0] = 1;
	for (int i = 1; i < 6; i++)
		pvparam[0].pyor[i] = SEK;
	k_pv = 0;
	emitfl = 0;
	loki = 0;
	maxyhteys = 0;
	minkilpno = 1;
	maxkilpno = 200;
	wcscpy(kilpailu, L"Testikisa");
	tph::makeEmptyKilpDat();
	for (int i = 0; i < NSPECS; i++) {
		const Spec &sp = SPECS[i];
		kilptietue x;
		x.nollaa();
		x.setIdAll(sp.bib);
		wcscpy(x.sukunimi, sp.name);
		wcscpy(x.etunimi, L"Testi");
		wcscpy(x.seura, sp.club);
		x.setSarjaAll(0);
		x.pv[0].tlahto = sp.start;
		x.pv[0].va[0].vatulos = sp.start;
		x.pv[0].va[1].vatulos = sp.finish;
		x.set_tark(L'-', 0);
		x.pv[0].badge[0] = 500000 + sp.bib;
		char buf[KILPBUFSIZE];
		x.pack(buf);
		DATAREF d = 0;
		addrec(&datf2, &d, buf);
		REQUIRE(d == (DATAREF)(i + 1));
	}
	REQUIRE(teejarj(false) == 0);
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

tulostusparamtp g_prm;

// The program's HTML file print of class 0 (as autofile with one page).
std::string programHtml()
{
	tulostusparamtp &prm = g_prm;
	prm.nollaa();
	prm.kohde = L'H';
	prm.tulmuot = filetulosmuot;
	prm.p_fld = fileflds;
	prm.n_fld = n_fileflds;
	prm.merkit = L'8';
	prm.yksihtml = true;
	prm.rajaus = L'L';
	prm.enssija = 1;
	prm.viimsija = 99999;
	prm.lstf = openprfile((wchar_t *)L"program.html", -1, 1, 0, (char *)&prm.merkit, 0);
	REQUIRE(prm.lstf != NULL);
	EnterCriticalSection(&print_CriticalSection);
	htmlalku(kilpailu, kilpailu, 0, &prm);
	INT srj = 0, l = 0, sv = 0;
	tulostasarja(&srj, &prm, &l, &sv, TRUE);   // console build: no keyboard polling
	htmlloppu(&prm);
	LeaveCriticalSection(&print_CriticalSection);
	closeprfile(prm.lstf);
	std::string s = readFile("program.html");
	if (s.size() >= 3 && (unsigned char)s[0] == 0xEF)
		s.erase(0, 3);
	return s;
}

int g_lockCalls = 0;
void onLock(void *, bool after)
{
	// Both locks are held here (V-TVM-13 reads the versions at this point).
	g_lockCalls++;
	(void)after;
}

std::string apiHtml(const HkDocParams &p)
{
	std::string html, err;
	HkDocTimes t;
	g_lockCalls = 0;
	REQUIRE(hkTulosHtml(p, L"api_tmp.html", html, t, onLock, 0, err));
	CHECK(g_lockCalls == 2);
	CHECK(tp::fileSize("api_tmp.html") < 0);   // removed
	return html;
}

} // namespace

TEST_CASE("V-TST-4b HK API HTML equals the program's HTML print")
{
	fixture();
	std::string kilpBefore = readFile("KILP.DAT");
	HkDocParams p;
	p.classes.push_back(0);
	p.restricted = false;
	std::string api = apiHtml(p);
	CHECK(readFile("KILP.DAT") == kilpBefore);              // V-TLS-2
	std::string prog = programHtml();
	tp::info(tp::fmt("api %d bytes, program %d bytes", (int)api.size(), (int)prog.size()));
	CHECK(api.size() > 200);
	CHECK(api == prog);
	CHECK(api.find("Aalto") != std::string::npos);
	CHECK(api.find("charset=utf-8") != std::string::npos);
	CHECK(api.find("OK \xC3\x84\xC3\xA4ni") != std::string::npos);  // UTF-8 (V-TLS-21)
	CHECK(api.find("<title>Testikisa</title>") != std::string::npos);
}

TEST_CASE("V-TLS-6 HK API HTML leaves the card column out for the public")
{
	fixture();
	// Show the card column in the program's file format.
	int badge = -1;
	for (int i = 0; i < n_fileflds; i++)
		if (fileflds[i].id == F_BADGE)
			badge = i;
	REQUIRE(badge >= 0);
	fileflds[badge].len = 8;
	HkDocParams p;
	p.classes.push_back(0);
	p.restricted = false;
	std::string full = apiHtml(p);
	p.restricted = true;
	std::string pub = apiHtml(p);
	CHECK(full.find("500001") != std::string::npos);
	CHECK(pub.find("500001") == std::string::npos);
	CHECK(pub.find("Aalto") != std::string::npos);
	CHECK(fileflds[badge].len == 8);           // the program's list is unchanged
}

TEST_CASE("HK API HTML: rank range and fragment")
{
	fixture();
	HkDocParams p;
	p.classes.push_back(0);
	p.fromRank = 1;
	p.toRank = 2;
	std::string top = apiHtml(p);
	// Dahl 2200 and Berg 2300 are the two best.
	CHECK(top.find("Dahl") != std::string::npos);
	CHECK(top.find("Berg") != std::string::npos);
	CHECK(top.find("Aalto") == std::string::npos);
	p.fromRank = 0;
	p.toRank = 0;
	p.fragment = true;
	std::string frag = apiHtml(p);
	CHECK(frag.find("<html") == std::string::npos);
	CHECK(frag.find("<HTML") == std::string::npos);
	CHECK(frag.find("Aalto") != std::string::npos);
	CHECK(hkHtmlFormatHash() == hkHtmlFormatHash());
	unsigned long h = hkHtmlFormatHash();
	filetulosmuot.fontsize++;
	CHECK(hkHtmlFormatHash() != h);              // V-TVM-3
}
