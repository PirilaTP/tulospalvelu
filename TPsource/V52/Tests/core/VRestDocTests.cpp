// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// V-TST-4 (b), relay: the HTML result list of the REST API (vTulosHtml,
// Juk/VRestDoc.cpp) is the same as the program's own HTML file print with
// the same choices (team results: osuus 0, viimos 'V'; leg results: the
// leg, viimos 0), and the API run changes nothing (V-TLS-2).

#include "../doctest.h"
#include "../fixtures/TpCore.h"
#include <stdio.h>
#include <string>
#include <vector>
#include "VDeclare.h"
#include "VMuotoilu.h"
#include "../fixtures/VFixture.h"
#include "VRestDoc.h"
#include "RestDocJson.h"
#include "DocSinkCheck.h"
#include "DocFailCheck.h"
#include "IofCheck.h"
#include "PdfOutput.h"

int luesarjat(void);   // Juk/vSarjat.cpp
void htmlalku(wchar_t *wtitle, wchar_t *wheader, int frame, tulostusparamtp *tulprm);
void htmlloppu(tulostusparamtp *tulprm);
int xmlots(tulostusparamtp *tulprm);     // Juk/XMLtulos.cpp
int xmlloppu(tulostusparamtp *tulprm);

namespace {

struct TeamSpec {
	int bib;
	const char *club;
	long finish[3];
};

const TeamSpec TEAMS[] = {
	{ 1, "OK A", { 1000, 2000, 3000 } },
	{ 2, "OK B", { 1010, 1990, 2950 } },
	{ 3, "OK C", { 990,  2050, 3100 } },
	{ 4, "OK D", { 1050, 2010, 2900 } },
};
const int NTEAMS = (int)(sizeof(TEAMS) / sizeof(TEAMS[0]));

void fixture()
{
	REQUIRE(tp::sandboxOk());
	tpv::initBase();
	REQUIRE(tp::fileSize("KilpSrj.xml") > 0);
	wcscpy(sarjaxmlfname, L"KilpSrj.xml");
	REQUIRE(luesarjat() == 0);
	tpv::computeRecordSizes();
	REQUIRE(sarjaluku == 1);
	emitfl = 0;
	sisaanluenta = 0;
	vaajat = 0;
	minkilpno = 1;
	maxkilpno = 200;
	wcscpy(kilpailu, L"Viestikisa");
	REQUIRE(makefile(&datf2, dataf2name, kilpparam.kilprecsize) == 0);
	long base = Sarjat[0].lahto;
	for (int i = 0; i < NTEAMS; i++) {
		const TeamSpec &t = TEAMS[i];
		kilptietue k;
		k.nollaa();
		k.kilpno = (INT16)t.bib;
		k.sarja = 0;
		strcpy(k.seura, t.club);
		k.joukkue = 1;
		for (int os = 0; os < 3; os++) {
			sprintf(k.ostiet[os].nimi, "Juoksija|%d-%d", t.bib, os + 1);
			k.ostiet[os].lisno = 2000 + 10 * t.bib + os;   // national id (IOF XML Person Id)
			if (t.bib == 1 && os == 0)
				strcpy(k.ostiet[os].hajonta, "AA");          // course (IOF XML Course)
			k.ostiet[os].keskhyl = '-';
			k.ostiet[os].va[0].aika = base + t.finish[os] * SEK;
			k.ostiet[os].va[1].aika = TMAALI0;
			k.ostiet[os].va[2].aika = TMAALI0;
		}
		char buf[KILPRECSIZE];
		DATAREF d = 0;
		addrec(&datf2, &d, k.pack(buf));
		REQUIRE(d == (DATAREF)(i + 1));
	}
	REQUIRE(teejarj() == 0);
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

tulostusparamtp g_prm;

std::string programHtml(int leg, wchar_t viimos = L'V', wchar_t rajaus = L'L')
{
	tulostusparamtp &prm = g_prm;
	prm.nollaa();
	prm.kohde = L'H';
	prm.tulmuot = filetulosmuot;
	prm.merkit = L'8';
	prm.yksihtml = true;
	prm.rajaus = rajaus;
	prm.enssija = 1;
	prm.viimsija = 9999;
	prm.osuus = leg < 0 ? 0 : leg;
	prm.viimos = leg < 0 ? viimos : 0;
	prm.lstf = openprfile((wchar_t *)L"program.html", -1, 1, 0, (char *)&prm.merkit, 0);
	REQUIRE(prm.lstf != NULL);
	EnterCriticalSection(&print_CriticalSection);
	htmlalku(kilpailu, kilpailu, 0, &prm);
	INT srj = 0, l = 0, sv = 0;
	tulostasarja(&srj, &prm, &l, &sv, TRUE);   // console build: no keyboard polling
	htmlloppu(&prm);
	LeaveCriticalSection(&print_CriticalSection);
	closeprfile(prm.lstf);
	std::string s = readFile("program.html");
	if (s.size() >= 3 && (unsigned char)s[0] == 0xEF)
		s.erase(0, 3);
	return s;
}

std::string apiHtml(const VDocParams &p)
{
	std::string html, err;
	VDocTimes t;
	REQUIRE(vTulosHtml(p, L"api_tmp.html", html, t, 0, 0, err));
	CHECK(tp::fileSize("api_tmp.html") < 0);
	return html;
}

// Compares the rows the sink got with the <td> cells of the HTML of the
// same run (V-TLS-51); in the <pre> form every value is in the text.
void compareRows(const std::string &html, const docsinkcheck::Recorder &rec, const char *what)
{
	std::vector<std::vector<std::string> > cells = docsinkcheck::htmlRows(html);
	tp::info(tp::fmt("%s: %d sink rows, %d HTML table rows, %d columns", what, (int)rec.rows.size(),
		(int)cells.size(), (int)rec.titles.size()));
	CHECK(rec.rows.size() > 0);
	if (!cells.empty()) {
		REQUIRE(cells.size() == rec.rows.size());
		for (size_t i = 0; i < cells.size(); i++)
			CHECK(cells[i] == rec.rows[i]);
		std::vector<std::vector<std::string> > th = docsinkcheck::htmlRows(html, "th");
		if (!th.empty())
			CHECK(th.back() == rec.titles);
	}
	else {
		for (size_t i = 0; i < rec.rows.size(); i++)
			for (size_t k = 0; k < rec.rows[i].size(); k++)
				CHECK(html.find(rec.rows[i][k]) != std::string::npos);
	}
}

// The program's IOF XML file export of class 0 as list() sets it (kohde
// I, tiedlaji X with the IOF option: kohde X, optiot 0x00400000, the
// finished, osuus 0, UTF-8); splits as tulostettava 'E', which list()
// prints with every leg (viimos 'K').
std::string programIof(bool splits)
{
	tulostusparamtp &prm = g_prm;
	prm.nollaa();
	prm.kohde = L'X';
	prm.optiot = 0x00400000;
	prm.tulmuot = filetulosmuot;
	prm.rajaus = L'L';
	prm.osuus = 0;
	prm.merkit = L'8';
	prm.tulostettava = splits ? L'E' : L'T';
	prm.viimos = splits ? L'K' : L'V';
	prm.hksijafl = splits;
	prm.emitva = splits;
	prm.poistanollat = splits;
	prm.lstf = openprfile((wchar_t *)L"program.xml", -1, 1, 0, (char *)&prm.merkit, 0);
	REQUIRE(prm.lstf != NULL);
	EnterCriticalSection(&print_CriticalSection);
	xmlots(&prm);
	INT srj = 0, l = 0, sv = 0;
	tulostasarja(&srj, &prm, &l, &sv, TRUE);   // console build: no keyboard polling
	xmlloppu(&prm);
	LeaveCriticalSection(&print_CriticalSection);
	closeprfile(prm.lstf);
	std::string s = readFile("program.xml");
	if (s.size() >= 3 && (unsigned char)s[0] == 0xEF)
		s.erase(0, 3);
	return s;
}

std::string apiIof(const VIofParams &p)
{
	std::string xml, err;
	VDocTimes t;
	REQUIRE(vTulosIof(p, L"api_tmp.xml", xml, t, 0, 0, err));
	CHECK(tp::fileSize("api_tmp.xml") < 0);
	return xml;
}

} // namespace

TEST_CASE("V-TST-4b relay API HTML equals the program's HTML print")
{
	fixture();
	std::string mem = std::string(kilparr, (size_t)datf2.numrec * kilpparam.kilprecsize);
	std::string kilpBefore = readFile(dataf2name);
	VDocParams p;
	p.classes.push_back(0);
	p.restricted = false;
	std::string apiTeams = apiHtml(p);
	p.leg = 1;
	std::string apiLeg = apiHtml(p);
	CHECK(std::string(kilparr, (size_t)datf2.numrec * kilpparam.kilprecsize) == mem);   // V-TLS-2
	CHECK(readFile(dataf2name) == kilpBefore);
	std::string progTeams = programHtml(-1);
	std::string progLeg = programHtml(1);
	tp::info(tp::fmt("teams api %d / program %d bytes, leg api %d / program %d bytes", (int)apiTeams.size(),
		(int)progTeams.size(), (int)apiLeg.size(), (int)progLeg.size()));
	CHECK(apiTeams.size() > 200);
	CHECK(apiTeams == progTeams);
	CHECK(apiLeg == progLeg);
	CHECK(apiTeams != apiLeg);
	CHECK(apiTeams.find("OK A") != std::string::npos);
}

TEST_CASE("V-TLS-51 relay JSON values are the HTML cells of the same run")
{
	fixture();
	VDocParams p;
	p.classes.push_back(0);
	p.restricted = false;
	for (int leg = -1; leg <= 1; leg += 2) {
		p.leg = leg;
		p.sink = 0;
		std::string plain = apiHtml(p);
		docsinkcheck::Recorder rec;
		p.sink = &rec;
		std::string html = apiHtml(p);
		CHECK(html == plain);
		CHECK(rec.names.size() == 1);
		compareRows(html, rec, leg < 0 ? "teams" : "leg 2");
		rest::DocJsonSink js(vDocFields());
		p.sink = &js;
		apiHtml(p);
		CHECK(js.rowCount() == rec.rows.size());
		std::string json = js.json(rest::DocJsonMeta());
		CHECK(json.find("OK A") != std::string::npos);
	}
}

TEST_CASE("V-TLS-10 relay API filters: club legs=all and selection")
{
	fixture();
	VDocParams p;
	p.classes.push_back(0);
	p.restricted = false;
	p.clubs.push_back(L"ok b");                             // the pipeline compares upper case
	std::string c = apiHtml(p);
	CHECK(c.find("OK B") != std::string::npos);
	CHECK(c.find("OK C") == std::string::npos);
	CHECK(c.find("OK A") == std::string::npos);

	// legs=all is the program's team list with every leg (viimos K).
	p.clubs.clear();
	p.legsAll = true;
	std::string all = apiHtml(p);
	std::string prog = programHtml(-1, L'K');
	CHECK(all == prog);
	CHECK(all != apiHtml(VDocParams()) );

	// Every selection gives what the program prints with it (V-TLS-1), for
	// the team and the leg results.
	p.legsAll = false;
	const wchar_t *sel = L"LHKYEA";
	for (int leg = -1; leg <= 1; leg += 2) {
		p.leg = leg;
		for (int i = 0; sel[i]; i++) {
			p.rajaus = sel[i];
			std::string api = apiHtml(p);
			CHECK(api == programHtml(leg, L'V', sel[i]));
		}
	}
	p.leg = -1;
	p.rajaus = L'K';                                        // nobody did not finish
	CHECK(apiHtml(p).find("OK A") == std::string::npos);
}

TEST_CASE("V-TST-4c relay API IOF XML is the program's IOF export")
{
	fixture();
	wcscpy(kilpparam.Date, L"2026-12-03");
	wcscpy(kilpparam.Name, L"Viestikisa");
	kilpparam.kilpkoodi[0] = 0;
	// One course, run by the first runner of team 1.
	static ratatp course;
	memset(&course, 0, sizeof(course));
	wcscpy(course.tunnus, L"A1");
	strcpy(course.rata, "AA");
	course.ratapit = 4100;
	course.nousu = 90;
	rata = &course;
	nrata = 1;
	std::string mem = std::string(kilparr, (size_t)datf2.numrec * kilpparam.kilprecsize);
	std::string kilpBefore = readFile(dataf2name);
	VIofParams p;
	p.classes.push_back(0);
	p.restricted = false;
	std::string api = apiIof(p);
	CHECK(std::string(kilparr, (size_t)datf2.numrec * kilpparam.kilprecsize) == mem);   // V-TLS-2
	CHECK(readFile(dataf2name) == kilpBefore);
	CHECK(kilpparam.kilpkoodi[0] == 0);                     // no setting changed (V-TLS-2)
	std::string prog = programIof(true);
	tp::info(tp::fmt("api %d bytes, program %d bytes", (int)api.size(), (int)prog.size()));
	CHECK(iofcheck::attr(api, "status") == "Snapshot");
	CHECK(iofcheck::attr(prog, "status") == "Complete");
	CHECK(iofcheck::normalize(api) == iofcheck::setAttr(iofcheck::normalize(prog), "status", "Snapshot"));
	CHECK(iofcheck::count(api, "<TeamResult>") == 4);
	CHECK(iofcheck::count(api, "<TeamMemberResult>") == 12);
	CHECK(api.find("<Id>2010</Id>") != std::string::npos);
	// The times have the competition date and the time zone (xs:dateTime).
	std::string norm0 = iofcheck::normalize(api);
	CHECK(norm0.find("<StartTime>2026-12-03T10:00:00+02:00</StartTime>") != std::string::npos);
	CHECK(norm0.find("<FinishTime>2026-12-03T10:16:30+02:00</FinishTime>") != std::string::npos);
	CHECK(iofcheck::count(api, "<StartTime>2026-12-03T") == 12);
	CHECK(iofcheck::count(norm0, "+02:00</StartTime>") == 12);    // every time has the zone
	CHECK(iofcheck::count(norm0, "+02:00</FinishTime>") == 12);
	// Behind the leader of the same leg: team 3 (990 s) won leg 1, team 4
	// had the best time of leg 3 (890 s) and leads after it (2900 s).
	CHECK(iofcheck::count(api, "<TimeBehind type=\"Leg\">0</TimeBehind>") == 3);
	CHECK(iofcheck::count(api, "<TimeBehind>0</TimeBehind>") == 3);
	CHECK(api.find("<TimeBehind>-") == std::string::npos);
	CHECK(api.find(">-") == std::string::npos);
	// The climb is Climb, not a second Length (IOF XML 3.0).
	CHECK(api.find("<Length>4100</Length>") != std::string::npos);
	CHECK(api.find("<Climb>90</Climb>") != std::string::npos);

	// The public role gets no person ids (V-TLS-6); nothing else changes.
	p.restricted = true;
	std::string pub = apiIof(p);
	CHECK(pub.find("<Id>2010</Id>") == std::string::npos);
	CHECK(iofcheck::count(pub, "<Person>") == 12);

	// splits=false: the export without split times (tulostettava 'T', the
	// team list with the final leg); the teams and members are the same.
	p.splits = false;
	p.restricted = false;
	std::string nosplits = apiIof(p);
	CHECK(iofcheck::normalize(nosplits) ==
		iofcheck::setAttr(iofcheck::normalize(programIof(false)), "status", "Snapshot"));
	CHECK(iofcheck::count(nosplits, "<TeamMemberResult>") == 12);
	p.splits = true;
	p.noSplits.push_back(0);
	CHECK(iofcheck::normalize(apiIof(p)) == iofcheck::normalize(nosplits));
	p.noSplits.clear();
	p.restricted = true;

	std::string norm = iofcheck::withoutCr(iofcheck::normalize(pub));
	FILE *f = fopen("iof_actual.xml", "wb");
	REQUIRE(f != NULL);
	fwrite(norm.data(), 1, norm.size(), f);
	fclose(f);
	std::string sample = readFile("expected_iof.xml");
	REQUIRE(sample.size() > 0);
	CHECK(norm == iofcheck::withoutCr(sample));

	// An older competition may still hold the date as dd.mm.yyyy (the
	// dialog saves yyyy-mm-dd): Event Date, Event Time and the times of
	// the members are the same xs:date / xs:dateTime (V-TLS-44).
	wcscpy(kilpparam.Date, L"03.12.2026");
	std::string oldDate = iofcheck::withoutCr(iofcheck::normalize(apiIof(p)));
	wcscpy(kilpparam.Date, L"2026-12-03");
	CHECK(oldDate.find("<Date>2026-12-03</Date>") != std::string::npos);
	CHECK(oldDate == norm);
}

extern INT potsfl;
void paaots_on(tulostusparamtp *tulprm);     // Juk/VTulostus.cpp
void paaots_pois(tulostusparamtp *tulprm);

namespace {

const wchar_t *PDF_PRINTER = L"Microsoft Print to PDF";

std::wstring withoutPrintTime(const std::wstring &s)
{
	std::wstring out;
	size_t p = 0;
	while (p < s.size()) {
		size_t e = s.find(L'\n', p);
		e = e == std::wstring::npos ? s.size() : e + 1;
		std::wstring line = s.substr(p, e - p);
		if (line.find(L"Tulostettu") == std::wstring::npos)
			out += line;
		p = e;
	}
	return out;
}

// The program's own printer list of the team results of class 0 as list()
// makes it (kohde P: tulosmuot, prtflds, osuus 0, viimos V), drawn on the
// PDF printer into file and recorded as well (a direct GDI print).
tp::GdiCapture programPdf(const wchar_t *file)
{
	tp::GdiCapture direct(true, file);
	tulostusparamtp &prm = g_prm;
	prm.nollaa();
	prm.lstf = openprfileGDIrec(PDF_PRINTER, &direct, 0);
	REQUIRE(prm.lstf != NULL);
	EnterCriticalSection(&print_CriticalSection);
	prm.printer = GDIPRINTER;
	prm.tulmuot = tulosmuot;
	initgdiprinter(&prm);
	prm.kohde = L'P';
	prm.p_fld = prtflds;
	prm.rajaus = L'L';
	prm.enssija = 1;
	prm.viimsija = 9999;
	prm.sj_raja = 0;
	prm.osuus = 0;
	prm.viimos = L'V';
	INT l = 0, sv = 0, srj = 0;
	initpage(&prm, NULL);
	if (paaots[0] && wcscmpU(paaots, sarjaots)) {
		paaots_on(&prm);
		putfld(&prm, paaots, 0, 80, 0, 0);
		endline(&prm, -1);
		paaots_pois(&prm);
		potsfl = TRUE;
		l += 2;
	}
	tulostasarja(&srj, &prm, &l, &sv, TRUE);   // console build: no keyboard polling
	if (l != 0)
		endpage(&prm);
	enddocGDI(prm.lstf);
	LeaveCriticalSection(&print_CriticalSection);
	closeprfile(prm.lstf);
	prm.lstf = NULL;
	return direct;
}

} // namespace

TEST_CASE("V-TST-4e relay API PDF: capture and replay equal the program's printer list")
{
	fixture();
	if (!tp::pdfPrinterAvailable(PDF_PRINTER)) {
		tp::reportSkip("Microsoft Print to PDF is not installed");
		return;
	}
	wcscpy(paaots, L"Viestikisa");
	std::string mem = std::string(kilparr, (size_t)datf2.numrec * kilpparam.kilprecsize);
	std::string kilpBefore = readFile(dataf2name);
	int inGDIdoc0 = inGDIdoc;
	VDocParams p;
	p.classes.push_back(0);
	p.restricted = false;
	std::string pdf, err;
	VDocTimes t;
	bool unavailable = true;
	tp::GdiCapture cap;
	bool built = vTulosPdf(p, PDF_PRINTER, L"api_tmp.pdf", pdf, t, 0, 0, err, unavailable, &cap);
	INFO("error: " << err);
	REQUIRE(built);
	CHECK_FALSE(unavailable);
	CHECK(tp::fileSize("api_tmp.pdf") < 0);
	CHECK(std::string(kilparr, (size_t)datf2.numrec * kilpparam.kilprecsize) == mem);   // V-TLS-2
	CHECK(readFile(dataf2name) == kilpBefore);
	CHECK(inGDIdoc == inGDIdoc0);
	CHECK(pdf.compare(0, 5, "%PDF-") == 0);
	int apiPages = tp::pdfPageCount(pdf);
	tp::info(tp::fmt("api pdf %d bytes, %d pages, %d commands, capture %ld ms, replay %ld ms", (int)pdf.size(),
		apiPages, (int)cap.commands().size(), t.captureMs, t.replayMs));
	CHECK(apiPages == cap.pages());
	CHECK(apiPages >= 1);
	std::wstring text = cap.pageText();
	CHECK(text.find(L"OK A") != std::wstring::npos);
	CHECK(text.find(L"Viestikisa") != std::wstring::npos);

	tp::GdiCapture direct = programPdf(L"direct.pdf");
	REQUIRE(tp::waitForPdf(L"direct.pdf", 30000));
	std::string directPdf = readFile("direct.pdf");
	CHECK(tp::pdfPageCount(directPdf) == apiPages);
	CHECK(direct.pages() == cap.pages());
	CHECK(withoutPrintTime(direct.pageText()) == withoutPrintTime(text));

	// Leg results are their own list (V-TLS-11).
	p.leg = 1;
	tp::GdiCapture leg;
	REQUIRE(vTulosPdf(p, PDF_PRINTER, L"api_tmp.pdf", pdf, t, 0, 0, err, unavailable, &leg));
	CHECK(leg.pageText() != text);
	CHECK(leg.pageText().find(L"OK A") != std::wstring::npos);

	unavailable = false;
	CHECK_FALSE(vTulosPdf(p, L"No such printer 1234", L"api_tmp.pdf", pdf, t, 0, 0, err, unavailable));
	CHECK(unavailable);
}

// Review of pull request #118, finding 1, relay: as in HkRestDocTests.cpp.
TEST_CASE("relay API documents: the lock time leaves out the wait for the lock")
{
	// As the HK test: the wait for tall_CriticalSection is in captureMs,
	// not in lockMs (V-KUO-5a).
	fixture();
	VDocParams p;
	p.classes.push_back(0);
	p.restricted = false;
	std::string html, err;
	VDocTimes t;
	{
		docfailcheck::LockHolder save(&tall_CriticalSection, 400);
		REQUIRE(vTulosHtml(p, L"api_tmp.html", html, t, 0, 0, err));
	}
	tp::info(tp::fmt("captureMs %ld, lockMs %ld", t.captureMs, t.lockMs));
	CHECK(t.captureMs >= 300);
	CHECK(t.lockMs >= 0);
	CHECK(t.lockMs < 200);
	CHECK(t.lockMs <= t.captureMs);
	CHECK(html.size() > 0);
}

TEST_CASE("relay API documents: an exception under the locks leaves no lock held")
{
	fixture();
	using docfailcheck::freeForOtherThread;
	VDocParams p;
	p.classes.push_back(0);
	p.restricted = true;                         // the global field lists are masked for the build
	int badge = -1;
	for (int i = 0; i < n_fileflds; i++)
		if (fileflds[i].id == F_BADGE)
			badge = i;
	if (badge >= 0)
		fileflds[badge].len = 8;
	std::string html, err;
	VDocTimes t;
	// 1. The lock callback throws right after both locks are taken.
	CHECK_THROWS_AS(vTulosHtml(p, L"api_tmp.html", html, t, docfailcheck::throwingOnLock, 0, err),
		std::runtime_error);
	CHECK(freeForOtherThread(&tall_CriticalSection));
	CHECK(freeForOtherThread(&print_CriticalSection));
	if (badge >= 0)
		CHECK(fileflds[badge].len == 8);         // the program's list is put back
	_wremove(L"api_tmp.html");
	std::string again = apiHtml(p);              // the next build works
	CHECK(again.find("OK A") != std::string::npos);

	// 2. The structured list fails inside the pipeline.
	docfailcheck::FailingSink failing;
	p.sink = &failing;
	CHECK_FALSE(vTulosHtml(p, L"api_tmp.html", html, t, 0, 0, err));
	CHECK(err.find("structured list") != std::string::npos);
	CHECK(tp::fileSize("api_tmp.html") < 0);
	CHECK(freeForOtherThread(&tall_CriticalSection));
	CHECK(freeForOtherThread(&print_CriticalSection));
	p.sink = 0;
	CHECK(apiHtml(p) == again);

	// 3. IOF XML.
	VIofParams ip;
	ip.classes.push_back(0);
	std::string xml;
	CHECK_THROWS_AS(vTulosIof(ip, L"api_tmp.xml", xml, t, docfailcheck::throwingOnLock, 0, err),
		std::runtime_error);
	CHECK(freeForOtherThread(&tall_CriticalSection));
	CHECK(freeForOtherThread(&print_CriticalSection));
	_wremove(L"api_tmp.xml");
	CHECK(apiIof(ip).find("ResultList") != std::string::npos);
}

TEST_CASE("relay API PDF: an exception under the locks restores the print state")
{
	fixture();
	if (!tp::pdfPrinterAvailable(PDF_PRINTER)) {
		tp::reportSkip("Microsoft Print to PDF is not installed");
		return;
	}
	using docfailcheck::freeForOtherThread;
	int badge = -1;
	for (int i = 0; i < n_prtflds; i++)
		if (prtflds[i].id == F_BADGE)
			badge = i;
	if (badge >= 0)
		prtflds[badge].len = 8;
	int inGDIdoc0 = inGDIdoc;
	INT potsfl0 = potsfl;
	GDIfontTp curr0 = CurrFnt;
	VDocParams p;
	p.classes.push_back(0);
	p.restricted = true;
	std::string pdf, err;
	VDocTimes t;
	bool unavailable = false;
	CHECK_THROWS_AS(vTulosPdf(p, PDF_PRINTER, L"api_tmp.pdf", pdf, t, docfailcheck::throwingOnLock, 0, err,
		unavailable), std::runtime_error);
	CHECK(freeForOtherThread(&tall_CriticalSection));
	CHECK(freeForOtherThread(&print_CriticalSection));
	CHECK(inGDIdoc == inGDIdoc0);
	CHECK(potsfl == potsfl0);
	CHECK(memcmp(&CurrFnt, &curr0, sizeof(CurrFnt)) == 0);
	if (badge >= 0)
		CHECK(prtflds[badge].len == 8);
	p.restricted = false;
	bool built = vTulosPdf(p, PDF_PRINTER, L"api_tmp.pdf", pdf, t, 0, 0, err, unavailable);
	INFO("error: " << err);
	REQUIRE(built);
	CHECK(pdf.compare(0, 5, "%PDF-") == 0);
}
