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

// HK core component tests (TpCoreHk): smoke test, H-041 (record larger
// than the KILPBUFSIZE stack buffer) and H-031 (refused console stage
// change leaves the vaiheenvaihto flag set). Plans:
// doc/arkkitehtuuri/testaus.md sections 5.2, 6 and 14.
// Run only through Tests/run_core_tests.py (one process per test case).

#include "../doctest.h"
#include "../fixtures/TpCore.h"
#include "HkDeclare.h"
#include "../fixtures/HkFixture.h"
#include "sitypes.h"
#include "SITulkinta.h"
#include "../fixtures/SiRealCards20261220.h"
#include "../fixtures/SiRealCards20261222.h"
#include "../fixtures/SiRealCards20261222B.h"
#include "../fixtures/SiRealCards20261222C.h"

TEST_CASE("TpCoreHk smoke: sandbox and build constants")
{
	REQUIRE(tp::sandboxOk());
	tp::info(tp::fmt("N_PV=%d VALUKU=%d KILPBUFSIZE=%d", (int) N_PV, (int) VALUKU,
		(int) KILPBUFSIZE));
	CHECK(tp::uiMessages().empty());
}

// ---------------------------------------------------------------- H-041

// Shipped HK Release defaults: N_PV 5, VALUKU 250 (Hk/HkDef.h:45-58), so
// KILPBUFSIZE is 10000 (Hk/HkDef.h:98-103). The only limit on the stage and
// split counts (Hk/HkSrj.cpp:158) is n_pv <= N_PV and valuku <= VALUKU.
static void setMaxStages()
{
	REQUIRE(tp::sandboxOk());
	tph::initBase();
	REQUIRE(N_PV == 5);
	REQUIRE(VALUKU == 250);
	REQUIRE(KILPBUFSIZE == 10000);
	tph::setStages(N_PV, VALUKU);
	// Structural checks of the sizes luekentat computed (no hard-coded
	// field sums): Hk/HkDat.cpp:137 and :176-177.
	REQUIRE(kilpparam.vatpsize > 0);
	REQUIRE(kilpparam.kilppvtpsize == kilpparam.kilppvtpsize0 + (VALUKU + 2) * kilpparam.vatpsize);
	REQUIRE(kilpparam.kilprecsize == kilpparam.kilprecsize0 + N_PV * kilpparam.kilppvtpsize);
}

static std::string sizeDetail()
{
	return tp::fmt("n_pv=%d valuku=%d kilprecsize0=%d kilppvtpsize0=%d vatpsize=%d "
		"kilppvtpsize=%d kilprecsize=%d KILPBUFSIZE=%d", kilpparam.n_pv, kilpparam.valuku,
		kilpparam.kilprecsize0, kilpparam.kilppvtpsize0, kilpparam.vatpsize,
		kilpparam.kilppvtpsize, kilpparam.kilprecsize, (int) KILPBUFSIZE);
}

// (a) Correct: the record of an accepted configuration fits KILPBUFSIZE.
// Defect: kilprecsize > KILPBUFSIZE for n_pv N_PV, valuku VALUKU.
TEST_CASE("H-041a HK record size vs KILPBUFSIZE at shipped limits")
{
	setMaxStages();
	bool observed = kilpparam.kilprecsize > KILPBUFSIZE;
	tp::reportResult("H-041", "record-larger-than-kilpbufsize", observed, sizeDetail());
}

