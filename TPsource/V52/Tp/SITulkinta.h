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

// Interpretation of the byte buffer of a SportIdent card (SI5/SI6/SI9/SI8/pCard/tCard/SI10/SI11)
// into badge, time and control punch data. This compilation unit is
// deliberately independent of global variables, the database and
// Windows/VCL, so that it can be compiled into the unit tests
// (see Tests/TulkSITest.cpp). The caller in lue_SI() of Tp/TpLaitteet.cpp
// picks t0 from the global and copies the result into the san_type type (see the
// adaptation code around the tulkSI call there).

#ifndef SITULKINTA_DEFINED
#define SITULKINTA_DEFINED

#include <stddef.h>
#include <tptype.h>

// The same set of fields as r21data of the san_type union (see HkDef.h/VDef.h,
// #ifdef SPORTIDENT), but as an independent struct, so that this file does not
// need HkDef.h/VDef.h (which would pull in windows.h).
//
// The layout is fixed with pack(4): with the classic Borland compiler (bcc32)
// tputil.h sets "#pragma option -a1" (1-byte alignment) for all structures
// defined after it. TpLaitteet.cpp (the caller) includes
// tputil.h, SITulkinta.cpp does not - without the fixing ct[] was at byte 86
// in the caller and at byte 88 in tulkSI, so all punch times were read
// 2 bytes off (SI5: times 0, SI6+: garbage times; badge and codes right).
#pragma pack(push, 4)
typedef struct {
	INT32 badge;
	INT32 lukija;
	INT32 start;
	INT32 check;
	INT32 finish;
	char cc[66];
	INT32 ct[66];
} SIResultTp;
#pragma pack(pop)

// Compile-time check: every compilation unit that uses this header
// sees the same layout (array size -1 = compile error).
typedef char SIResultTp_asettelu_ct[offsetof(SIResultTp, ct) == 88 ? 1 : -1];
typedef char SIResultTp_asettelu_koko[sizeof(SIResultTp) == 352 ? 1 : -1];

// Connection slot (0..n-1) for a reader setting written without a number: the last
// slot that is free or already holds a reader of the same type, else the last one.
int siLukijaPaikka(const int *regnly, int n, int laji);

// Value of ct[] for a punch that has a code but no time (SI5 punches 31-36).
#define SI_EI_AIKAA -1L

// Interprets the byte buffer buf of one SportIdent card (used length buflen)
// of type SItype (5=SI5, 6=SI6, 7=SI9, 8=SI10/11, 9=SI8, 10=pCard, 11=tCard)
// and fills the result structure. SIt is the BIOS clock time of the read (biostime()),
// t0 the zero moment of the competition in hours; both are needed to calculate the
// lukija field (see t_time_l). Always returns 0 (no error signalling in
// use yet).
int tulkSI(char *buf, SIResultTp *result, INT32 SIt, int SItype, int buflen, int t0);

// ---------------------------------------------------------------------------
// Step for re-using card numbers (BADGEASKEL, see BadgeAskel()
// in TpLaitteet.cpp): a read card number is shifted in the competition data
// to the form number + n * step, so that the same card can be used again.
// Emit numbers are below 1 000 000, so the step for Emit is 1 000 000.
// SportIdent numbers reach almost 10 million (SI9 1 M, SI8 2 M,
// pCard 4 M, tCard 6 M, SI10 7 M, SIAC 8 M, SI11 9 M), so a number shifted by
// the step 1 000 000 could be the number of another real card
// (e.g. SI5 229401 -> 1229401 = an SI9 card). In a SportIdent competition
// (badge type 'I') the step is therefore 10 000 000.
long siBadgeAskel(wchar_t badgelaji);

// Card number to print in a list when the field width is len characters
// (0 = no limit). putfld cuts too long a text at the end, so a
// shifted code (e.g. 10229401 into a 7-character field -> "1022940") would look like
// the number of another card. If the number does not fit, the card's own
// number without shifts is returned (badge % step); otherwise the number as it is.
long siNaytettavaBadge(long badge, long askel, int len);

// How many times the card number badge can be shifted by the step askel so
// that badge + n * askel stays below 2 000 000 000. VIx.cpp and HkIx.cpp
// mark the repeats of the index with the value 2 000 000 000, and INT32 overflows
// after 2 147 483 647. With the SportIdent step (10 000 000) the limit is
// reached only in a relay with very many legs (MAXOSUUSLUKU=250): the code
// 9 999 999 of a card can be shifted 199 times.
long siMaxSiirrot(long badge, long askel);

