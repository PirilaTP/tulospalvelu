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

// Unit tests for the interpretation of all SportIdent card types
// (Tp/SITulkinta.cpp:tulkSI): SI5 (5), SI6 (6), SI9 (7), SI10/SI11 (8),
// SI8 (9), pCard (10), tCard (11), SI6 through the EXT protocol (12).
//
// t0 is always given here as 0: it affects only the lukija field
// (through t_time_l), not the badge/check/finish/start/cc/ct fields, which
// these tests check.
//
// SI5/SI6 are built as real SI5tp/SI6tp structs (not with hand-calculated
// byte offsets): these structs have no #pragma pack definition of their own,
// so the compiler may add padding to them. When the test sets the fields by name
// (tp.CN[0] = ...) and tulkSI reads the same struct members, both see
// the same - real - memory layout whatever the compiler. SI9/SI10-11/
// SI8/pCard/tCard, on the other hand, are the byte protocol of the EXT protocol: there
// hand-calculated byte offsets are the right way, because tulkSI itself reads them
// directly from the byte buffer and not through a struct.

#include <stdio.h>
#include <string.h>
#include <tptype.h>
#include <TpDef.h>
#include "sitypes.h"
#include "SITulkinta.h"
#include <stdlib.h>
#include "SICenterJson.h"
#include "doctest.h"
#include "fixtures/SiRealCards20261220.h"
#include "fixtures/SiRealCards20261222.h"
#include "fixtures/SiRealCards20261222B.h"
#include "fixtures/SiRealCards20261222C.h"

// Read moment in BIOS ticks like SIt of lue_SI (biostime, DAYTICKS = 1573040
// ticks/day). SI5 needs the read moment to infer morning/afternoon
// (see SITulkinta.cpp:tulkSI5Puolipaiva).
static INT32 siTics(int h, int m, int s)
{
	return (INT32) ((h*3600L + m*60L + s) * 1573040.0 / 86400.0 + 0.5);
}

// ===========================================================================
// SI5 (SItype == 5): legacy protocol, through the SI5tp struct.
// ===========================================================================

TEST_CASE("SI5: badge puretaan CN[0..1]:sta, CNS jatkaa sen yli 65535:n jos > 1")
{
	SI5tp tp;
	SIResultTp result;

	memset(&tp, 0, sizeof(tp));
	tp.CN[0] = 10; tp.CN[1] = 20; tp.CNS = 0;
	tulkSI((char *) &tp, &result, 0, 5, sizeof(tp), 0);
	CHECK(result.badge == 256L*10 + 20);
}

TEST_CASE("SI5: CNS > 1 lisaa CNS*100000 badgeen (SI5-sarjan jatko)")
{
	SI5tp tp;
	SIResultTp result;

	memset(&tp, 0, sizeof(tp));
	tp.CN[0] = 10; tp.CN[1] = 20; tp.CNS = 2;
	tulkSI((char *) &tp, &result, 0, 5, sizeof(tp), 0);
	CHECK(result.badge == 256L*10 + 20 + 2*100000L);
}

TEST_CASE("SI5: start/check/finish puretaan ST/CT/FT-kentista")
{
	SI5tp tp;
	SIResultTp result;

	memset(&tp, 0, sizeof(tp));
	tp.ST[0] = 11; tp.ST[1] = 0;   // 11*256 s
	tp.CT[0] = 12; tp.CT[1] = 0;
	tp.FT[0] = 13; tp.FT[1] = 0;
	tulkSI((char *) &tp, &result, siTics(1, 0, 0), 5, sizeof(tp), 0);  // read at 1.00

	CHECK(result.start  == 11L*256);
	CHECK(result.check  == 12L*256);
	CHECK(result.finish == 13L*256);
}

TEST_CASE("SI5: ensimmainen rastileima (row[0].c[0]) puretaan ja verrataan starttiin")
{
	SI5tp tp;
	SIResultTp result;

	memset(&tp, 0, sizeof(tp));
	tp.ST[0] = (char) (18000 >> 8); tp.ST[1] = (char) 18000;  // start 5 h (not 61166)
	tp.row[0].c[0].cc = 31;
	tp.row[0].c[0].ct[0] = 0; tp.row[0].c[0].ct[1] = 50;  // 50 s, hours before the start
	tulkSI((char *) &tp, &result, siTics(12, 30, 0), 5, sizeof(tp), 0);  // read at 12.30

	// hours before the start -> the next 12 h period
	CHECK((int) (unsigned char) result.cc[1] == 31);
	CHECK(result.ct[1] == 50L + 43200L);
}

// A real SI5 card (SIID 229401, from the SI Config log): the low byte of the badge 0xD9,
// punch times 0x84.., empty start/finish/check 0xEE-EE and unused
// punch places 00-EE-EE. Bytes >= 0x80 must be interpreted as unsigned
// whether or not the compiler's char is signed (HkKisaWin/bcc32c,
// g++) or not (ViestiWin, VS /J).
static void buildSI5_229401(SI5tp *tp)
{
	static const unsigned char punches[3][3] = {
		{31, 0x84, 0x2F}, {32, 0x84, 0x82}, {50, 0x8B, 0xC7} };
	int r, i;

	memset(tp, 0, sizeof(*tp));
	tp->CN[0] = (char) 0x72; tp->CN[1] = (char) 0xD9; tp->CNS = 2;
	tp->ST[0] = tp->ST[1] = (char) 0xEE;
	tp->FT[0] = tp->FT[1] = (char) 0xEE;
	tp->CT[0] = tp->CT[1] = (char) 0xEE;
	for (r = 0; r < 6; r++)
		for (i = 0; i < 5; i++) {
			tp->row[r].c[i].ct[0] = tp->row[r].c[i].ct[1] = (char) 0xEE;
			}
	for (i = 0; i < 3; i++) {
		tp->row[0].c[i].cc = (char) punches[i][0];
		tp->row[0].c[i].ct[0] = (char) punches[i][1];
		tp->row[0].c[i].ct[1] = (char) punches[i][2];
		}
}

TEST_CASE("SI5: tavut >= 0x80 tulkitaan etumerkittomina (oikea kortti 229401)")
{
	SI5tp tp;
	SIResultTp result;

	buildSI5_229401(&tp);
	tulkSI((char *) &tp, &result, siTics(9, 44, 27), 5, sizeof(tp), 0);  // read in the morning

	CHECK(result.badge == 229401L);
	CHECK(result.start == TMAALI0);    // 0xEEEE = no start
	CHECK(result.finish == TMAALI0);
	CHECK(result.check == TMAALI0);
	CHECK((int) (unsigned char) result.cc[1] == 31);
	CHECK(result.ct[1] == 33839L);     // 09:23:59
	CHECK((int) (unsigned char) result.cc[2] == 32);
	CHECK(result.ct[2] == 33922L);     // 09:25:22
	CHECK((int) (unsigned char) result.cc[3] == 50);
	CHECK(result.ct[3] == 35783L);     // 09:56:23
}

// SI5 has no morning/afternoon information: the punches of a card read in the afternoon
// are shifted by +12 h so that they are on the same scale as the read moment
// calculated from the PC clock (otherwise row 250 of HkIV.cpp would be 12 h off).
TEST_CASE("SI5: iltapaivalla luettu kortti -> leimat +12 h")
{
	SI5tp tp;
	SIResultTp result;

	buildSI5_229401(&tp);
	tulkSI((char *) &tp, &result, siTics(21, 44, 27), 5, sizeof(tp), 0);

	CHECK(result.ct[1] == 33839L + 43200L);   // 21:23:59
	CHECK(result.ct[2] == 33922L + 43200L);   // 21:25:22
	CHECK(result.ct[3] == 35783L + 43200L);   // 21:56:23
	CHECK(result.start == TMAALI0);           // empty ones stay empty
	CHECK(result.finish == TMAALI0);
	CHECK(result.ct[4] == 0L);                // unused ones are not shifted
}

TEST_CASE("SI5: puolipaivan paattely toimii myos t0 != 0 (viestin oletus t0=12)")
{
	SI5tp tp;
	SIResultTp result;

	buildSI5_229401(&tp);
	tulkSI((char *) &tp, &result, siTics(21, 44, 27), 5, sizeof(tp), 12);
	CHECK(result.ct[1] == 33839L + 43200L);

	tulkSI((char *) &tp, &result, siTics(9, 44, 27), 5, sizeof(tp), 12);
	CHECK(result.ct[1] == 33839L);
}

TEST_CASE("SI5: leima juuri ennen puoltayota, luku puolenyon jalkeen")
{
	// Card 11:50:00 (= 23:50:00), read at 00:10:00 -> punch 23:50:00.
	SI5tp tp;
	SIResultTp result;
	unsigned t = 11*3600 + 50*60;

	memset(&tp, 0, sizeof(tp));
	tp.ST[0] = tp.ST[1] = (char) 0xEE;
	tp.FT[0] = tp.FT[1] = (char) 0xEE;
	tp.CT[0] = tp.CT[1] = (char) 0xEE;
	tp.row[0].c[0].cc = 31;
	tp.row[0].c[0].ct[0] = (char) (t >> 8);
	tp.row[0].c[0].ct[1] = (char) t;
	tulkSI((char *) &tp, &result, siTics(0, 10, 0), 5, sizeof(tp), 0);

	CHECK(result.ct[1] == 23L*3600 + 50*60);

	// Punch 08:00, the card is read only at 15:00 (7 h later) -> 08:00,
	// not 20:00 (which would be closer to the read moment, but in the future).
	t = 8*3600;
	tp.row[0].c[0].ct[0] = (char) (t >> 8);
	tp.row[0].c[0].ct[1] = (char) t;
	tulkSI((char *) &tp, &result, siTics(15, 0, 0), 5, sizeof(tp), 0);
	CHECK(result.ct[1] == 8L*3600);
}

TEST_CASE("SI5: kayttamattomat leimapaikat (00-EE-EE) jaavat nollaksi")
{
	SI5tp tp;
	SIResultTp result;
	int i;

	buildSI5_229401(&tp);
	tulkSI((char *) &tp, &result, 0, 5, sizeof(tp), 0);

	for (i = 4; i <= 30; i++) {
		CHECK(result.cc[i] == 0);
		CHECK(result.ct[i] == 0L);
		}
}

TEST_CASE("SI5: myohemmat leimat kaannetaan +12h jos pienempia kuin edellinen")
{
	SI5tp tp;
	SIResultTp result;

	memset(&tp, 0, sizeof(tp));
	tp.row[0].c[0].cc = 31;
	tp.row[0].c[0].ct[0] = (char) (18000 >> 8); tp.row[0].c[0].ct[1] = (char) 18000;
	tp.row[0].c[1].cc = 32;
	tp.row[0].c[1].ct[0] = 0; tp.row[0].c[1].ct[1] = 100;  // ct[2] = 100, hours before ct[1]
	tulkSI((char *) &tp, &result, siTics(12, 30, 0), 5, sizeof(tp), 0);  // read at 12.30

	CHECK(result.ct[1] == 18000L);
	CHECK(result.ct[2] == 100L + 43200L);
}

TEST_CASE("SI5: row[r].ccx tallentuu cc[31+r]:hen")
{
	SI5tp tp;
	SIResultTp result;

	memset(&tp, 0, sizeof(tp));
	tp.row[2].ccx = 99;
	tulkSI((char *) &tp, &result, 0, 5, sizeof(tp), 0);
	CHECK((int) (unsigned char) result.cc[31+2] == 99);
}

// ===========================================================================
// SI6 (SItype == 6): legacy multi-block protocol, through the SI6tp struct.
// ===========================================================================

TEST_CASE("SI6: badge puretaan CN[0..3]:sta big-endian (4 tavua)")
{
	SI6tp tp;
	SIResultTp result;

	memset(&tp, 0, sizeof(tp));
	tp.CN[0] = 1; tp.CN[1] = 2; tp.CN[2] = 3; tp.CN[3] = 4;
	tulkSI((char *) &tp, &result, 0, 6, sizeof(tp), 0);
	CHECK(result.badge == ((1L*256+2)*256+3)*256+4);
}

TEST_CASE("SI6: start/check/finish puretaan PT-kentista, PTD-bitti 0 lisaa 12h")
{
	SI6tp tp;
	SIResultTp result;

	memset(&tp, 0, sizeof(tp));
	tp.st.PT[0]  = 0; tp.st.PT[1]  = 50; tp.st.PTD  = 1;  // 50 + 12h
	tp.chk.PT[0] = 0; tp.chk.PT[1] = 60; tp.chk.PTD = 0;  // 60, no wrap
	tp.fi.PT[0]  = 0; tp.fi.PT[1]  = 70; tp.fi.PTD  = 1;  // 70 + 12h
	tulkSI((char *) &tp, &result, 0, 6, sizeof(tp), 0);

	CHECK(result.start  == 50L + 43200L);
	CHECK(result.check  == 60L);
	CHECK(result.finish == 70L + 43200L);
}

TEST_CASE("SI6: ilman tarkastusleimaa (0xEEEE) nollausleima clr tulee check-kenttaan")
{
	SI6tp tp;
	SIResultTp result;

	memset(&tp, 0, sizeof(tp));
	tp.chk.PT[0] = tp.chk.PT[1] = (char) 0xEE; tp.chk.CN = (char) 0xEE;
	tp.clr.CN = (char) 0xFF;
	tp.clr.PT[0] = (char) 0x83; tp.clr.PT[1] = (char) 0xB3; tp.clr.PTD = 1;
	tulkSI((char *) &tp, &result, 0, 6, sizeof(tp), 0);

	CHECK(result.check == 0x83B3L + 43200L);   // 21:21:55
}

// pblk[0] and pblk[1] are two DIFFERENT 32-punch blocks (64 in total), not
// the same area twice. Earlier both wrote to the same
// cc[1..32]/ct[1..32] area, so pblk[1] overwrote pblk[0] -
// fixed (see case 6 of SITulkinta.cpp) so that they continue one after the other:
// pblk[0] -> cc[1..32], pblk[1] -> cc[33..64], CN=0xEE ends each
// block's list separately.
TEST_CASE("SI6: pblk[0] ja pblk[1] jatkuvat perakkain, ei ylikirjoita")
{
	SI6tp tp;
	SIResultTp result;

	memset(&tp, 0, sizeof(tp));
	tp.pblk[0].punch[0].CN = 31;
	tp.pblk[0].punch[0].PT[0] = 0; tp.pblk[0].punch[0].PT[1] = 10;
	memset(&tp.pblk[0].punch[1], 0xEE, sizeof(tp.pblk[0].punch[1]));   // only 1 punch in pblk[0]
	tp.pblk[1].punch[0].CN = 32;
	tp.pblk[1].punch[0].PT[0] = 0; tp.pblk[1].punch[0].PT[1] = 20;
	memset(&tp.pblk[1].punch[1], 0xEE, sizeof(tp.pblk[1].punch[1]));   // only 1 punch in pblk[1]
	tulkSI((char *) &tp, &result, 0, 6, sizeof(tp), 0);

	CHECK((int) (unsigned char) result.cc[1] == 31);
	CHECK(result.ct[1] == 10L);
	CHECK((int) (unsigned char) result.cc[2] == 32);
	CHECK(result.ct[2] == 20L);
}

// ===========================================================================
// Common helper functions for the SI9/SI10-11/SI8/pCard/tCard tests (EXT protocol,
// the part of tulkSI that indexes the byte buffer directly).
// ===========================================================================

// Builds a synthetic block of the EXT protocol (256 bytes by default,
// block0 + block1). The layout has been verified against real hardware/pcap:
//   [8]  PTD  [9]  CN   [10:12) time   -- Check punch
//   [12] PTD  [13] CN   [14:16) time   -- Start punch (CN=EE -> no start)
//   [16] PTD  [17] CN   [18:20) time   -- Finish punch
//   [20:24)   EE EE EE EE               -- not in use
//   [25:28)   SIID (3 bytes, big-endian)
//
// NOTE: the own comment of case 7 in SITulkinta.cpp described this order
// wrongly (it swapped the start and the "not in use" area) - that is
// only a comment and does not affect the run-time behaviour of the code, which this test
// follows.
static void buildBlock(unsigned char *b, int len, unsigned long siid)
{
	memset(b, 0xEE, len);  // CN=EE everywhere = "no punch" by default
	b[25] = (unsigned char) (siid >> 16);
	b[26] = (unsigned char) (siid >> 8);
	b[27] = (unsigned char) siid;
}