// (b3) The production pack() (Hk/HkDat.cpp:424-430) is run twice into a heap
// buffer pre-filled with two different patterns. Bytes equal in both runs
// were written by pack. The test shows that pack writes exactly
// kilprecsize bytes, i.e. beyond KILPBUFSIZE, the size of the stack buffer
// that write() (:583), read() (:565) and addfrec (:629) pass to it.
// Correct: pack writes at most KILPBUFSIZE bytes (or the configuration is
// refused). Deterministic; no crash.
TEST_CASE("H-041b3 HK pack writes past KILPBUFSIZE (heap guard)")
{
	setMaxStages();
	kilptietue *k = new kilptietue;   // after n_pv / valuku are final (Q34)
	k->nollaa();
	const int size = kilpparam.kilprecsize;
	const int total = KILPBUFSIZE + 4096;
	REQUIRE(size < total);
	std::vector<unsigned char> buf(total), a(total), b(total);
	memset(&buf[0], 0xA5, total);
	k->pack((char *) &buf[0]);
	a = buf;
	memset(&buf[0], 0x5A, total);
	k->pack((char *) &buf[0]);
	b = buf;
	int lastWritten = -1;
	int writtenBeyond = 0;
	for (int i = 0; i < total; i++) {
		if (a[i] == b[i]) {
			lastWritten = i;
			if (i >= KILPBUFSIZE)
				writtenBeyond++;
		}
	}
	// Precondition: pack writes exactly [0, kilprecsize) and nothing after.
	bool exact = true;
	for (int i = 0; i < total; i++) {
		bool written = a[i] == b[i];
		if (written != (i < size)) {
			exact = false;
			break;
		}
	}
	REQUIRE(exact);
	bool observed = size > KILPBUFSIZE && writtenBeyond > 0;
	tp::reportResult("H-041", "pack-writes-past-kilpbufsize", observed,
		sizeDetail() + tp::fmt("; pack wrote bytes [0,%d), %d bytes at or after offset %d",
			lastWritten + 1, writtenBeyond, (int) KILPBUFSIZE));
}

#ifdef __SANITIZE_ADDRESS__
// (b2) AddressSanitizer build only. The production kilptietue::write(d, 0)
// (Hk/HkDat.cpp:581-589) packs the record into its stack buffer
// char buf[KILPBUFSIZE]. ASan must report a stack-buffer-overflow WRITE on
// variable 'buf' of size KILPBUFSIZE in frame kilptietue::write. The report
// callback prints the TPRESULT; the runner checks the report itself.
// write() is called through a volatile member pointer so that whole
// program optimisation cannot inline it into this test.
TEST_CASE("H-041b2 HK write overflows its stack buffer (ASan)")
{
	setMaxStages();
	tph::makeEmptyKilpDat();
	kilptietue *k = new kilptietue;
	k->nollaa();
	int (kilptietue::*volatile wr)(int, int) = &kilptietue::write;
	static const char *const expect[] = { "stack-buffer-overflow", "WRITE of size", "'buf'",
		"kilptietue::write", 0 };
	tp::info(sizeDetail());
	tp::armCrash("H-041", "write-stack-buffer-overflow", "asan", expect);
	(k->*wr)(1, 0);
	tp::disarmCrash();
	// Survived: no overflow of write's stack buffer was seen. Reported as
	// observed=0 (XPASS, never accepted); the detail says whether the record
	// would still exceed KILPBUFSIZE (e.g. buffer moved or resized by a fix).
	tp::reportResult("H-041", "write-stack-buffer-overflow", false,
		sizeDetail() + "; no ASan report from kilptietue::write");
}

// (b4) C-11 stage 4, method C (testaus.md section 19). The write path of
// the black-box run: kilptietue::addfrec (Hk/HkDat.cpp:626-636) packs the
// record into char buf[KILPBUFSIZE] before addrec writes it to KILP.DAT.
// Sizes as in data/hk/h041_v220.xml / h041_v221.xml: n_pv 5, valuku 220
// (record 10000 bytes, fits exactly) and 221 (10040, 40 bytes too many).
// Fixture as H-031: empty KILP.DAT, indexes and kilparr from the
// production teejarj(false).
static void addfrecFixture(int valuku, int expectSize)
{
	REQUIRE(tp::sandboxOk());
	tph::initBase();
	REQUIRE(KILPBUFSIZE == 10000);
	maxkilpno = 100;
	sarjaluku = 0;
	nsarjayhd = 0;
	emitfl = 0;
	k_pv = 0;
	tph::setStages(5, valuku);
	REQUIRE(kilpparam.kilprecsize == expectSize);
	tph::makeEmptyKilpDat();
	REQUIRE(teejarj(false) == 0);
	REQUIRE(kilparr != 0);
	tp::info(sizeDetail() + tp::fmt("; maxrec=%d", (int) maxrec));
}

// Control: at valuku 220 the record fits; addfrec runs without an ASan
// report and the file holds the header record plus one record.
TEST_CASE("H-041b4 control: HK addfrec at valuku 220 (ASan)")
{
	addfrecFixture(220, 10000);
	kilptietue *k = new kilptietue;
	k->nollaa();
	void (kilptietue::*volatile add)(int *) = &kilptietue::addfrec;
	int d = -1;
	(k->*add)(&d);
	tp::info(tp::fmt("d=%d numrec=%d", d, (int) datf2.numrec));
	CHECK(d >= 1);
	closefile(&datf2);
	long long size = tp::fileSize("KILP.DAT");
	tp::info(tp::fmt("KILP.DAT size=%lld", size));
	CHECK(size == 2 * 10000);
}

