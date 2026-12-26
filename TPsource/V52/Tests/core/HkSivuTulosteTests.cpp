// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// H-091 (fixed in REST API phase 4, batch 2): with the continuous page
// print on (lisaToimetOn), a save that changes the status V/E -> '-'
// printed the page from tallenna, which runs under tall_CriticalSection,
// and sivuTuloste takes print_CriticalSection (order tall -> print). The
// result list printing takes print -> tall, so two threads could deadlock.
// After the fix the save only queues the record (sivuTulosteJonoon), and a
// separate thread prints it holding print_CriticalSection alone.
//
// The test holds print_CriticalSection in the main thread (as a running
// result list print would) and saves the status change in another thread
// under tall_CriticalSection. Correct: the save finishes, and the queued
// page print waits for print_CriticalSection. Defect: the save blocks.
// The printer handle is a dummy that is cleared before the lock is
// released, so the print thread returns without calling GDI.

#include "../doctest.h"
#include "../fixtures/TpCore.h"
#include "HkDeclare.h"
#include "HkMuotoilu.h"                // GDIPRINTER
#include "../fixtures/HkFixture.h"

namespace {

// One competitor (bib 12, status E) in class H21 of
// data/hk/run1_kilpsrj.xml, indexes built by teejarj as at start-up.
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
	REQUIRE(ToimintaTila == 2);
	tph::makeEmptyKilpDat();
	kilptietue x;
	x.nollaa();
	x.setIdAll(12);
	wcscpy(x.sukunimi, L"Xkoski");
	wcscpy(x.etunimi, L"Testi");
	x.setSarjaAll(0);
	x.pv[0].tlahto = 10 * TUNTI;
	x.pv[0].va[0].vatulos = 10 * TUNTI;
	x.set_tark(L'E', 0);
	char buf[KILPBUFSIZE];
	x.pack(buf);
	DATAREF d = 0;
	addrec(&datf2, &d, buf);
	REQUIRE(d == 1);
	REQUIRE(teejarj(false) == 0);
	REQUIRE(nrec == 2);
	REQUIRE(kilparr[1].tark(0) == L'E');
}

PRFILE g_dummyPrinter;

void saveStatusChange(void *)
{
	EnterCriticalSection(&tall_CriticalSection);
	kilptietue k;
	k.GETREC(1);
	k.set_tark(L'-', 0);
	k.tallenna(1, 0, -1, 0, 0);   // kielto -1: no questions to the user
	LeaveCriticalSection(&tall_CriticalSection);
}

} // namespace

TEST_CASE("H-091 HK save with continuous page print does not take print_CriticalSection")
{
	fixture();
	memset(&g_dummyPrinter, 0, sizeof(g_dummyPrinter));
	sivutulostusparam.printer = GDIPRINTER;
	sivutulostusparam.lstf = &g_dummyPrinter;
	lisaToimetOn = true;
	REQUIRE(sivuTulosteJonossa() == 0);

	EnterCriticalSection(&print_CriticalSection);
	tp::ThreadRun r = tp::runOnThread(saveStatusChange, NULL, 5000, "tallenna");
	int queued = sivuTulosteJonossa();
	// No GDI calls with the dummy handle: clear it before the print thread
	// can get the lock.
	sivutulostusparam.lstf = NULL;
	LeaveCriticalSection(&print_CriticalSection);

	tp::info(tp::fmt("save outcome %d (0 finished, 1 blocked), queued %d", (int)r.outcome, queued));
	REQUIRE(r.outcome == tp::THREAD_FINISHED);
	CHECK(kilparr[1].tark(0) == L'-');
	CHECK(queued == 1);
	for (int i = 0; i < 500 && sivuTulosteJonossa() > 0; i++)
		Sleep(10);
	CHECK(sivuTulosteJonossa() == 0);
}

