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

#include <stdio.h>
#include <string.h>
#include <tptype.h>
#include <TpDef.h>

#include "sitypes.h"
#include "SITulkinta.h"

// t_time_l is also declared in tputil.h, but that cannot be included
// here: it pulls in windows.h and would make this compilation unit
// impossible to compile into the tests. The implementation (tputilv2/T_time_l.cpp) is independent.
extern long t_time_l(long tics, int t0);

// The fields of SI5tp/SI6tp are plain char fields. HkKisaWin is compiled
// with signed char (bcc32c does not obey "#pragma option
// -K" of tputil.h, and this file does not include it), so bytes >= 0x80
// (the 0xEE sentinel, the bytes of badge/time) are always read through this.
static inline long ub(char c) { return (unsigned char) c; }

// An unused punch record is EE EE EE EE {PTD, CN, time_H, time_L}. CN alone does
// not tell it apart: 238 (0xEE) is a valid control code. A punch time is below
// 43200, so it is never 0xEEEE.
static inline bool siTyhja(const unsigned char *p)
	{
	return p[1] == 0xEE && p[2] == 0xEE && p[3] == 0xEE;
	}

static inline bool siTyhja(const SI6P &p)
	{
	return ub(p.CN) == 0xEE && ub(p.PT[0]) == 0xEE && ub(p.PT[1]) == 0xEE;
	}

// ===========================================================================
// Generations of SportIdent cards and interpretation protocols.
//
// The type of a card (and thus the SItype value) is decided by the range of
// the badge number (SIID):
//   <1 000 000            SI6 (legacy protocol SItype 6, or through the EXT
//                          protocol SItype 12 - the same card generation,
//                          two different wire encodings)
//   1 000 000 - 1 999 999 SI9   (SItype 7)
//   2 000 000 - 3 999 999 SI8   (SItype 9)
//   4 000 000 - 5 999 999 pCard (SItype 10)
//   6 000 000 - 6 999 999 tCard (SItype 11)
//   >= 7 000 000          SI10/SI11 (SItype 8)
// SI5 cards (SItype 5) are not part of the SIID numbering - SItype is decided
// before this function, from the read command/protocol (see the caller
// lue_SI() in Tp/TpLaitteet.cpp).
//
// Two different hardware protocols:
//  - Legacy protocol (SItype 5, 6): the SI station sends the card contents
//    directly as a byte buffer matching a known struct (SI5tp/SI6tp, see sitypes.h) -
//    the interpretation is just reading the members of the struct.
//  - EXT protocol (SItype 7-12): a newer, extensible command set
//    where the header and punch data are at fixed byte offsets in the buffer
//    (not through a struct) - see tulkExtOtsikko/tulkExtLeimat below.
//
// Common to all types:
//  - A "punch" = one control visit. CN (control number, control code)
//    identifies the control; the time of the punch is stored as seconds from midnight.
//  - SI stores the time only with the accuracy of a 12 h period. Cards of the EXT
//    protocol and SI6 tell AM/PM in bit 0 of the PTD byte (the "half-day" flag),
//    which is used as it is. SI5 has no such bit: the half-day is inferred from the
//    previous punch/start and the read moment (case 5, tulkSI5Puolipaiva).
//  - In the byte buffers of the EXT protocol and SI6 an unused punch record is
//    EE EE EE EE (siTyhja). CN=0xEE alone is control code 238.
// ===========================================================================