// Defect: at valuku 221 ASan must report a stack-buffer-overflow WRITE on
// variable 'buf' (KILPBUFSIZE bytes) in frame kilptietue::addfrec.
TEST_CASE("H-041b4 HK addfrec overflows its stack buffer at valuku 221 (ASan)")
{
	addfrecFixture(221, 10040);
	kilptietue *k = new kilptietue;
	k->nollaa();
	void (kilptietue::*volatile add)(int *) = &kilptietue::addfrec;
	static const char *const expect[] = { "stack-buffer-overflow", "WRITE of size", "'buf'",
		"kilptietue::addfrec", 0 };
	tp::armCrash("H-041", "addfrec-stack-buffer-overflow", "asan", expect);
	int d = -1;
	(k->*add)(&d);
	tp::disarmCrash();
	tp::reportResult("H-041", "addfrec-stack-buffer-overflow", false,
		sizeDetail() + "; no ASan report from kilptietue::addfrec");
}
#endif

// ---------------------------------------------------------------- H-031

// Console vaihdavaihe (Hk/HkIx.cpp:1855-2005). Fixture: empty KILP.DAT,
// indexes built by the production teejarj(false), one open link.
static void stageChangeFixture()
{
	REQUIRE(tp::sandboxOk());
	tph::initBase();
	kilpparam.n_pv_akt = 2;
	tph::setStages(2, 10);
	maxkilpno = 100;
	sarjaluku = 0;
	nsarjayhd = 0;
	emitfl = 0;
	vaihevalinta = 0;
	k_pv = 0;
	arv_pv = 0;
	tph::makeEmptyKilpDat();
	REQUIRE(teejarj(false) == 0);
	maxyhteys = 1;
	comopen[0] = 1;
	keyclose[0] = 0;
	lah_alku[0] = 0;
	lah_vaihto[0] = 0;
	REQUIRE(vaiheenvaihto == false);
}

// Control: in a fresh process an allowed first change (empty queue) goes
// through: k_pv becomes 1 and the flag is cleared again (:1995). Shows that
// the allowed path runs in this fixture, so a difference in the defect test
// is due to the flag.
TEST_CASE("H-031 control: allowed stage change proceeds")
{
	stageChangeFixture();
	cjseur[0] = 0;
	cjens[0] = 0;
	REQUIRE(lahettamatta(0) == 0);
	int r = vaihdavaihe(1, 0);
	tp::info(tp::fmt("r=%d k_pv=%d arv_pv=%d vaiheenvaihto=%d comopen0=%d lah_alku0=%d ui=%d", r, k_pv,
		arv_pv, vaiheenvaihto ? 1 : 0, comopen[0], lah_alku[0], (int) tp::uiMessages().size()));
	CHECK(r == 0);
	CHECK(k_pv == 1);
	CHECK(arv_pv == 1);
	CHECK(vaiheenvaihto == false);
	CHECK(comopen[0] == 1);
	CHECK(lah_alku[0] == 1);
	CHECK(tp::lockFreeForOtherThread(&tall_CriticalSection) == 1);
	CHECK(tp::lockFreeForOtherThread(&ajat_CriticalSection) == 1);
	CHECK(tp::lockFreeForOtherThread(&emit_CriticalSection) == 1);
}

