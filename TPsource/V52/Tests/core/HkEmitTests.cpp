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

// Regression tests for the second emit card (issue #95, review of PR #120):
// which record stays active on a station that receives a record and after a
// reload, the wait at a stage change, and the expiry of the wait.

#include <process.h>
#include <time.h>
#include <fcntl.h>
#include <io.h>
#include "../doctest.h"
#include "../fixtures/TpCore.h"
#include "HkDeclare.h"
#include "../fixtures/HkFixture.h"

void initindex(void);                        // Hk/HkIx.cpp:102
INT on_emit(emittp *em, int poista);         // Hk/HkEmit.cpp: clears the record index
extern ekditp *kuvio;                        // Hk/HkEmit.cpp:72: codes accepted per control
extern INT nkuvio;

static const int BADGE1 = 100100;
static const int BADGE2 = 200200;

// Competitor 12 with two registered cards on a course with controls 31, 32, 33.
static void kaksiKorttiaFixture()
{
	REQUIRE(tp::sandboxOk());
	tph::initBase();
	kilpparam.n_pv_akt = 1;
	kilpparam.kaksibadge = 1;
	tph::setStages(1, 10);
	loki = 0;
	k_pv = 0;
	sarjaluku = 1;
	maxyhteys = 0;
	maxrec = 10;
	minkilpno = 1;
	maxkilpno = 100;
	wcscpy(Sarjat[0].sarjanimi, L"H21");
	Sarjat[0].mno[0] = 1;
	kilparr = new kilptietue[maxrec + 1];
	kilptietue &x = kilparr[1];
	x.nollaa();
	x.setIdAll(12);
	wcscpy(x.sukunimi, L"Testaaja");
	x.setSarjaAll(0);
	x.pv[0].badge[0] = BADGE1;
	x.pv[0].badge[1] = BADGE2;
	initindex();
	idindex->ix = (char *) calloc(maxrec + 2, idindex->recl);
	idindex->nrec = 0;
	tph::makeEmptyKilpDat();
	char buf[KILPBUFSIZE];
	x.pack(buf);
	DATAREF d = 0;
	addrec(&datf2, &d, buf);
	nrec = datf2.numrec;
	REQUIRE(setpos(12, 1) == 0);

	nrata = 1;
	rata = (ratatp *) calloc(1, sizeof(ratatp));
	wcscpy(rata[0].tunnus, L"H21");
	rata[0].rastiluku = 3;
	for (int i = 0; i < 3; i++)
		rata[0].rastikoodi[i] = 31 + i;

	nkuvio = 3;
	kuvio = (ekditp *) calloc(nkuvio, sizeof(ekditp));
	for (int i = 0; i < nkuvio; i++) {
		kuvio[i].rasti = 31 + i;
		kuvio[i].koodi = 31 + i;
		}

	bdg_kno = (bdg_kno_tp *) calloc(maxrec + 2, sizeof(bdg_kno_tp));
	bdg_kno[0].badge = BADGE1;
	bdg_kno[0].kilpno = 12;
	bdg_kno[1].badge = BADGE2;
	bdg_kno[1].kilpno = 12;
	nbadge = 2;
	emitjarr[0] = (INT *) malloc((maxrec + 2) * sizeof(INT));
	for (int i = 0; i < maxrec + 2; i++)
		emitjarr[0][i] = -1;

	wcscpy(emitfname, L"EMIT.DAT");
	emitfile = _wopen(emitfname, _O_RDWR | _O_CREAT | _O_BINARY, _S_IREAD | _S_IWRITE);
	REQUIRE(emitfile >= 0);
	femitfile = _wfdopen(emitfile, L"r+b");
	setvbuf(femitfile, NULL, _IONBF, 0);
	emithead = emithead2 = 0;
	emitfl = 1;
	KuntoMaali = -1;
	ProsEmitOn = true;
}