// Interpretation of the header block of the EXT protocol: SIID (badge), check, finish and
// start punches. The same byte layout for all SItype 7-11 (SI9, SI10/SI11, SI8,
// pCard, tCard) - only the position/size of the split punches differs (see the callers,
// tulkExtLeimat). SItype 12 (SI6-EXT) does not use this: its header has a different
// byte layout, see case 12.
//
// Block 0 layout (pcap-verified, card 1009090):
//   [8]  PTD  [9]  CN   [10] time_H [11] time_L  - Check punch; also a reset
//        (clear, CN=255) writes here - SI Config shows it as the "Clear"
//        row. HkIV/VIv use this as the zero moment if there is no start punch.
//   [12] PTD  [13] CN   [14] time_H [15] time_L  - Start punch (CN=EE->no start)
//   [16] PTD  [17] CN   [18] time_H [19] time_L  - Finish punch
//   [24] CNS  [25:28] SIID (3 bytes, big-endian)
// PTD bit 0 = half-day flag: add 43200 s when set (times wrap at 12 h).
// The CNS byte (24) is not used here: the badge comes directly from the 3-byte
// SIID, not from the CN+CNS combination as with SI5 (case 5).
static void tulkExtOtsikko(const unsigned char *b, SIResultTp *result)
	{
	result->badge  = b[25]*65536L + b[26]*256L + b[27];
	result->check  = siTyhja(b+8) ? TMAALI0 :
		256L*b[10] + b[11] + (b[8]  & 1) * 43200L;
	result->finish = siTyhja(b+16) ? TMAALI0 :
		256L*b[18] + b[19] + (b[16] & 1) * 43200L;
	result->start  = siTyhja(b+12) ? TMAALI0 :
		256L*b[14] + b[15] + (b[12] & 1) * 43200L;
	}

// Interpretation of the split punch list of the EXT protocol: records {PTD, CN, time_H,
// time_L, ...} starting at byte start, record size step bytes (SI9/SI10-11/
// SI8/pCard/SI6-EXT: 4; tCard: 8 - the extra bytes are skipped), up to byte
// bound. An empty record ends the list. The same loop for all card types of the EXT
// protocol (SItype 7-12) - only start/step/bound differ between the callers.
static void tulkExtLeimat(const unsigned char *b, SIResultTp *result, int start, int step, int bound)
	{
	int i, r = 0;

	for (i = start; i + 3 < bound; i += step) {
		unsigned char cn = b[i+1];
		long pt;
		if (siTyhja(b+i)) break;
		pt = 256L*b[i+2] + b[i+3] + (b[i] & 1) * 43200L;
		r++;
		if (r < 66) {
			result->cc[r] = cn;
			// PTD bit 0 (in pt above) tells AM/PM. A time smaller than the previous
			// one is a punch after midnight or a unit whose clock is behind.
			result->ct[r] = pt;
			}
		}
	}

// SI5 stores times only in a 12 h period (0..43199 s) without morning/afternoon
// information (cf. bit 0 of PTD of EXT cards). Without a correction the punches of a card
// read in the afternoon would be 12 h off from the read moment calculated from
// the PC clock (row 250 of HkIV.cpp/VIv.cpp), so the finish time and the advance
// calculated from the card would also be 12 h wrong. The half-day (+0 or +12 h) is chosen
// so that the latest event of the card is closest before
// the read moment. The clock of the control units may be at most SI5_KELLOERO (1 h) ahead
// of the PC clock (an unsynchronised control unit), and the card must be read less than
// 11 h after the last punch.
// Empty start/check/finish (0xEEEE = 61166) are changed to TMAALI0 as with
// EXT cards; otherwise a real time shifted by +12 h, 17966 s (04:59:26),
// would be confused with the 61166 sentinel.
#define SI5_KELLOERO 3600L

// SI5 has only a 12 h clock. The time raw of the next event of the card, placed
// relative to the previous one *prev (-1 = none yet): up to SI5_KELLOERO earlier
// (the units are not exactly in time), otherwise later, in the next 12 h period
// if needed. Returns the time of day and updates *prev. 61166 = 0xEEEE (no time)
// is returned as it is.
static long siSI5Seuraava(long *prev, long raw)
	{
	long t = raw;

	if (raw == 61166L)
		return raw;
	if (*prev >= 0) {
		long d = ((raw - *prev) % 43200L + 43200L) % 43200L;
		if (d >= 43200L - SI5_KELLOERO)
			d -= 43200L;
		t = *prev + d;
		}
	*prev = t < 0 ? t + 86400L : t;
	return *prev % 86400L;
	}