// Defect: a change refused because of unsent messages (:1870-1874) leaves
// vaiheenvaihto set, so a later change that is allowed (queue empty)
// returns at :1868-1869 without doing anything. Correct: the later change
// proceeds as in the control.
TEST_CASE("H-031 refused stage change blocks a later allowed change")
{
	stageChangeFixture();
	cjseur[0] = 1;
	cjens[0] = 0;
	REQUIRE(lahettamatta(0) == 1);
	size_t m0 = tp::uiMessages().size();
	int r1 = vaihdavaihe(1, 0);
	REQUIRE(r1 == 1);                         // refused
	REQUIRE(k_pv == 0);
	REQUIRE(tp::uiMessages().size() == m0 + 1);  // the refusal message
	bool flagAfterRefusal = vaiheenvaihto;

	cjens[0] = cjseur[0];                     // queue now empty: allowed
	REQUIRE(lahettamatta(0) == 0);
	size_t m1 = tp::uiMessages().size();
	int r2 = vaihdavaihe(1, 0);
	bool nothingDone = r2 == 0 && k_pv == 0 && arv_pv == 0 && lah_alku[0] == 0 &&
		tp::uiMessages().size() == m1;
	bool observed = flagAfterRefusal && vaiheenvaihto && nothingDone;
	tp::reportResult("H-031", "refused-change-blocks-later-change", observed,
		tp::fmt("refused: r1=%d flag_after=%d; later allowed call: r2=%d k_pv=%d arv_pv=%d "
			"vaiheenvaihto=%d lah_alku0=%d new_messages=%d (control: k_pv becomes 1)",
			r1, flagAfterRefusal ? 1 : 0, r2, k_pv, arv_pv, vaiheenvaihto ? 1 : 0, lah_alku[0],
			(int) (tp::uiMessages().size() - m1)));
}


// ---------------------------------------------------------------- SportIdent finish field
// Finish unit in finish mode (the finish is stored in the finish field of the card, row 240 of
// siEmitLeimat, with no code): tarkista and e_maaliaika (Hk/HkEmit.cpp) read the row 240 as a
// punch of the finish control of the course (maalilaji > 1). Card 579671 of the SI Config log
// 2026-12-20, course H21E of the test folder: controls 32, 33 and the finish control 900 whose
// unit code is 100.
extern ekditp *kuvio;
extern INT nkuvio;

static ratatp g_rata;
static ekditp g_kuvio[8];

static void setupSiRata(int maalilaji, int withFinish)
{
	tph::initBase();
	tph::setStages(1, 10);
	memset(&g_rata, 0, sizeof(g_rata));
	wcscpy(g_rata.tunnus, L"H21E");
	g_rata.rastikoodi[0] = 32;
	g_rata.rastikoodi[1] = 33;
	g_rata.rastiluku = 2;
	if (withFinish) {
		g_rata.rastikoodi[2] = 900;
		g_rata.rastiluku = 3;
		}
	g_rata.maalilaji = maalilaji;
	g_rata.ennakko = -1;
	g_kuvio[0].rasti = 32; g_kuvio[0].koodi = 32;
	g_kuvio[1].rasti = 33; g_kuvio[1].koodi = 33;
	g_kuvio[2].rasti = 900; g_kuvio[2].koodi = 100;
	kuvio = g_kuvio;
	nkuvio = 3;
	rata = &g_rata;
	nrata = 1;
	wcscpy(Sarjat[0].rata[0], L"H21E");
	k_pv = 0;
}

// Start 23:00:34, 32 at 23:01:01, 33 at 23:01:26, finish field 23:01:53, read 23:03:00.
// Rows as siEmitLeimat makes them (seconds from the start): 32 @27, 33 @52, finish field
// 240 @79, reader 250 @146.
static void siCard579671(emittp *em, int row240, int punch100)
{
	int n = 1;

	memset(em, 0, sizeof(*em));
	em->package = EMITPKG_SPORTIDENT + 1;
	em->badge = 579671;
	em->time = 83000L * 10L;
	em->ctrlcode[n] = 32;  em->ctrltime[n++] = 27;
	em->ctrlcode[n] = 33;  em->ctrltime[n++] = 52;
	if (punch100) {
		em->ctrlcode[n] = 100; em->ctrltime[n++] = 79;
		}
	if (row240) {
		em->ctrlcode[n] = 240; em->ctrltime[n++] = 79;
		}
	em->ctrlcode[n] = 250; em->ctrltime[n] = 146;
}

static INT32 siMaali(void)
{
	return (INT32) (SEK*(83000L - 146L + 79L));
}

TEST_CASE("SI finish field HK: row 240 is the finish control and the finish time")
{
	emittp em;
	kilptietue kilp;
	INT idx = 0;

	setupSiRata(4, 1);
	siCard579671(&em, 1, 0);
	CHECK(tarkista(&em, &idx, 1, 0) == 0);
	CHECK(e_maaliaika(&em, &kilp, 0) == siMaali());
}