// An Emit card that has lost its code shows the code 200 ("faulty
// card"). In a SportIdent competition (badge type 'I') 200 is the number of a real SI5 card,
// so it is not treated as faulty.
bool siViallinenEmit200(long badge, wchar_t badgelaji);

// ---------------------------------------------------------------------------
// The read sequence of an SI station (lue_SI in Tp/TpLaitteet.cpp). The pure decisions
// are separated here for unit tests; lue_SI handles the serial port.

// The station's notification at the start of the lue_SI buffer (after the STX synchronisation,
// n = number of bytes read). Return value:
//   SIILM_ODOTA   too few bytes yet (lue_SI increments the od counter)
//   SIILM_EI      no message to handle - discarded
//   SIILM_SI5     old SI5 notification 02 46 49 03 -> request SI5pyynto
//   SIILM_SI5EXT  EXT E5 (SI5)           -> request B1
//   SIILM_SI9     EXT E8 (SI8/9/10/11, pCard, tCard) -> block 0
//   SIILM_SI6EXT  EXT E6 (SI6)           -> block 0
//   SIILM_SI6     old SI6 notification (id 102, ETX at byte 8)
//   SIILM_SI5AUTO SI5 auto-send of the old protocol (02 31 <data>)
//   SIILM_D3      punch message of an online control station (02 D3 ...)
#define SIILM_ODOTA   0
#define SIILM_EI      1
#define SIILM_SI5     2
#define SIILM_SI5EXT  3
#define SIILM_SI9     4
#define SIILM_SI6EXT  5
#define SIILM_SI6     6
#define SIILM_SI5AUTO 7
#define SIILM_D3      8
int siTunnistaIlmoitus(const unsigned char *b, int n);

// Read state of a card: SItype (5..12, for the SI9 family it is refined after
// block 0), the additional blocks read, the punch blocks needed by SI10/11 and
// the total length to collect (bytes into SIbuf before tulkSI).
typedef struct {
	int SItype;
	int nblock;
	int nblocks_needed;
	int datalen;
} SILukuTp;

// Next block request (siLukuSeuraava): SIPYY_EI = no request.
#define SIPYY_EI       0
#define SIPYY_SI9_B1   1   // EF block 1 (SI9/SI8/pCard/tCard)
#define SIPYY_SI11_B4  2   // EF block 4 (SI10/11 first punch block)
#define SIPYY_SI11_B5  3
#define SIPYY_SI11_B6  4
#define SIPYY_SI11_B7  5
#define SIPYY_SI6X_B1  6   // E1 block 1 (SI6-EXT)
#define SIPYY_SI6X_B6  7
#define SIPYY_SI6X_B7  8

// Starts reading a card: datalen by type (SI5 133, SI6 402, SI9
// family 256, SI6-EXT 512) and *skip = header bytes to skip from the start of the
// response (SI9/SI6-EXT 6, other EXT 2, old protocol 0).
void siLukuAloita(SILukuTp *t, int SItype, int SIext, int *skip);

// Called when l bytes have accumulated in SIbuf. When a block is full,
// decides the next request: for the SI9 family the card type from the SIID
// (block 0, bytes 25..27) and for SI10/11 the punch count (byte 22) ->
// the punch blocks needed. Sets *skip = 9 whenever a request is sent
// (CRC+ETX 3 bytes of the previous response + the header of the next, 6 bytes).
// Returns a SIPYY_* value.
int siLukuSeuraava(SILukuTp *t, const unsigned char *buf, int l, int *skip);

// SI5 auto-send (SIILM_SI5AUTO): builds the start of SIbuf from the bytes
// already read, pre[0..prelen) (02 31 <data...>): the three-byte SI5tp header
// (02 02 31) and the data from pre[2] with the DLE encoding decoded. *dle carries
// the DLE state to the read loop. Returns the number of bytes written to buf.
int siAutosendAlku(const unsigned char *pre, int prelen, unsigned char *buf, int *dle);

// ---------------------------------------------------------------------------
// Frame check of the EXT protocol (STX, ETX and CRC). A response of the station is
// STX CMD LEN <LEN bytes> CRC_H CRC_L ETX, the CRC covers CMD, LEN and the data. lue_SI
// collects all bytes of an EXT card read into one buffer and checks the frames
// with these functions before the card data is interpreted.

// CRC-16 of the SportIdent protocol (polynomial 0x8005, programmer's manual).
// s = the bytes from CMD to the last data byte, n = their number.
unsigned int siCrc16(const unsigned char *s, int n);