static void setPunch(unsigned char *b, int offs, unsigned char ptd, unsigned char cn, unsigned t)
{
	b[offs]   = ptd;
	b[offs+1] = cn;
	b[offs+2] = (unsigned char) (t >> 8);
	b[offs+3] = (unsigned char) t;
}

// ===========================================================================
// SI9 (SItype == 7): EXT protocol, split punches starting at byte 56, step 4.
// ===========================================================================

TEST_CASE("SI9: badge puretaan SIID:sta 3 tavusta big-endian")
{
	unsigned char buf[256];
	SIResultTp result;

	buildBlock(buf, 256, 1009090UL);
	tulkSI((char *) buf, &result, 0, 7, 256, 0);
	CHECK(result.badge == 1009090L);
}

TEST_CASE("SI9: check/finish/start puretaan kun CN != EE")
{
	unsigned char buf[256];
	SIResultTp result;

	buildBlock(buf, 256, 1009090UL);
	setPunch(buf, 8,  0, 200, 12*3600);   // check at 12:00:00
	setPunch(buf, 16, 0, 200, 13*3600);   // finish at 13:00:00
	setPunch(buf, 12, 0, 200, 11*3600);   // start at 11:00:00
	tulkSI((char *) buf, &result, 0, 7, 256, 0);

	CHECK(result.check  == 12*3600L);
	CHECK(result.finish == 13*3600L);
	CHECK(result.start  == 11*3600L);
}

TEST_CASE("SI9: CN=EE lahtotavussa tarkoittaa ettei lahtoa ole, arvo TMAALI0")
{
	unsigned char buf[256];
	SIResultTp result;

	buildBlock(buf, 256, 1009090UL);
	// setPunch is not called here for the start bytes -> CN stays 0xEE
	tulkSI((char *) buf, &result, 0, 7, 256, 0);
	CHECK(result.start == TMAALI0);
}

TEST_CASE("SI9: CN=EE check- ja maalitavussa tarkoittaa ettei arvoa ole, arvo TMAALI0")
{
	unsigned char buf[256];
	SIResultTp result;

	// Before this fix check/finish returned 0 (= midnight) with CN=EE,
	// which HkIV.cpp/VIv.cpp interpreted WRONGLY as a real finish time
	// (they compare only with TMAALI0, not with 0) - producing wrong
	// code-240 punches for cards that really had no finish.
	buildBlock(buf, 256, 1009090UL);
	tulkSI((char *) buf, &result, 0, 7, 256, 0);
	CHECK(result.check == TMAALI0);
	CHECK(result.finish == TMAALI0);
}

TEST_CASE("SI9: PTD-bitti 0 lisaa 12h (puolipaivan kaannos)")
{
	unsigned char buf[256];
	SIResultTp result;

	buildBlock(buf, 256, 1009090UL);
	setPunch(buf, 8, 1 /* PTD bit0 */, 200, 100);  // 100s + 12h
	tulkSI((char *) buf, &result, 0, 7, 256, 0);
	CHECK(result.check == 100L + 43200L);
}

TEST_CASE("SI9: valiaikaleimat luetaan tavusta 56 alkaen, CN=EE paattaa listan")
{
	unsigned char buf[256];
	SIResultTp result;

	buildBlock(buf, 256, 1009090UL);
	setPunch(buf, 56, 0, 31, 12*3600);       // 1st control: code 31, at 12:00:00
	setPunch(buf, 60, 0, 32, 12*3600+30);    // 2nd control: code 32, at 12:00:30
	// buf[64] stays 0xEE -> the list ends here
	tulkSI((char *) buf, &result, 0, 7, 256, 0);

	CHECK((int) (unsigned char) result.cc[1] == 31);
	CHECK(result.ct[1] == 12*3600L);
	CHECK((int) (unsigned char) result.cc[2] == 32);
	CHECK(result.ct[2] == 12*3600L+30);
}

TEST_CASE("SI9: a punch after midnight keeps the half-day of its PTD bit")
{
	unsigned char buf[256];
	SIResultTp result;

	buildBlock(buf, 256, 1009090UL);
	setPunch(buf, 12, 1, 200, 11*3600);      // start at 23:00:00
	setPunch(buf, 56, 0, 31, 1*3600);        // 1st control at 01:00:00 the next day
	tulkSI((char *) buf, &result, 0, 7, 256, 0);

	CHECK(result.start == 23*3600L);
	CHECK(result.ct[1] == 1*3600L);
}

// Documents an existing edge case: cc[]/ct[] has size 66 (indexes
// 0..65), but the loop allowed writing up to index 66 (r <= 66 after
// r had already been incremented). 50 split punches is the theoretical maximum
// of the 256-byte block of SI9 ((256-56)/4), so 66 is not
// reachable with SI9 - the purpose of this test is only to make sure the loop does not
// crash or overflow near the real maximum of the block.
TEST_CASE("SI9: cc/ct-taulukot eivat ylivuoda lohkon todellisessa maksimissa")
{
	unsigned char buf[256];
	SIResultTp result;
	int i;

	buildBlock(buf, 256, 1009090UL);
	for (i = 0; i < 50 && 56 + i*4 + 3 < 256; i++)
		setPunch(buf, 56 + i*4, 0, (unsigned char) (33 + (i % 200)), 12*3600 + i);
	tulkSI((char *) buf, &result, 0, 7, 256, 0);
	// No crash / no overflow; the last punch that fits is stored correctly.
	CHECK((int) (unsigned char) result.cc[1] == 33);
}

// ===========================================================================
// SI10/SI11 (SItype == 8): EXT protocol, split punches starting at byte 128,
// continuing in additional blocks up to buflen (256-640 bytes).
// ===========================================================================

TEST_CASE("SI10/11: header (badge/check/finish/start) sama kuin SI9:lla")
{
	unsigned char buf[256];
	SIResultTp result;

	buildBlock(buf, 256, 7000000UL);
	setPunch(buf, 8,  0, 200, 12*3600);
	setPunch(buf, 16, 0, 200, 13*3600);
	setPunch(buf, 12, 0, 200, 11*3600);   // start at 11:00:00
	tulkSI((char *) buf, &result, 0, 8, 256, 0);

	CHECK(result.badge  == 7000000L);
	CHECK(result.check  == 12*3600L);
	CHECK(result.finish == 13*3600L);
	CHECK(result.start  == 11*3600L);
}

TEST_CASE("SI10/11: valiaikaleimat alkavat tavusta 128, ei 56:sta kuten SI9:lla")
{
	unsigned char buf[256];
	SIResultTp result;

	buildBlock(buf, 256, 7000000UL);
	setPunch(buf, 56, 0, 99, 1*3600);   // data at the place of SI9 must NOT show
	setPunch(buf, 128, 0, 31, 12*3600); // the real 1st control with SI10/11
	tulkSI((char *) buf, &result, 0, 8, 256, 0);

	CHECK((int) (unsigned char) result.cc[1] == 31);
	CHECK(result.ct[1] == 12*3600L);
}

TEST_CASE("SI10/11: leimat jatkuvat lisalohkoissa buflen:iin asti (640 tavua, 4 lohkoa)")
{
	unsigned char buf[640];
	SIResultTp result;

	int i;

	// The loop scans every 4-byte place i=128,132,136,... continuously
	// and stops at the first CN=EE, so the punches must be filled
	// WITHOUT BREAKS - it is not enough to set one per 128-byte block leaving
	// 0xEE gaps in between (the loop would stop right after the first punch
	// into the gap after it).
	buildBlock(buf, 640, 7000000UL);
	for (i = 128; i + 3 < 512; i += 4)
		setPunch(buf, i, 0, (unsigned char) (40 + ((i-128)/4) % 100), 10*3600 + (i-128)/4);
	tulkSI((char *) buf, &result, 0, 8, 640, 0);

	// r=1 -> i=128 (block 4, the first)
	CHECK((int) (unsigned char) result.cc[1] == 40);
	// r=33 -> i=128+4*32=256 (the first of block 5)
	CHECK((int) (unsigned char) result.cc[33] == 40+32);
	CHECK(result.ct[33] == 10*3600L + 32);
	// r=65 -> i=128+4*64=384 (the first of block 6)
	CHECK((int) (unsigned char) result.cc[65] == 40+64);
	CHECK(result.ct[65] == 10*3600L + 64);
}

TEST_CASE("SI10/11: buflen rajaa lukua - 256-tavuinen puskuri ei lue lohkoa 5:ta")
{
	unsigned char buf[640];
	SIResultTp result;

	buildBlock(buf, 640, 7000000UL);
	setPunch(buf, 128, 0, 31, 10*3600);
	setPunch(buf, 256, 0, 32, 11*3600);  // this is outside buflen=256
	tulkSI((char *) buf, &result, 0, 8, 256, 0);  // buflen=256!

	CHECK((int) (unsigned char) result.cc[1] == 31);
	// result is the own memory of tulkSI (zeroed with memset(result,0,...) at the start),
	// not the input buffer, so an unread place is 0 - not the 0xEE fill of the input buffer.
	CHECK((int) (unsigned char) result.cc[2] == 0);
}

// ===========================================================================
// SI8 (SItype == 9): EXT protocol, split punches starting at byte 136.
// ===========================================================================

TEST_CASE("SI8: header sama kuin SI9:lla, leimat alkavat tavusta 136")
{
	unsigned char buf[256];
	SIResultTp result;

	buildBlock(buf, 256, 2000000UL);
	setPunch(buf, 8, 0, 200, 12*3600);
	setPunch(buf, 56, 0, 99, 1*3600);    // the place of SI9 - must NOT show with SI8
	setPunch(buf, 136, 0, 31, 10*3600);  // the real 1st control with SI8
	tulkSI((char *) buf, &result, 0, 9, 256, 0);

	CHECK(result.badge == 2000000L);
	CHECK(result.check == 12*3600L);
	CHECK((int) (unsigned char) result.cc[1] == 31);
	CHECK(result.ct[1] == 10*3600L);
}

// ===========================================================================
// pCard (SItype == 10): EXT protocol, split punches starting at byte 176.
// ===========================================================================

TEST_CASE("pCard: header sama kuin SI9:lla, leimat alkavat tavusta 176")
{
	unsigned char buf[256];
	SIResultTp result;

	buildBlock(buf, 256, 4000000UL);
	setPunch(buf, 8, 0, 200, 12*3600);
	setPunch(buf, 136, 0, 99, 1*3600);   // the place of SI8 - must NOT show with pCard
	setPunch(buf, 176, 0, 31, 10*3600);  // the real 1st control with pCard
	tulkSI((char *) buf, &result, 0, 10, 256, 0);

	CHECK(result.badge == 4000000L);
	CHECK(result.check == 12*3600L);
	CHECK((int) (unsigned char) result.cc[1] == 31);
	CHECK(result.ct[1] == 10*3600L);
}

// ===========================================================================
// tCard (SItype == 11): EXT protocol, punches starting at byte 56 as with SI9,
// but in 8-byte records (4 extra sub-second/spare bytes per punch).
// ===========================================================================

TEST_CASE("tCard: header sama kuin SI9:lla")
{
	unsigned char buf[256];
	SIResultTp result;

	buildBlock(buf, 256, 6000000UL);
	setPunch(buf, 8, 0, 200, 12*3600);
	tulkSI((char *) buf, &result, 0, 11, 256, 0);

	CHECK(result.badge == 6000000L);
	CHECK(result.check == 12*3600L);
}

TEST_CASE("tCard: leimat askeltavat 8 tavua (ei 4:aa kuten SI9:lla)")
{
	unsigned char buf[256];
	SIResultTp result;

	buildBlock(buf, 256, 6000000UL);
	setPunch(buf, 56, 0, 31, 10*3600);      // 1st punch, byte 56
	setPunch(buf, 64, 0, 32, 11*3600);      // the 2nd punch is EXPECTED at byte 64 (56+8)
	setPunch(buf, 60, 0, 99, 1*3600);       // the "in-between" byte 60 must NOT have an effect
	tulkSI((char *) buf, &result, 0, 11, 256, 0);

	CHECK((int) (unsigned char) result.cc[1] == 31);
	CHECK((int) (unsigned char) result.cc[2] == 32);
	CHECK(result.ct[2] == 11*3600L);
}

// ===========================================================================
// SI6 through the EXT protocol (SItype == 12): a different wire encoding for the same
// card generation as legacy SI6 (SItype 6) - NOT the same byte layout as
// with SI9+ (SItype 7-11). Badge in bytes [10:14), punches starting at byte 256
// (blocks 6 and 7), 32 punches/block, like the two SI6PBLK blocks of legacy SI6.
//
// buildBlock/setPunch (for SI9+) do not fit here (badge/header different
// bytes), so the tests build the buffer directly.
// ===========================================================================

TEST_CASE("SI6-EXT: badge puretaan tavuista [10:14) big-endian (4 tavua)")
{
	unsigned char buf[512];
	SIResultTp result;

	memset(buf, 0xEE, sizeof(buf));
	buf[10] = 0x00; buf[11] = 0x08; buf[12] = 0xD8; buf[13] = 0x57;  // 579671
	tulkSI((char *) buf, &result, 0, 12, 512, 0);

	CHECK(result.badge == 579671L);
}

TEST_CASE("SI6-EXT: oikea kortti (SIID 579671) - finish/check puretaan, ei lahtoa")
{
	// A real byte dump of block 0 (verified with a real card).
	unsigned char buf[512];
	SIResultTp result;

	memset(buf, 0xEE, sizeof(buf));
	buf[10] = 0x00; buf[11] = 0x08; buf[12] = 0xD8; buf[13] = 0x57;  // badge
	setPunch(buf, 20, 0x0D, 0x0A, 0x258B);          // finish: PTD=0D,CN=0A,time=25 8B
	// start: bytes [24:28) stay 0xEE -> no start
	setPunch(buf, 28, 0x0D, 0x03, 0x0E46);           // check: PTD=0D,CN=03,time=0E 46
	tulkSI((char *) buf, &result, 0, 12, 512, 0);

	CHECK(result.badge  == 579671L);
	CHECK(result.finish == 52811L);   // 256*0x25+0x8B + 43200 (PTD&1=1)
	CHECK(result.start  == TMAALI0);
	CHECK(result.check  == 46854L);   // 256*0x0E+0x46 + 43200
}

TEST_CASE("SI6-EXT: ilman tarkastusleimaa nollausleima (tavu 32) tulee check-kenttaan")
{
	// Real card 579671 (SI Config): Clear 255 Sa 21.21.55, Check empty.
	unsigned char buf[512];
	SIResultTp result;

	memset(buf, 0xEE, sizeof(buf));
	setPunch(buf, 32, 0x0D, 0xFF, 0x83B3);
	tulkSI((char *) buf, &result, 0, 12, 512, 0);
	CHECK(result.check == 0x83B3L + 43200L);   // 21:21:55

	// When there is a check punch, it wins over the clear punch.
	setPunch(buf, 28, 0x0D, 0x03, 0x0E46);
	tulkSI((char *) buf, &result, 0, 12, 512, 0);
	CHECK(result.check == 46854L);
}

TEST_CASE("SI6-EXT: leimat alkavat tavusta 256 (lohko 6), ei 128:sta tai 56:sta")
{
	unsigned char buf[512];
	SIResultTp result;

	memset(buf, 0xEE, sizeof(buf));
	buf[10] = 0; buf[11] = 0; buf[12] = 0; buf[13] = 1;
	setPunch(buf, 56,  0, 99, 1*3600);   // the place of SI9 - must NOT show
	setPunch(buf, 128, 0, 98, 2*3600);   // the place of SI10/11 - must NOT show
	setPunch(buf, 256, 0, 31, 12*3600);  // the real 1st control with SI6-EXT (block 6)
	tulkSI((char *) buf, &result, 0, 12, 512, 0);

	CHECK((int) (unsigned char) result.cc[1] == 31);
	CHECK(result.ct[1] == 12*3600L);
}