TEST_CASE("H-091 control: no page print without the status change")
{
	fixture();
	sivutulostusparam.lstf = NULL;
	lisaToimetOn = true;
	EnterCriticalSection(&tall_CriticalSection);
	kilptietue k;
	k.GETREC(1);
	wcscpy(k.seura, L"UUSI");          // status stays E
	k.tallenna(1, 0, -1, 0, 0);   // kielto -1: no questions to the user
	LeaveCriticalSection(&tall_CriticalSection);
	CHECK(sivuTulosteJonossa() == 0);
	CHECK(wcscmp(kilparr[1].seura, L"UUSI") == 0);
}

namespace {

volatile LONG g_throwCalls = 0;

void throwingPrint(kilptietue *)
{
	InterlockedIncrement(&g_throwCalls);
	throw std::bad_alloc();
}

volatile LONG g_lockFree = 0;

void tryPrintLock(void *)
{
	if (TryEnterCriticalSection(&print_CriticalSection)) {
		LeaveCriticalSection(&print_CriticalSection);
		InterlockedExchange(&g_lockFree, 1);
	}
}

} // namespace

// Review of #118 (2026-12-15): an exception in the page print thread must
// not keep print_CriticalSection or end the thread. The print function is
// replaced by one that throws; both queued records are tried, and the lock
// is free afterwards.
TEST_CASE("H-091 page print thread survives an exception and releases the print lock")
{
	fixture();
	void (*saved)(kilptietue *) = sivuTulosteTulostin;
	sivuTulosteTulostin = throwingPrint;
	g_throwCalls = 0;
	g_lockFree = 0;
	int errorsBefore = sivuTulosteVirheita();

	sivuTulosteJonoon(1);
	sivuTulosteJonoon(1);
	for (int i = 0; i < 500 && sivuTulosteJonossa() > 0; i++)
		Sleep(10);
	sivuTulosteTulostin = saved;

	CHECK(sivuTulosteJonossa() == 0);
	CHECK(g_throwCalls == 2);
	CHECK(sivuTulosteVirheita() - errorsBefore == 2);
	tp::ThreadRun r = tp::runOnThread(tryPrintLock, NULL, 5000, "trylock");
	REQUIRE(r.outcome == tp::THREAD_FINISHED);
	CHECK(g_lockFree == 1);
}

namespace {

volatile LONG g_fieldCalls = 0;

void throwingFields(kilptietue *, tulostusparamtp *)
{
	InterlockedIncrement(&g_fieldCalls);
	throw std::bad_alloc();
}

} // namespace

// Review of #118 (2026-12-26): an exception after the page print has
// started its printer document must not leave the document open. Before
// the fix enddoc was skipped, inGDIdoc stayed 1, and the next GDI print
// skipped starting its own document. The printer handle is a dummy, so the
// GDI helpers return without drawing; inGDIdoc is set all the same.
TEST_CASE("H-091 page print exception aborts the printer document")
{
	fixture();
	PRFILE dummy;
	memset(&dummy, 0, sizeof(dummy));
	sivutulostusparam.printer = GDIPRINTER;
	sivutulostusparam.lstf = &dummy;
	inGDIdoc = 0;
	void (*saved)(kilptietue *, tulostusparamtp *) = sivuTulosteKentat;
	sivuTulosteKentat = throwingFields;
	g_fieldCalls = 0;
	g_lockFree = 0;

	bool thrown = false;
	kilptietue k;
	k.GETREC(1);
	try {
		sivuTuloste(&k);
	}
	catch (std::bad_alloc &) {
		thrown = true;
	}
	sivuTulosteKentat = saved;
	sivutulostusparam.lstf = NULL;

	REQUIRE(thrown);
	CHECK(g_fieldCalls == 1);
	CHECK(inGDIdoc == 0);
	tp::ThreadRun r = tp::runOnThread(tryPrintLock, NULL, 5000, "trylock");
	REQUIRE(r.outcome == tp::THREAD_FINISHED);
	CHECK(g_lockFree == 1);
}