TEST_CASE("SI second card HK: a second-card record keeps the SportIdent rules")
{
	emittp em;
	kilptietue kilp;
	INT idx = 0;

	setupSiRata(4, 1);
	siCard579671(&em, 1, 0);
	em.package |= EMIT_TOINEN_TIETUE;   // stored as the second card (issue #95)
	CHECK(ON_SPORTIDENT_EM(&em));
	CHECK(tarkista(&em, &idx, 1, 0) == 0);
	CHECK(e_maaliaika(&em, &kilp, 0) == siMaali());
}

TEST_CASE("SI finish field HK: no finish field leaves the finish control missing")
{
	emittp em;
	kilptietue kilp;
	INT idx = 0;

	setupSiRata(4, 1);
	siCard579671(&em, 0, 0);
	CHECK(tarkista(&em, &idx, 1, 0) != 0);
	CHECK(e_maaliaika(&em, &kilp, 0) == TMAALI0);
}

TEST_CASE("SI finish field HK: a punch of the finish control wins over row 240")
{
	emittp em;
	kilptietue kilp;
	INT idx = 0;

	setupSiRata(4, 1);
	siCard579671(&em, 1, 1);
	em.ctrltime[4] = 80;                                // the finish field a second later
	CHECK(tarkista(&em, &idx, 1, 0) == 0);
	CHECK(e_maaliaika(&em, &kilp, 0) == siMaali());
}

TEST_CASE("SI finish field HK: without a finish unit (maalilaji 1) row 240 is not used")
{
	emittp em;
	kilptietue kilp;
	INT idx = 0;

	setupSiRata(1, 0);
	siCard579671(&em, 1, 0);
	CHECK(tarkista(&em, &idx, 1, 0) == 0);
	CHECK(e_maaliaika(&em, &kilp, 0) != siMaali());
}

TEST_CASE("SI finish field HK: EMIT card is not affected")
{
	emittp em;
	kilptietue kilp;
	INT idx = 0;

	setupSiRata(4, 1);
	siCard579671(&em, 1, 0);
	em.package = 0;
	CHECK(tarkista(&em, &idx, 1, 0) != 0);
	CHECK(e_maaliaika(&em, &kilp, 0) == TMAALI0);
}

// Six real cards of 2026-12-20 (SI Config log, raw bytes in Tests/fixtures/SiRealCards20261220.h):
// start station code 31, controls 32 and 33, finish station code 100. Through the production
// tulkSI and siEmitLeimat to the card of the program; the course is H21E (32, 33 and the finish
// control 900 with the unit code 100). The finish station in finish mode gives the finish field
// of the card (row 240), the finish time is the finish time of the card.
static void siRealEmit(const SiRealCard20261220 *c, emittp *em)
{
	unsigned char buf[640], cc[50];
	UINT16 ct[50];
	SIResultTp result;
	long lukuaika;
	int i, lkja = 0, buflen;

	memset(buf, c->type == 5 ? 0 : 0xEE, sizeof(buf));
	memcpy(buf, c->raw, c->len);
	buflen = (c->type == 5) ? (int) sizeof(SI5tp) : c->len;
	// the read moment in BIOS ticks like SIt of lue_SI (needed by SI5 for morning/afternoon)
	tulkSI((char *) buf, &result, (INT32) ((c->readH*3600L + c->readM*60L + c->readS) * 1573040.0 / 86400.0 + 0.5),
		c->type, buflen, 0);
	REQUIRE(result.start == c->start);
	result.lukija = (INT32) ((c->readH*3600L + c->readM*60L + c->readS) * 10L);
	siEmitLeimat(&result, 0, cc, ct, 50, &lukuaika);
	memset(em, 0, sizeof(*em));
	em->package = EMITPKG_SPORTIDENT + 1;
	em->badge = c->badge;
	for (i = 0; i < 50; i++) {
		em->ctrlcode[i] = cc[i];
		em->ctrltime[i] = ct[i];
		if (cc[i] == 250)
			lkja = i;
		}
	REQUIRE(lkja > 0);
	// the read moment as the program has it: the start plus the reader row
	em->time = (INT32) (10L * (c->start + ct[lkja]));
}

