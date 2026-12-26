// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila

// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.

// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.

// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

// H-001: relay text result output clears the 40-byte local stsk[20] with
// memset(stsk, 0, sizeof(st)), where st is wchar_t[80] (160 bytes):
// Juk/VTulostus.cpp:2238 in textjtulos and :4012 in textosuus (both
// static; the public entry tulostasarja needs a full result index).
// This file includes Juk/VTulostus.cpp so the static functions can be
// called directly; TpCoreJuk leaves VTulostus.cpp out of its source list.
// The H-001 tests change nothing in VTulostus.cpp. The overrun is shown with
// AddressSanitizer (TpCoreJuk Asan build); the plain Release build has
// only the C4789 compile-time warning. Plan: testaus.md sections 6 and 15.

#include "../doctest.h"
#include "../fixtures/TpCore.h"
#include "../../Juk/VTulostus.cpp"
#include "../fixtures/VFixture.h"

#ifdef __SANITIZE_ADDRESS__

// One class, one leg, shooting places on leg 1 (paikat[0] != 0, the
// condition at :2227 and :3980). No output file: lstf stays NULL.
static void outputFixture()
{
	REQUIRE(tp::sandboxOk());
	tpv::initBase();
	REQUIRE(kilpparam.maxnosuus == 1);   // textjtulos returns early otherwise (:2193)
	sarjaluku = 1;
	Sarjat[0].osuusluku = 1;
	Sarjat[0].ntosuus = 1;
	Sarjat[0].nosuus[0] = 1;
	Sarjat[0].paikat[0] = 1;
}

static tulostusparamtp g_prm;   // static: about 20 KB

// Correct: the memset stays inside stsk. Defect: ASan reports a
// stack-buffer-overflow WRITE of 160 bytes (sizeof(st)) at the memset line
// in this function. The variable is not used as evidence: MSVC x86 ASan
// lists this frame's objects with overlapping offsets, so its attribution
// to a variable is not reliable here.
TEST_CASE("H-001a relay textjtulos clears past stsk (ASan)")
{
	outputFixture();
	kilptietue k;
	k.nollaa();
	k.sarja = 0;
	g_prm.kohde = L'E';
	INT (*volatile f)(kilptietue *, tulostusparamtp *, int, INT) = textjtulos;
	static const char *const expect[] = { "stack-buffer-overflow", "WRITE of size 160",
		"VTulostus.cpp:2238 in textjtulos", 0 };
	tp::armCrash("H-001", "textjtulos-memset-past-stsk", "asan", expect);
	f(&k, &g_prm, 0, 1);
	tp::disarmCrash();
	tp::reportResult("H-001", "textjtulos-memset-past-stsk", false, "no ASan report from textjtulos");
}

TEST_CASE("H-001b relay textosuus clears past stsk (ASan)")
{
	outputFixture();
	kilptietue k;
	k.nollaa();
	k.sarja = 0;
	g_prm.kohde = L'I';
	g_prm.tulostettava = L'H';
	void (*volatile f)(kilptietue *, tulostusparamtp *, int, int) = textosuus;
	static const char *const expect[] = { "stack-buffer-overflow", "WRITE of size 160",
		"VTulostus.cpp:4012 in textosuus", 0 };
	tp::armCrash("H-001", "textosuus-memset-past-stsk", "asan", expect);
	f(&k, &g_prm, 0, 1);
	tp::disarmCrash();
	tp::reportResult("H-001", "textosuus-memset-past-stsk", false, "no ASan report from textosuus");
}

#endif

// H-149 and H-151 (N1), fixed in REST API phase 4, batch 6c: the relay
// automatic output file (autofile) cleared no pointer after closing its
// PRFILE. These control tests run in the Release and the ASan build: any
// ASan report fails them. The C-9 probes that showed the defects are in
// doc/arkkitehtuuri/todisteet/c9/vaihe2/koeohjelmat/. No network: hComm is
// 0, so wrt_st_TCP returns before any socket call.