static void tulkSI5Puolipaiva(SIResultTp *result, int t0)
	{
	long luku, ref = -1, d0, d1;
	int i;

	// Read moment as time of day in seconds, the same conversion as lukija_abs of
	// HkIV.cpp: lukija is in tenths relative to t0 (+/-12 h).
	luku = ((result->lukija + (t0 + 48) * 36000L + 24L*36000L) % (24L*36000L)) / 10;
	for (i = 30; i >= 1 && ref < 0; i--)
		if (result->cc[i])
			ref = result->ct[i];
	if (ref < 0 && result->finish != 61166L)
		ref = result->finish;
	if (ref < 0 && result->check != 61166L)
		ref = result->check;
	if (ref < 0 && result->start != 61166L)
		ref = result->start;
	if (ref >= 0) {
		// Time from the latest event to the read moment with each interpretation,
		// in the range [-SI5_KELLOERO, 24 h - SI5_KELLOERO).
		d0 = ((luku - ref + SI5_KELLOERO) % 86400L + 86400L) % 86400L - SI5_KELLOERO;
		d1 = ((luku - ref - 43200L + SI5_KELLOERO) % 86400L + 86400L) % 86400L - SI5_KELLOERO;
		if (d1 < d0) {
			for (i = 1; i <= 30; i++)
				if (result->cc[i])
					result->ct[i] = (result->ct[i] + 43200L) % 86400L;
			if (result->start != 61166L)
				result->start = (result->start + 43200L) % 86400L;
			if (result->check != 61166L)
				result->check = (result->check + 43200L) % 86400L;
			if (result->finish != 61166L)
				result->finish = (result->finish + 43200L) % 86400L;
			}
		}
	if (result->start == 61166L)
		result->start = TMAALI0;
	if (result->check == 61166L)
		result->check = TMAALI0;
	if (result->finish == 61166L)
		result->finish = TMAALI0;
	}

