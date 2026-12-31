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

// Relay core component tests: H-025 (combufsize lacks the packet header)
// and H-042 (XML leg and split counts are not clamped).
// Plans: doc/arkkitehtuuri/testaus.md, sections 5.3 and 5.4.
// Run only through Tests/run_core_tests.py (one process per test case).

// Standard and helper headers first: Juk/VDef.h:29 defines __fastcall away,
// which breaks C++ standard headers included after it.
#include "../doctest.h"
#include "../fixtures/TpCore.h"
#include <process.h>
#include <stddef.h>
#include <io.h>
#include "VDeclare.h"
#include "../fixtures/VFixture.h"
#include "sitypes.h"
#include "SITulkinta.h"
#include "../fixtures/SiRealCards20261220.h"
#include "../fixtures/SiRealCards20261222.h"
#include "../fixtures/SiRealCards20261222B.h"
#include "../fixtures/SiRealCards20261222C.h"

// Defined in Juk/VCom.cpp / Tp/TpComY.cpp / Juk/VInit.cpp, not in headers.
extern int class_len[];
extern int combufsize;
void init_class_len(void);
void tallSRRleima(int r_no, const unsigned char *data, int dlen);   // Tp/TpLaitteet.cpp
int opencomfile(int vaihto);
void buflah(int cn, combufrec *obuf);
int luesarjat(void);

// Number of packet classes, Juk/VCom.cpp:75 (N_CLASS is local to that file).
static const int TP_N_CLASS = 15;

// Bytes before the data union d in a combufrec: lahetetty 4, portti 2,
// so/id/iid 3, pkgclass 1, len 2, checksum 2 (Juk/VDef.h:1165-1171).
static int headerSize()
{
	return (int) offsetof(combufrec, d);
}

static int largestClass()
{
	int best = 0;
	for (int i = 1; i < TP_N_CLASS; i++)
		if (class_len[i] > class_len[best])
			best = i;
	return best;
}

// ---------------------------------------------------------------- H-025

// (a) Sizes. Correct behaviour (as in HK, Hk/HkCom32.cpp:1095-1105): every
// packet incl. its 14-byte header fits in combufsize. Defect mechanism:
// combufsize == max(class_len), i.e. the header was left out
// (Juk/VCom.cpp:1236-1240).
TEST_CASE("H-025a relay combufsize vs header plus largest class")
{
	REQUIRE(tp::sandboxOk());
	tpv::initBase();
	REQUIRE(headerSize() == 14);

	const int nosList[2] = { 4, MAXOSUUSLUKU };
	bool mechanismAll = true;
	std::string detail;
	for (int k = 0; k < 2; k++) {
		kilpparam.n_os = nosList[k];
		init_class_len();
		int big = largestClass();
		int maxLen = class_len[big];
		REQUIRE(maxLen > 0);
		int need = headerSize() + maxLen;
		bool missingHeader = (combufsize == maxLen) && (combufsize < need);
		mechanismAll = mechanismAll && missingHeader;
		detail += tp::fmt("n_os=%d: combufsize=%d largest class=%d len=%d header+len=%d; ",
			nosList[k], combufsize, big, maxLen, need);
		// Correct behaviour would hold for every class.
		for (int i = 0; i < TP_N_CLASS; i++)
			if (combufsize < headerSize() + class_len[i])
				detail += tp::fmt("class %d does not fit; ", i);
	}
	tp::reportResult("H-025", "combufsize-excludes-header", mechanismAll, detail);
}