TEST_CASE("SI6-EXT: leimat jatkuvat lohkoon 7 (tavu 384) asti, CN=EE paattaa")
{
	// A real card: 8 punches in block 6, the rest 0xEE. This test also covers
	// the continuation into block 7, which was not in the real dump.
	unsigned char buf[512];
	SIResultTp result;
	int i;

	memset(buf, 0xEE, sizeof(buf));
	buf[10] = 0; buf[11] = 0; buf[12] = 0; buf[13] = 1;
	// fill block 6 completely (32 punches, bytes 256..383) and continue into block 7
	for (i = 256; i + 3 < 384+16; i += 4)
		setPunch(buf, i, 0, (unsigned char) (40 + (i-256)/4), 10*3600 + (i-256)/4);
	tulkSI((char *) buf, &result, 0, 12, 512, 0);

	// r=32 -> i=256+4*31=380 (the last of block 6)
	CHECK((int) (unsigned char) result.cc[32] == 40+31);
	// r=33 -> i=384 (the first of block 7)
	CHECK((int) (unsigned char) result.cc[33] == 40+32);
	CHECK(result.ct[33] == 10*3600L + 32);
}

TEST_CASE("SI6-EXT: leimat puolenyon yli (oikea kortti 579671) - ei +12 h kun PTD kertoo AM")
{
	// Real card 579671, read 2026-12-19 00:17 with SI Config: controls 31..55
	// punched 22:56 -> 00:02, no start and no finish punch. Punches 54 and 55
	// are after midnight (PTD 0C = AM). They used to get +12 h (12:00:23 and
	// 12:02:11) because they were smaller than the previous punch.
	static const unsigned char blk6[] = {
		0x0B,0x1F,0x99,0xF0, 0x0B,0x20,0x9A,0x1C, 0x0B,0x21,0x9A,0x34, 0x0B,0x22,0x9A,0x4A,
		0x0B,0x23,0x9A,0x62, 0x0B,0x24,0x9A,0x7B, 0x0B,0x25,0x9A,0x8F, 0x0B,0x26,0x9A,0xAA,
		0x0B,0x27,0x9A,0xC3, 0x0B,0x27,0x9A,0xC4, 0x0B,0x28,0x9A,0xD8, 0x0B,0x29,0x9A,0xF2,
		0x0B,0x2A,0x9B,0x09, 0x0B,0x2B,0x9B,0x21, 0x0B,0x2C,0x9B,0x3A, 0x0B,0x2D,0x9B,0x53,
		0x0B,0x2E,0x9B,0x6F, 0x0B,0x2F,0x9B,0x88, 0x0B,0x30,0x9B,0xA1, 0x0B,0x31,0x9B,0xB8,
		0x0B,0x32,0x9B,0xD2, 0x0B,0x33,0x9B,0xF0, 0x0B,0x34,0xA7,0x9E, 0x0B,0x35,0xA7,0xB8,
		0x0C,0x36,0x00,0x17, 0x0C,0x37,0x00,0x83 };
	unsigned char buf[512];
	SIResultTp result;

	memset(buf, 0xEE, sizeof(buf));
	buf[10] = 0x00; buf[11] = 0x08; buf[12] = 0xD8; buf[13] = 0x57;   // badge
	setPunch(buf, 28, 0x0B, 0xFF, 0x99CF);                              // check/clear 22:56:15
	memcpy(buf + 256, blk6, sizeof(blk6));
	tulkSI((char *) buf, &result, 0, 12, 512, 0);

	CHECK(result.start  == TMAALI0);
	CHECK(result.finish == TMAALI0);
	CHECK(result.check  == 0x99CFL + 43200L);               // 22:56:15
	CHECK((int) (unsigned char) result.cc[1]  == 31);
	CHECK(result.ct[1]  == 0x99F0L + 43200L);               // 22:56:48
	CHECK((int) (unsigned char) result.cc[24] == 53);
	CHECK(result.ct[24] == 0xA7B8L + 43200L);               // 23:55:36
	CHECK((int) (unsigned char) result.cc[25] == 54);
	CHECK(result.ct[25] == 23L);                            // 00:00:23, not 12:00:23
	CHECK((int) (unsigned char) result.cc[26] == 55);
	CHECK(result.ct[26] == 131L);                           // 00:02:11, not 12:02:11
}

TEST_CASE("siEnnakko: aika alusta, kun lukuhetken kymmenykset ovat kadonneet lukijarivilta (oikeat kortit)")
{
	// Real cards read 2026-12-19 00:25-00:26. Start - zero moment (the check punch) is the
	// expected advance. The old two truncating terms gave one second less for every card,
	// whatever the tenths of the read moment (here .8 .2 .3 .4 .3).
	CHECK(siEnnakko(37920000, -416452, 5379) == -1455);   // card 579671, start 22:32:00
	CHECK(siEnnakko(37920000, -416368, 5387) == -1456);   // card 2170603, start 22:32:00
	CHECK(siEnnakko(38040000, -416327, 5389) == -1338);   // card 1009090, start 22:34:00
	CHECK(siEnnakko(38100000, -416276, 5392) == -1280);   // card 9081114, start 22:35:00
	CHECK(siEnnakko(38220000, -416237, 5394) == -1162);   // card 8004087, start 22:37:00
}

TEST_CASE("siEnnakko: lukuhetki ei kierra +-12 h rajaa (negatiivinen erotus)")
{
	// start 11:00:00 (-3600 s from t0 12:00), zero moment 10:55:00, read 11:10:00.7:
	// reader row 900 s, the advance is start - zero = 300 s.
	CHECK(siEnnakko(-3600000, -29993, 900) == 300);
	// whole-second read moment (no tenths to restore)
	CHECK(siEnnakko(-3600000, -30000, 900) == 300);
}

TEST_CASE("SI5: oikea kortti 229401 koko muisti, leimat puolenyon yli (SI Config 2026-12-19)")
{
	// Real SI5 card, all 25 punches (controls 31..55) 22:56 -> 00:02; the last two
	// are after midnight (12 h values 0x0014 and 0x0079 = 00:00:20 and 00:02:01).
	// Read at 00:25:50 (t0 = 12). The same punches were seen in the HkKisaWin log
	// (31/82606 ... 53/86133 54/20 55/121).
	// The buffer of tulkSI starts at the length byte of the 02 B1 frame (82 00 FA), then
	// the 128 bytes of card memory.
	static const unsigned char raw[3 + 128] = {
		0x82, 0x00, 0xFA,
		0xAA, 0x2E, 0x00, 0x01, 0x72, 0xD9, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
		0x65, 0x72, 0xD9, 0xEE, 0xEE, 0xEE, 0xEE, 0x1A, 0x56, 0x99, 0xCD, 0x28, 0x02, 0x4D, 0x00, 0x07,
		0x00, 0x1F, 0x99, 0xEE, 0x20, 0x9A, 0x19, 0x21, 0x9A, 0x32, 0x22, 0x9A, 0x48, 0x23, 0x9A, 0x60,
		0x00, 0x24, 0x9A, 0x78, 0x25, 0x9A, 0x8D, 0x26, 0x9A, 0xA6, 0x27, 0x9A, 0xC1, 0x28, 0x9A, 0xD6,
		0x00, 0x29, 0x9A, 0xF0, 0x2A, 0x9B, 0x07, 0x2B, 0x9B, 0x1F, 0x2C, 0x9B, 0x38, 0x2D, 0x9B, 0x50,
		0x00, 0x2E, 0x9B, 0x6B, 0x2F, 0x9B, 0x84, 0x30, 0x9B, 0x9E, 0x31, 0x9B, 0xB4, 0x32, 0x9B, 0xD0,
		0x00, 0x33, 0x9B, 0xEC, 0x34, 0xA7, 0x9B, 0x35, 0xA7, 0xB5, 0x36, 0x00, 0x14, 0x37, 0x00, 0x79,
		0x00, 0x00, 0xEE, 0xEE, 0x00, 0xEE, 0xEE, 0x00, 0xEE, 0xEE, 0x00, 0xEE, 0xEE, 0x00, 0xEE, 0xEE
		};
	unsigned char buf[sizeof(SI5tp)];
	SIResultTp result;

	memset(buf, 0, sizeof(buf));
	memcpy(buf, raw, sizeof(raw));
	tulkSI((char *) buf, &result, siTics(0, 25, 50), 5, sizeof(buf), 12);

	CHECK(result.badge == 229401L);
	CHECK(result.start == TMAALI0);
	CHECK(result.finish == TMAALI0);
	CHECK(result.check == 82573L);                          // 22:56:13
	CHECK((int) (unsigned char) result.cc[1] == 31);
	CHECK(result.ct[1] == 82606L);                          // 22:56:46
	CHECK((int) (unsigned char) result.cc[23] == 53);
	CHECK(result.ct[23] == 86133L);                         // 23:55:33
	CHECK((int) (unsigned char) result.cc[24] == 54);
	CHECK(result.ct[24] == 20L);                            // 00:00:20
	CHECK((int) (unsigned char) result.cc[25] == 55);
	CHECK(result.ct[25] == 121L);                           // 00:02:01
}

// ===========================================================================
// Maximum punch counts for each card type (SIResultTp.cc[66]/ct[66] -
// only indexes 0..65 usable, 65 punches storable).
//
// This set was found/recorded during this session, because
// SITulkinta.cpp had "if (r <= 66)" in every case of the EXT protocol
// (7-11, and the new 12): when r==66, the code wrote to result->ct[66],
// which is ONE INT32 past the LAST member of the SIResultTp structure -
// i.e. OUTSIDE the structure (undefined behaviour, not only in the test buffer
// but in the real HkMaali/HkKisaWin program). An SI10/SI11 card with a full 128
// punches triggered this for real (65 < 128). Fixed to "if (r < 66)".
//
// Only SI10/11 exceeds 65 punches in practice (SI9 50, SI8 30, pCard 20,
// tCard 25, SI6-EXT 64, SI5 30, legacy SI6 32 - all stay below the
// limit), but all types are tested here with the full count, so that
// a similar bug cannot creep back into any type.
// ===========================================================================

TEST_CASE("SI5: maksimileimamaara (30, kaikki 6 rivia x 5) mahtuu")
{
	// NOTE: the PT/ct bytes are read as SIGNED char fields (see the comment at the
	// start of the file about signed char elsewhere in the session); +1 s/punch keeps
	// both bytes < 128 for the whole formula, so that sign extension does not
	// affect the expected values (60 s/punch would have exceeded 128 in several
	// cases).
	SI5tp tp;
	SIResultTp result;
	int r, i;

	memset(&tp, 0, sizeof(tp));
	for (r = 0; r < 6; r++) {
		for (i = 0; i < 5; i++) {
			unsigned t = 3600 + (r*5+i);   // rising, no +12h wraps
			tp.row[r].c[i].cc = (char) (33 + r*5 + i);
			tp.row[r].c[i].ct[0] = (char) (t >> 8);
			tp.row[r].c[i].ct[1] = (char) t;
			}
		}
	tulkSI((char *) &tp, &result, siTics(2, 0, 0), 5, sizeof(tp), 0);  // read at 2.00

	CHECK((int) (unsigned char) result.cc[1]  == 33);
	CHECK((int) (unsigned char) result.cc[30] == 33+29);
	CHECK(result.ct[30] == 3600L + 29L);
}

TEST_CASE("SI6: maksimileimamaara (64, pblk[0]+pblk[1] taynna) tallentuu kokonaan")
{
	// NOTE: the same signed char caution as in the maximum test of SI5 above.
	SI6tp tp;
	SIResultTp result;
	int i;

	memset(&tp, 0, sizeof(tp));
	for (i = 0; i < 32; i++) {
		unsigned t = 3600 + i;
		tp.pblk[0].punch[i].CN = (char) (33 + i);
		tp.pblk[0].punch[i].PT[0] = (char) (t >> 8);
		tp.pblk[0].punch[i].PT[1] = (char) t;
		}
	for (i = 0; i < 32; i++) {
		unsigned t = 7200 + i;
		tp.pblk[1].punch[i].CN = (char) (70 + i);
		tp.pblk[1].punch[i].PT[0] = (char) (t >> 8);
		tp.pblk[1].punch[i].PT[1] = (char) t;
		}
	tulkSI((char *) &tp, &result, 0, 6, sizeof(tp), 0);

	CHECK((int) (unsigned char) result.cc[1]  == 33);
	CHECK((int) (unsigned char) result.cc[32] == 33+31);
	CHECK(result.ct[32] == 3600L + 31L);
	CHECK((int) (unsigned char) result.cc[33] == 70);
	CHECK((int) (unsigned char) result.cc[64] == 70+31);
	CHECK(result.ct[64] == 7200L + 31L);
}

TEST_CASE("SI9: maksimileimamaara (50) tallentuu kokonaan")
{
	unsigned char buf[256];
	SIResultTp result;
	int i;

	buildBlock(buf, 256, 1009090UL);
	for (i = 0; i < 50; i++)
		setPunch(buf, 56 + i*4, 0, (unsigned char) (33 + i), 3600 + i*60);
	tulkSI((char *) buf, &result, 0, 7, 256, 0);

	CHECK((int) (unsigned char) result.cc[1]  == 33);
	CHECK((int) (unsigned char) result.cc[50] == 33+49);
	CHECK(result.ct[50] == 3600L + 49*60);
}

TEST_CASE("SI10/11: 128 leimaa (taysi 4 lohkoa) ei ylivuoda cc/ct[66]-taulukkoa")
{
	// Critical regression test (see the explanation above): fills the card to exactly
	// the real maximum (128 punches, 4 full blocks) and checks that
	// the last STORABLE index (65 - the largest allowed in the array) is
	// correct and nothing crashes/corrupts on the way.
	unsigned char buf[640];
	SIResultTp result;
	int i;

	buildBlock(buf, 640, 7000000UL);
	for (i = 128; i + 3 < 640; i += 4)
		setPunch(buf, i, 0, (unsigned char) (33 + ((i-128)/4) % 200), 3600 + (i-128)/4*60);
	tulkSI((char *) buf, &result, 0, 8, 640, 0);

	CHECK((int) (unsigned char) result.cc[1]  == 33);
	CHECK((int) (unsigned char) result.cc[65] == 33+64);
	CHECK(result.ct[65] == 3600L + 64*60);
}

TEST_CASE("SI8: maksimileimamaara (30) tallentuu kokonaan")
{
	unsigned char buf[256];
	SIResultTp result;
	int i;

	buildBlock(buf, 256, 2000000UL);
	for (i = 0; i < 30; i++)
		setPunch(buf, 136 + i*4, 0, (unsigned char) (33 + i), 3600 + i*60);
	tulkSI((char *) buf, &result, 0, 9, 256, 0);

	CHECK((int) (unsigned char) result.cc[1]  == 33);
	CHECK((int) (unsigned char) result.cc[30] == 33+29);
	CHECK(result.ct[30] == 3600L + 29*60);
}

TEST_CASE("pCard: maksimileimamaara (20) tallentuu kokonaan")
{
	unsigned char buf[256];
	SIResultTp result;
	int i;

	buildBlock(buf, 256, 4000000UL);
	for (i = 0; i < 20; i++)
		setPunch(buf, 176 + i*4, 0, (unsigned char) (33 + i), 3600 + i*60);
	tulkSI((char *) buf, &result, 0, 10, 256, 0);

	CHECK((int) (unsigned char) result.cc[1]  == 33);
	CHECK((int) (unsigned char) result.cc[20] == 33+19);
	CHECK(result.ct[20] == 3600L + 19*60);
}