// Interprets SportIdent card data (buf) into the result structure. SItype:
// 5=SI5, 6=SI6, 7=SI9, 8=SI10/SI11, 9=SI8, 10=pCard, 11=tCard,
// 12=SI6 through the EXT protocol (see the overview above of the SIID ranges
// and protocols). SIt is the read time, buflen = the used length of SIbuf;
// returns 0 on success.
int tulkSI(char *buf, SIResultTp *result, INT32 SIt, int SItype, int buflen, int t0)
	{
	SI5tp *tp5;
	SI6tp *tp6;
	int r, i;

	memset(result, 0, sizeof(*result));
	result->lukija = t_time_l(SIt, t0);
	switch (SItype) {
		case 5: {
			// SI5 (legacy protocol): the card contents as an SI5tp struct (see
			// sitypes.h) - not at fixed byte offsets as in the EXT protocol.
			// Badge (CN) is 2 bytes (0-65535); CNS > 1 continues the series
			// (badge += CNS*100000) with newer SI5 cards, of which there are
			// more than 65536.
			// The punches are in a 6x5 matrix (row[6].c[5], 30 punches max):
			// row[r].ccx is the row's own "skip code" (stored into cc[31..36],
			// not into the real punches), row[r].c[i] the actual punches
			// (cc[1..30]/ct[1..30]).
			// Unused punch places are 00-EE-EE on the card (CN=0, time
			// 0xEEEE); they are left zero, otherwise the 61166 time would show as
			// ghost rows in the read view after the scaling of HkIV.cpp.
			tp5 = (SI5tp *) buf;
			result->badge = 256L * ub(tp5->CN[0]) + ub(tp5->CN[1]) +
				(ub(tp5->CNS) > 1 ? ub(tp5->CNS) * 100000L : 0);
			result->start = 256L * ub(tp5->ST[0]) + ub(tp5->ST[1]);
			result->check = 256L * ub(tp5->CT[0]) + ub(tp5->CT[1]);
			result->finish = 256L * ub(tp5->FT[0]) + ub(tp5->FT[1]);
			// The events of the card in their order: check, start, punches, finish
			// (siSI5Seuraava).
			long prev = -1;
			result->check = siSI5Seuraava(&prev, result->check);
			result->start = siSI5Seuraava(&prev, result->start);
			for (r = 0; r < 6; r++) {
				result->cc[31+r] = tp5->row[r].ccx;
				if (result->cc[31+r])
					result->ct[31+r] = SI_EI_AIKAA;   // punches 31-36 have no time
				for (i = 0; i < 5; i++) {
					if (ub(tp5->row[r].c[i].cc) == 0)
						continue;
					result->cc[1+i+5*r] = tp5->row[r].c[i].cc;
					result->ct[1+i+5*r] = siSI5Seuraava(&prev,
						256L*ub(tp5->row[r].c[i].ct[0]) + ub(tp5->row[r].c[i].ct[1]));
					}
				}
			result->finish = siSI5Seuraava(&prev, result->finish);
			tulkSI5Puolipaiva(result, t0);
			break;
			}
		case 6: {
			// SI6 (legacy protocol): the card contents as an SI6tp struct.
			// Badge (CN) is 4 bytes (big-endian) - a wider value range than the
			// 2 bytes of SI5, no need for a CNS-type series continuation.
			// st/chk/fi are single punches (start, check, finish),
			// each SI6P: {PTD, CN, PT[2]} - the same triple as in the punch records
			// of the EXT protocol (PTD bit 0 = half-day
			// flip), but here as their own named fields and not
			// as a list.
			int cnt;
			tp6 = (SI6tp *) buf;
			result->badge =
				ub(tp6->CN[3]) + 256L * (ub(tp6->CN[2]) + 256L * (ub(tp6->CN[1]) + 256L * ub(tp6->CN[0])));
			result->start =
					256L*ub(tp6->st.PT[0]) + ub(tp6->st.PT[1]) +
					(tp6->st.PTD & 1) * 43200L;
			result->check =
					256L*ub(tp6->chk.PT[0]) + ub(tp6->chk.PT[1]) +
					(tp6->chk.PTD & 1) * 43200L;
			// No check punch (0xEEEE) -> the clear punch (clr) in its place,
			// as with EXT cards (see tulkExtOtsikko).
			if (result->check == 61166L && !siTyhja(tp6->clr))
				result->check =
						256L*ub(tp6->clr.PT[0]) + ub(tp6->clr.PT[1]) +
						(tp6->clr.PTD & 1) * 43200L;
			result->finish =
					256L*ub(tp6->fi.PT[0]) + ub(tp6->fi.PT[1]) +
					(tp6->fi.PTD & 1) * 43200L;
			// pblk[0] and pblk[1] are two SEPARATE 32-punch blocks (64 total
			// capacity), not two copies of the same 32 slots - they used to
			// both write cc[1..32]/ct[1..32], so pblk[1] silently overwrote
			// pblk[0]'s punches (a card with 33-64 punches lost its first 32;
			// a card with <=32 punches had its real punches overwritten by
			// pblk[1]'s unused/0xEE slots). Fixed to concatenate: pblk[0] ->
			// cc[1..32], pblk[1] -> cc[33..64], stopping at the first
			// unused slot (siTyhja), same convention as the EXT-protocol
			// cards below.
			cnt = 0;
			for (r = 0; r < 2; r++) {
				for (i = 0; i < 32; i++) {
					unsigned char cn = (unsigned char) tp6->pblk[r].punch[i].CN;
					if (siTyhja(tp6->pblk[r].punch[i]))
						break;
					cnt++;
					if (cnt < 66) {
						result->cc[cnt] = cn;
						result->ct[cnt] =
							256L*(unsigned char) tp6->pblk[r].punch[i].PT[0] +
							(unsigned char) tp6->pblk[r].punch[i].PT[1] +
							(tp6->pblk[r].punch[i].PTD & 1) * 43200L;
						}
					}
				}
			break;
			}
		case 7: {
			// SI9 (SIID 1M-2M): split punches starting at byte 56, step 4,
			// up to byte 256 (the end of block 1, buf[128:256]).
			unsigned char *b = (unsigned char *) buf;
			tulkExtOtsikko(b, result);
			tulkExtLeimat(b, result, 56, 4, 256);
			break;
			}
		case 8: {
			// SI10/SI11 (SIID >=7M): split punches starting at byte 128
			// (block 4), continuing in additional blocks up to buflen
			// (256-640 bytes, 32 punches/block).
			unsigned char *b = (unsigned char *) buf;
			tulkExtOtsikko(b, result);
			tulkExtLeimat(b, result, 128, 4, buflen);
			break;
			}
		case 9: {
			// SI8 (SIID 2M-4M): split punches starting at byte 136
			// (block 1 offset 8), not at byte 56 as with SI9.
			unsigned char *b = (unsigned char *) buf;
			tulkExtOtsikko(b, result);
			tulkExtLeimat(b, result, 136, 4, 256);
			break;
			}
		case 10: {
			// pCard (SIID 4M-6M): split punches starting at byte 176
			// (block 1 byte 48), at most 20.
			unsigned char *b = (unsigned char *) buf;
			tulkExtOtsikko(b, result);
			tulkExtLeimat(b, result, 176, 4, 256);
			break;
			}
		case 11: {
			// tCard (SIID 6M-7M): split punches starting at byte 56,
			// at most 25, in 8-byte records {PTD, CN, time_H,
			// time_L, sub_H, sub_L, 0x00, 0x00} - the sub-seconds are skipped,
			// step 8 (not 4 as with the other EXT types).
			unsigned char *b = (unsigned char *) buf;
			tulkExtOtsikko(b, result);
			tulkExtLeimat(b, result, 56, 8, 256);
			break;
			}
		case 12: {
			// SI6 (SIID <1M) via EXT protocol (cmd 0xE1, trigger 0xE6) - a
			// different wire encoding of the same card generation as legacy
			// SI6 (case 6), not the same block layout as SI9+ (cases 7-11).
			//
			// Block 0 layout (verified against a real card, SIID 579671):
			//   [10:14] CN (badge, 4-byte big-endian - not the 3-byte SIID
			//           used by SI9+)
			//   [20] PTD [21] CN [22:24] time - Finish punch
			//   [24] PTD [25] CN [26:28] time - Start punch (CN=EE -> no start)
			//   [28] PTD [29] CN [30:32] time - Check punch
			//   [32] PTD [33] CN [34:36] time - Clear punch (-> check, if
			//        there is no check punch; see tulkExtOtsikko)
			//   [48:128] surname/firstname/country/club text (ignored)
			//
			// Block 1 (buf[128:256]) holds extended personalisation data
			// (e.g. an email address on some cards); not needed and not
			// parsed here.
			//
			// Blocks 6/7 (buf[256:384], buf[384:512]) each hold up to 32
			// {PTD, CN, time_H, time_L} punch records, same format as SI9+
			// (case 7), terminated by CN=0xEE.
			unsigned char *b = (unsigned char *) buf;
			result->badge  = b[10]*16777216L + b[11]*65536L + b[12]*256L + b[13];
			result->finish = siTyhja(b+20) ? TMAALI0 :
				256L*b[22] + b[23] + (b[20] & 1) * 43200L;
			result->start  = siTyhja(b+24) ? TMAALI0 :
				256L*b[26] + b[27] + (b[24] & 1) * 43200L;
			result->check  = siTyhja(b+28) ? TMAALI0 :
				256L*b[30] + b[31] + (b[28] & 1) * 43200L;
			if (result->check == TMAALI0 && !siTyhja(b+32))
				result->check = 256L*b[34] + b[35] + (b[32] & 1) * 43200L;
			tulkExtLeimat(b, result, 256, 4, buflen);
			break;
			}
		}
	return(0);
	}

