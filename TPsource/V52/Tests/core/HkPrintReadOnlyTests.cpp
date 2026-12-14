// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// V-TST-4 (a), HK: the result list pipeline in read-only mode
// (tulostusparamtp::vainluku, V-TLS-2) does not change KILP.DAT, the
// records in memory or the outgoing message queue. The production
// tulostasarja writes an HTML list of one class. The stored ranks are 0, so
// the pipeline has ranks to store: sijat() writes the record to KILP.DAT
// (PUTREC(d, 1)), the list loop changes the record in memory (PUTREC(d, 0))
// and with vaihelkm 3 sijat2(srj, true, ...) saves it with tallenna, which
// would also send a changed record. The control runs the same list without
// the flag and must see the changes, so the comparison is shown to be able
// to see them; a direct laheta shows that the queue check sees a message. The list
// text of both runs must be the same: the read-only run prints the same
// ranks.

#include "../doctest.h"
#include "../fixtures/TpCore.h"
#include "HkDeclare.h"
#include "../fixtures/HkFixture.h"
#include "PrintReadOnly.h"
#include <process.h>
#include <stdio.h>
#include <string>
#include <vector>

extern combufrec *outbuf[];                       // Tp/TpComY.cpp
extern int combufsize;
void init_class_len(void);                        // Hk/HkCom32.cpp
int lahettamatta(int cn);                         // Tp/TpComY.cpp
void htmlalku(wchar_t *wtitle, wchar_t *wheader, int frame, tulostusparamtp *tulprm);
void htmlloppu(tulostusparamtp *tulprm);

namespace {

struct Spec {
	int bib;
	const wchar_t *name;
	long start;
	long split1;
	long split2;
	long finish;
};

const long S = SEK;
const long H = TUNTI;

// Class H21 of data/hk/run1_kilpsrj.xml (two splits).
const Spec SPECS[] = {
	{ 1, L"Aalto", 10 * H,           600 * S, 1300 * S, 2400 * S },
	{ 2, L"Berg",  10 * H + 60 * S,  590 * S, 1310 * S, 2300 * S },
	{ 3, L"Cede",  10 * H + 120 * S, 610 * S, 1290 * S, 2350 * S },
	{ 4, L"Dahl",  10 * H + 180 * S, 650 * S, 1250 * S, 2200 * S },
	{ 5, L"Eklo",  10 * H + 240 * S, 580 * S, 0,        0 },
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
	REQUIRE(kilpparam.valuku == 2);
	luekentat(0);
	Sarjat[0].valuku[0] = 2;
	Sarjat[0].va_koodi[0][0] = 31;
	Sarjat[0].va_koodi[0][1] = 32;
	pvparam[0].pyor[0] = 1;
	for (int i = 1; i < 6; i++)
		pvparam[0].pyor[i] = SEK;
	k_pv = 0;
	emitfl = 0;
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
		x.pv[0].va[1].vatulos = sp.finish;
		x.pv[0].va[2].vatulos = sp.split1;
		x.pv[0].va[3].vatulos = sp.split2;
		x.set_tark(L'-', 0);
		char buf[KILPBUFSIZE];
		x.pack(buf);
		DATAREF d = 0;
		addrec(&datf2, &d, buf);
		REQUIRE(d == (DATAREF)(i + 1));
	}
	REQUIRE(teejarj(false) == 0);
	REQUIRE(nrec == NSPECS + 1);
	// One open connection with an in-memory queue, so that a save by the
	// pipeline (tallenna -> laheta -> buflah) shows as a queued message.
	init_class_len();
	maxyhteys = 1;
	comopen[0] = 1;
	lahcom[0] = 1;
	lahec[0] = 0;
	lahkellovain[0] = false;
	levypusk = 0;
	broadcasts = 0;
	if (outbuf[0] == NULL)
		outbuf[0] = (combufrec *) calloc(OUTBUFL, combufsize);
	REQUIRE(outbuf[0] != NULL);
	cjseur[0] = 0;
	cjens[0] = 0;
	comfl = 1;                   // tallenna sends only when comfl is set
	REQUIRE(lahettamatta(0) == 0);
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
	std::string file;               // KILP.DAT bytes
	std::vector<std::string> recs;  // packed records in memory
	std::vector<int> ranks;         // p_sija at the finish, as stored
	int queued;
};

State snapshot()
{
	State s;
	char name[300];
	wcstombs(name, dataf2name, sizeof(name));
	s.file = readFile(name);
	for (int d = 1; d < nrec; d++) {
		char buf[KILPBUFSIZE];
		memset(buf, 0, sizeof(buf));
		kilparr[d].pack(buf);
		s.recs.push_back(std::string(buf, sizeof(buf)));
		s.ranks.push_back(kilparr[d].pv[0].va[1].vasija);
	}
	s.queued = lahettamatta(0);
	return s;
}

// The HTML list of class 0 into file 'name'. Returns the list text.
std::string printList(const wchar_t *name, bool readOnly, int vaihelkm, bool kaikkiva)
{
	tulostusparamtp prm;
	prm.kohde = L'H';
	prm.merkit = L'A';
	prm.vainluku = readOnly;
	prm.vaihelkm = vaihelkm;
	prm.kaikkiva = kaikkiva;
	prm.lstf = openprfile((wchar_t *)name, -1, 1, 0, (char *)&prm.merkit, 0);
	REQUIRE(prm.lstf != NULL);
	htmlalku(0, 0, 1, &prm);
	INT srj = 0, l = 0, sv = 0;
	EnterCriticalSection(&print_CriticalSection);
	EnterCriticalSection(&tall_CriticalSection);
	int r = tulostasarja(&srj, &prm, &l, &sv, TRUE);
	LeaveCriticalSection(&tall_CriticalSection);
	LeaveCriticalSection(&print_CriticalSection);
	htmlloppu(&prm);
	closeprfile(prm.lstf);
	tp::info(tp::fmt("tulostasarja returned %d", r));
	char n8[300];
	wcstombs(n8, name, sizeof(n8));
	return readFile(n8);
}