TEST_CASE("tCard: maksimileimamaara (25) tallentuu kokonaan")
{
	unsigned char buf[256];
	SIResultTp result;
	int i;

	buildBlock(buf, 256, 6000000UL);
	for (i = 0; i < 25; i++)
		setPunch(buf, 56 + i*8, 0, (unsigned char) (33 + i), 3600 + i*60);
	tulkSI((char *) buf, &result, 0, 11, 256, 0);

	CHECK((int) (unsigned char) result.cc[1]  == 33);
	CHECK((int) (unsigned char) result.cc[25] == 33+24);
	CHECK(result.ct[25] == 3600L + 24*60);
}

TEST_CASE("SI6-EXT: maksimileimamaara (64, lohkot 6+7 taynna) tallentuu kokonaan")
{
	unsigned char buf[512];
	SIResultTp result;
	int i;

	memset(buf, 0xEE, sizeof(buf));
	buf[10] = 0; buf[11] = 0; buf[12] = 0; buf[13] = 1;
	for (i = 256; i + 3 < 512; i += 4)
		setPunch(buf, i, 0, (unsigned char) (33 + ((i-256)/4) % 200), 3600 + (i-256)/4*60);
	tulkSI((char *) buf, &result, 0, 12, 512, 0);

	CHECK((int) (unsigned char) result.cc[1]  == 33);
	CHECK((int) (unsigned char) result.cc[64] == 33+63);
	CHECK(result.ct[64] == 3600L + 63*60);
}

// ===========================================================================
// The read sequence of an SI station (lue_SI): siTunnistaIlmoitus, siLukuAloita,
// siLukuSeuraava, siAutosendAlku.
// ===========================================================================

TEST_CASE("siTunnistaIlmoitus: kortin ilmoitukset tunnistetaan")
{
	unsigned char si5[4]  = {0x02, 'F', 'I', 0x03};
	unsigned char e5[12]  = {0x02, 0xE5, 0x06, 0x00, 0x0A, 0x00, 0x02, 0x72, 0xD9, 0, 0, 0x03};
	unsigned char e8[12]  = {0x02, 0xE8, 0x06, 0x00, 0x0A, 0x00, 0x0F, 0x65, 0xC2, 0, 0, 0x03};
	unsigned char e6[12]  = {0x02, 0xE6, 0x06, 0x00, 0x0A, 0x00, 0x08, 0xD8, 0x57, 0, 0, 0x03};
	unsigned char si6[10] = {0x02, 102, 0x83, 0, 0, 0x08, 0xD8, 0x57, 0x03, 0};
	unsigned char a31[10] = {0x02, 0x31, 0x10, 0x00, 0x10, 0x00, 0x10, 0x00, 0x10, 0x00};
	unsigned char d3[10]  = {0x02, 0xD3, 0x0D, 0x00, 0x32, 0x00, 0x02, 0x72, 0xD9, 0x01};

	CHECK(siTunnistaIlmoitus(si5, 4) == SIILM_SI5);
	CHECK(siTunnistaIlmoitus(e5, 10) == SIILM_SI5EXT);
	CHECK(siTunnistaIlmoitus(e8, 10) == SIILM_SI9);
	CHECK(siTunnistaIlmoitus(e6, 10) == SIILM_SI6EXT);
	CHECK(siTunnistaIlmoitus(si6, 10) == SIILM_SI6);
	CHECK(siTunnistaIlmoitus(a31, 10) == SIILM_SI5AUTO);
	CHECK(siTunnistaIlmoitus(d3, 10) == SIILM_D3);
}

TEST_CASE("siTunnistaIlmoitus: liian lyhyt puskuri odottaa, tuntematon hylataan")
{
	unsigned char e8[12] = {0x02, 0xE8, 0x06, 0x00, 0x0A, 0x00, 0x0F, 0x65, 0xC2, 0, 0, 0x03};
	unsigned char si6[10] = {0x02, 102, 0x83, 0, 0, 0x08, 0xD8, 0x57, 0x03, 0};
	unsigned char e7[10] = {0x02, 0xE7, 0x06, 0x00, 0x0A, 0x00, 0x0F, 0x65, 0xC2, 0};

	CHECK(siTunnistaIlmoitus(e8, 3) == SIILM_ODOTA);
	// old SI6 notification needs 10 bytes (ETX at byte 8)
	CHECK(siTunnistaIlmoitus(si6, 9) == SIILM_ODOTA);
	si6[8] = 0x00;
	CHECK(siTunnistaIlmoitus(si6, 10) == SIILM_EI);
	// E7 = card removed - not handled
	CHECK(siTunnistaIlmoitus(e7, 10) == SIILM_EI);
}

TEST_CASE("siLukuAloita: kerattava pituus ja ohitettava otsikko tyypeittain")
{
	SILukuTp t;
	int skip;

	siLukuAloita(&t, 5, 0, &skip);  CHECK(t.datalen == 133); CHECK(skip == 0);
	siLukuAloita(&t, 5, 1, &skip);  CHECK(t.datalen == 133); CHECK(skip == 2);
	siLukuAloita(&t, 6, 0, &skip);  CHECK(t.datalen == 402); CHECK(skip == 0);
	siLukuAloita(&t, 7, 1, &skip);  CHECK(t.datalen == 256); CHECK(skip == 6);
	siLukuAloita(&t, 12, 1, &skip); CHECK(t.datalen == 512); CHECK(skip == 6);
	CHECK(t.nblock == 0);
	CHECK(t.nblocks_needed == 1);
}

// Runs the read sequence like lue_SI: l grows one byte at a time until
// datalen is reached, and the requests sent are collected. buf = the card data.
static int ajaLuku(int SItype, int SIext, const unsigned char *buf, int *pyynnot,
	SILukuTp *t)
{
	int l, n = 0, skip;

	siLukuAloita(t, SItype, SIext, &skip);
	for (l = 1; l <= 640; l++) {
		int p = siLukuSeuraava(t, buf, l, &skip);
		if (p != SIPYY_EI) {
			CHECK(skip == 9);
			pyynnot[n++] = p;
			}
		if (l == t->datalen)
			break;
		}
	return n;
}

TEST_CASE("siLukuSeuraava: SI9-perheen tyyppi SIID:sta, yksi lisalohko")
{
	unsigned char b[640];
	int p[8], n;
	SILukuTp t;

	buildBlock(b, 640, 1009090);        // SI9
	n = ajaLuku(7, 1, b, p, &t);
	CHECK(n == 1); CHECK(p[0] == SIPYY_SI9_B1); CHECK(t.SItype == 7); CHECK(t.datalen == 256);

	buildBlock(b, 640, 1999999);        // SI9 upper limit
	n = ajaLuku(7, 1, b, p, &t);
	CHECK(t.SItype == 7);

	buildBlock(b, 640, 2000123);        // SI8
	n = ajaLuku(7, 1, b, p, &t);
	CHECK(n == 1); CHECK(p[0] == SIPYY_SI9_B1); CHECK(t.SItype == 9); CHECK(t.datalen == 256);

	buildBlock(b, 640, 4000001);        // pCard
	n = ajaLuku(7, 1, b, p, &t);
	CHECK(t.SItype == 10); CHECK(p[0] == SIPYY_SI9_B1);

	buildBlock(b, 640, 6000001);        // tCard
	n = ajaLuku(7, 1, b, p, &t);
	CHECK(t.SItype == 11); CHECK(p[0] == SIPYY_SI9_B1);
}

TEST_CASE("siLukuSeuraava: SI10/11 lukee leimamaaran mukaan 1..4 leimalohkoa")
{
	unsigned char b[640];
	int p[8], n;
	SILukuTp t;

	buildBlock(b, 640, 7000000);        // SI10 lower limit
	b[22] = 0;                          // no punches -> still 1 block
	n = ajaLuku(7, 1, b, p, &t);
	CHECK(t.SItype == 8); CHECK(t.nblocks_needed == 1); CHECK(t.datalen == 256);
	CHECK(n == 1); CHECK(p[0] == SIPYY_SI11_B4);

	buildBlock(b, 640, 8647177);
	b[22] = 40;                         // 40 punches -> 2 blocks
	n = ajaLuku(7, 1, b, p, &t);
	CHECK(t.nblocks_needed == 2); CHECK(t.datalen == 384);
	REQUIRE(n == 2);
	CHECK(p[0] == SIPYY_SI11_B4); CHECK(p[1] == SIPYY_SI11_B5);

	b[22] = 128;                        // full card -> 4 blocks
	n = ajaLuku(7, 1, b, p, &t);
	CHECK(t.datalen == 640);
	REQUIRE(n == 4);
	CHECK(p[0] == SIPYY_SI11_B4); CHECK(p[1] == SIPYY_SI11_B5);
	CHECK(p[2] == SIPYY_SI11_B6); CHECK(p[3] == SIPYY_SI11_B7);

	b[22] = 200;                        // over 128 -> limited to 4
	n = ajaLuku(7, 1, b, p, &t);
	CHECK(t.nblocks_needed == 4); CHECK(n == 4);
}

TEST_CASE("siLukuSeuraava: SI6-EXT lukee lohkot 0, 1, 6 ja 7")
{
	unsigned char b[640];
	int p[8], n;
	SILukuTp t;

	memset(b, 0, sizeof(b));
	n = ajaLuku(12, 1, b, p, &t);
	REQUIRE(n == 3);
	CHECK(p[0] == SIPYY_SI6X_B1); CHECK(p[1] == SIPYY_SI6X_B6); CHECK(p[2] == SIPYY_SI6X_B7);
	CHECK(t.datalen == 512);
}

TEST_CASE("siLukuSeuraava: vanhan protokollan SI5/SI6 ei pyyda lisalohkoja")
{
	unsigned char b[640];
	int p[8];
	SILukuTp t;

	memset(b, 0, sizeof(b));
	CHECK(ajaLuku(5, 0, b, p, &t) == 0);
	CHECK(ajaLuku(5, 1, b, p, &t) == 0);
	CHECK(ajaLuku(6, 0, b, p, &t) == 0);
}

TEST_CASE("siAutosendAlku: SI5tp-otsikko ja DLE-koodauksen purku")
{
	unsigned char pre[6] = {0x02, 0x31, 0x41, 0x10, 0x05, 0x42};
	unsigned char buf[16];
	int dle = 0, n;

	n = siAutosendAlku(pre, 6, buf, &dle);
	REQUIRE(n == 6);
	CHECK(buf[0] == 0x02); CHECK(buf[1] == 0x02); CHECK(buf[2] == 0x31);
	CHECK(buf[3] == 0x41); CHECK(buf[4] == 0x05); CHECK(buf[5] == 0x42);
	CHECK(dle == 0);

	// buffer ends in a DLE -> the state moves to the read loop
	n = siAutosendAlku(pre, 4, buf, &dle);
	CHECK(n == 4);
	CHECK(dle == 1);
}

TEST_CASE("SI5 auto-send: asemalta tuleva kehys tuottaa oikean kortin (229401)")
{
	// Frame on the line: 02 31 <128 data bytes DLE-encoded> CS 03. lue_SI
	// first reads 10 bytes (r_msg_len), siAutosendAlku builds the start of
	// SIbuf from them and the rest is read by the read loop of the auto-send mode.
	SI5tp tp;
	SIResultTp result;
	unsigned char *data, wire[400], buf[640];
	int nw = 0, i, n, dle = 0;

	buildSI5_229401(&tp);
	data = (unsigned char *) &tp;
	wire[nw++] = 0x02;
	wire[nw++] = 0x31;
	for (i = 3; i < 131; i++) {          // data of SI5tp = bytes 3..130
		if (data[i] < 0x20)
			wire[nw++] = 0x10;
		wire[nw++] = data[i];
		}
	wire[nw++] = 0x10; wire[nw++] = 0x00;   // CS (encoded)
	wire[nw++] = 0x03;

	n = siAutosendAlku(wire, 10, buf, &dle);
	for (i = 10; i < nw && n < 133; i++) {   // the auto-send loop of lue_SI
		if (dle) { buf[n++] = wire[i]; dle = 0; }
		else if (wire[i] == 16) dle = 1;
		else buf[n++] = wire[i];
		}
	CHECK(n == 133);
	tulkSI((char *) buf, &result, siTics(10, 0, 0), 5, 133, 0);
	CHECK(result.badge == 229401);
	CHECK(result.cc[1] == 31);
}

// ===========================================================================
// Result of tulkSI as punches of emittp (tall_emit): siEmitLeimat
// ===========================================================================

// lukija on the t_time_l scale (tenths) when t0 = 0: lukija_abs = s.
static INT32 lukijaT(long s)
{
	return (INT32) (s * 10L);
}

static void tyhjaTulos(SIResultTp *r)
{
	memset(r, 0, sizeof(*r));
	r->start = r->check = r->finish = 61166L;
}

TEST_CASE("siEmitLeimat: leimat, maali- ja lukijarivi suhteessa lahtoon")
{
	SIResultTp r;
	unsigned char cc[50];
	UINT16 ct[50];
	long lukuaika;

	tyhjaTulos(&r);
	r.start = 36000;                                    // 10:00:00
	r.cc[1] = 31; r.ct[1] = 36100;
	r.cc[2] = 32; r.ct[2] = 36200;
	r.cc[3] = 33; r.ct[3] = 36300;
	r.finish = 36400;
	r.lukija = lukijaT(36500);
	siEmitLeimat(&r, 0, cc, ct, 50, &lukuaika);
	CHECK(cc[1] == 31); CHECK(ct[1] == 100);
	CHECK(cc[3] == 33); CHECK(ct[3] == 300);
	CHECK(cc[4] == 240); CHECK(ct[4] == 400);           // finish
	CHECK(cc[5] == 250); CHECK(ct[5] == 500);           // reader
	CHECK(cc[6] == 0);
	CHECK(lukuaika == 500);
}

TEST_CASE("siEmitLeimat: ilman lahtoleimaa nollahetki on nollaus, jos enintaan 12 h ennen")
{
	SIResultTp r;
	unsigned char cc[50];
	UINT16 ct[50];
	long lukuaika;

	tyhjaTulos(&r);
	r.check = 35000;                                    // reset 1100 s before
	r.cc[1] = 31; r.ct[1] = 36100;
	r.lukija = lukijaT(36500);
	siEmitLeimat(&r, 0, cc, ct, 50, &lukuaika);
	CHECK(ct[1] == 1100);
	CHECK(lukuaika == 1500);

	// a reset older than 12 h (the previous day) is not valid -> the first punch
	r.check = 36100 - 43201 + 86400;
	siEmitLeimat(&r, 0, cc, ct, 50, &lukuaika);
	CHECK(ct[1] == 0);
	CHECK(lukuaika == 400);
}

TEST_CASE("siEmitLeimat: ilman lahtoa ja nollausta ensimmainen leima on nollahetki")
{
	SIResultTp r;
	unsigned char cc[50];
	UINT16 ct[50];
	long lukuaika;

	tyhjaTulos(&r);
	r.cc[1] = 31; r.ct[1] = 36100;
	r.cc[2] = 32; r.ct[2] = 36250;
	r.lukija = lukijaT(36500);
	siEmitLeimat(&r, 0, cc, ct, 50, &lukuaika);
	CHECK(ct[1] == 0); CHECK(ct[2] == 150);
	CHECK(cc[3] == 250); CHECK(ct[3] == 400);           // no finish -> straight to the reader
}

TEST_CASE("siEmitLeimat: iltapaivan ajat (> 65535 s) ja puoliyon ylitys")
{
	SIResultTp r;
	unsigned char cc[50];
	UINT16 ct[50];
	long lukuaika;

	tyhjaTulos(&r);
	r.cc[1] = 31; r.ct[1] = 66600;                      // 18:30, does not fit into 16 bits
	r.cc[2] = 32; r.ct[2] = 66900;
	r.lukija = lukijaT(67000);
	siEmitLeimat(&r, 0, cc, ct, 50, &lukuaika);
	CHECK(ct[1] == 0); CHECK(ct[2] == 300);

	tyhjaTulos(&r);
	r.start = 86000;                                    // 23:53:20
	r.cc[1] = 31; r.ct[1] = 200;                        // 00:03:20
	r.lukija = lukijaT(400);
	siEmitLeimat(&r, 0, cc, ct, 50, &lukuaika);
	CHECK(ct[1] == 600);
	CHECK(lukuaika == 800);
}