// Walks the consecutive frames in b[0..n). Return value:
//   SIKEHYS_OK      every frame is complete and valid
//   SIKEHYS_KESKEN  the last frame is incomplete; *puuttuu = bytes still missing
//   SIKEHYS_STX     a frame does not start with STX (0x02)
//   SIKEHYS_ETX     a frame does not end with ETX (0x03)
//   SIKEHYS_CRC     the CRC of a frame does not match
// The first error in the buffer is returned, also before an incomplete last frame.
#define SIKEHYS_OK     0
#define SIKEHYS_KESKEN 1
#define SIKEHYS_STX    2
#define SIKEHYS_ETX    3
#define SIKEHYS_CRC    4
int siTarkistaKehykset(const unsigned char *b, int n, int *puuttuu);

// ---------------------------------------------------------------------------
// Result of tulkSI as punches of emittp (tall_emit of HkIV.cpp/VIv.cpp).

// Fills ctrlcode[0..maxn)/ctrltime[0..maxn) (maxn = MAXNLEIMA) from the punches
// of the card: times relative to the zero moment (the start punch; if missing
// the reset/check punch, if it is at most 12 h before the first
// punch; otherwise the first punch). The last two places are left for the finish
// (240) and the reader row (250), which are added after the punches. A value
// 61166 (0xEEEE) or TMAALI0 of r->start/check/finish = no time. t0 = the zero
// moment of the competition in hours (r->lukija is on the t_time_l scale).
// *lukuaika = read moment - zero moment in seconds (for the 12 h warning),
// or -1 if no reader row was added or there is no zero moment.
void siEmitLeimat(const SIResultTp *r, int t0, unsigned char *ctrlcode,
	UINT16 *ctrltime, int maxn, long *lukuaika);

// The advance (ennakko, seconds) that turns the punch times of siEmitLeimat (relative to the
// zero moment) into times relative to the competitor's start: split = ctrltime - enn.
// tlahto: the start in ms relative to t0, emtime: the read moment in tenths (em->time),
// ctlukija: ctrltime of the reader row (whole seconds, floored from tenths).
long siEnnakko(long tlahto, long emtime, long ctlukija);

// ---------------------------------------------------------------------------
// Repeated punches (tarkista and e_maaliaika of HkEmit.cpp/VEmit.cpp).
// ctrlcode is the ring buffer of emittp (n = MAXNLEIMA places).

// tarkista: j = the punch matched to a control of the course. Walks backwards
// over earlier consecutive punches of the same code (not past the reader row of the reader
// nor reader+1) and returns the index of the first of them. The skipped (later)
// indexes are written to ohitetut[], the count to *nohit, so that the caller can
// mark them extra.
int siToistoAlkuun(const unsigned char *ctrlcode, int n, int j, int lukija,
	int *ohitetut, int *nohit);

// e_maaliaika: l = position of the finish punch counted from lk. Returns the position of the
// first of consecutive finish punches of the same code (not below 1).
int siMaaliToistoAlkuun(const unsigned char *ctrlcode, int n, int lk, int l);

// Time limit of reading one card (lue_SI of TpLaitteet.cpp) in biostime ticks (18.2 Hz) from the
// setting SIAIKARAJA (seconds). Less than 1 (not set) = the default 5 s, more than 60 = 60 s.
long siLukuRaja(int sekuntia);

// Two reads of the same SportIdent card (codes of the rows of emittp, n rows): the same read if
// every code is the same. The rows of a SportIdent card are made by siEmitLeimat (the punches, the
// finish field, the reader row), so all codes are compared; a punch of any code, also a code of
// the reader range, shows that the card has been read again with a new punch.
bool siSamaLeimalista(const unsigned char *koodit1, const unsigned char *koodit2, int n);

// e_maaliaika, SportIdent card with no punch of the finish control of the course: the finish
// field of the card is the row with code 240 (siEmitLeimat), just before the row where
// the search of e_maaliaika stopped. k = the stopping offset from lk (the reader row at
// offset n). Returns the offset l of the row 240 from lk, or -1 if there is none.
int siMaaliKentta(const unsigned char *ctrlcode, const UINT16 *ctrltime, int n, int lk, int k);

// Card read in before the start: -1 if the card has been cleared, otherwise the number of
// control punches left on it (0 = only a finish time). Start and check punches are not
// counted, they are made after clearing.
int siNollaamattomatLeimat(const SIResultTp *r);

#endif