TEST_CASE("SI real cards 20261220 HK: finish field of six cards is the finish control and time")
{
	int k;

	for (k = 0; k < 6; k++) {
		const SiRealCard20261220 *c = &siRealCards20261220[k];
		emittp em;
		kilptietue kilp;
		INT idx = 0;

		INFO("badge " << c->badge);
		setupSiRata(4, 1);
		siRealEmit(c, &em);
		CHECK(tarkista(&em, &idx, 1, 0) == 0);
		CHECK(e_maaliaika(&em, &kilp, 0) == SEK*c->finish);
		}
}

TEST_CASE("SI finish field HK: the view shows the code of the finish control of the course")
{
	emittp em;

	setupSiRata(4, 1);
	siCard579671(&em, 1, 0);
	// row 240 read as the finish control (interpretation = rastiluku): the unit code 100
	CHECK(emitNaytaKoodi(&em, &g_rata, 240, g_rata.rastiluku) == 100);
	// not the finish control, not row 240, no finish unit (maalilaji 1) or not SportIdent: as is
	CHECK(emitNaytaKoodi(&em, &g_rata, 240, 1) == 0);
	CHECK(emitNaytaKoodi(&em, &g_rata, 32, g_rata.rastiluku) == 0);
	g_rata.maalilaji = 1;
	CHECK(emitNaytaKoodi(&em, &g_rata, 240, g_rata.rastiluku) == 0);
	g_rata.maalilaji = 4;
	em.package = 0;
	CHECK(emitNaytaKoodi(&em, &g_rata, 240, g_rata.rastiluku) == 0);
}

TEST_CASE("SI finish field HK: the finish field is stored as the finish control of the course")
{
	emittp em;
	kilptietue kilp;
	INT idx = 0;

	setupSiRata(4, 1);
	siCard579671(&em, 1, 0);
	CHECK(emitMaaliKoodiRadalle(&em, &g_rata) == 1);
	CHECK((int) em.ctrlcode[3] == 100);                // the unit code of the finish control
	CHECK((int) em.ctrlcode[4] == 250);                // the reader row is not changed
	CHECK(tarkista(&em, &idx, 1, 0) == 0);             // now a normal punch of the finish control
	CHECK(e_maaliaika(&em, &kilp, 0) == siMaali());
	CHECK(emitMaaliKoodiRadalle(&em, &g_rata) == 0);   // no row 240 any more

	// nothing to change: no finish unit (maalilaji 1), not SportIdent, a punch of the finish control
	setupSiRata(1, 0);
	siCard579671(&em, 1, 0);
	CHECK(emitMaaliKoodiRadalle(&em, &g_rata) == 0);
	CHECK((int) em.ctrlcode[3] == 240);
	setupSiRata(4, 1);
	siCard579671(&em, 1, 0);
	em.package = 0;
	CHECK(emitMaaliKoodiRadalle(&em, &g_rata) == 0);
	siCard579671(&em, 1, 1);
	CHECK(emitMaaliKoodiRadalle(&em, &g_rata) == 0);
	CHECK((int) em.ctrlcode[4] == 240);
}

// Six real cards of 2026-12-22 (SI Config log, raw bytes in Tests/fixtures/SiRealCards20261222.h):
// the course H21E is 32, 33 and 100; the cards have an extra control 31, a missing 32, 33 and 32 in
// the wrong order or 32 twice, and the finish station in control mode (the punch 100). tarkista
// gives 0 only when all controls are found in the order of the course (extra punches are allowed).
static void siErrEmit(const SiErrCard20261222 *c, emittp *em)
{
	unsigned char buf[640], cc[50];
	UINT16 ct[50];
	SIResultTp result;
	long lukuaika;
	int i, lkja = 0, buflen;

	memset(buf, c->type == 5 ? 0 : 0xEE, sizeof(buf));
	memcpy(buf, c->raw, c->len);
	buflen = (c->type == 5) ? (int) sizeof(SI5tp) : c->len;
	tulkSI((char *) buf, &result, (INT32) ((c->readH*3600L + c->readM*60L + c->readS) * 1573040.0 / 86400.0 + 0.5),
		c->type, buflen, 0);
	REQUIRE(result.check == c->zero);
	result.lukija = (INT32) ((c->readH*3600L + c->readM*60L + c->readS) * 10L);
	siEmitLeimat(&result, 0, cc, ct, 50, &lukuaika);
	memset(em, 0, sizeof(*em));
	em->package = EMITPKG_SPORTIDENT + 1;
	em->badge = c->badge;
	for (i = 0; i < 50; i++) {
		em->ctrlcode[i] = cc[i];
		em->ctrltime[i] = ct[i];
		if (cc[i] == 250)
			lkja = i;
		}
	REQUIRE(lkja > 0);
	em->time = (INT32) (10L * (c->zero + ct[lkja]));
}