// (b) Disk queue. For one configuration: two packets of the largest class
// are queued with the production buflah() into a fresh queue file in the
// sandbox (obfilename, as production does). Returns true when the defect
// mechanism is seen: the slot stride is combufsize, so the last
// (header + len - combufsize) bytes of each packet are not stored; the file
// position where they belong is the start of the next slot. The tail is
// not overwritten, only never written.
static bool diskQueueCase(int nos, const wchar_t *wname, const char *name, std::string &detail)
{
	kilpparam.n_os = nos;
	init_class_len();
	const int big = largestClass();
	const int len = class_len[big];
	const int hdr = headerSize();
	const int full = hdr + len;
	REQUIRE(len > 0);
	REQUIRE(tp::fileSize(name) == -1);   // an existing file would prompt

	wcscpy(obfilename, wname);
	levypusk = 1;
	maxyhteys = 1;
	cjseur[0] = 0;
	cjens[0] = 0;
	kirjheti = 0;
	obfile = -1;
	REQUIRE(opencomfile(0) == 1);
	REQUIRE(obfile >= 0);
	REQUIRE(tp::fileSize(name) == (long long) maxyhteys * combufsize);
	size_t uiBefore = tp::uiMessages().size();

	// Buffers are larger than both full and combufsize so that buflah()
	// can read combufsize bytes and the test can hold the whole packet.
	const int bufLen = (full > combufsize ? full : combufsize) + 64;
	std::vector<unsigned char> p1(bufLen, 0), p2(bufLen, 0);
	combufrec *c1 = (combufrec *) &p1[0];
	combufrec *c2 = (combufrec *) &p2[0];
	c1->pkgclass = c2->pkgclass = (UCHAR) big;
	c1->len = c2->len = (UINT16) len;
	c1->so = c2->so = 1;
	c1->id = 1;
	c2->id = 2;
	for (int i = 0; i < len; i++) {
		p1[hdr + i] = (unsigned char) (0x11 + i * 7);
		p2[hdr + i] = (unsigned char) (0xC3 - i * 5);
	}
	buflah(0, c1);
	buflah(0, c2);
	REQUIRE(cjseur[0] == 2);
	REQUIRE(tp::uiMessages().size() == uiBefore);  // no write error reported
	_close(obfile);
	obfile = -1;

	const long long stride = combufsize;
	const long long pos1 = (1LL * maxyhteys + 0) * stride;   // slot of packet 1
	const long long pos2 = (2LL * maxyhteys + 0) * stride;   // slot of packet 2
	const long long fsize = tp::fileSize(name);
	// Header row + two packet slots, each exactly one stride.
	REQUIRE(fsize == 3 * stride);
	const size_t pre = (size_t) (stride < full ? stride : full);
	std::vector<unsigned char> f1(full, 0), f2(full, 0);
	size_t n1 = tp::readAt(name, pos1, &f1[0], full);
	size_t n2 = tp::readAt(name, pos2, &f2[0], full);

	// Precondition: what was written is the packet prefix (buflah sets
	// lahetetty to 0, which it already is).
	REQUIRE(n1 >= pre);
	REQUIRE(n2 >= pre);
	REQUIRE(memcmp(&f1[0], &p1[0], pre) == 0);
	REQUIRE(memcmp(&f2[0], &p2[0], pre) == 0);

	bool whole1 = n1 == (size_t) full && memcmp(&f1[0], &p1[0], full) == 0;
	long long lost = full - stride;
	bool tailIsNextSlot = lost > 0 &&
		memcmp(&f1[(size_t) stride], &p2[0], (size_t) lost) == 0;
	detail += tp::fmt("n_os=%d class=%d len=%d header=%d packet=%d stride(combufsize)=%lld "
		"bytes_not_stored=%lld file_size=%lld (=3 strides) slot1_whole=%d "
		"slot1_tail_position_holds_slot2_header=%d; ", nos, big, len, hdr, full, stride,
		lost > 0 ? lost : 0, fsize, whole1 ? 1 : 0, tailIsNextSlot ? 1 : 0);
	return !whole1 && lost > 0 && tailIsNextSlot;
}

// Two configurations: n_os 4 (largest class EMITVA, sent only with the
// LAHEMVA setting) and n_os MAXOSUUSLUKU (largest class YHTEISLAHTOT).
// Correct behaviour: each slot holds header + len bytes of the packet.
TEST_CASE("H-025b relay disk queue stores whole packet")
{
	REQUIRE(tp::sandboxOk());
	tpv::initBase();
	std::string detail;
	bool o1 = diskQueueCase(4, L"COMFILE4.DAT", "COMFILE4.DAT", detail);
	bool o2 = diskQueueCase(MAXOSUUSLUKU, L"COMFILE.DAT", "COMFILE.DAT", detail);
	tp::reportResult("H-025", "disk-slot-truncates-packet", o1 && o2, detail);
}

// ---------------------------------------------------------------- H-042

// Control: the data path works for a file inside the compile-time limits,
// so a rejection of the over-limit file cannot be a fixture error.
TEST_CASE("H-042 control: in-limit KilpSrj.xml is read")
{
	REQUIRE(tp::sandboxOk());
	tpv::initBase();
	REQUIRE(tp::fileSize("KilpSrj.xml") > 0);
	wcscpy(sarjaxmlfname, L"KilpSrj.xml");
	int r = luesarjat();
	tp::info(tp::fmt("luesarjat=%d n_os=%d valuku=%d n_os_akt=%d sarjaluku=%d ui=%d",
		r, kilpparam.n_os, kilpparam.valuku, kilpparam.n_os_akt, sarjaluku,
		(int) tp::uiMessages().size()));
	CHECK(r == 0);
	CHECK(kilpparam.n_os == MAXOSUUSLUKU);
	CHECK(kilpparam.valuku == VAIKALUKU);
	CHECK(kilpparam.n_os_akt == MAXOSUUSLUKU);
	CHECK(tp::uiMessages().empty());
}