TEST_CASE("siEmitLeimat: yli 47 leimaa - maali- ja lukijarivi mahtuvat silti")
{
	SIResultTp r;
	unsigned char cc[50];
	UINT16 ct[50];
	long lukuaika;
	int i;

	tyhjaTulos(&r);
	r.start = 36000;
	for (i = 1; i <= 60; i++) {
		r.cc[i] = (char) (30 + i);
		r.ct[i] = 36000 + 10 * i;
		}
	r.finish = 37000;
	r.lukija = lukijaT(37100);
	siEmitLeimat(&r, 0, cc, ct, 50, &lukuaika);
	CHECK(cc[47] == 77);                                // the last one that fits
	CHECK(cc[48] == 240); CHECK(ct[48] == 1000);
	CHECK(cc[49] == 250); CHECK(ct[49] == 1100);
	CHECK(lukuaika == 1100);

	// exactly 47 punches: the same result, no drops
	tyhjaTulos(&r);
	r.start = 36000;
	for (i = 1; i <= 47; i++) {
		r.cc[i] = (char) (30 + i);
		r.ct[i] = 36000 + 10 * i;
		}
	r.finish = 37000;
	r.lukija = lukijaT(37100);
	siEmitLeimat(&r, 0, cc, ct, 50, &lukuaika);
	CHECK(cc[47] == 77); CHECK(cc[48] == 240); CHECK(cc[49] == 250);
}

TEST_CASE("siEmitLeimat: vanha maaliaika tyhjentamattomalta kortilta jatetaan pois")
{
	SIResultTp r;
	unsigned char cc[50];
	UINT16 ct[50];
	long lukuaika;

	// finish before the last punch (an old time of an uncleared card)
	tyhjaTulos(&r);
	r.start = 36000;
	r.cc[1] = 31; r.ct[1] = 36100;
	r.cc[2] = 32; r.ct[2] = 36200;
	r.finish = 30000;
	r.lukija = lukijaT(36500);
	siEmitLeimat(&r, 0, cc, ct, 50, &lukuaika);
	CHECK(cc[2] == 32);
	CHECK(cc[3] == 250); CHECK(ct[3] == 500);           // no row 240
	CHECK(lukuaika == 500);

	// finish after the read moment
	tyhjaTulos(&r);
	r.start = 36000;
	r.cc[1] = 31; r.ct[1] = 36100;
	r.cc[2] = 32; r.ct[2] = 36200;
	r.finish = 37000;
	r.lukija = lukijaT(36500);
	siEmitLeimat(&r, 0, cc, ct, 50, &lukuaika);
	CHECK(cc[3] == 250);

	// finish just after the last punch and at the read moment: kept
	tyhjaTulos(&r);
	r.start = 36000;
	r.cc[1] = 31; r.ct[1] = 36100;
	r.cc[2] = 32; r.ct[2] = 36200;
	r.finish = 36200;
	r.lukija = lukijaT(36200);
	siEmitLeimat(&r, 0, cc, ct, 50, &lukuaika);
	CHECK(cc[3] == 240); CHECK(ct[3] == 200);
	CHECK(cc[4] == 250);

	// across midnight
	tyhjaTulos(&r);
	r.start = 86000;
	r.cc[1] = 31; r.ct[1] = 86100;
	r.finish = 50;                                      // 00:00:50
	r.lukija = lukijaT(100);
	siEmitLeimat(&r, 0, cc, ct, 50, &lukuaika);
	CHECK(cc[2] == 240); CHECK(ct[2] == 450);
}

TEST_CASE("siEmitLeimat: tyhja kortti - ei lukijarivia eika 12 h -varoitusta")
{
	SIResultTp r;
	unsigned char cc[50];
	UINT16 ct[50];
	long lukuaika;

	tyhjaTulos(&r);
	r.check = 35000;
	r.lukija = lukijaT(36000);
	siEmitLeimat(&r, 0, cc, ct, 50, &lukuaika);
	CHECK(cc[1] == 0); CHECK(cc[2] == 0);
	CHECK(lukuaika == -1);
}

TEST_CASE("siEmitLeimat: lukuaika yli 12 h nollauksesta (varoitus)")
{
	SIResultTp r;
	unsigned char cc[50];
	UINT16 ct[50];
	long lukuaika;

	tyhjaTulos(&r);
	r.start = 3600;                                     // 01:00
	r.cc[1] = 31; r.ct[1] = 3700;
	r.lukija = lukijaT(3600 + 13 * 3600L);             // 14:00
	siEmitLeimat(&r, 0, cc, ct, 50, &lukuaika);
	CHECK(lukuaika == 13 * 3600L);
}

// ===========================================================================
// Repeated punches (tarkista, e_maaliaika): siToistoAlkuun, siMaaliToistoAlkuun
// ===========================================================================

TEST_CASE("siToistoAlkuun: peraakkaisista saman rastin leimoista ensimmainen")
{
	// reader at index 6; the punches of control 32 at indexes 2..4
	unsigned char c[10] = {0, 31, 32, 32, 32, 100, 250, 0, 0, 0};
	int ohit[10], nohit, j;

	j = siToistoAlkuun(c, 10, 4, 6, ohit, &nohit);
	CHECK(j == 2);
	REQUIRE(nohit == 2);
	CHECK(ohit[0] == 4); CHECK(ohit[1] == 3);          // later ones = extra
}

TEST_CASE("siToistoAlkuun: ei toistoa -> leima ennallaan")
{
	unsigned char c[10] = {0, 31, 32, 33, 34, 100, 250, 0, 0, 0};
	int ohit[10], nohit;

	CHECK(siToistoAlkuun(c, 10, 4, 6, ohit, &nohit) == 4);
	CHECK(nohit == 0);
}

TEST_CASE("siToistoAlkuun: ei kulje lukijan (lukija, lukija+1) ohi rengaspuskurissa")
{
	unsigned char c[10] = {40, 40, 40, 0, 0, 0, 0, 0, 0, 40};
	int ohit[10], nohit;

	// reader = 7: j = 1 -> 0 -> 9 (ring), stops before 8 (reader+1)
	CHECK(siToistoAlkuun(c, 10, 1, 7, ohit, &nohit) == 9);
	CHECK(nohit == 2);
	// reader = 3: index 4 is reader+1 -> not moved to
	unsigned char c2[10] = {0, 0, 0, 250, 40, 40, 0, 0, 0, 0};
	CHECK(siToistoAlkuun(c2, 10, 5, 3, ohit, &nohit) == 5);
	CHECK(nohit == 0);
}

TEST_CASE("siMaaliToistoAlkuun: perakkaisista maalileimoista ensimmainen")
{
	unsigned char c[10] = {0, 31, 100, 100, 100, 250, 0, 0, 0, 0};

	CHECK(siMaaliToistoAlkuun(c, 10, 0, 4) == 2);
	CHECK(siMaaliToistoAlkuun(c, 10, 0, 2) == 2);      // no repeat
}

TEST_CASE("siMaaliKentta: maalikentan rivi 240 juuri ennen lukijarivia")
{
	unsigned char c[10] = {31, 32, 240, 250, 0, 0, 0, 0, 0, 0};
	UINT16 t[10] = {0, 26, 77, 80, 0, 0, 0, 0, 0, 0};

	// lk = reader row 3; the search stops at offset n (the reader row itself)
	CHECK(siMaaliKentta(c, t, 10, 3, 10) == 9);
	CHECK((3 + 9) % 10 == 2);
	// no row 240 before the reader row
	c[2] = 33;
	CHECK(siMaaliKentta(c, t, 10, 3, 10) == -1);
	// row 240 without a time
	c[2] = 240; t[2] = 0;
	CHECK(siMaaliKentta(c, t, 10, 3, 10) == -1);
	CHECK(siMaaliKentta(c, t, 10, 3, 1) == -1);
}

TEST_CASE("siMaaliToistoAlkuun: ei mene alle 1:n")
{
	unsigned char c[10] = {100, 100, 100, 100, 0, 0, 0, 0, 0, 0};

	CHECK(siMaaliToistoAlkuun(c, 10, 0, 3) == 1);
}

// ===========================================================================
// Step for re-using card numbers (BADGEASKEL): siBadgeAskel
// ===========================================================================

TEST_CASE("siBadgeAskel: SportIdent-kilpailussa 10 000 000, muuten 1 000 000")
{
	CHECK(siBadgeAskel(L'I') == 10000000L);
	CHECK(siBadgeAskel(L'E') == 1000000L);   // Emit
	CHECK(siBadgeAskel(L'T') == 1000000L);   // emiTag
	CHECK(siBadgeAskel(L'S') == 1000000L);   // Sirit
	CHECK(siBadgeAskel(L' ') == 1000000L);   // no badge type
}

TEST_CASE("siBadgeAskel: siirretty numero ei voi olla oikean kortin numero")
{
	// The largest real numbers: Emit < 1 000 000, SportIdent SI11 < 10 000 000.
	long si11 = 9999999L, emit = 999999L;
	// SI5 229401 + 1 000 000 = 1229401 would be the number of an SI9 card; with the 10 000 000
	// step the smallest shifted number is larger than any SI number.
	CHECK(229401L + siBadgeAskel(L'I') > si11);
	CHECK(0L + siBadgeAskel(L'I') > si11);
	CHECK(0L + siBadgeAskel(L'E') > emit);
	// 30 legs (MAXOSUUSLUKU): 29 shifts fit into a 32-bit number.
	CHECK(si11 + 29L * siBadgeAskel(L'I') < 2147483647L);
}

TEST_CASE("siNaytettavaBadge: mahtuva numero sellaisenaan")
{
	CHECK(siNaytettavaBadge(229401L, 10000000L, 7) == 229401L);
	CHECK(siNaytettavaBadge(10229401L, 10000000L, 8) == 10229401L);
	CHECK(siNaytettavaBadge(1229401L, 1000000L, 7) == 1229401L);   // Emit unchanged
	CHECK(siNaytettavaBadge(10229401L, 10000000L, 0) == 10229401L); // no limit
}

TEST_CASE("siNaytettavaBadge: liian pitka siirretty koodi -> kortin oma numero")
{
	// in a 7-character field putfld would cut 10229401 -> "1022940" (wrong card)
	CHECK(siNaytettavaBadge(10229401L, 10000000L, 7) == 229401L);
	CHECK(siNaytettavaBadge(28647177L, 10000000L, 7) == 8647177L);  // 2 shifts
	CHECK(siNaytettavaBadge(129647177L, 10000000L, 8) == 9647177L);  // 12 shifts
	CHECK(siNaytettavaBadge(0L, 10000000L, 3) == 0L);
}

TEST_CASE("siMaxSiirrot: siirretty koodi pysyy alle toistomerkin 2 000 000 000")
{
	// SportIdent step: the largest card 9 999 999 -> 199 shifts (1 999 999 999)
	CHECK(siMaxSiirrot(9999999L, 10000000L) == 199L);
	CHECK(9999999L + siMaxSiirrot(9999999L, 10000000L) * 10000000L < 2000000000L);
	CHECK(siMaxSiirrot(229401L, 10000000L) == 199L);
	// a 30-leg relay never hits the limit, a 250-leg relay does
	CHECK(siMaxSiirrot(9999999L, 10000000L) >= 29L);
	CHECK(siMaxSiirrot(9999999L, 10000000L) < 249L);
	// Emit step: the limit is not reached in practice
	CHECK(siMaxSiirrot(999999L, 1000000L) == 1999L);   // 999 999 + 1999 * 1 000 000 = 1 999 999 999
	CHECK(999999L + (siMaxSiirrot(999999L, 1000000L) + 1) * 1000000L >= 2000000000L);
	// step 1 (code 200, laskemtn.cpp)
	CHECK(siMaxSiirrot(200L, 1L) == 1999999799L);
	// invalid inputs
	CHECK(siMaxSiirrot(-1L, 10000000L) == 0L);
	CHECK(siMaxSiirrot(9999999L, 0L) == 0L);
	CHECK(siMaxSiirrot(2000000000L, 10000000L) == 0L);
}

TEST_CASE("siViallinenEmit200: koodi 200 viallinen vain muussa kuin SportIdent-kilpailussa")
{
	CHECK(siViallinenEmit200(200L, L'E'));
	CHECK(siViallinenEmit200(200L, L'T'));
	CHECK_FALSE(siViallinenEmit200(200L, L'I'));    // SI5 card 200
	CHECK_FALSE(siViallinenEmit200(201L, L'E'));
	CHECK_FALSE(siViallinenEmit200(10000200L, L'I')); // shifted SI5 200
}

// ---------------------------------------------------------------------------
// Frame check of the EXT protocol: CRC-16, STX, ETX, LEN.

// One response frame of the EF/E1 kind: STX CMD LEN(0x83) 00 0A blocknum data[128]
// CRC_H CRC_L ETX. Returns the length (137).
static int ekstKehys(unsigned char *out, unsigned char cmd, int blk, int fill)
{
	int i, n = 0;
	unsigned int crc;

	out[n++] = 0x02; out[n++] = cmd; out[n++] = 0x83;
	out[n++] = 0x00; out[n++] = 0x0A; out[n++] = (unsigned char) blk;
	for (i = 0; i < 128; i++)
		out[n++] = (unsigned char) (fill + i);
	crc = siCrc16(out + 1, n - 1);
	out[n++] = (unsigned char) (crc >> 8);
	out[n++] = (unsigned char) (crc & 0xFF);
	out[n++] = 0x03;
	return n;
}

TEST_CASE("siCrc16: pyyntokehysten CRC:t vastaavat oikeaa asemaa")
{
	// The request CRCs below were verified against real pcap logs (see the
	// request frames in lue_SI, Tp/TpLaitteet.cpp).
	const unsigned char b1[]  = {0xB1, 0x00};
	const unsigned char ef0[] = {0xEF, 0x01, 0x00};
	const unsigned char ef1[] = {0xEF, 0x01, 0x01};
	const unsigned char ef4[] = {0xEF, 0x01, 0x04};
	const unsigned char ef5[] = {0xEF, 0x01, 0x05};
	const unsigned char ef6[] = {0xEF, 0x01, 0x06};
	const unsigned char ef7[] = {0xEF, 0x01, 0x07};
	const unsigned char e10[] = {0xE1, 0x01, 0x00};
	const unsigned char e11[] = {0xE1, 0x01, 0x01};
	const unsigned char e16[] = {0xE1, 0x01, 0x06};
	const unsigned char e17[] = {0xE1, 0x01, 0x07};
	const unsigned char bp[]  = {0xF9, 0x01, 0x01};

	CHECK(siCrc16(b1, 2)  == 0xB100u);
	CHECK(siCrc16(ef0, 3) == 0xE209u);
	CHECK(siCrc16(ef1, 3) == 0xE309u);
	CHECK(siCrc16(ef4, 3) == 0xE609u);
	CHECK(siCrc16(ef5, 3) == 0xE709u);
	CHECK(siCrc16(ef6, 3) == 0xE409u);
	CHECK(siCrc16(ef7, 3) == 0xE509u);
	CHECK(siCrc16(e10, 3) == 0x460Au);
	CHECK(siCrc16(e11, 3) == 0x470Au);
	CHECK(siCrc16(e16, 3) == 0x400Au);
	CHECK(siCrc16(e17, 3) == 0x410Au);
	CHECK(siCrc16(bp, 3)  == 0x170Au);
	CHECK(siCrc16(bp, 0)  == 0u);
}