TEST_CASE("SI real cards 20261222 HK: extra missing and wrong order controls of six cards")
{
	int k;

	for (k = 0; k < 6; k++) {
		const SiErrCard20261222 *c = &siErrCards20261222[k];
		emittp em;
		kilptietue kilp;
		INT idx = 0;

		INFO("badge " << c->badge);
		setupSiRata(4, 1);
		siErrEmit(c, &em);
		CHECK(tarkista(&em, &idx, 1, 0) == c->tarkista);
		// the finish station is in control mode: the finish time is the punch 100, the last one
		CHECK(e_maaliaika(&em, &kilp, 0) == SEK*c->time[c->n-1]);
		}
}

// Real cards of 2026-12-22 10:49 (raw bytes in Tests/fixtures/SiRealCards20261222B.h): the course H21E (32 33 and
// the finish control 100) and after the finish punch an extra punch of the control 240 (a code of the reader
// range). The extra punch changes nothing: the check, the finish time and the reader row are as for the same
// card without it (siX...b).
INT haelukija(emittp *em);

static void siExtraEmit(const unsigned char *raw, const SiExtraCard20261222 *c, emittp *em, int finishField)
{
	unsigned char buf[640], cc[50];
	UINT16 ct[50];
	SIResultTp result;
	long lukuaika;
	int i, lkja = 0, buflen;

	memset(buf, c->type == 5 ? 0 : 0xEE, sizeof(buf));
	memcpy(buf, raw, c->len);
	buflen = (c->type == 5) ? (int) sizeof(SI5tp) : c->len;
	tulkSI((char *) buf, &result, (INT32) ((c->readH*3600L + c->readM*60L + c->readS) * 1573040.0 / 86400.0 + 0.5),
		c->type, buflen, 0);
	if (finishField)
		result.finish = c->zero + 6000;                   // a finish field after the last punch
	result.lukija = (INT32) ((c->readH*3600L + c->readM*60L + c->readS) * 10L);
	siEmitLeimat(&result, 0, cc, ct, 50, &lukuaika);
	memset(em, 0, sizeof(*em));
	em->package = EMITPKG_SPORTIDENT + 1;
	em->badge = c->badge;
	for (i = 0; i < 50; i++) {
		em->ctrlcode[i] = cc[i];
		em->ctrltime[i] = ct[i];
		if (cc[i] == 250)
			lkja = i;
		}
	REQUIRE(lkja > 0);
	em->time = (INT32) (10L * (c->zero + ct[lkja]));
}

TEST_CASE("SI real cards 20261222B HK: an extra punch of the control 240 changes nothing")
{
	int k;

	for (k = 0; k < 3; k++) {
		const SiExtraCard20261222 *c = &siExtraCards20261222[k];
		emittp a, b, f, g;
		kilptietue kilp;
		INT idxa = 0, idxb = 0, idxf = 0, idxg = 0;

		INFO("badge " << c->badge);
		setupSiRata(4, 1);
		siExtraEmit(c->raw, c, &a, 0);       // with the extra punch
		siExtraEmit(c->base, c, &b, 0);      // the same card without it
		CHECK(tarkista(&a, &idxa, 1, 0) == tarkista(&b, &idxb, 1, 0));
		CHECK(e_maaliaika(&a, &kilp, 0) == e_maaliaika(&b, &kilp, 0));
		CHECK(haelukija(&a) == haelukija(&b) + 1);       // the reader row is found, one row later
		CHECK((int) a.ctrlcode[haelukija(&a)] == 250);

		// with the finish field of a finish unit in finish mode before the reader row
		siExtraEmit(c->raw, c, &f, 1);
		siExtraEmit(c->base, c, &g, 1);
		CHECK(tarkista(&f, &idxf, 1, 0) == tarkista(&g, &idxg, 1, 0));
		CHECK(e_maaliaika(&f, &kilp, 0) == e_maaliaika(&g, &kilp, 0));
		CHECK(haelukija(&f) == haelukija(&g) + 1);
		}
}