// Over-limit file: Legs = LegCount = MAXOSUUSLUKU+1, Intermediaries =
// VAIKALUKU+1 (data/juk/h042_over_limit.xml). Correct behaviour: the file is
// rejected (non-zero return) or the values are clamped. Defect mechanism:
// luesarjat() returns 0 and kilpparam holds values above the compile-time
// array sizes (Juk/VXml.cpp:442, :445, :482).
TEST_CASE("H-042 relay XML counts above compile-time limits")
{
	REQUIRE(tp::sandboxOk());
	tpv::initBase();
	REQUIRE(tp::fileSize("KilpSrj.xml") > 0);
	wcscpy(sarjaxmlfname, L"KilpSrj.xml");
	int r = luesarjat();
	bool over = kilpparam.n_os > MAXOSUUSLUKU || kilpparam.n_os_akt > MAXOSUUSLUKU ||
		kilpparam.valuku > VAIKALUKU;
	bool exact = kilpparam.n_os == MAXOSUUSLUKU + 1 && kilpparam.n_os_akt == MAXOSUUSLUKU + 1 &&
		kilpparam.valuku == VAIKALUKU + 1;
	// observed only if accepted AND the stored values are the file values.
	bool observed = r == 0 && over && exact;
	// Record size the start-up would derive next (Juk/VInit.cpp:2661-2662),
	// compared with the compile-time buffer size; reported only.
	tpv::computeRecordSizes();
	tp::reportResult("H-042", "xml-counts-not-clamped", observed,
		tp::fmt("luesarjat=%d n_os=%d (max %d) n_os_akt=%d valuku=%d (max %d) ui_messages=%d; "
			"derived kilprecsize=%d vs KILPRECSIZE=%d (overflow itself not run)",
			r, kilpparam.n_os, MAXOSUUSLUKU, kilpparam.n_os_akt, kilpparam.valuku, VAIKALUKU,
			(int) tp::uiMessages().size(), (int) kilpparam.kilprecsize, (int) KILPRECSIZE));
}


// ---------------------------------------------------------------- SportIdent finish field
// As the HK tests above: tarkista and e_maaliaika (Juk/VEmit.cpp) read row 240 (the finish
// field of the card) as a punch of the finish control of the course (maalilaji > 1).
extern ekditp *kuvio;
extern INT nkuvio;

static ratatp g_rata;
static ekditp g_kuvio[8];

static void setupSiRata(int maalilaji, int withFinish, kilptietue *kilp)
{
	tpv::initBase();
	tpv::computeRecordSizes();
	memset(&g_rata, 0, sizeof(g_rata));
	wcscpy(g_rata.tunnus, L"H21E");
	strcpy(g_rata.rata, "H21E");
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
	strcpy(kilp->ostiet[0].hajonta, "H21E");
}