TEST_CASE("siTarkistaKehykset: oikeat kehykset hyvaksytaan")
{
	// real request frames: STX CMD LEN data CRC ETX
	const unsigned char r1[] = {0x02, 0xB1, 0x00, 0xB1, 0x00, 0x03};
	const unsigned char r2[] = {0x02, 0xEF, 0x01, 0x00, 0xE2, 0x09, 0x03};
	unsigned char two[13];
	unsigned char buf[300];
	int n, puute = -1;

	CHECK(siTarkistaKehykset(r1, 6, &puute) == SIKEHYS_OK);
	CHECK(siTarkistaKehykset(r2, 7, &puute) == SIKEHYS_OK);
	memcpy(two, r1, 6);
	memcpy(two + 6, r2, 7);
	CHECK(siTarkistaKehykset(two, 13, &puute) == SIKEHYS_OK);
	// two response frames of a block read in a row
	n = ekstKehys(buf, 0xEF, 0, 0x10);
	n += ekstKehys(buf + n, 0xEF, 1, 0x40);
	CHECK(n == 274);
	CHECK(siTarkistaKehykset(buf, n, &puute) == SIKEHYS_OK);
	CHECK(puute == 0);
}

TEST_CASE("siTarkistaKehykset: kesken jaanyt kehys ilmoittaa puuttuvat tavut")
{
	unsigned char buf[300];
	int n, puute = -1;

	n = ekstKehys(buf, 0xEF, 0, 0);
	// CRC and ETX not yet received
	CHECK(siTarkistaKehykset(buf, n - 3, &puute) == SIKEHYS_KESKEN);
	CHECK(puute == 3);
	CHECK(siTarkistaKehykset(buf, n - 1, &puute) == SIKEHYS_KESKEN);
	CHECK(puute == 1);
	// only the start of the header
	CHECK(siTarkistaKehykset(buf, 2, &puute) == SIKEHYS_KESKEN);
	CHECK(puute == 1);
	CHECK(siTarkistaKehykset(buf, 0, &puute) == SIKEHYS_KESKEN);
	CHECK(puute > 0);
	// a complete first frame and the start of the second
	n += ekstKehys(buf + n, 0xEF, 1, 0);
	CHECK(siTarkistaKehykset(buf, n - 10, &puute) == SIKEHYS_KESKEN);
	CHECK(puute == 10);
}

TEST_CASE("siTarkistaKehykset: virheellinen kehys hylataan")
{
	unsigned char buf[300], k[300];
	int n, n1, puute = -1;

	n = ekstKehys(buf, 0xEF, 0, 0x20);

	// a data byte changed -> CRC error
	memcpy(k, buf, n);
	k[50] ^= 0x01;
	CHECK(siTarkistaKehykset(k, n, &puute) == SIKEHYS_CRC);
	// the CRC changed
	memcpy(k, buf, n);
	k[n-2] ^= 0x80;
	CHECK(siTarkistaKehykset(k, n, &puute) == SIKEHYS_CRC);
	// the ETX replaced
	memcpy(k, buf, n);
	k[n-1] = 0x00;
	CHECK(siTarkistaKehykset(k, n, &puute) == SIKEHYS_ETX);
	// the STX replaced
	memcpy(k, buf, n);
	k[0] = 0x00;
	CHECK(siTarkistaKehykset(k, n, &puute) == SIKEHYS_STX);
	// a stray byte before the second frame -> the second frame starts wrong
	n1 = ekstKehys(k, 0xEF, 0, 0x20);
	k[n1] = 0x15;
	n = n1 + 1 + ekstKehys(k + n1 + 1, 0xEF, 1, 0x20);
	CHECK(siTarkistaKehykset(k, n, &puute) == SIKEHYS_STX);
	// the first error is returned before the incomplete last frame
	n1 = ekstKehys(k, 0xEF, 0, 0x20);
	k[10] ^= 0x04;
	ekstKehys(k + n1, 0xEF, 1, 0x20);
	CHECK(siTarkistaKehykset(k, n1 + 20, &puute) == SIKEHYS_CRC);
}

// ===========================================================================
// The whole chain from the bytes of a card to a split time:
// tulkSI -> siEmitLeimat -> siEnnakko -> split = ctrltime - enn.
//
// The two real bugs of the SportIdent reader (12 h added to punches after midnight,
// every split 1 s too late) were both born between two stages, so each stage passed
// its own unit test. This sweep builds cards from known true times and compares the
// split of every punch with the exact answer, for every EXT card type, with all start
// times of the day (so many cards cross midnight) and random read moments (tenths
// of a second come from the BIOS clock ticks like in lue_SI).
//
// Truth: the competitor starts at S (time of day), the zero moment of the card is Z
// (start punch if there is one, otherwise the check/clear punch). The advance enn must
// be S - Z and the split of a punch at time P must be P - S, all in whole seconds.
// ===========================================================================

struct KetjuTyyppi {
	int type, len, checkOff, startOff, finishOff, punchOff, punchStep, maxPunch;
	bool ext6;
};

static const KetjuTyyppi ketjuTyypit[] = {
	{  7, 256,  8, 12, 16,  56, 4, 40, false },   // SI9
	{  8, 256,  8, 12, 16, 128, 4, 30, false },   // SI10/11
	{  9, 256,  8, 12, 16, 136, 4, 30, false },   // SI8
	{ 10, 256,  8, 12, 16, 176, 4, 20, false },   // pCard
	{ 11, 256,  8, 12, 16,  56, 8, 25, false },   // tCard
	{ 12, 512, 28, 24, 20, 256, 4, 60, true  } }; // SI6 through the EXT protocol
#define N_KETJUTYYPIT ((int) (sizeof(ketjuTyypit)/sizeof(ketjuTyypit[0])))

static unsigned int ketjuRnd(unsigned int *s)
{
	*s ^= *s << 13;
	*s ^= *s >> 17;
	*s ^= *s << 5;
	return *s;
}

// time of day in seconds, 0..86399
static long ketjuPv(long x)
{
	return ((x % 86400L) + 86400L) % 86400L;
}

// PTD bit 0 = afternoon, the time field = seconds within the 12 h half
static void ketjuPunch(unsigned char *b, int off, unsigned char cn, long s)
{
	setPunch(b, off, (unsigned char) (s >= 43200L ? 1 : 0), cn, (unsigned) (s % 43200L));
}

// The advance as haeennakko calculated it before the 1 s fix (two separately truncated terms).
static long ketjuEnnVanha(long tlahto, long emtime, long ctlukija)
{
	long enn = (tlahto - KSEK*emtime)/SEK + ctlukija;
	enn = (enn + 51L*3600L) % (24L*3600L) - 3L*3600L;
	if (enn > 12L*3600L)
		enn = 0;
	return enn;
}

// Runs count random cards of one type through the chain. Returns the number of cards
// with a wrong split or advance; the first failure is described in first. oldEnn = true
// uses the old advance formula (to show that the sweep notices that bug). *wrapped counts
// the cards whose punches cross midnight, *tenths the cards read at a non-whole second.
static int ketjuSweep(const KetjuTyyppi *ty, unsigned int seed, int count, bool oldEnn,
	int *wrapped, int *tenths, char *first, int firstSize)
{
	unsigned int s = seed;
	int bad = 0, it;

	*wrapped = *tenths = 0;
	first[0] = 0;
	for (it = 0; it < count; it++) {
		unsigned char buf[512];
		SIResultTp result;
		unsigned char cc[50];
		UINT16 ct[50];
		long lukuaika, S, Z, C, e, off[40], P[40], F = -1, offF = 0, offR, Rs, tlahto, enn, implied;
		char detail[160];
		int mode = it % 3, t0 = (int) (ketjuRnd(&s) % 24), n, i, lkja = -1, wrong = 0, wrap = 0;
		INT32 SIt;
		double frac;

		detail[0] = 0;
		// half of the cards start in the two hours before midnight
		S = (it & 1) ? 79200L + (long) (ketjuRnd(&s) % 7200UL) : (long) (ketjuRnd(&s) % 86400UL);
		n = 1 + (int) (ketjuRnd(&s) % (unsigned) (ty->maxPunch < 20 ? ty->maxPunch : 20));
		if (mode == 1) {
			// start punch at the real start (jitter +-60 s), check punch earlier
			e = -60L + (long) (ketjuRnd(&s) % 121UL);
			Z = ketjuPv(S - e);
			C = ketjuPv(Z - 10L - (long) (ketjuRnd(&s) % 3000UL));
			}
		else {
			// no start punch: the check punch is the zero moment, from 3 h after the
			// start to 11 h before it
			e = -10800L + (long) (ketjuRnd(&s) % 51800UL);
			Z = C = ketjuPv(S - e);
			}
		off[0] = (e > 0 ? e : 0) + 70L + (long) (ketjuRnd(&s) % 300UL);
		for (i = 1; i < n; i++)
			off[i] = off[i-1] + 5L + (long) (ketjuRnd(&s) % 400UL);
		if (mode != 2) {
			offF = off[n-1] + 5L + (long) (ketjuRnd(&s) % 300UL);
			F = ketjuPv(Z + offF);
			}
		offR = (mode != 2 ? offF : off[n-1]) + 60L + (long) (ketjuRnd(&s) % 39600UL);
		if (offR > 60000L)
			offR = 60000L;
		Rs = ketjuPv(Z + offR);

		memset(buf, 0xEE, sizeof(buf));
		if (ty->ext6) {
			buf[10] = 0; buf[11] = 0x08; buf[12] = 0xD8; buf[13] = 0x57;
			}
		else
			buildBlock(buf, ty->len, 1009090UL);
		ketjuPunch(buf, ty->checkOff, 3, C);
		if (mode == 1)
			ketjuPunch(buf, ty->startOff, 1, Z);
		if (F >= 0)
			ketjuPunch(buf, ty->finishOff, 2, F);
		for (i = 0; i < n; i++) {
			P[i] = ketjuPv(Z + off[i]);
			ketjuPunch(buf, ty->punchOff + i*ty->punchStep, (unsigned char) (31 + i), P[i]);
			if (i && P[i] < P[i-1])
				wrap = 1;
			}
		if (wrap)
			(*wrapped)++;
		frac = (double) (ketjuRnd(&s) % 1000UL) / 1000.0;
		SIt = (INT32) (((double) Rs + frac) * 1573040.0 / 86400.0);
		tulkSI((char *) buf, &result, SIt, ty->type, ty->len, t0);
		if (result.lukija % 10)
			(*tenths)++;
		// the read moment as the BIOS clock gave it must be the intended one (+-1 s)
		implied = (long) (((result.lukija + ((INT32) t0 + 48) * 36000L + 24L*36000L) %
			(24L*36000L)) / 10);
		if (ketjuPv(implied - Rs + 1) > 2)
			wrong = 100;
		siEmitLeimat(&result, t0, cc, ct, 50, &lukuaika);
		for (i = 1; i < 50; i++)
			if (cc[i] == 250)
				lkja = i;
		tlahto = ketjuPv(S - 3600L*t0) * 1000L;
		if (lkja < 0)
			wrong |= 1;
		else {
			enn = oldEnn ? ketjuEnnVanha(tlahto, result.lukija, ct[lkja]) :
				siEnnakko(tlahto, result.lukija, ct[lkja]);
			if (enn != e)
				wrong |= 2;
			for (i = 0; i < n; i++) {
				if (cc[i+1] != 31 + i || (long) ct[i+1] - enn != off[i] - e) {
					if (!(wrong & 4))
						sprintf(detail, " punch %d: code %d ct %ld want %ld (card %02X %02X time %ld)", i, (int) cc[i+1],
							(long) ct[i+1] - enn, off[i] - e, (int) (unsigned char) result.cc[i+1], 0, (long) result.ct[i+1]);
					wrong |= 4;
					}
				}
			if (F >= 0 && (cc[n+1] != 240 || (long) ct[n+1] - enn != offF - e))
				wrong |= 8;
			}
		if (wrong) {
			if (!bad)
				sprintf(first, "type %d seed %u card %d mode %d t0 %d: S=%ld Z=%ld e=%ld enn=%ld lukija=%ld flags=%d%s",
					ty->type, seed, it, mode, t0, S, Z, e, lkja < 0 ? 0L : enn, (long) result.lukija, wrong, detail);
			bad++;
			}
		}
	return bad;
}

TEST_CASE("Ketju kortti -> leimat -> ennakko -> valiaika: oikea aika joka korttityypilla ja kellonajalla")
{
	int k;

	for (k = 0; k < N_KETJUTYYPIT; k++) {
		char first[400];
		int wrapped, tenths, bad;

		bad = ketjuSweep(&ketjuTyypit[k], 12345u + k, 3000, false, &wrapped, &tenths, first, sizeof(first));
		INFO(first);
		CHECK(bad == 0);
		// the sweep must really exercise midnight and the tenths of the read moment
		CHECK(wrapped > 100);
		CHECK(tenths > 1000);
		}
}

TEST_CASE("Ketju: sama pyyhkaisy loytaa vanhan 1 s virheen (testin herkkyys)")
{
	// The old formula is wrong by exactly one second whenever the reader row has lost
	// tenths, which is nearly always. If this ever passes with 0 mistakes the sweep
	// above is no longer able to see the bug.
	char first[400];
	int wrapped, tenths, bad;

	bad = ketjuSweep(&ketjuTyypit[0], 777u, 3000, true, &wrapped, &tenths, first, sizeof(first));
	CHECK(bad > 2000);
}


// ---------------------------------------------------------------------------
// Real cards read with SI Config 2026-12-19 00:34 (controls 31..55 punched 22:56 -> 00:02,
// the last two punches after midnight). Block 0 and block 1 of the card memory (128 bytes
// each, without the protocol header) are the buffer of tulkSI. The start times and the
// read moments are those of the competition data and the log; the expected values are
// not what the program printed but punch time minus start time, calculated from the
// raw bytes by hand: split = ctrltime - enn must be exactly that for every punch. The
// competitor data field of the card (bytes 32..55, name and club) is blanked.
// ---------------------------------------------------------------------------

static const unsigned char kulta1009090[256] = {
	0x67,0xF4,0xA7,0x71,0xEA,0xEA,0xEA,0xEA,0x0B,0xFF,0x99,0xD2,0xEE,0xEE,0xEE,0xEE,
	0xEE,0xEE,0xEE,0xEE,0x00,0x37,0x19,0xEF,0x01,0x0F,0x65,0xC2,0x0C,0xFF,0x74,0x24,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0B,0x1F,0x99,0xF4,0x0B,0x20,0x9A,0x23,
	0x0B,0x21,0x9A,0x39,0x0B,0x22,0x9A,0x4F,0x0B,0x23,0x9A,0x68,0x0B,0x24,0x9A,0x80,
	0x0B,0x25,0x9A,0x95,0x0B,0x26,0x9A,0xAF,0x0B,0x27,0x9A,0xC8,0x0B,0x28,0x9A,0xDD,
	0x0B,0x29,0x9A,0xF8,0x0B,0x2A,0x9B,0x0E,0x0B,0x2B,0x9B,0x27,0x0B,0x2C,0x9B,0x40,
	0x0B,0x2D,0x9B,0x58,0x0B,0x2E,0x9B,0x74,0x0B,0x2F,0x9B,0x8E,0x0B,0x30,0x9B,0xA6,
	0x0B,0x31,0x9B,0xBE,0x0B,0x32,0x9B,0xD9,0x0B,0x33,0x9B,0xF7,0x0B,0x34,0xA7,0xA3,
	0x0B,0x35,0xA7,0xBF,0x0C,0x36,0x00,0x20,0x0C,0x37,0x00,0x8D,0xEE,0xEE,0xEE,0xEE,
	0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,
	0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,
	0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,
	0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,
	0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,
	0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE
	};
static const long kultaVali1009090[25] = {
	1372, 1419, 1441, 1463, 1488, 1512, 1533, 1559,
	1584, 1605, 1632, 1654, 1679, 1704, 1728, 1756,
	1782, 1806, 1830, 1857, 1887, 4875, 4903, 5192,
	5301
	};

