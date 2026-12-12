// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// H-151 (fixed in REST API phase 4, batch 6c): the sendtcpfile thread of
// the HK automatic output file (autofile) closed aftulparam.lstf without
// clearing the pointer, and the next autofile read the freed PRFILE in its
// entry check. Control test, run in the Release and the ASan build: any
// ASan report fails it. The C-9 probe that showed the defect is in
// doc/arkkitehtuuri/todisteet/c9/vaihe2/koeohjelmat/c9_hk_probes.cpp. No
// network: hComm is 0, so wrt_st_TCP returns before any socket call.

#include "../doctest.h"
#include "../fixtures/TpCore.h"
#include "HkDeclare.h"
#include "../fixtures/HkFixture.h"

#include <string>

namespace {

void fixture()
{
	REQUIRE(tp::sandboxOk());
	tph::initBase();
	tph::setStages(2, 10);
	sarjaluku = 0;
	nsarjayhd = 0;
	k_pv = 0;
	fileyht = -1;
	memset(&autofileparam, 0, sizeof(autofileparam));
	wcscpy(autofileparam.afname, L"af_tulos.html");
	wcscpy(autofileparam.aflstnm, L"AUTOFILE.LST");
	aftulparam.lstf = NULL;
	aftulparam.kohde = L'H';
	aftulparam.yksihtml = true;
	if (!aftulparam.sarjalista) {
		aftulparam.sarjalista = new INT16[MAXSARJALUKU + MAXYHD];
		memset(aftulparam.sarjalista, 0, (MAXSARJALUKU + MAXYHD) * 2);
	}
}

std::string text(const char *name)
{
	long long n = tp::fileSize(name);
	std::string s(n > 0 ? (size_t) n : 0, '\0');
	if (n > 0)
		tp::readAt(name, 0, &s[0], (size_t) n);
	return s;
}

} // namespace

TEST_CASE("H-151 HK autofile with a TCP link: the thread clears the closed file (fixed)")
{
	fixture();
	const int yht = 5;
	REQUIRE(hComm[yht] == 0);
	InitializeCriticalSection(&tcp_CriticalSection[yht]);
	taustaon = 0;                       // skip the send loop
	fileyht = yht;
	for (int i = 0; i < 3; i++) {
		CHECK(autofile(0) == 0);        // 1 would mean "still sending"
		int waited = 0;
		while (aftulparam.lstf != NULL && waited < 5000) {
			Sleep(10);
			waited += 10;
		}
		CHECK(aftulparam.lstf == NULL);
		Sleep(50);                      // the thread ends just after clearing it
		std::string s = text("af_tulos.html");
		CHECK(s.find("</html>") != std::string::npos);
	}
	// The thread has finished: the next round runs again.
	Sleep(100);
	CHECK(autofile(0) == 0);
	// Let that round's send thread end before the test program exits: the
	// process ending under a running thread failed now and then with
	// 0xC0000409 after every check had passed.
	int waited = 0;
	while (aftulparam.lstf != NULL && waited < 5000) {
		Sleep(10);
		waited += 10;
	}
	CHECK(aftulparam.lstf == NULL);
	Sleep(100);
}

TEST_CASE("H-151 HK autofile without a TCP link closes the file (control)")
{
	fixture();
	for (int i = 0; i < 3; i++) {
		CHECK(autofile(0) == 0);
		CHECK(aftulparam.lstf == NULL);
	}
}