// A read card with controls 31.. up to the given count.
static emittp kortti(int badge, int rasteja, int luettu)
{
	emittp em;
	em.nollaa();
	em.kilpno = 12;
	em.badge = badge;
	em.badge0 = badge;
	em.time = luettu;
	em.maali = TMAALI0 / KSEK;
	em.kirjaus = TMAALI0 / KSEK;
	int j = 1;		// entry 0 is the card's zeroing (code 0)
	for (int i = 0; i < rasteja; i++, j++) {
		em.ctrlcode[j] = (char) (31 + i);
		em.ctrltime[j] = (UINT16) (100 * (i + 1));
		}
	em.ctrlcode[j] = (char) 250;
	em.ctrltime[j] = 2000;
	return(em);
}

static int aktiivinenKortti()
{
	emittp em;
	REQUIRE(getem(&em, 12, 0) >= 0);
	return(em.badge);
}

// Reload of the emit file, as at program start or a stage change.
static void lataaUudelleen()
{
	ProsEmitOn = false;
	REQUIRE(lueemitfile() == 0);
	ProsEmitOn = true;
}

// Program start: the emit file is closed and the record index is empty.
static void kaynnistaUudelleen()
{
	fclose(femitfile);
	femitfile = NULL;
	on_emit(NULL, 1);
	for (int i = 0; i < maxrec + 2; i++)
		emitjarr[0][i] = -1;
	lataaUudelleen();
}

TEST_CASE("PR120-2 an incomplete second card does not replace the accepted first card")
{
	kaksiKorttiaFixture();
	emittp a = kortti(BADGE1, 3, 1000), b = kortti(BADGE2, 1, 1001);
	REQUIRE(tarkista(&a, NULL, 0, &kilparr[1]) == 0);
	REQUIRE(tarkista(&b, NULL, 0, &kilparr[1]) != 0);
	addem(&a, 0);
	addem(&b, 0);
	CHECK(emithead == 2);
	CHECK(aktiivinenKortti() == BADGE1);
	lataaUudelleen();
	CHECK(aktiivinenKortti() == BADGE1);
}

TEST_CASE("PR120-2 a second card that alone is complete becomes the active record")
{
	kaksiKorttiaFixture();
	emittp a = kortti(BADGE1, 1, 1000), b = kortti(BADGE2, 3, 1001);
	addem(&a, 0);
	addem(&b, 0);
	CHECK(aktiivinenKortti() == BADGE2);
	lataaUudelleen();
	CHECK(aktiivinenKortti() == BADGE2);
}

// The second registered card is read first: the merged record then has the Badge2
// number. It must stay active although a control is still missing.
TEST_CASE("PR120-9 a merged record stays active when the Badge2 card was read first")
{
	kaksiKorttiaFixture();
	emittp b = kortti(BADGE2, 1, 1000);			// control 31
	emittp a = kortti(BADGE1, 2, 1001);			// controls 31, 32
	emittp m = kortti(BADGE2, 2, 1000);			// b extended with control 32, 33 missing
	REQUIRE(tarkista(&m, NULL, 0, &kilparr[1]) != 0);
	addem(&b, 0);
	addem(&a, 0);
	addem(&m, 0);
	REQUIRE(emithead == 3);
	emittp akt;
	REQUIRE(getem(&akt, 12, 0) >= 0);
	CHECK(akt.badge == BADGE2);
	CHECK(akt.ctrlcode[2] == 32);
	lataaUudelleen();
	REQUIRE(getem(&akt, 12, 0) >= 0);
	CHECK(akt.badge == BADGE2);
	CHECK(akt.ctrlcode[2] == 32);
	kaynnistaUudelleen();
	REQUIRE(getem(&akt, 12, 0) >= 0);
	CHECK(akt.badge == BADGE2);
	CHECK(akt.ctrlcode[2] == 32);
}