static const unsigned char kulta2170603[256] = {
	0xC5,0xED,0x80,0x9A,0xEA,0xEA,0xEA,0xEA,0x0B,0xFF,0x99,0xD0,0xEE,0xEE,0xEE,0xEE,
	0xEE,0xEE,0xEE,0xEE,0x00,0x37,0x19,0xD8,0x02,0x21,0x1E,0xEB,0xFF,0xFF,0xB7,0x35,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0B,0x1F,0x99,0xF2,0x0B,0x20,0x9A,0x21,
	0x0B,0x21,0x9A,0x36,0x0B,0x22,0x9A,0x4D,0x0B,0x23,0x9A,0x65,0x0B,0x24,0x9A,0x7D,
	0x0B,0x25,0x9A,0x92,0x0B,0x26,0x9A,0xAC,0x0B,0x27,0x9A,0xC6,0x0B,0x28,0x9A,0xDB,
	0x0B,0x29,0x9A,0xF5,0x0B,0x2A,0x9B,0x0C,0x0B,0x2B,0x9B,0x24,0x0B,0x2C,0x9B,0x3D,
	0x0B,0x2D,0x9B,0x56,0x0B,0x2E,0x9B,0x71,0x0B,0x2F,0x9B,0x8B,0x0B,0x30,0x9B,0xA3,
	0x0B,0x31,0x9B,0xBB,0x0B,0x32,0x9B,0xD5,0x0B,0x33,0x9B,0xF2,0x0B,0x34,0xA7,0xA0,
	0x0B,0x35,0xA7,0xBB,0x0C,0x36,0x00,0x1A,0x0C,0x37,0x00,0x88,0xEE,0xEE,0xEE,0xEE,
	0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE,0xEE
	};
static const long kultaVali2170603[25] = {
	1490, 1537, 1558, 1581, 1605, 1629, 1650, 1676,
	1702, 1723, 1749, 1772, 1796, 1821, 1846, 1873,
	1899, 1923, 1947, 1973, 2002, 4992, 5019, 5306,
	5416
	};

// Runs the chain for one real card: lukija is the read moment (tenths relative to t0 = 12,
// em->time), tlahto the start in ms relative to t0, ctlukija the reader row seen in the log.
static void ketjuKulta(const unsigned char *raw, int type, long badge, long tlahto, long lukija,
	long ctlukija, long ennOdotus, const long *vali, int n)
{
	unsigned char cc[50];
	UINT16 ct[50];
	long lukuaika, enn;
	SIResultTp result;
	int i, lkja = -1;

	tulkSI((char *) raw, &result, 0, type, 256, 12);
	CHECK(result.badge == badge);
	result.lukija = (INT32) lukija;
	siEmitLeimat(&result, 12, cc, ct, 50, &lukuaika);
	for (i = 1; i < 50; i++)
		if (cc[i] == 250)
			lkja = i;
	REQUIRE(lkja == n + 1);
	CHECK(ct[lkja] == ctlukija);
	enn = siEnnakko(tlahto, lukija, ct[lkja]);
	CHECK(enn == ennOdotus);
	for (i = 0; i < n; i++) {
		CHECK((int) cc[i+1] == 31 + i);
		CHECK((long) ct[i+1] - enn == vali[i]);
		}
}

TEST_CASE("Ketju: oikea SI9-kortti 1009090, leimat puolenyon yli, valiajat tasmalleen")
{
	ketjuKulta(kulta1009090, 7, 1009090L, 37920000L + 120000L, -416327L, 5389L, -1338L, kultaVali1009090, 25);
}

TEST_CASE("Ketju: oikea SI8-kortti 2170603, leimat puolenyon yli, valiajat tasmalleen")
{
	ketjuKulta(kulta2170603, 9, 2170603L, 37920000L, -416368L, 5387L, -1456L, kultaVali2170603, 25);
}

TEST_CASE("Ketju: leima tasan kello 00:00:00 ei katoa (aika 0 on oikea aika, ei tyhja paikka)")
{
	// SI9 card, cleared 23:59:00, punches 23:59:58, 00:00:00 and 00:00:03. The middle one has
	// the time 0, which used to be read as an empty slot: it kept the time 0 instead of 60 s
	// from the zero moment.
	unsigned char buf[256];
	SIResultTp result;
	unsigned char cc[50];
	UINT16 ct[50];
	long lukuaika;

	buildBlock(buf, 256, 1009090UL);
	ketjuPunch(buf, 8, 3, 86340L);               // check 23:59:00
	ketjuPunch(buf, 56, 31, 86398L);             // 23:59:58
	ketjuPunch(buf, 60, 32, 0L);                 // 00:00:00
	ketjuPunch(buf, 64, 33, 3L);                 // 00:00:03
	tulkSI((char *) buf, &result, 0, 7, 256, 0);
	CHECK(result.ct[1] == 86398L);
	CHECK(result.ct[2] == 0L);
	CHECK(result.ct[3] == 3L);
	siEmitLeimat(&result, 0, cc, ct, 50, &lukuaika);
	CHECK(cc[1] == 31); CHECK(ct[1] == 58);
	CHECK(cc[2] == 32); CHECK(ct[2] == 60);
	CHECK(cc[3] == 33); CHECK(ct[3] == 63);
}

TEST_CASE("Ketju: ensimmainen leima tasan 00:00:00 on nollahetki, kun lahtoa ja nollausta ei ole")
{
	SIResultTp r;
	unsigned char cc[50];
	UINT16 ct[50];
	long lukuaika;

	tyhjaTulos(&r);
	r.cc[1] = 31; r.ct[1] = 0;                   // 00:00:00, a real time
	r.cc[2] = 32; r.ct[2] = 100;
	r.lukija = lukijaT(500);
	siEmitLeimat(&r, 0, cc, ct, 50, &lukuaika);
	CHECK(ct[1] == 0);
	CHECK(ct[2] == 100);
	CHECK(cc[3] == 250); CHECK(ct[3] == 500);
}

TEST_CASE("SI5: leima tallentunut aikana 0 (12:00:00) kaannetaan +12 h kuten muutkin")
{
	// 11:59:59 and then a punch stored as 0 = 12:00:00 (SI5 has only a 12 h clock).
	SI5tp tp;
	SIResultTp result;

	memset(&tp, 0, sizeof(tp));
	tp.row[0].c[0].cc = 31;
	tp.row[0].c[0].ct[0] = (char) (43199 >> 8); tp.row[0].c[0].ct[1] = (char) 43199;
	tp.row[0].c[1].cc = 32;
	tp.row[0].c[1].ct[0] = 0; tp.row[0].c[1].ct[1] = 0;
	tulkSI((char *) &tp, &result, siTics(12, 30, 0), 5, sizeof(tp), 0);
	CHECK(result.ct[1] == 43199L);
	CHECK(result.ct[2] == 43200L);
}

// ---------------------------------------------------------------------------
// A card with no start punch and no check/clear punch, whose first control is punched at
// exactly 00:00:00. The first punch is then the zero moment, so its relative time
// ctrltime is 0 - the same value as an empty slot. HK (tarkista in HkEmit.cpp) accepts
// the first course control whatever its time ("i == 0 ||"), and the relay version
// (VEmit.cpp) has no time test there at all. This test pins what can be tested in the unit
// test project: the control code and time survive, and split = ctrltime - enn is exact.
// ---------------------------------------------------------------------------

TEST_CASE("Ketju: ei lahtoa eika nollausta, ensimmainen rasti tasan 00:00:00 (nollahetki), kaikki korttityypit")
{
	static const long offs[3] = { 0L, 70L, 150L };          // control 1 at the zero moment
	static const long starts[4] = { -600L, -45L, -7200L, -10000L }; // start before 00:00:00 (siEnnakko range: -3 h..+12 h)
	size_t t;
	int si, k;

	for (t = 0; t < sizeof(ketjuTyypit)/sizeof(ketjuTyypit[0]); t++) {
		const KetjuTyyppi *ty = &ketjuTyypit[t];
		for (si = 0; si < 4; si++) {
			unsigned char buf[512], cc[50];
			UINT16 ct[50];
			SIResultTp result;
			long lukuaika, S = starts[si], Rs = 900L, tlahto, enn;
			int lkja = -1;
			INT32 SIt;

			memset(buf, 0xEE, sizeof(buf));
			if (ty->ext6) {
				buf[10] = 0; buf[11] = 0x08; buf[12] = 0xD8; buf[13] = 0x57;
				}
			else
				buildBlock(buf, ty->len, 1009090UL);
			// no check, start or finish punch: the 0xEE fill of the card means "none"
			for (k = 0; k < 3; k++)
				ketjuPunch(buf, ty->punchOff + k*ty->punchStep, (unsigned char) (31 + k), offs[k]);
			SIt = (INT32) ((double) Rs * 1573040.0 / 86400.0 + 0.5);
			tulkSI((char *) buf, &result, SIt, ty->type, ty->len, 0);
			CHECK(result.cc[1] == 31);
			CHECK(result.ct[1] == 0L);                    // 00:00:00 survived the card reading
			CHECK(result.ct[2] == 70L);
			CHECK(result.ct[3] == 150L);
			siEmitLeimat(&result, 0, cc, ct, 50, &lukuaika);
			CHECK(cc[1] == 31); CHECK(ct[1] == 0);        // zero moment = first punch
			CHECK(cc[2] == 32); CHECK(ct[2] == 70);
			CHECK(cc[3] == 33); CHECK(ct[3] == 150);
			for (k = 1; k < 50; k++)
				if (cc[k] == 250)
					lkja = k;
			REQUIRE(lkja > 0);
			tlahto = (((S % 86400L) + 86400L) % 86400L) * 1000L;
			enn = siEnnakko(tlahto, result.lukija, ct[lkja]);
			CHECK(enn == S);                              // start - zero moment
			CHECK((long) ct[1] - enn == offs[0] - S);     // split of control 1 from the start
			CHECK((long) ct[2] - enn == offs[1] - S);
			CHECK((long) ct[3] - enn == offs[2] - S);
			}
		}
}


// ===========================================================================
// Real cards of 2026-12-20: start station code 31, controls 32 and 33, finish station 100
// (SI Config log, six cards of different types). Raw bytes in the fixture header.
// ===========================================================================

static void siRealPuskuri(const SiRealCard20261220 *c, unsigned char *buf, int *buflen)
{
	memset(buf, c->type == 5 ? 0 : 0xEE, 640);
	memcpy(buf, c->raw, c->len);
	*buflen = (c->type == 5) ? (int) sizeof(SI5tp) : c->len;
}

TEST_CASE("Oikeat kortit 2026-12-20: lahto 31, rastit 32 ja 33, maali 100 - kentat ja rivit kaikilla korttityypeilla")
{
	int k, t0;

	for (t0 = 0; t0 <= 12; t0 += 12) {
		for (k = 0; k < 6; k++) {
			const SiRealCard20261220 *c = &siRealCards20261220[k];
			unsigned char buf[640], cc[50];
			UINT16 ct[50];
			SIResultTp result;
			long lukuaika;
			int buflen;

			INFO("badge " << c->badge << " t0 " << t0);
			siRealPuskuri(c, buf, &buflen);
			tulkSI((char *) buf, &result, siTics(c->readH, c->readM, c->readS), c->type, buflen, t0);
			CHECK(result.badge == c->badge);
			CHECK(result.start == c->start);
			CHECK(result.finish == c->finish);
			CHECK((int) (unsigned char) result.cc[1] == 32);
			CHECK(result.ct[1] == c->c32);
			CHECK((int) (unsigned char) result.cc[2] == 33);
			CHECK(result.ct[2] == c->c33);
			CHECK((int) (unsigned char) result.cc[3] == 0);

			// The zero moment is the start punch: the rows are the splits from the start.
			siEmitLeimat(&result, t0, cc, ct, 50, &lukuaika);
			CHECK((int) cc[1] == 32); CHECK((long) ct[1] == c->c32 - c->start);
			CHECK((int) cc[2] == 33); CHECK((long) ct[2] == c->c33 - c->start);
			CHECK((int) cc[3] == 240); CHECK((long) ct[3] == c->finish - c->start);
			CHECK((int) cc[4] == 250); CHECK((long) ct[4] > (long) ct[3]);
			CHECK(cc[5] == 0);
			}
		}
}


// ===========================================================================
// Real cards of 2026-12-22 (SI Config log 09:18): errors on the course 32, 33, 100 - an extra
// control 31, a missing 32, 33 and 32 in the wrong order, 32 twice, the finish station in
// control mode (code 100). No start punch and no finish field: the zero moment is the check punch.
// ===========================================================================

TEST_CASE("Oikeat kortit 2026-12-22: ylimaarainen, puuttuva, vaarassa jarjestyksessa - rivit nollahetkesta (tarkastusleima)")
{
	int k, i, t0;

	for (t0 = 0; t0 <= 12; t0 += 12) {
		for (k = 0; k < 6; k++) {
			const SiErrCard20261222 *c = &siErrCards20261222[k];
			unsigned char buf[640], cc[50];
			UINT16 ct[50];
			SIResultTp result;
			long lukuaika;
			int buflen;

			INFO("badge " << c->badge << " t0 " << t0);
			memset(buf, c->type == 5 ? 0 : 0xEE, 640);
			memcpy(buf, c->raw, c->len);
			buflen = (c->type == 5) ? (int) sizeof(SI5tp) : c->len;
			tulkSI((char *) buf, &result, siTics(c->readH, c->readM, c->readS), c->type, buflen, t0);
			CHECK(result.badge == c->badge);
			CHECK(result.start == TMAALI0);
			CHECK(result.finish == TMAALI0);
			CHECK(result.check == c->zero);
			for (i = 0; i < c->n; i++) {
				CHECK((int) (unsigned char) result.cc[i+1] == c->code[i]);
				CHECK(result.ct[i+1] == c->time[i]);
				}
			CHECK((int) (unsigned char) result.cc[c->n+1] == 0);

			siEmitLeimat(&result, t0, cc, ct, 50, &lukuaika);
			for (i = 0; i < c->n; i++) {
				CHECK((int) cc[i+1] == c->code[i]);
				CHECK((long) ct[i+1] == c->time[i] - c->zero);
				}
			CHECK((int) cc[c->n+1] == 250);              // no finish row 240
			}
		}
}


// ===========================================================================
// Time limit of reading one card (SIAIKARAJA): siLukuRaja
// ===========================================================================

TEST_CASE("siLukuRaja: oletus 5 s, 1-60 s sellaisenaan, rajat 1 ja 60")
{
	CHECK(siLukuRaja(0) == 91L);                 // not set: the default 5 s (18.2 ticks/s)
	CHECK(siLukuRaja(-3) == 91L);
	CHECK(siLukuRaja(5) == 91L);
	CHECK(siLukuRaja(1) == 18L);
	CHECK(siLukuRaja(10) == 182L);
	CHECK(siLukuRaja(60) == 1092L);
	CHECK(siLukuRaja(61) == 1092L);              // at most 60 s
	CHECK(siLukuRaja(1000) == 1092L);
}


// ===========================================================================
// Real cards of 2026-12-22 10:49: after the finish punch 100 an extra punch of the control 240 (a code
// of the reader range). A repeated read of a card is recognised by the codes of all rows.
// ===========================================================================

static void siExtraRivit(const unsigned char *raw, const SiExtraCard20261222 *c, unsigned char *cc, UINT16 *ct)
{
	unsigned char buf[640];
	SIResultTp result;
	long lukuaika;
	int buflen;

	memset(buf, c->type == 5 ? 0 : 0xEE, 640);
	memcpy(buf, raw, c->len);
	buflen = (c->type == 5) ? (int) sizeof(SI5tp) : c->len;
	tulkSI((char *) buf, &result, siTics(c->readH, c->readM, c->readS), c->type, buflen, 0);
	siEmitLeimat(&result, 0, cc, ct, 50, &lukuaika);
}