static void afFixture(wchar_t kohde, bool yksihtml, const char *list)
{
	REQUIRE(tp::sandboxOk());
	tpv::initBase();
	sarjaluku = 0;
	nsarjayhd = 0;
	fileyht = -1;
	memset(&autofileparam, 0, sizeof(autofileparam));
	wcscpy(autofileparam.afname, L"af_tulos.html");
	wcscpy(autofileparam.aflstnm, L"AUTOFILE.LST");
	autofileparam.afvali = 60 * SEK;
	aftulparam.lstf = NULL;
	aftulparam.kohde = kohde;
	aftulparam.yksihtml = yksihtml;
	aftulparam.merkit = L'A';
	aftulparam.tulmuot = filetulosmuot;
	if (list) {
		FILE *f = fopen("AUTOFILE.LST", "wb");
		REQUIRE(f != NULL);
		fputs(list, f);
		fclose(f);
	}
}

static std::string afText(const char *name)
{
	long long n = tp::fileSize(name);
	std::string s(n > 0 ? (size_t) n : 0, '\0');
	if (n > 0)
		tp::readAt(name, 0, &s[0], (size_t) n);
	return s;
}

static int afCount(const std::string &s, const char *what)
{
	int n = 0;
	for (size_t p = s.find(what); p != std::string::npos; p = s.find(what, p + 1))
		n++;
	return n;
}

// A TCP file link as fileyht >= 0 makes it (Tp/TpComY.cpp), without a socket.
static void afTcpLink()
{
	const int yht = 5;
	REQUIRE(hComm[yht] == 0);
	InitializeCriticalSection(&tcp_CriticalSection[yht]);
	comfl = 0;
	fileyht = yht;
}

// Waits for the sendtcpfile thread; false after 5 s.
static bool afWaitSent()
{
	for (int i = 0; i < 500 && afSending; i++)
		Sleep(10);
	return !afSending;
}

TEST_CASE("H-149 relay autofile single-file mode closes the file once (fixed)")
{
	afFixture(L'H', true, 0);
	for (int i = 0; i < 3; i++) {
		CHECK(autofile() == 0);
		CHECK(aftulparam.lstf == NULL);
		std::string s = afText("af_tulos.html");
		CHECK(afCount(s, "</HTML>") == 1);
	}
}

TEST_CASE("H-149 relay autofile T mode closes the file once (fixed)")
{
	afFixture(L'T', true, 0);
	for (int i = 0; i < 3; i++) {
		CHECK(autofile() == 0);
		CHECK(aftulparam.lstf == NULL);
	}
	CHECK(tp::fileSize("af_tulos.html") >= 0);
}

TEST_CASE("H-149 relay autofile separate files without a list (fixed)")
{
	afFixture(L'H', false, 0);
	for (int i = 0; i < 3; i++) {
		CHECK(autofile() == 0);
		CHECK(aftulparam.lstf == NULL);
	}
}

TEST_CASE("H-149 relay autofile X mode leaves no PRFILE for the next round (fixed)")
{
	afFixture(L'X', false, 0);
	for (int i = 0; i < 2; i++) {
		CHECK(autofile() == 0);
		CHECK(aftulparam.lstf == NULL);
	}
}

TEST_CASE("H-151 relay autofile single-file mode with a TCP link sends and closes (fixed)")
{
	afFixture(L'H', true, 0);
	afTcpLink();
	for (int i = 0; i < 3; i++) {
		CHECK(autofile() == 0);          // 1 would mean "still sending"
		REQUIRE(afWaitSent());
		CHECK(aftulparam.lstf == NULL);
		std::string s = afText("af_tulos.html");
		CHECK(afCount(s, "</HTML>") == 1);
	}
}