long siBadgeAskel(wchar_t badgelaji)
	{
	return badgelaji == L'I' ? 10000000L : 1000000L;
	}

long siNaytettavaBadge(long badge, long askel, int len)
	{
	int n = 1;
	long b;

	for (b = badge; b >= 10 || b <= -10; b /= 10)
		n++;
	if (len > 0 && n > len && badge > 0 && askel > 0)
		return badge % askel;
	return badge;
	}

long siMaxSiirrot(long badge, long askel)
	{
	if (badge < 0 || askel <= 0 || badge >= 2000000000L)
		return 0;
	return (2000000000L - 1 - badge) / askel;
	}

bool siViallinenEmit200(long badge, wchar_t badgelaji)
	{
	return badge == 200 && badgelaji != L'I';
	}

// ===========================================================================
// The read sequence of an SI station (see SITulkinta.h and lue_SI in TpLaitteet.cpp).

int siTunnistaIlmoitus(const unsigned char *b, int n)
	{
	if (n < 4 || (b[1] == 102 && n < 10))
		return SIILM_ODOTA;
	if (b[0] == 0x02 && b[1] == 'F' && b[2] == 'I' && b[3] == 0x03)
		return SIILM_SI5;
	if (b[1] == 0xE5)
		return SIILM_SI5EXT;
	if (b[1] == 0xE8)
		return SIILM_SI9;
	if (b[1] == 0xE6)
		return SIILM_SI6EXT;
	if (b[1] == 102 && b[8] == 0x03)
		return SIILM_SI6;
	if (b[1] == 0x31)
		return SIILM_SI5AUTO;
	if (b[1] == 0xD3)
		return SIILM_D3;
	return SIILM_EI;
	}