// Real cards with many punches (Tests/fixtures/SiRealCards20261222C.h) on a long course: the controls 31..76
// (53 once, the cards have it twice) and the finish control 100. Only 47 punches of a card are kept, so the
// long cards pass this course and fail 32..77 (a course of MAXNRASTI entries: H-184 below).
// The SI5 card (36 punches) and the SI8 card (30) do not have all the controls. The SI5 card also gets no
// finish time, see TulkSITest.cpp.
static ekditp g_bigKuvio[64];

static void siBigRata(int firstControl, kilptietue *kilp, int controls = 46)
{
	int i, n = 0, nk = 0;

	setupSiRata(4, 1);
	(void) kilp;
	for (i = firstControl; i < firstControl+controls; i++) {
		g_rata.rastikoodi[n++] = i;
		g_bigKuvio[nk].rasti = i; g_bigKuvio[nk++].koodi = i;
		}
	g_rata.rastikoodi[n++] = 900;
	g_bigKuvio[nk].rasti = 900; g_bigKuvio[nk++].koodi = 100;
	g_rata.rastiluku = n;
	kuvio = g_bigKuvio;
	nkuvio = nk;
}

static void siBigEmit(const SiBigCard20261222 *c, emittp *em)
{
	unsigned char buf[640], cc[50];
	UINT16 ct[50];
	SIResultTp result;
	long lukuaika;
	int i, lkja = 0, buflen;

	memset(buf, c->type == 5 ? 0 : 0xEE, sizeof(buf));
	memcpy(buf, c->raw, c->len);
	buflen = (c->type == 5) ? (int) sizeof(SI5tp) : c->len;
	tulkSI((char *) buf, &result, (INT32) ((c->readH*3600L + c->readM*60L + c->readS) * 1573040.0 / 86400.0 + 0.5),
		c->type, buflen, 0);
	result.lukija = (INT32) ((c->readH*3600L + c->readM*60L + c->readS) * 10L);
	siEmitLeimat(&result, 0, cc, ct, 50, &lukuaika);
	memset(em, 0, sizeof(*em));
	em->package = EMITPKG_SPORTIDENT + 1;
	em->badge = c->badge;
	for (i = 0; i < 50; i++) {
		em->ctrlcode[i] = cc[i];
		em->ctrltime[i] = ct[i];
		if (cc[i] == 250)
			lkja = i;
		}
	REQUIRE(lkja > 0);
	em->time = (INT32) (10L * (c->zero + ct[lkja]));
}

TEST_CASE("SI real cards 20261222C HK: a long course and the same length shifted by one control")
{
	int k;

	for (k = 0; k < 6; k++) {
		const SiBigCard20261222 *c = &siBigCards20261222[k];
		int allControls = c->n > 47;
		emittp em;
		kilptietue kilp;
		INT idx = 0;

		INFO("badge " << c->badge);
		siBigEmit(c, &em);
		siBigRata(31, &kilp);                      // 31..76 and the finish
		CHECK((tarkista(&em, &idx, 1, 0) == 0) == (allControls != 0));
		if (c->type != 5)
			CHECK(e_maaliaika(&em, &kilp, 0) == (INT32) (SEK*c->finish));
		else
			CHECK(e_maaliaika(&em, &kilp, 0) == TMAALI0);
		idx = 0;
		siBigRata(32, &kilp);                      // 32..77: 77 is not among the kept punches
		CHECK(tarkista(&em, &idx, 1, 0) != 0);
		}
}

// H-184: tarkista needs one place in oikeat[] after the last course entry (the reader row). A course of
// MAXNRASTI entries, the most the course loader accepts, wrote past the array.
TEST_CASE("H-184 HK: a course of MAXNRASTI entries stays inside oikeat")
{
	int k;

	for (k = 0; k < 6; k++) {
		const SiBigCard20261222 *c = &siBigCards20261222[k];
		emittp em;
		kilptietue kilp;
		INT idx = 0;

		INFO("badge " << c->badge);
		siBigEmit(c, &em);
		siBigRata(31, &kilp, MAXNRASTI-1);                // and the finish: MAXNRASTI entries
		REQUIRE(g_rata.rastiluku == MAXNRASTI);
		CHECK(tarkista(&em, &idx, 1, 0) != 0);           // no card has all of these controls stored
		}
}