static void siCard579671(emittp *em, int row240, int punch100)
{
	int n = 1;

	memset(em, 0, sizeof(*em));
	em->package = EMITPKG_SPORTIDENT + 1;
	em->badge = 579671;
	em->osuus = 0;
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

// The relay e_maaliaika folds the time into -12 h .. +12 h.
static INT32 siMaali(void)
{
	return (INT32) ((SEK*(83000L - 146L + 79L) + 36*TUNTI) % (24*TUNTI) - 12*TUNTI);
}

TEST_CASE("SI finish field relay: row 240 is the finish control and the finish time")
{
	emittp em;
	kilptietue kilp;

	setupSiRata(4, 1, &kilp);
	siCard579671(&em, 1, 0);
	CHECK(tarkista(&em, &kilp, 0, 0, 0) == 0);
	CHECK(e_maaliaika(&em, &kilp, 0) == siMaali());
}

TEST_CASE("SI second card relay: a second-card record keeps the SportIdent rules")
{
	emittp em;
	kilptietue kilp;

	setupSiRata(4, 1, &kilp);
	siCard579671(&em, 1, 0);
	em.package |= EMIT_TOINEN_TIETUE;   // stored as the second card (issue #95)
	CHECK(ON_SPORTIDENT_EM(&em));
	CHECK(tarkista(&em, &kilp, 0, 0, 0) == 0);
	CHECK(e_maaliaika(&em, &kilp, 0) == siMaali());
}

TEST_CASE("SI finish field relay: no finish field leaves the finish control missing")
{
	emittp em;
	kilptietue kilp;

	setupSiRata(4, 1, &kilp);
	siCard579671(&em, 0, 0);
	CHECK(tarkista(&em, &kilp, 0, 0, 0) != 0);
	CHECK(e_maaliaika(&em, &kilp, 0) == TMAALI0);
}

TEST_CASE("SI finish field relay: a punch of the finish control wins over row 240")
{
	emittp em;
	kilptietue kilp;

	setupSiRata(4, 1, &kilp);
	siCard579671(&em, 1, 1);
	em.ctrltime[4] = 80;                                // the finish field a second later
	CHECK(tarkista(&em, &kilp, 0, 0, 0) == 0);
	CHECK(e_maaliaika(&em, &kilp, 0) == siMaali());
}

TEST_CASE("SI finish field relay: without a finish unit (maalilaji 1) row 240 is not used")
{
	emittp em;
	kilptietue kilp;

	setupSiRata(1, 0, &kilp);
	siCard579671(&em, 1, 0);
	CHECK(tarkista(&em, &kilp, 0, 0, 0) == 0);
	CHECK(e_maaliaika(&em, &kilp, 0) != siMaali());
}

TEST_CASE("SI finish field relay: EMIT card is not affected")
{
	emittp em;
	kilptietue kilp;

	setupSiRata(4, 1, &kilp);
	siCard579671(&em, 1, 0);
	em.package = 0;
	CHECK(tarkista(&em, &kilp, 0, 0, 0) != 0);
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

TEST_CASE("SI real cards 20261220 relay: finish field of six cards is the finish control and time")
{
	int k;

	for (k = 0; k < 6; k++) {
		const SiRealCard20261220 *c = &siRealCards20261220[k];
		emittp em;
		kilptietue kilp;

		INFO("badge " << c->badge);
		setupSiRata(4, 1, &kilp);
		siRealEmit(c, &em);
		CHECK(tarkista(&em, &kilp, 0, 0, 0) == 0);
		CHECK(e_maaliaika(&em, &kilp, 0) == (INT32) ((SEK*c->finish + 36*TUNTI) % (24*TUNTI) - 12*TUNTI));
		}
}

TEST_CASE("SI finish field relay: the view shows the code of the finish control of the course")
{
	emittp em;
	kilptietue kilp;

	setupSiRata(4, 1, &kilp);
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

TEST_CASE("SI finish field relay: the finish field is stored as the finish control of the course")
{
	emittp em;
	kilptietue kilp;

	setupSiRata(4, 1, &kilp);
	siCard579671(&em, 1, 0);
	CHECK(emitMaaliKoodiRadalle(&em, &g_rata) == 1);
	CHECK((int) em.ctrlcode[3] == 100);                // the unit code of the finish control
	CHECK((int) em.ctrlcode[4] == 250);                // the reader row is not changed
	CHECK(tarkista(&em, &kilp, 0, 0, 0) == 0);             // now a normal punch of the finish control
	CHECK(e_maaliaika(&em, &kilp, 0) == siMaali());
	CHECK(emitMaaliKoodiRadalle(&em, &g_rata) == 0);   // no row 240 any more

	// nothing to change: no finish unit (maalilaji 1), not SportIdent, a punch of the finish control
	setupSiRata(1, 0, &kilp);
	siCard579671(&em, 1, 0);
	CHECK(emitMaaliKoodiRadalle(&em, &g_rata) == 0);
	CHECK((int) em.ctrlcode[3] == 240);
	setupSiRata(4, 1, &kilp);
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

TEST_CASE("SI real cards 20261222 relay: extra missing and wrong order controls of six cards")
{
	int k;

	for (k = 0; k < 6; k++) {
		const SiErrCard20261222 *c = &siErrCards20261222[k];
		emittp em;
		kilptietue kilp;

		INFO("badge " << c->badge);
		setupSiRata(4, 1, &kilp);
		siErrEmit(c, &em);
		CHECK(tarkista(&em, &kilp, 0, 0, 0) == c->tarkista);
		CHECK(e_maaliaika(&em, &kilp, 0) == (INT32) ((SEK*c->time[c->n-1] + 36*TUNTI) % (24*TUNTI) - 12*TUNTI));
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

TEST_CASE("SI real cards 20261222B relay: an extra punch of the control 240 changes nothing")
{
	int k;

	for (k = 0; k < 3; k++) {
		const SiExtraCard20261222 *c = &siExtraCards20261222[k];
		emittp a, b, f, g;
		kilptietue kilp;

		INFO("badge " << c->badge);
		setupSiRata(4, 1, &kilp);
		siExtraEmit(c->raw, c, &a, 0);       // with the extra punch
		siExtraEmit(c->base, c, &b, 0);      // the same card without it
		CHECK(tarkista(&a, &kilp, 0, 0, 0) == tarkista(&b, &kilp, 0, 0, 0));
		CHECK(e_maaliaika(&a, &kilp, 0) == e_maaliaika(&b, &kilp, 0));
		CHECK(haelukija(&a) == haelukija(&b) + 1);       // the reader row is found, one row later
		CHECK((int) a.ctrlcode[haelukija(&a)] == 250);

		// with the finish field of a finish unit in finish mode before the reader row
		siExtraEmit(c->raw, c, &f, 1);
		siExtraEmit(c->base, c, &g, 1);
		CHECK(tarkista(&f, &kilp, 0, 0, 0) == tarkista(&g, &kilp, 0, 0, 0));
		CHECK(e_maaliaika(&f, &kilp, 0) == e_maaliaika(&g, &kilp, 0));
		CHECK(haelukija(&f) == haelukija(&g) + 1);
		}
}

// Real cards with many punches (Tests/fixtures/SiRealCards20261222C.h) on a long course: the controls 31..76
// (53 once, the cards have it twice) and the finish control 100. Only 47 punches of a card are kept, so the
// long cards pass this course and fail 32..77 (a course of MAXNRASTI entries: H-184 below).
// The SI5 card (36 punches) and the SI8 card (30) do not have all the controls. All of them, also the
// SI5 card with punches without a time, get their finish time.
static ekditp g_bigKuvio[64];

static void siBigRata(int firstControl, kilptietue *kilp, int controls = 46)
{
	int i, n = 0, nk = 0;

	setupSiRata(4, 1, kilp);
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

TEST_CASE("SI real cards 20261222C relay: a long course and the same length shifted by one control")
{
	int k;

	for (k = 0; k < 6; k++) {
		const SiBigCard20261222 *c = &siBigCards20261222[k];
		int allControls = c->n > 47;
		emittp em;
		kilptietue kilp;

		INFO("badge " << c->badge);
		siBigEmit(c, &em);
		siBigRata(31, &kilp);                      // 31..76 and the finish
		CHECK((tarkista(&em, &kilp, 0, 0, 0) == 0) == (allControls != 0));
		CHECK(e_maaliaika(&em, &kilp, 0) == (INT32) ((SEK*c->finish + 36*TUNTI) % (24*TUNTI) - 12*TUNTI));
		siBigRata(32, &kilp);                      // 32..77: 77 is not among the kept punches
		CHECK(tarkista(&em, &kilp, 0, 0, 0) != 0);
		}
}

// H-184: tarkista needs one place in oikeat[] after the last course entry (the reader row). A course of
// MAXNRASTI entries, the most the course loader accepts, wrote past the array.
TEST_CASE("H-184 relay: a course of MAXNRASTI entries stays inside oikeat")
{
	int k;

	for (k = 0; k < 6; k++) {
		const SiBigCard20261222 *c = &siBigCards20261222[k];
		emittp em;
		kilptietue kilp;

		INFO("badge " << c->badge);
		siBigEmit(c, &em);
		siBigRata(31, &kilp, MAXNRASTI-1);                // and the finish: MAXNRASTI entries
		REQUIRE(g_rata.rastiluku == MAXNRASTI);
		CHECK(tarkista(&em, &kilp, 0, 0, 0) != 0);           // no card has all of these controls stored
		}
}
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <string>
#include <vector>

void initindex(void);
void vapautaemitmuisti(bool vapautarata, bool vapautaleimat, bool vapautalainaemit, bool vapautaanal);
INT lue_toinen_badge(emittp *em2, INT kno, INT os, INT *uusipos, INT rekisteroi, wchar_t *msg);
extern ekditp *kuvio;
extern INT nkuvio;

static const int B1 = 100100, B2 = 200200;

static emittp vkortti(int badge, int mask, int luettu)
{
	emittp em;
	em.nollaa();
	em.kilpno = 12;
	em.osuus = 0;
	em.badge = badge;
	em.badge0 = badge;
	em.time = luettu;
	em.maali = TMAALI0 / KSEK;
	em.kirjaus = TMAALI0 / KSEK;
	int j = 1;
	for (int i = 0; i < 5; i++)
		if (mask & (1 << i)) {
			em.ctrlcode[j] = (UCHAR) (31 + i);
			em.ctrltime[j++] = (UINT16) (100 * (i + 1));
			}
	em.ctrlcode[j] = 250;
	em.ctrltime[j] = 2000;
	return(em);
}

static std::string vnyk()
{
	emittp em;
	char b[40];
	if (getem(&em, 12, 0) < 0) return "none";
	std::string s = em.badge == B1 ? "Badge1:" : "Badge2:";
	for (int i = 1; i < 50; i++)
		if (em.ctrlcode[i] && em.ctrlcode[i] != 250) { sprintf(b, " %d", em.ctrlcode[i] - 30); s += b; }
	return s;
}

static void vtyhjaa()
{
	_chsize(emitfile, 0);
	emithead = emithead2 = 0;
	vapautaemitmuisti(false, false, false, false);
	for (int i = 0; i < 12; i++) emitjarr[0][i] = -1;
}

static void vuudelleen()
{
	fclose(femitfile);
	femitfile = NULL;
	vapautaemitmuisti(false, false, false, false);
	for (int i = 0; i < 12; i++) emitjarr[0][i] = -1;
	REQUIRE(lueemitfile() == 0);
}

// Relay leg with both badges of one team registered and a six control course. The sixth control
// is on neither card, so the result of the leg is never recalculated.
static void vleg()
{
	REQUIRE(tp::sandboxOk());
	tpv::initBase();
	kilpparam.n_os = kilpparam.n_os_akt = kilpparam.osuusluku = 1;
	kilpparam.valuku = 1;
	tpv::computeRecordSizes();
	kilpparam.kaksibadge = 1;
	loki = 0;
	emitfl = 1;
	minkilpno = 1;
	maxkilpno = 100;
	kilpnoix = (int *) malloc(101 * sizeof(int));
	for (int i = 0; i < 101; i++) kilpnoix[i] = -1;
	Sarjat[0].osuusluku = 1;
	Sarjat[0].valuku[0] = 0;
	initindex();
	kilparr = (char *) calloc(4, kilpparam.kilprecsize);
	datf2.numrec = 2;
	{
		kilptietue k;
		k.nollaa();
		k.kilpno = 12;
		k.sarja = 0;
		k.ostiet[0].badge[0] = B1;
		k.ostiet[0].badge[1] = B2;
		strcpy(k.ostiet[0].hajonta, "R1");
		k.pack(kilparr + kilpparam.kilprecsize);
	}
	REQUIRE(setpos(12, 1) == 1);
	nrata = 1;
	rata = (ratatp *) calloc(1, sizeof(ratatp));
	strcpy(rata[0].rata, "R1");
	wcscpy(rata[0].tunnus, L"R1");
	rata[0].rastiluku = 6;
	nkuvio = 6;
	kuvio = (ekditp *) calloc(nkuvio, sizeof(ekditp));
	for (int i = 0; i < 6; i++) {
		rata[0].rastikoodi[i] = 31 + i;
		kuvio[i].rasti = 31 + i;
		kuvio[i].koodi = 31 + i;
		}
	bdg_kno[0] = (bdg_kno_tp *) calloc(4, sizeof(bdg_kno_tp));
	bdg_kno[1] = (bdg_kno_tp *) calloc(4, sizeof(bdg_kno_tp));
	bdg_kno[0][0].badge = B1;
	bdg_kno[0][0].kilpno = 12;
	bdg_kno[1][0].badge = B2;
	bdg_kno[1][0].kilpno = 12;
	nbadge[0] = nbadge[1] = 1;
	REQUIRE(bdg2kno(B1, NULL) == 12);
	emitjarr[0] = (INT *) malloc(12 * sizeof(INT));
	ntulost[0] = 1;						// no question when the emit file is read
	wcscpy(emitfname, L"EMIT.DAT");
	emitfile = _wopen(emitfname, _O_RDWR | _O_CREAT | _O_BINARY, _S_IREAD | _S_IWRITE);
	REQUIRE(emitfile >= 0);
	femitfile = _wfdopen(emitfile, L"r+b");
	setvbuf(femitfile, NULL, _IONBF, 0);
	ProsEmitOn = true;

}

// Reads the first card, then offers the second card to the same leg as the reading station does.
// Returns the records of the emit file and the active record in asema.
static std::vector<emittp> vluenta(bool badge2Ensin, int m1, int m2, std::string &asema)
{
	static int aika = 1000;

	vtyhjaa();
	aika += 2;
	emittp a = vkortti(badge2Ensin ? B2 : B1, m1, aika);
	addem(&a, 0);
	emittp b = vkortti(badge2Ensin ? B1 : B2, m2, aika + 1);
	b.kilpno = 0;
	addem(&b, 0);
	emithead2 = emithead - 1;
	INT upos = emithead2;
	wchar_t msg[600] = L"";
	REQUIRE(lue_toinen_badge(&b, 12, 0, &upos, 0, msg) == 0);
	asema = vnyk();
	std::vector<emittp> t(emithead);
	for (int i = 0; i < emithead; i++)
		REQUIRE(lueem(&t[i], i) >= 0);
	return(t);
}

TEST_CASE("PR120V-1 relay active record after a reload")
{
	vleg();
	std::string asema;

	// A single read of the Badge2 card stays active
	vtyhjaa();
	emittp a = vkortti(B2, 3, 500);
	addem(&a, 0);
	CHECK(vnyk() == "Badge2: 1 2");
	vuudelleen();
	CHECK(vnyk() == "Badge2: 1 2");

	for (int badge2Ensin = 0; badge2Ensin < 2; badge2Ensin++) {
		CAPTURE(badge2Ensin);
		std::string ensin = badge2Ensin ? "Badge2:" : "Badge1:";
		// The second card adds controls: the merged record
		vluenta(badge2Ensin != 0, 3, 12, asema);
		CHECK(asema == ensin + " 1 2 3 4");
		vuudelleen();
		CHECK(vnyk() == asema);
		// The second card adds nothing: the first card
		vluenta(badge2Ensin != 0, 15, 3, asema);
		CHECK(asema == ensin + " 1 2 3 4");
		vuudelleen();
		CHECK(vnyk() == asema);
		}
}

TEST_CASE("PR120V-2 relay active record on a receiving station")
{
	vleg();
	std::string asema;

	for (int badge2Ensin = 0; badge2Ensin < 2; badge2Ensin++)
		for (int lisaa = 0; lisaa < 2; lisaa++) {
			CAPTURE(badge2Ensin);
			CAPTURE(lisaa);
			std::vector<emittp> t = vluenta(badge2Ensin != 0, lisaa ? 3 : 15, lisaa ? 12 : 3, asema);
			vtyhjaa();
			// Times shifted so that the records are not taken as repeats of the reading above
			for (size_t i = 0; i < t.size(); i++) {
				t[i].time += 1000000;
				addem(&t[i], 0);
				}
			CHECK(vnyk() == asema);
			}
}

#if defined(SPORTIDENT)
#include "SICenterJson.h"

void siParsePunch(SIPunchTp *pu);            // Juk/VIv.cpp

TEST_CASE("SI Center relay: a punch that no leg takes goes to the timing queue")
{
	vleg();
	kilptietue kilp;
	GETREC(&kilp, 1);
	kilp.setMaali(0, 0, 3600000);             // the leg has finished already
	kilp.pack(kilparr + kilpparam.kilprecsize);
	aikajono[0] = new aikajonotp(100);

	SIPunchTp pu;
	memset(&pu, 0, sizeof(pu));
	pu.id = 1;
	sprintf(pu.card, "%d", B1);
	strcpy(pu.type, "Finish");
	pu.time = 12*3600*1000LL;
	siParsePunch(&pu);

	CHECK(aikajono[0]->rwtime == 1);
}
// A radio punch (SRR dongle or online control) stores the same competition time
// as the other readers, also when the base hour is not 12.
TEST_CASE("SI radio relay: a punch is stored relative to the base hour")
{
	vleg();
	memset(emitjarr[0], 0xff, 12*sizeof(INT));   // no card read for any leg
	ToimintaTila = 1;                         // the fixture has no ranking lists
	t0 = 10;                                  // the base hour is not 12
	srrkorttiaika = 1;                        // the time of the message, not the clock
	aikajono[0] = new aikajonotp(100);

	// D3 data: control 31, card 200200, punch time 11:00:00 (39600 s = 0x9AB0)
	static const unsigned char d3[10] = {0, 31, 0, 2, 0, 200, 0, 0x9A, 0xB0, 0};
	tallSRRleima(0, d3, sizeof(d3));

	REQUIRE(aikajono[0]->rwtime == 1);
	aikatp row;
	gettm(0, &row, 0);
	CHECK(row.badge == 200200);
	// stored times are relative to the base hour
	CHECK(purajak(row.t) == (11 - 10) * 3600000L);
}
// A Center punch more than 12 h from the base hour is stored in the same
// -12 h .. +12 h range as the times of the other readers.
TEST_CASE("SI Center relay: a punch over 12 h from the base hour is wrapped")
{
	vleg();
	memset(emitjarr[0], 0xff, 12*sizeof(INT));   // no card read for any leg
	ToimintaTila = 1;                         // the fixture has no ranking lists
	t0 = 23;                                  // night event
	aikajono[0] = new aikajonotp(100);

	SIPunchTp pu;
	memset(&pu, 0, sizeof(pu));
	pu.id = 1;
	sprintf(pu.card, "%d", B1);
	strcpy(pu.type, "Finish");
	pu.time = 6*3600*1000LL;                  // 06:00 the next morning
	siParsePunch(&pu);

	REQUIRE(aikajono[0]->rwtime == 1);
	aikatp row;
	gettm(0, &row, 0);
	// 7 h after the base hour, as from the other readers - not -17 h
	CHECK(purajak(row.t) == 7 * 3600000L);
	kilptietue kilp;
	GETREC(&kilp, 1);
	CHECK(kilp.Maali(row.osuus, 0) == 7 * 3600000L);
}
bool siKasitteleVastaus(SIPunchTp *punches, int n, const wchar_t *avain);   // Juk/VIv.cpp

// A response that arrives while the program is closing is not
// processed and the cursor does not advance.
TEST_CASE("SI Center relay: a response arriving at exit is not processed")
{
	vleg();
	memset(emitjarr[0], 0xff, 12*sizeof(INT));   // no card read for any leg
	ToimintaTila = 1;                         // the fixture has no ranking lists
	aikajono[0] = new aikajonotp(100);
	SIPunchTp pu;
	memset(&pu, 0, sizeof(pu));
	pu.id = 7;
	sprintf(pu.card, "%d", B1);
	strcpy(pu.type, "Finish");
	pu.time = 12*3600*1000LL;
	siParam.afterId = 0;

	// the program is closing
	taustaon = 0;
	CHECK(!siKasitteleVastaus(&pu, 1, L"test"));
	CHECK(aikajono[0]->rwtime == 0);
	CHECK(siParam.afterId == 0);            // fetched again later
	taustaon = 1;
	CHECK(siKasitteleVastaus(&pu, 1, L"test"));
	CHECK(aikajono[0]->rwtime == 1);
	CHECK(siParam.afterId == 7);
}

// The storing thread of the next two tests.
static SIPunchTp siSaiePu[2];
static volatile LONG siSaieValmis;
static void siSaie(void *)
{
	siKasitteleVastaus(siSaiePu, 2, L"test");
	InterlockedExchange(&siSaieValmis, 1);
}

// Starts storing two punches (ids 7 and 8). The caller holds the queue
// lock, so the thread stops inside the first punch.
static void siKaynnistaSaie(void)
{
	memset(siSaiePu, 0, sizeof(siSaiePu));
	for (int i = 0; i < 2; i++) {
		siSaiePu[i].id = 7 + i;
		sprintf(siSaiePu[i].card, "%d", B1);
		strcpy(siSaiePu[i].type, "Finish");
		siSaiePu[i].time = 12*3600*1000LL;
	}
	siParam.afterId = 0;
	taustaon = 1;
	siSaieValmis = 0;
	_beginthread(siSaie, 0, NULL);
	Sleep(500);
}

static void siOdotaSaie(void)
{
	for (int i = 0; i < 100 && !siSaieValmis; i++)
		Sleep(50);
}

// Stopped in the middle of a response: the punch already stored is not fetched
// again (it could go to another stage), the other one is.
TEST_CASE("SI Center relay: a stopped response continues after the stored punch")
{
	vleg();
	memset(emitjarr[0], 0xff, 12*sizeof(INT));   // no card read for any leg
	ToimintaTila = 1;                         // the fixture has no ranking lists
	aikajono[0] = new aikajonotp(100);
	EnterCriticalSection(&ajat_CriticalSection);
	siKaynnistaSaie();
	taustaon = 0;
	LeaveCriticalSection(&ajat_CriticalSection);
	siCenterOdota();
	CHECK(aikajono[0]->rwtime == 1);
	CHECK(siParam.afterId == 7);
	siOdotaSaie();
	taustaon = 1;
}

// The wait at exit ends also when the storing thread is blocked, and that thread
// does not save its position afterwards.
TEST_CASE("SI Center relay: the wait at exit is limited")
{
	vleg();
	memset(emitjarr[0], 0xff, 12*sizeof(INT));   // no card read for any leg
	ToimintaTila = 1;                         // the fixture has no ranking lists
	aikajono[0] = new aikajonotp(100);
	EnterCriticalSection(&ajat_CriticalSection);
	siKaynnistaSaie();
	taustaon = 0;
	siCenterOdota();                          // would never return without a limit
	CHECK(siSaieValmis == 0);
	LeaveCriticalSection(&ajat_CriticalSection);
	siOdotaSaie();
	CHECK(siSaieValmis == 1);
	CHECK(siParam.afterId == 0);
	taustaon = 1;
}

// The SIGPRS lines of a file add up; a list that does not fit is reported and a
// number cut at the end of a line is not used.
void lue_parametrit(int argc, wchar_t *argv[], wchar_t *cfgflname);   // Juk/VInit.cpp

TEST_CASE("SI Center relay: SIGPRS lines of the configuration add up")
{
	FILE *f = fopen("sigprs.cfg", "wt");
	REQUIRE(f != NULL);
	fprintf(f, "SIGPRS1=9000001,9000002\nSIGPRS2=9000003\n");
	fclose(f);
	wchar_t a0[] = L"x", a1[] = L"CFG=sigprs.cfg", *argv[] = {a0, a1, NULL};
	size_t n0 = tp::uiMessages().size();
	lue_parametrit(2, argv, NULL);
	CHECK(wcscmp(siParam.sigprs, L"9000001,9000002,9000003") == 0);
	CHECK(tp::uiMessages().size() == n0);

	// 7 + 9*8 = 79 characters: over the length of a line
	f = fopen("sigprs.cfg", "wt");
	fprintf(f, "SIGPRS=9000001,9000002,9000003,9000004,9000005,9000006,9000007,9000008,9000009\n");
	fclose(f);
	lue_parametrit(2, argv, NULL);
	CHECK(wcscmp(siParam.sigprs,
		L"9000001,9000002,9000003,9000004,9000005,9000006,9000007,9000008") == 0);
	CHECK(tp::uiMessages().size() > n0);
}

// The message of an unknown card is shown after the punches are stored: an exit
// started from the message would otherwise wait for itself.
TEST_CASE("SI Center relay: unknown card message is shown after storing")
{
	vleg();
	memset(emitjarr[0], 0xff, 12*sizeof(INT));   // no card read for any leg
	ToimintaTila = 1;                         // the fixture has no ranking lists
	aikajono[0] = new aikajonotp(100);
	ilmtunt = 1;
	taustaon = 1;
	SIPunchTp pu;
	memset(&pu, 0, sizeof(pu));
	pu.id = 7;
	strcpy(pu.card, "99887766");
	strcpy(pu.type, "Finish");
	pu.time = 12*3600*1000LL;
	size_t n0 = tp::uiMessages().size();
	siParsePunch(&pu);
	CHECK(tp::uiMessages().size() == n0);
	siKasitteleVastaus(&pu, 0, L"test");
	CHECK(tp::uiMessages().size() == n0 + 1);
	siKasitteleVastaus(&pu, 1, L"test");
	CHECK(tp::uiMessages().size() == n0 + 2);
}
// A stored Center punch is also sent as a timing queue row. The receiving
// computer stores pyoristatls(purajak(row.t), 1) (Juk/VCom.cpp, tark_aika),
// so that value must equal the one kept by the computer that got the punch.
TEST_CASE("SI Center relay: sender and receiver keep the same finish time")
{
	vleg();
	kilpparam.pyor[1] = SEK/100;              // the program default
	memset(emitjarr[0], 0xff, 12*sizeof(INT));   // no card read for any leg
	ToimintaTila = 1;                         // the fixture has no ranking lists
	aikajono[0] = new aikajonotp(100);

	SIPunchTp pu;
	memset(&pu, 0, sizeof(pu));
	pu.id = 1;
	sprintf(pu.card, "%d", B1);
	strcpy(pu.type, "Finish");
	pu.time = 12*3600*1000LL + 1234;
	siParsePunch(&pu);

	REQUIRE(aikajono[0]->rwtime == 1);
	aikatp row;
	gettm(0, &row, 0);
	kilptietue kilp;
	GETREC(&kilp, 1);
	REQUIRE(row.piste == 0);
	REQUIRE(kilp.Maali(row.osuus, 0) != TMAALI0);
	CHECK(pyoristatls(purajak(row.t), 1) == kilp.Maali(row.osuus, 0));
}
#endif