// Badge2 is read first and Badge1 adds nothing: the reading station keeps the Badge2
// record, and so must a reload, a program start and a receiving station.
TEST_CASE("PR120-10 a second card that adds nothing does not replace the first card")
{
	kaksiKorttiaFixture();
	kilparr[1].set_tark(L'H', 0);		// set by hand: the merge does not rewrite the result lists
	emittp b = kortti(BADGE2, 2, 1000);		// controls 31, 32
	addem(&b, 0);
	emittp a = kortti(BADGE1, 1, 1001);		// control 31 only
	a.kilpno = 0;							// queued, not yet processed
	addem(&a, 0);
	INT upos = emithead2 = emithead - 1;
	wchar_t msg[600] = L"";
	REQUIRE(lue_toinen_badge(&a, 12, &upos, 0, msg, false) == 0);
	REQUIRE(emithead == 2);					// nothing to merge
	CHECK(aktiivinenKortti() == BADGE2);
	lataaUudelleen();
	CHECK(aktiivinenKortti() == BADGE2);
	kaynnistaUudelleen();
	CHECK(aktiivinenKortti() == BADGE2);

	// a receiving station gets the same two records
	emittp t[2];
	REQUIRE(lueem(&t[0], 0) == 0);
	REQUIRE(lueem(&t[1], 1) == 0);
	_chsize(emitfile, 0);
	emithead = emithead2 = 0;
	on_emit(NULL, 1);
	for (int i = 0; i < maxrec + 2; i++)
		emitjarr[0][i] = -1;
	addem(&t[0], 0);
	addem(&t[1], 0);
	CHECK(aktiivinenKortti() == BADGE2);
}

TEST_CASE("PR120-5 the wait of one stage is not carried over to another")
{
	REQUIRE(tp::sandboxOk());
	tph::initBase();
	wcscpy(emitfname, L"EMIT1.DAT");
	emitlisa_palauta();
	emitLisaKilpno = 12;
	emitLisaAika = (INT32) time(NULL);
	emitRapKilpno = 12;
	emitlisa_tallenna();

	wcscpy(emitfname, L"EMIT2.DAT");		// stage without a wait file
	emitlisa_palauta();
	CHECK(emitLisaKilpno == 0);
	CHECK(emitRapKilpno == 0);

	wcscpy(emitfname, L"EMIT1.DAT");		// back to the first stage
	emitlisa_palauta();
	CHECK(emitLisaKilpno == 12);
	CHECK(emitRapKilpno == 12);
}

TEST_CASE("PR120-8 an expired wait ends without another card")
{
	REQUIRE(tp::sandboxOk());
	tph::initBase();
	wcscpy(emitfname, L"EMIT.DAT");
	emittulparam = NULL;			// nothing is printed
	emitLisaKilpno = 12;
	emitRapKilpno = 12;
	emitLisaAika = (INT32) time(NULL);
	CHECK(!emit_odotus_vanhentunut());
	CHECK(emitLisaKilpno == 12);
	emitLisaAika = (INT32) time(NULL) - 181;
	CHECK(emit_odotus_vanhentunut());
	CHECK(emitLisaKilpno == 0);
	CHECK(emitRapKilpno == 0);
	CHECK(!emit_odotus_vanhentunut());
}

#if defined(SPORTIDENT)
#include <stdio.h>
#include <string.h>
#include <string>
#include "SICenterJson.h"

void siParsePunch(SIPunchTp *pu);            // Hk/HkIV.cpp

// Review of PR #45, item 8: an online finish punch of a competitor with no start
// time goes to the timing queue and is not reported as stored.
TEST_CASE("PR45-8 an online finish punch without a start time is queued")
{
	kaksiKorttiaFixture();
	kilptietue kilp;
	kilp.GETREC(1);
	REQUIRE(kilp.TLahto() == TMAALI0);
	ilmtunt = 0;
	aikajono[0] = new aikajonotp(100);
	wchar_t lokinimi[] = L"sigprs.log";
	loki = 1;
	lokitulparam.lstf = openprfile(lokinimi, -1, FALSE, 1, 0, 0);
	REQUIRE(lokitulparam.lstf != NULL);

	SIPunchTp pu;
	memset(&pu, 0, sizeof(pu));
	pu.id = 1;
	sprintf(pu.card, "%d", BADGE1);
	strcpy(pu.type, "Finish");
	pu.time = 12*3600*1000LL;
	siParsePunch(&pu);

	closeprfile(lokitulparam.lstf);
	lokitulparam.lstf = NULL;
	loki = 0;
	std::string log;
	FILE *f = fopen("sigprs.log", "rb");
	REQUIRE(f != NULL);
	for (int c; (c = fgetc(f)) != EOF; )
		if (c != 0)
			log += (char) c;
	fclose(f);
	REQUIRE(log.find("SIGPRS") != std::string::npos);

	kilp.GETREC(1);
	CHECK((kilp.maali(0) == TMAALI0 || kilp.maali(0) == 0));
	CHECK(log.find("SIGPRS: tallennettu") == std::string::npos);
	CHECK(log.find("aikajonossa") != std::string::npos);
	CHECK(aikajono[0]->rwtime == 1);
}