TEST_CASE("siSamaLeimalista: lisaleima lukijakoodilla 240 tunnistetaan uudeksi luvuksi oikeilla korteilla")
{
	int k, i;

	for (k = 0; k < 3; k++) {
		const SiExtraCard20261222 *c = &siExtraCards20261222[k];
		unsigned char cc1[50], cc2[50], cc3[50];
		UINT16 ct1[50], ct2[50], ct3[50];

		INFO("badge " << c->badge);
		siExtraRivit(c->raw, c, cc1, ct1);                 // with the extra punch
		siExtraRivit(c->base, c, cc2, ct2);                // without it
		siExtraRivit(c->raw, c, cc3, ct3);                 // the same card read again
		CHECK(siSamaLeimalista(cc1, cc3, 50));
		CHECK(siSamaLeimalista(cc2, cc2, 50));
		CHECK(!siSamaLeimalista(cc1, cc2, 50));            // the new punch of the code 240 is noticed
		CHECK(!siSamaLeimalista(cc2, cc1, 50));
		// the extra punch is a row of the code 240 before the reader row, the other rows are as without it
		for (i = 1; i < 50 && cc2[i] != 250; i++)
			CHECK(cc1[i] == cc2[i]);
		CHECK(cc1[i] == 240);
		CHECK(cc1[i+1] == 250);
		}
}

TEST_CASE("siSamaLeimalista: yksikin eri koodi tai pituus erottaa luvut")
{
	unsigned char a[6] = {0, 31, 32, 250, 0, 0};
	unsigned char b[6] = {0, 31, 32, 250, 0, 0};

	CHECK(siSamaLeimalista(a, b, 6));
	b[3] = 243;
	CHECK(!siSamaLeimalista(a, b, 6));
	b[3] = 250; b[4] = 240;
	CHECK(!siSamaLeimalista(a, b, 6));
	CHECK(siSamaLeimalista(a, b, 4));                      // only the first 4 rows are compared
}

// ===========================================================================
// Real cards with many punches (fixtures/SiRealCards20261222C.h).

static void siBigTulkinta(const SiBigCard20261222 *c, SIResultTp *result)
{
	unsigned char buf[640];
	int buflen;

	memset(buf, c->type == 5 ? 0 : 0xEE, sizeof(buf));
	memcpy(buf, c->raw, c->len);
	buflen = (c->type == 5) ? (int) sizeof(SI5tp) : c->len;
	tulkSI((char *) buf, result, siTics(c->readH, c->readM, c->readS), c->type, buflen, 0);
}

TEST_CASE("tulkSI real cards 20261222C: every punch code and time and the finish field are decoded")
{
	int k, i;

	for (k = 0; k < 6; k++) {
		const SiBigCard20261222 *c = &siBigCards20261222[k];
		SIResultTp result;

		INFO("badge " << c->badge);
		siBigTulkinta(c, &result);
		CHECK(result.badge == c->badge);
		CHECK(result.finish == c->finish);
		for (i = 0; i < c->n; i++) {
			INFO("punch " << i+1);
			CHECK((int) (unsigned char) result.cc[i+1] == c->codes[i]);
			CHECK((long) result.ct[i+1] == (c->type == 5 && i >= 30 ? SI_EI_AIKAA : c->times[i]));
			}
		CHECK((int) (unsigned char) result.cc[c->n+1] == 0);
		}
}

// With 50 places (MAXNLEIMA) row 0 is empty and siEmitLeimat keeps at most 47 punches; the finish
// field (row 240) and the reader row (250) follow them. SI5 punches 31-36 have no time and
// must not hide the finish field.
TEST_CASE("siEmitLeimat real cards 20261222C: at most 47 punches are kept before finish and reader rows")
{
	int k, i;

	for (k = 0; k < 6; k++) {
		const SiBigCard20261222 *c = &siBigCards20261222[k];
		SIResultTp result;
		unsigned char cc[50];
		UINT16 ct[50];
		long lukuaika;
		int stored = c->n < 47 ? c->n : 47;
		int row = stored + 1;

		INFO("badge " << c->badge);
		siBigTulkinta(c, &result);
		result.lukija = (INT32) ((c->readH*3600L + c->readM*60L + c->readS) * 10L);
		siEmitLeimat(&result, 0, cc, ct, 50, &lukuaika);
		CHECK((int) cc[0] == 0);
		for (i = 0; i < stored; i++) {
			INFO("punch " << i+1);
			CHECK((int) cc[i+1] == c->codes[i]);
			if (c->times[i])
				CHECK((long) ct[i+1] == c->times[i] - c->zero);
			}
		CHECK((int) cc[row] == 240);
		CHECK((long) ct[row] == c->finish - c->zero);
		row++;
		CHECK((int) cc[row] == 250);
		for (i = row+1; i < 50; i++)
			CHECK((int) cc[i] == 0);
		}
}

// ---------------------------------------------------------------------------
// Review of PR #45, items 4-6.
// ---------------------------------------------------------------------------

TEST_CASE("Control code 238 does not end the punch list (EXT card)")
{
	unsigned char buf[256];
	SIResultTp result;

	buildBlock(buf, 256, 1009090UL);
	setPunch(buf, 8,  0, 238, 9*3600);          // check, start and finish from unit 238
	setPunch(buf, 12, 0, 238, 10*3600);
	setPunch(buf, 16, 0, 238, 11*3600);
	setPunch(buf, 56, 0, 31,  10*3600 + 60);
	setPunch(buf, 60, 0, 238, 10*3600 + 120);
	setPunch(buf, 64, 0, 32,  10*3600 + 180);
	tulkSI((char *) buf, &result, 0, 7, 256, 0);

	CHECK(result.check == 9*3600L);
	CHECK(result.start == 10*3600L);
	CHECK(result.finish == 11*3600L);
	CHECK((int) (unsigned char) result.cc[2] == 238);
	CHECK((int) (unsigned char) result.cc[3] == 32);
	CHECK(result.cc[4] == 0);
}

TEST_CASE("Control code 238 does not end the punch list (SI6)")
{
	SI6tp tp;
	SIResultTp result;

	memset(&tp, 0, sizeof(tp));
	memset(tp.pblk, 0xEE, sizeof(tp.pblk));     // every record empty
	tp.pblk[0].punch[0].PTD = 0; tp.pblk[0].punch[0].CN = (char) 238;
	tp.pblk[0].punch[0].PT[0] = 0; tp.pblk[0].punch[0].PT[1] = 10;
	tp.pblk[0].punch[1].PTD = 0; tp.pblk[0].punch[1].CN = 32;
	tp.pblk[0].punch[1].PT[0] = 0; tp.pblk[0].punch[1].PT[1] = 20;
	tulkSI((char *) &tp, &result, 0, 6, sizeof(tp), 0);

	CHECK((int) (unsigned char) result.cc[1] == 238);
	CHECK((int) (unsigned char) result.cc[2] == 32);
	CHECK(result.cc[3] == 0);
}

TEST_CASE("EXT card: a punch slightly earlier than the previous one keeps its PTD half-day")
{
	unsigned char buf[256];
	SIResultTp result;

	buildBlock(buf, 256, 1009090UL);
	setPunch(buf, 12, 0, 200, 10*3600);
	setPunch(buf, 56, 0, 31, 9*3600 + 3599);    // start unit 1 s ahead
	setPunch(buf, 60, 0, 32, 10*3600 + 50);
	setPunch(buf, 64, 0, 33, 10*3600 + 30);     // unit of this control is behind
	setPunch(buf, 68, 0, 34, 10*3600 + 90);
	tulkSI((char *) buf, &result, 0, 7, 256, 0);

	CHECK(result.ct[1] == 9*3600L + 3599);
	CHECK(result.ct[3] == 10*3600L + 30);
	CHECK(result.ct[4] == 10*3600L + 90);
}

TEST_CASE("SI5: a step back of seconds is a clock difference, not a new half-day")
{
	SI5tp tp;
	SIResultTp result;
	static const unsigned t[4] = { 36050, 36030, 36090, 60 };  // last one: 12:01
	int i;

	memset(&tp, 0, sizeof(tp));
	tp.ST[0] = (char) (36051 >> 8); tp.ST[1] = (char) 36051;
	for (i = 0; i < 4; i++) {
		tp.row[0].c[i].cc = (char) (31 + i);
		tp.row[0].c[i].ct[0] = (char) (t[i] >> 8);
		tp.row[0].c[i].ct[1] = (char) t[i];
		}
	tulkSI((char *) &tp, &result, siTics(12, 10, 0), 5, sizeof(tp), 0);

	CHECK(result.ct[1] == 36050L);
	CHECK(result.ct[2] == 36030L);
	CHECK(result.ct[3] == 36090L);
	CHECK(result.ct[4] == 43260L);
}

TEST_CASE("siEmitLeimat: a punch a few seconds before the start gets time 0")
{
	SIResultTp r;
	unsigned char cc[50];
	UINT16 ct[50];
	long lukuaika;

	tyhjaTulos(&r);
	r.start = 36000;
	r.cc[1] = 31; r.ct[1] = 35990;
	r.cc[2] = 32; r.ct[2] = 36200;
	r.lukija = lukijaT(36500);
	siEmitLeimat(&r, 0, cc, ct, 50, &lukuaika);
	CHECK(cc[1] == 31); CHECK(ct[1] == 0);
	CHECK(ct[2] == 200);
}

TEST_CASE("siEmitLeimat: finish time is kept when the unit clocks differ a little")
{
	SIResultTp r;
	unsigned char cc[50];
	UINT16 ct[50];
	long lukuaika;

	// finish unit 30 s ahead of the PC, card read 15 s after the finish punch
	tyhjaTulos(&r);
	r.start = 36000;
	r.cc[1] = 31; r.ct[1] = 36100;
	r.finish = 36430;
	r.lukija = lukijaT(36415);
	siEmitLeimat(&r, 0, cc, ct, 50, &lukuaika);
	CHECK(cc[2] == 240); CHECK(ct[2] == 430);
	CHECK(cc[3] == 250); CHECK(ct[3] == 415);

	// finish unit 30 s behind the last control
	tyhjaTulos(&r);
	r.start = 36000;
	r.cc[1] = 31; r.ct[1] = 36400;
	r.finish = 36380;
	r.lukija = lukijaT(36500);
	siEmitLeimat(&r, 0, cc, ct, 50, &lukuaika);
	CHECK(cc[2] == 240); CHECK(ct[2] == 380);
}

// Item 7 of the same review.
TEST_CASE("SI5: finish time of a run that crosses 12:00")
{
	SI5tp tp;
	SIResultTp result;
	static const unsigned t[2] = { 11*3600 + 50*60, 5*60 };     // 11:50 and 12:05
	int i;

	memset(&tp, 0, sizeof(tp));
	tp.ST[0] = (char) (41400 >> 8); tp.ST[1] = (char) 41400;    // start 11:30
	tp.FT[0] = (char) (600 >> 8); tp.FT[1] = (char) 600;        // finish 12:10
	tp.CT[0] = tp.CT[1] = (char) 0xEE;
	for (i = 0; i < 2; i++) {
		tp.row[0].c[i].cc = (char) (31 + i);
		tp.row[0].c[i].ct[0] = (char) (t[i] >> 8);
		tp.row[0].c[i].ct[1] = (char) t[i];
		}
	tulkSI((char *) &tp, &result, siTics(12, 15, 0), 5, sizeof(tp), 0);

	CHECK(result.finish == 12*3600L + 10*60);
}

TEST_CASE("SI5: check, start and first punch across 12:00")
{
	SI5tp tp;
	SIResultTp result;

	memset(&tp, 0, sizeof(tp));
	tp.CT[0] = (char) (43080 >> 8); tp.CT[1] = (char) 43080;    // check 11:58
	tp.ST[0] = 0; tp.ST[1] = 60;                                // start 12:01
	tp.FT[0] = tp.FT[1] = (char) 0xEE;
	tp.row[0].c[0].cc = 31;
	tp.row[0].c[0].ct[0] = (char) (300 >> 8); tp.row[0].c[0].ct[1] = (char) 300;  // 12:05
	tulkSI((char *) &tp, &result, siTics(12, 15, 0), 5, sizeof(tp), 0);

	CHECK(result.check == 43080L);
	CHECK(result.start == 43260L);
	CHECK(result.ct[1] == 43500L);
	CHECK(result.finish == TMAALI0);
}

// Item 9 of the same review: a response larger than the buffer (siHaeKasvavaan).
struct SiHakuKoe {
	int pituus, er, tila, kutsut;
};

static int siHakuKoeFn(void *ctx, char *buf, int buflen, int *haettu, int *katkaistu, int *tila)
{
	SiHakuKoe *k = (SiHakuKoe *) ctx;

	k->kutsut++;
	*tila = k->tila;
	*katkaistu = k->pituus >= buflen;
	*haettu = *katkaistu ? buflen - 1 : k->pituus;
	memset(buf, 'x', *haettu);
	return k->er;
}

TEST_CASE("siHaeKasvavaan: the buffer grows until the response fits")
{
	SiHakuKoe k = {900, 0, 200, 0};
	int koko = 100, haettu, katkaistu, tila;
	char *buf = (char *) malloc(koko);

	CHECK(siHaeKasvavaan(siHakuKoeFn, &k, &buf, &koko, 10000, &haettu, &katkaistu, &tila) == 0);
	CHECK(katkaistu == 0);
	CHECK(haettu == 900);
	CHECK(koko == 1600);
	CHECK(k.kutsut == 5);
	free(buf);
}

TEST_CASE("siHaeKasvavaan: stops at the largest size, and does not grow after an error")
{
	SiHakuKoe k = {900, 0, 200, 0};
	int koko = 100, haettu, katkaistu, tila;
	char *buf = (char *) malloc(koko);

	siHaeKasvavaan(siHakuKoeFn, &k, &buf, &koko, 500, &haettu, &katkaistu, &tila);
	CHECK(katkaistu == 1);
	CHECK(koko == 500);
	CHECK(k.kutsut == 4);

	k.tila = 500;
	k.kutsut = 0;
	siHaeKasvavaan(siHakuKoeFn, &k, &buf, &koko, 10000, &haettu, &katkaistu, &tila);
	CHECK(k.kutsut == 1);
	free(buf);
}

TEST_CASE("siNollaamattomatLeimat: cleared card, old punches, old finish time")
{
	SIResultTp r;

	memset(&r, 0, sizeof(r));
	r.start = TMAALI0;
	r.check = 3600;			// check is made after clearing: does not count
	r.finish = TMAALI0;
	CHECK(siNollaamattomatLeimat(&r) == -1);
	r.finish = 61166L;
	CHECK(siNollaamattomatLeimat(&r) == -1);
	r.finish = 7200;
	CHECK(siNollaamattomatLeimat(&r) == 0);
	r.cc[1] = 32;
	r.cc[65] = (char) 238;
	CHECK(siNollaamattomatLeimat(&r) == 2);
}

TEST_CASE("siEmitLeimat: SI5 punches without a time keep the finish")
{
	SIResultTp r;
	unsigned char code[50];
	UINT16 tm[50];
	long luku;
	int i;

	memset(&r, 0, sizeof(r));
	r.start = 12*3600L;
	r.check = TMAALI0;
	for (i = 1; i <= 30; i++) { r.cc[i] = (char)(40 + i); r.ct[i] = r.start + 60*i; }
	r.cc[31] = 71;
	r.ct[31] = SI_EI_AIKAA;
	r.finish = r.start + 3600;
	r.lukija = (r.finish + 300) * 10;
	siEmitLeimat(&r, 0, code, tm, 50, &luku);
	CHECK(code[31] == 71);
	CHECK(tm[31] == tm[30]);
	CHECK(code[32] == 240);
	CHECK(tm[32] == 3600);
}

TEST_CASE("siLukijaPaikka: unnumbered readers do not replace each other")
{
	int regnly[4] = {0, 0, 0, 0};

	CHECK(siLukijaPaikka(regnly, 4, 7) == 3);
	regnly[3] = 7;
	CHECK(siLukijaPaikka(regnly, 4, 7) == 3);    // same type: as before
	CHECK(siLukijaPaikka(regnly, 4, 8) == 2);    // another type: next free
	regnly[0] = regnly[1] = regnly[2] = 9;
	CHECK(siLukijaPaikka(regnly, 4, 8) == 3);    // all taken: the last one
}