// Length to collect by type, index SItype-5: SI5 133, SI6 402,
// SI9/SI10-11/SI8/pCard/tCard 256 (SI10/11 is refined by the punch count),
// SI6-EXT 512.
static const int SIdatalen[8] = {133, 402, 256, 256, 256, 256, 256, 512};

void siLukuAloita(SILukuTp *t, int SItype, int SIext, int *skip)
	{
	t->SItype = SItype;
	t->nblock = 0;
	t->nblocks_needed = 1;
	t->datalen = SIdatalen[SItype-5];
	*skip = (SItype == 7 || SItype == 12) ? 6 : (SIext ? 2 : 0);
	}

int siLukuSeuraava(SILukuTp *t, const unsigned char *buf, int l, int *skip)
	{
	int pyynto = SIPYY_EI;

	// SI9 family: block 0 read - the card type from the SIID (bytes 25..27).
	if (t->SItype == 7 && l == 128 && t->nblock == 0) {
		unsigned long siid = buf[25] * 65536L + buf[26] * 256L + buf[27];
		t->nblock = 1;
		*skip = 9;
		if (siid >= 7000000L) {
			// SI10/11: byte 22 = punch count -> 1..4 punch blocks (32/block).
			unsigned char rc = buf[22];
			t->SItype = 8;
			t->nblocks_needed = (rc + 31) / 32;
			if (t->nblocks_needed < 1) t->nblocks_needed = 1;
			if (t->nblocks_needed > 4) t->nblocks_needed = 4;
			t->datalen = 128 + t->nblocks_needed * 128;
			pyynto = SIPYY_SI11_B4;
			}
		else {
			if (siid >= 6000000L)
				t->SItype = 11;   // tCard
			else if (siid >= 4000000L)
				t->SItype = 10;   // pCard
			else if (siid >= 2000000L)
				t->SItype = 9;    // SI8
			t->datalen = SIdatalen[t->SItype-5];
			pyynto = SIPYY_SI9_B1;
			}
		}
	// SI10/11: the next punch block, until the needed ones have been read.
	if (t->SItype == 8 && t->nblock > 0 && t->nblock < t->nblocks_needed
		&& l == 128 + t->nblock * 128) {
		t->nblock++;
		*skip = 9;
		if (t->nblock == 2)
			pyynto = SIPYY_SI11_B5;
		else if (t->nblock == 3)
			pyynto = SIPYY_SI11_B6;
		else
			pyynto = SIPYY_SI11_B7;
		}
	// SI6-EXT: a fixed sequence of blocks 0, 1, 6, 7.
	if (t->SItype == 12 && l == 128 && t->nblock == 0) {
		t->nblock = 1;
		*skip = 9;
		pyynto = SIPYY_SI6X_B1;
		}
	else if (t->SItype == 12 && l == 256 && t->nblock == 1) {
		t->nblock = 2;
		*skip = 9;
		pyynto = SIPYY_SI6X_B6;
		}
	else if (t->SItype == 12 && l == 384 && t->nblock == 2) {
		t->nblock = 3;
		*skip = 9;
		pyynto = SIPYY_SI6X_B7;
		}
	return pyynto;
	}

int siAutosendAlku(const unsigned char *pre, int prelen, unsigned char *buf, int *dle)
	{
	int n = 0, k;

	buf[n++] = 0x02;
	buf[n++] = 0x02;
	buf[n++] = 0x31;
	for (k = 2; k < prelen; k++) {
		if (*dle) {
			buf[n++] = pre[k];
			*dle = 0;
			}
		else if (pre[k] == 16)
			*dle = 1;
		else
			buf[n++] = pre[k];
		}
	return n;
	}

// ===========================================================================
// Result of tulkSI as punches of emittp (see SITulkinta.h and tall_emit).

// Largest accepted clock difference around the finish field, seconds.
#define SI_MAALIVARA 300L

int siLukijaPaikka(const int *regnly, int n, int laji)
	{
	int i;

	for (i = n-1; i >= 0; i--)
		if (!regnly[i] || regnly[i] == laji)
			return i;
	return n-1;
	}