bool siKasitteleVastaus(SIPunchTp *punches, int n, const wchar_t *avain);   // Hk/HkIV.cpp

// A response that arrives while the program is closing or changing
// stage is not
// processed and the cursor does not advance.
TEST_CASE("SI Center HK: a response arriving at exit or stage change is not processed")
{
	kaksiKorttiaFixture();
	ilmtunt = 0;
	aikajono[0] = new aikajonotp(100);
	SIPunchTp pu;
	memset(&pu, 0, sizeof(pu));
	pu.id = 7;
	sprintf(pu.card, "%d", BADGE1);
	strcpy(pu.type, "Finish");
	pu.time = 12*3600*1000LL;
	siParam.afterId = 0;

	// the program is closing
	taustaon = 0;
	CHECK(!siKasitteleVastaus(&pu, 1, L"test"));
	CHECK(aikajono[0]->rwtime == 0);
	CHECK(siParam.afterId == 0);            // fetched again later
	// the stage is changing
	taustaon = 1;
	vaiheenvaihto = true;
	CHECK(!siKasitteleVastaus(&pu, 1, L"test"));
	CHECK(aikajono[0]->rwtime == 0);
	CHECK(siParam.afterId == 0);            // fetched again later
	vaiheenvaihto = false;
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
		sprintf(siSaiePu[i].card, "%d", BADGE1);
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
TEST_CASE("SI Center HK: a stopped response continues after the stored punch")
{
	kaksiKorttiaFixture();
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
TEST_CASE("SI Center HK: the wait at exit is limited")
{
	kaksiKorttiaFixture();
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

// The message of an unknown card is shown after the punches are stored: an exit
// started from the message would otherwise wait for itself.
TEST_CASE("SI Center HK: unknown card message is shown after storing")
{
	kaksiKorttiaFixture();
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

// Center punches of a night event: wrapped around the base hour and rounded as the
// punches of the other readers (tall_etulos).
TEST_CASE("SI Center HK: punches are wrapped around the base hour and rounded")
{
	kaksiKorttiaFixture();
	kilparr[1].set_tark(L'P');                // absent: not in the ranking lists, which the fixture lacks
	t0 = 20;
	for (int i = 0; i < (int) (sizeof(pvparam[k_pv].pyor)/sizeof(pvparam[k_pv].pyor[0])); i++)
		pvparam[k_pv].pyor[i] = i ? SEK : 1;      // [0] is not rounded
	aikajono[0] = new aikajonotp(100);

	SIPunchTp pu;
	memset(&pu, 0, sizeof(pu));
	sprintf(pu.card, "%d", BADGE1);
	pu.id = 1;
	strcpy(pu.type, "Start");
	pu.time = 23*3600000LL + 500;             // 23:00:00.500
	siParsePunch(&pu);
	pu.id = 2;
	strcpy(pu.type, "Finish");
	pu.time = 30*60000LL + 789;               // 00:30:00.789
	siParsePunch(&pu);

	REQUIRE(aikajono[0]->rwtime == 2);
	aikatp row;
	int loytyi = 0;
	for (int i = 0; i < 2; i++) {
		gettm(i, &row, 0);
		// 4 h 30 min after the base hour, not -19 h 30 min
		if (purajak(row.t) == 4*3600000L + 30*60000L + 789)
			loytyi++;
		}
	CHECK(loytyi == 1);
	kilptietue kilp;
	kilp.GETREC(1);
	CHECK(kilp.TLahto() == 3*3600000L);
	CHECK(kilp.tulos_pv(k_pv, 0, 0) == 90*60000L);
}

// A radio punch (SRR dongle or online control) stores the same competition time
// as the other readers, also when the base hour is not 12.
void tallSRRleima(int r_no, const unsigned char *data, int dlen);   // Tp/TpLaitteet.cpp

TEST_CASE("SI radio HK: a punch is stored relative to the base hour")
{
	kaksiKorttiaFixture();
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
#endif