// The list rows only: from the first <TABLE to the last </TABLE>. The page
// head and foot carry the print time.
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

int recordsChanged(const State &a, const State &b)
{
	int n = 0;
	for (size_t i = 0; i < a.recs.size() && i < b.recs.size(); i++)
		if (a.recs[i] != b.recs[i])
			n++;
	return n;
}

} // namespace

TEST_CASE("V-TST-4a HK result list in read-only mode changes nothing")
{
	fixture();
	State before = snapshot();
	for (size_t i = 0; i < before.ranks.size(); i++)
		REQUIRE(before.ranks[i] == 0);

	// Read-only: sijat() (kaikkiva) and the list loop.
	std::string ro1 = printList(L"ro1.html", true, 1, true);
	State afterRo = snapshot();
	CHECK(afterRo.file == before.file);
	CHECK(recordsChanged(before, afterRo) == 0);
	CHECK(afterRo.queued == before.queued);
	CHECK_FALSE(printReadOnly.engaged());
	CHECK(printReadOnly.entries() == 0);
	tp::info(tp::fmt("read-only: KILP.DAT %d bytes same=%d, records changed %d, queued %d",
		(int)afterRo.file.size(), afterRo.file == before.file ? 1 : 0,
		recordsChanged(before, afterRo), afterRo.queued));

	// Control: the same lists without the flag store the ranks.
	std::string n1 = printList(L"n1.html", false, 1, true);
	State afterN1 = snapshot();
	CHECK(afterN1.file != before.file);             // sijat(): PUTREC(d, 1)
	CHECK(recordsChanged(before, afterN1) >= 4);
	tp::info(tp::fmt("control kaikkiva: KILP.DAT changed=%d, records changed %d",
		afterN1.file != before.file ? 1 : 0, recordsChanged(before, afterN1)));

	// The read-only list printed the same ranks as the normal one.
	CHECK(ro1.size() > 0);
	CHECK(rows(ro1) == rows(n1));
	CHECK(rows(ro1).find("Aalto") != std::string::npos);
}

TEST_CASE("V-TST-4a HK control: sijat2 save path and the send queue")
{
	fixture();
	State before = snapshot();
	std::string ro3 = printList(L"ro3.html", true, 3, false);
	State afterRo = snapshot();
	CHECK(afterRo.file == before.file);
	CHECK(recordsChanged(before, afterRo) == 0);
	CHECK(afterRo.queued == before.queued);

	std::string n3 = printList(L"n3.html", false, 3, false);
	State afterN3 = snapshot();
	tp::info(tp::fmt("control vaihelkm 3: KILP.DAT changed=%d, records changed %d, queued %d -> %d",
		afterN3.file != before.file ? 1 : 0, recordsChanged(before, afterN3), before.queued,
		afterN3.queued));
	CHECK(afterN3.file != before.file);             // tallenna writes the record
	// A save that changes only ranks sends nothing (kilppvtp::vert0 and
	// kilpcmp do not compare ranks), so the normal run queues nothing either.
	CHECK(afterN3.queued == before.queued);
	CHECK(rows(ro3) == rows(n3));
	// The queue check sees a message: the competitor record of bib 1.
	laheta(1, 1, 0, 0, 0, 0, 0);
	CHECK(lahettamatta(0) == before.queued + 1);
}

// The table is visible only to the thread that holds the mode.
namespace {
struct OtherArg {
	int rank;
	bool active;
};
unsigned __stdcall otherThread(void *p)
{
	OtherArg *a = (OtherArg *) p;
	kilptietue k;
	k.GETREC(1);
	a->rank = k.pv[0].va[1].vasija;
	a->active = lukutila();
	return 0;
}
} // namespace

TEST_CASE("V-TLS-2 HK read-only ranks are seen only by the owning thread")
{
	fixture();
	REQUIRE(kilparr[1].pv[0].va[1].vasija == 0);
	{
		tp::PrintReadOnlyScope lt(printReadOnly, GetCurrentThreadId());
		REQUIRE(lt.ok());
		CHECK(lukutila());
		lukutilaSija(1, 0, 7);
		kilptietue k;
		k.GETREC(1);
		CHECK(k.pv[0].va[1].vasija == 7);
		CHECK(kilparr[1].pv[0].va[1].vasija == 0);

		OtherArg a = { -1, true };
		HANDLE h = (HANDLE) _beginthreadex(NULL, 0, otherThread, &a, 0, NULL);
		REQUIRE(h != 0);
		WaitForSingleObject(h, 10000);
		CloseHandle(h);
		CHECK(a.rank == 0);
		CHECK_FALSE(a.active);

		// A second scope in another thread is refused.
		tp::PrintReadOnly &p = printReadOnly;
		CHECK_FALSE(p.begin(GetCurrentThreadId() + 1));
	}
	CHECK_FALSE(lukutila());
	kilptietue k;
	k.GETREC(1);
	CHECK(k.pv[0].va[1].vasija == 0);
}

// Review of PR #118, finding 1b: htmlalku and htmlloppu kept the "header file
// was used" flag in one static variable. An output that began in between
// (the API and autofile run under different locks) reset it, and the first
// output got the default end instead of HTMLLOPY.TXT. The flag is now kept in
// tulostusparamtp. Two interleaved outputs: A uses the one-file header
// (yksihtml), B does not.
TEST_CASE("HK HTML header flag is per output (review of PR #118 finding 1b)")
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