int siNollaamattomatLeimat(const SIResultTp *r)
	{
	int i, n = 0;

	for (i = 1; i < (int) sizeof(r->cc); i++)
		if (r->cc[i])
			n++;
	if (!n && (r->finish == 61166L || r->finish == TMAALI0))
		return -1;
	return n;
	}

void siEmitLeimat(const SIResultTp *r, int t0, unsigned char *ctrlcode,
	UINT16 *ctrltime, int maxn, long *lukuaika)
	{
	INT32 lukija_abs, start, check, finish;
	int i;

	*lukuaika = -1;
	memset(ctrlcode, 0, maxn);
	memset(ctrltime, 0, maxn * sizeof(UINT16));
	// lukija is on the t_time_l scale (tenths relative to t0, +/-12 h);
	// converted to time of day in seconds like the punches.
	lukija_abs = (INT32) (((r->lukija + ((INT32) t0 + 48) * 36000L + 24L*36000L) %
		(24L*36000L)) / 10);
	start = r->start == 61166L ? TMAALI0 : r->start;
	check = r->check == 61166L ? TMAALI0 : r->check;
	finish = r->finish == 61166L ? TMAALI0 : r->finish;
	// No start punch: the reset/check punch, if it is before the first
	// punch and at most 12 h earlier; otherwise the first punch (below).
	if (start == TMAALI0 && check != TMAALI0) {
		for (i = 1; i < maxn && !r->cc[i] && !r->ct[i]; i++) ;
		if (i >= maxn || (r->ct[i] - check + 86400L) % 86400L <= 43200L)
			start = check;
		}
	for (i = 0; i < maxn-2; i++) {
		ctrlcode[i] = (unsigned char) r->cc[i];
		if (r->ct[i] == SI_EI_AIKAA) {
			// A punch without a time repeats the time of the previous one, so that
			// it does not look later than the finish.
			ctrltime[i] = i ? ctrltime[i-1] : 0;
			continue;
			}
		ctrltime[i] = (UINT16) r->ct[i];
		if (start == TMAALI0 && (r->cc[i] || r->ct[i]))
			start = r->ct[i];
		if ((r->cc[i] || r->ct[i]) && start != TMAALI0)
			{
			long rel = (r->ct[i] - start + 86400L) % 86400L;

			// A punch just before the zero moment (unit clocks differ) would wrap to
			// almost 24 h, which ctrltime cannot hold.
			ctrltime[i] = (UINT16) (rel > 86400L - SI5_KELLOERO ? 0 : rel);
			}
		}
	for (i = maxn; i > 1; i--)
		if (ctrlcode[i-1])
			break;
	if (i < maxn-1 && i > 1) {
		// The finish field of the card is not cleared by the check: an old finish time of an
		// uncleared card is left out. A valid finish is not before the last punch and not
		// after the read moment (the reader row), with SI_MAALIVARA for the difference
		// between the clocks of the units and the PC.
		if (finish != TMAALI0 && start != TMAALI0) {
			long fin = (finish - start + 86400L) % 86400L;

			if (fin > 0 && fin + SI_MAALIVARA >= (long) ctrltime[i-1] &&
				fin <= (lukija_abs - start + 86400L) % 86400L + SI_MAALIVARA) {
				ctrlcode[i] = 240;
				ctrltime[i] = (UINT16) fin;
				i++;
				}
			}
		ctrlcode[i] = 250;
		if (start != TMAALI0)
			ctrltime[i] = (UINT16) ((lukija_abs - start + 86400L) % 86400L);
		else
			ctrltime[i] = (UINT16) ((lukija_abs + 86400L) % 86400L);
		if (start != TMAALI0)
			*lukuaika = (lukija_abs - start + 86400L) % 86400L;
		}
	}

// The reader row ctrltime has whole seconds (floored) while the read moment em->time has
// tenths. Truncating the two terms separately always lost exactly one second (the
// fractions add up to 1 s), so every split was 1 s too late. The lost tenths of the reader
// row are added back before the only division.
long siEnnakko(long tlahto, long emtime, long ctlukija)
	{
	long frac, d, enn;

	frac = ((emtime % 10L) + 10L) % 10L;
	d = tlahto - KSEK*emtime + SEK*ctlukija + KSEK*frac;
	d += SEK/2;                      // round: d is a whole number of seconds
	enn = d / SEK;
	if (d % SEK < 0)
		enn--;
	enn = (enn + 51L*3600L) % (24L*3600L) - 3L*3600L;
	if (enn > 12L*3600L)
		enn = 0;
	return(enn);
	}