TEST_CASE("H-149 N1 relay list mode after sendtcpfile (fixed)")
{
	afFixture(L'H', false, "N1SARJA 1 0 n1_sarja.html\r\n");
	sarjaluku = 1;
	strcpy(Sarjat[0].sarjanimi, "N1SARJA");
	Sarjat[0].ntosuus = 1;
	ntulos[0][0][0] = 1;
	REQUIRE(haesarja_w(L"N1SARJA", true) == 0);
	afTcpLink();
	aftulparam.lstf = openprfile(L"n1_edellinen.html", -1, 1, 2, (char *) &aftulparam.merkit, 0);
	REQUIRE(aftulparam.lstf != NULL);
	afSending = 1;
	sendtcpfile(&aftulparam);
	CHECK(aftulparam.lstf == NULL);
	CHECK(afSending == 0);
	CHECK(autofile() == 0);
	REQUIRE(afWaitSent());
	CHECK(aftulparam.lstf == NULL);
	CHECK(tp::fileSize("n1_sarja.html") > 0);
}

// H-186: ampsakot[LSAKOT] is the penalty-lap counter of the leg
// (ViestiWin/UnitSakkoKierr.cpp), in the slot the shooting string would use
// as its terminator. With LSAKOT shootings, saving the shootings cleared the
// counter, and string handling read the counter and went on into sakko.

static void ampFixture(osrec &o, const char *shots, char laps)
{
	o.nollaa();
	memset(o.ampsakot, 0, sizeof(o.ampsakot));
	memcpy(o.ampsakot, shots, strlen(shots));
	o.ampsakot[LSAKOT] = laps;
}

TEST_CASE("H-186 relay setAmpsakot keeps the lap counter (fixed)")
{
	tpv::initBase();
	osrec o;
	ampFixture(o, "12010", 3);
	o.setAmpsakot(const_cast<wchar_t *>(L"21000"));
	CHECK(memcmp(o.ampsakot, "21000", LSAKOT) == 0);
	CHECK(o.ampsakot[LSAKOT] == 3);
	// Fewer shootings: terminated after them, the counter stays.
	ampFixture(o, "1-", 4);
	o.setAmpsakot(const_cast<wchar_t *>(L"12"));
	CHECK(strcmp(o.ampsakot, "12") == 0);
	CHECK(o.ampsakot[LSAKOT] == 4);
	// A longer string is cut to LSAKOT, and nothing is written into sakko.
	ampFixture(o, "", 2);
	o.sakko = 0x01020304;
	o.setAmpsakot(const_cast<wchar_t *>(L"1234567"));
	CHECK(memcmp(o.ampsakot, "12345", LSAKOT) == 0);
	CHECK(o.ampsakot[LSAKOT] == 2);
	CHECK(o.sakko == 0x01020304);
}

TEST_CASE("H-186 relay Ampsakot shows the shootings only (fixed)")
{
	tpv::initBase();
	osrec o;
	wchar_t st[40];
	ampFixture(o, "12010", 7);
	wmemset(st, L'x', 40);
	CHECK(wcscmp(o.Ampsakot(st), L"12010") == 0);
	ampFixture(o, "21", 7);
	wmemset(st, L'x', 40);
	CHECK(wcscmp(o.Ampsakot(st), L"21") == 0);
	ampFixture(o, "", 0);
	wmemset(st, L'x', 40);
	CHECK(wcscmp(o.Ampsakot(st), L"") == 0);
}

TEST_CASE("H-186 relay sum of misses stops at LSAKOT (fixed)")
{
	tpv::initBase();
	kilptietue k;
	k.nollaa();
	// Counter 49 is '1' and sakko 50 has the low byte '2': before the fix
	// both were counted as misses.
	ampFixture(k.ostiet[0], "12010", '1');
	k.ostiet[0].sakko = '2';
	CHECK(saksum(&k, 0) == 4);
	ampFixture(k.ostiet[0], "2", 9);
	CHECK(saksum(&k, 0) == 2);
}