// ===========================================================================
// Repeated punches (see SITulkinta.h).

int siToistoAlkuun(const unsigned char *ctrlcode, int n, int j, int lukija,
	int *ohitetut, int *nohit)
	{
	int k;

	*nohit = 0;
	while ((k = (j+n-1)%n) != lukija && k != (lukija+1)%n && ctrlcode[k] == ctrlcode[j]) {
		ohitetut[(*nohit)++] = j;
		j = k;
		}
	return j;
	}

bool siSamaLeimalista(const unsigned char *koodit1, const unsigned char *koodit2, int n)
	{
	int i;

	for (i = 0; i < n; i++)
		if (koodit1[i] != koodit2[i])
			return false;
	return true;
	}

long siLukuRaja(int sekuntia)
	{
	if (sekuntia < 1)
		sekuntia = 5;
	if (sekuntia > 60)
		sekuntia = 60;
	return (sekuntia * 182L) / 10L;
	}

int siMaaliToistoAlkuun(const unsigned char *ctrlcode, int n, int lk, int l)
	{
	while (l > 1 && ctrlcode[(lk+l-1)%n] == ctrlcode[(lk+l)%n])
		l--;
	return l;
	}

int siMaaliKentta(const unsigned char *ctrlcode, const UINT16 *ctrltime, int n, int lk, int k)
	{
	int l, p;

	if (k < 2)
		return -1;
	l = k - 1;
	p = (lk + l) % n;
	if (ctrlcode[p] == 240 && ctrltime[p])
		return l;
	return -1;
	}

// ===========================================================================
// Frame check of the EXT protocol (see SITulkinta.h).

unsigned int siCrc16(const unsigned char *s, int n)
	{
	unsigned long crc, val;
	int i, j, m;
	unsigned char w[2];

	if (n < 1)
		return 0;
	if (n == 1)
		return s[0];
	crc = ((unsigned long) s[0] << 8) | s[1];
	// The rest is taken two bytes at a time; an odd rest is padded with one zero
	// byte and an even rest with two, as in the manual's example.
	m = n - 2;
	if (m > 0) {
		m += (m % 2) ? 1 : 2;
		for (i = 0; i < m; i += 2) {
			w[0] = (2 + i < n) ? s[2+i] : 0;
			w[1] = (3 + i < n) ? s[3+i] : 0;
			val = ((unsigned long) w[0] << 8) | w[1];
			for (j = 0; j < 16; j++) {
				if (crc & 0x8000UL) {
					crc <<= 1;
					if (val & 0x8000UL)
						crc++;
					crc ^= 0x8005UL;
					}
				else {
					crc <<= 1;
					if (val & 0x8000UL)
						crc++;
					}
				val <<= 1;
				crc &= 0xFFFFUL;
				val &= 0xFFFFUL;
				}
			}
		}
	return (unsigned int) (crc & 0xFFFFUL);
	}

int siTarkistaKehykset(const unsigned char *b, int n, int *puuttuu)
	{
	int p = 0, kok;

	*puuttuu = 0;
	if (n < 1) {
		*puuttuu = 6;
		return SIKEHYS_KESKEN;
		}
	while (p < n) {
		if (b[p] != 0x02)
			return SIKEHYS_STX;
		if (n - p < 3) {
			*puuttuu = 3 - (n - p);
			return SIKEHYS_KESKEN;
			}
		// STX, CMD, LEN, LEN data bytes, CRC (2), ETX
		kok = 6 + b[p+2];
		if (n - p < kok) {
			*puuttuu = kok - (n - p);
			return SIKEHYS_KESKEN;
			}
		if (b[p+kok-1] != 0x03)
			return SIKEHYS_ETX;
		if (siCrc16(b + p + 1, kok - 4) !=
			(((unsigned int) b[p+kok-3] << 8) | b[p+kok-2]))
			return SIKEHYS_CRC;
		p += kok;
		}
	return SIKEHYS_OK;
	}
