// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// V-TST-4 (b), HK: the HTML result list of the REST API (hkTulosHtml,
// Hk/HkRestDoc.cpp) is the same as the program's own HTML file print with
// the same choices: htmlalku + tulostasarja + htmlloppu with the file
// format (filetulosmuot, fileflds), UTF-8, one page. The program's print
// runs in its normal mode after the API run, which stores the ranks, so
// both print the same ranks. Also: the API run changes nothing (V-TLS-2),
// the restricted columns are left out for the public (V-TLS-6), the rank
// range and the fragment.

#include "../doctest.h"
#include "../fixtures/TpCore.h"
#include "HkDeclare.h"
#include "HkMuotoilu.h"
#include "../fixtures/HkFixture.h"
#include "HkRestDoc.h"
#include "RestDocJson.h"
#include "DocSinkCheck.h"
#include "DocFailCheck.h"
#include "IofCheck.h"
#include "PdfOutput.h"
#include <stdio.h>
#include <string>

void htmlalku(wchar_t *wtitle, wchar_t *wheader, int frame, tulostusparamtp *tulprm);
void htmlloppu(tulostusparamtp *tulprm);
int xmlots(tulostusparamtp *tulprm);     // Hk/HkXmlTulokset.cpp
int xmlloppu(tulostusparamtp *tulprm);
extern wchar_t seuranimi[][LSEURA+1];   // Hk/HkTulostus.cpp
extern INT potsfl;

namespace {

struct Spec {
	int bib;
	const wchar_t *name;
	const wchar_t *club;
	long start;
	long finish;
};

const long S = SEK;
const long H = TUNTI;

const Spec SPECS[] = {
	{ 1, L"Aalto", L"OK \x00c4\x00e4ni", 10 * H,           2400 * S },
	{ 2, L"Berg",  L"IF Berg",           10 * H + 60 * S,  2300 * S },
	{ 3, L"Cede",  L"OK A",              10 * H + 120 * S, 2350 * S },
	{ 4, L"Dahl",  L"OK B",              10 * H + 180 * S, 2200 * S },
	{ 5, L"Eklo",  L"OK C",              10 * H + 240 * S, 0 },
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
	wcscpy(kilpailu, L"Testikisa");
	tph::makeEmptyKilpDat();
	for (int i = 0; i < NSPECS; i++) {
		const Spec &sp = SPECS[i];
		kilptietue x;
		x.nollaa();
		x.setIdAll(sp.bib);
		wcscpy(x.sukunimi, sp.name);
		wcscpy(x.etunimi, L"Testi");
		wcscpy(x.seura, sp.club);
		x.setSarjaAll(0);
		x.pv[0].tlahto = sp.start;
		x.pv[0].va[0].vatulos = sp.start;
		x.pv[0].va[1].vatulos = sp.finish;
		x.set_tark(sp.finish ? L'-' : L'K', 0);   // Eklo did not finish
		x.sukup = (sp.bib % 2) ? L'M' : L'N';
		x.piiri = (UINT16)sp.bib;
		x.pv[0].badge[0] = 500000 + sp.bib;
		x.lisno[0] = 1000 + sp.bib;                  // national id (IOF XML type local)
		x.lisno[1] = sp.bib == 1 ? 50001 : 0;        // IOF id
		if (sp.bib == 1)
			wcscpy(x.pv[0].rata, L"H21");             // course (IOF XML Course)
		char buf[KILPBUFSIZE];
		x.pack(buf);
		DATAREF d = 0;
		addrec(&datf2, &d, buf);
		REQUIRE(d == (DATAREF)(i + 1));
	}
	REQUIRE(teejarj(false) == 0);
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

// The program's HTML file print of class 0 (as autofile with one page).
std::string programHtml(wchar_t rajaus = L'L')
{
	tulostusparamtp &prm = g_prm;
	prm.nollaa();
	prm.kohde = L'H';
	prm.tulmuot = filetulosmuot;
	prm.p_fld = fileflds;
	prm.n_fld = n_fileflds;
	prm.merkit = L'8';
	prm.yksihtml = true;
	prm.rajaus = rajaus;
	prm.enssija = 1;
	prm.viimsija = 99999;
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

int g_lockCalls = 0;
void onLock(void *, bool after)
{
	// Both locks are held here (V-TVM-13 reads the versions at this point).
	g_lockCalls++;
	(void)after;
}

std::string apiHtml(const HkDocParams &p)
{
	std::string html, err;
	HkDocTimes t;
	g_lockCalls = 0;
	REQUIRE(hkTulosHtml(p, L"api_tmp.html", html, t, onLock, 0, err));
	CHECK(g_lockCalls == 2);
	CHECK(tp::fileSize("api_tmp.html") < 0);   // removed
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
// I, tiedlaji X: kohde X, xmlstd I, the finished, UTF-8); splits as
// tulostettava 'E' ("Tulokset ja valiajat").
std::string programIof(bool splits)
{
	tulostusparamtp &prm = g_prm;
	prm.nollaa();
	prm.kohde = L'X';
	prm.xmlstd = L'I';
	prm.tulmuot = filetulosmuot;
	prm.p_fld = fileflds;
	prm.n_fld = n_fileflds;
	prm.rajaus = L'L';
	prm.enssija = 1;
	prm.viimsija = 99999;
	wcscpy(prm.muottied, lsttulparam.muottied);
	prm.merkit = L'8';
	prm.tulostettava = splits ? L'E' : L'T';
	prm.xmlva = splits ? L'E' : L'M';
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

std::string apiIof(const HkIofParams &p)
{
	std::string xml, err;
	HkDocTimes t;
	g_lockCalls = 0;
	REQUIRE(hkTulosIof(p, L"api_tmp.xml", xml, t, onLock, 0, err));
	CHECK(g_lockCalls == 2);
	CHECK(tp::fileSize("api_tmp.xml") < 0);    // removed
	return xml;
}

} // namespace

TEST_CASE("V-TST-4b HK API HTML equals the program's HTML print")
{
	fixture();
	std::string kilpBefore = readFile("KILP.DAT");
	HkDocParams p;
	p.classes.push_back(0);
	p.restricted = false;
	std::string api = apiHtml(p);
	CHECK(readFile("KILP.DAT") == kilpBefore);              // V-TLS-2
	std::string prog = programHtml();
	tp::info(tp::fmt("api %d bytes, program %d bytes", (int)api.size(), (int)prog.size()));
	CHECK(api.size() > 200);
	CHECK(api == prog);
	CHECK(api.find("Aalto") != std::string::npos);
	CHECK(api.find("charset=utf-8") != std::string::npos);
	CHECK(api.find("OK \xC3\x84\xC3\xA4ni") != std::string::npos);  // UTF-8 (V-TLS-21)
	CHECK(api.find("<title>Testikisa</title>") != std::string::npos);
}

TEST_CASE("V-TLS-6 HK API HTML leaves the card column out for the public")
{
	fixture();
	// Show the card column in the program's file format.
	int badge = -1;
	for (int i = 0; i < n_fileflds; i++)
		if (fileflds[i].id == F_BADGE)
			badge = i;
	REQUIRE(badge >= 0);
	fileflds[badge].len = 8;
	HkDocParams p;
	p.classes.push_back(0);
	p.restricted = false;
	std::string full = apiHtml(p);
	p.restricted = true;
	std::string pub = apiHtml(p);
	CHECK(full.find("500001") != std::string::npos);
	CHECK(pub.find("500001") == std::string::npos);
	CHECK(pub.find("Aalto") != std::string::npos);
	CHECK(fileflds[badge].len == 8);           // the program's list is unchanged
}

TEST_CASE("HK API HTML: rank range and fragment")
{
	fixture();
	HkDocParams p;
	p.classes.push_back(0);
	p.fromRank = 1;
	p.toRank = 2;
	std::string top = apiHtml(p);
	// Dahl 2200 and Berg 2300 are the two best.
	CHECK(top.find("Dahl") != std::string::npos);
	CHECK(top.find("Berg") != std::string::npos);
	CHECK(top.find("Aalto") == std::string::npos);
	p.fromRank = 0;
	p.toRank = 0;
	p.fragment = true;
	std::string frag = apiHtml(p);
	CHECK(frag.find("<html") == std::string::npos);
	CHECK(frag.find("<HTML") == std::string::npos);
	CHECK(frag.find("Aalto") != std::string::npos);
	CHECK(hkHtmlFormatHash() == hkHtmlFormatHash());
	unsigned long h = hkHtmlFormatHash();
	filetulosmuot.fontsize++;
	CHECK(hkHtmlFormatHash() != h);              // V-TVM-3
}

TEST_CASE("V-TLS-51 HK JSON values are the HTML cells of the same run")
{
	fixture();
	HkDocParams p;
	p.classes.push_back(0);
	p.restricted = false;
	std::string plain = apiHtml(p);
	docsinkcheck::Recorder rec;
	p.sink = &rec;
	std::string html = apiHtml(p);
	CHECK(html == plain);                         // the sink does not change the HTML
	REQUIRE(rec.names.size() == 1);
	CHECK(rec.nCounts <= 1);
	compareRows(html, rec, "hk");

	rest::DocJsonSink js(hkDocFields());
	p.sink = &js;
	apiHtml(p);
	CHECK(js.classCount() == 1);
	CHECK(js.rowCount() == rec.rows.size());
	rest::DocJsonMeta m;
	m.title = "Testikisa";
	std::string json = js.json(m);
	CHECK(json.find("\"title\":\"Testikisa\"") != std::string::npos);
	CHECK(json.find("Aalto") != std::string::npos);
	CHECK(json.find("OK \xC3\x84\xC3\xA4ni") != std::string::npos);
	CHECK(json.find("\"key\":\"rank\"") != std::string::npos);

	// The card column, when on, is in the full list only (V-TLS-6).
	int badge = -1;
	for (int i = 0; i < n_fileflds; i++)
		if (fileflds[i].id == F_BADGE)
			badge = i;
	REQUIRE(badge >= 0);
	fileflds[badge].len = 8;
	rest::DocJsonSink full(hkDocFields()), pub(hkDocFields());
	p.sink = &full;
	apiHtml(p);
	p.restricted = true;
	p.sink = &pub;
	apiHtml(p);
	CHECK(full.json(m).find("\"key\":\"card\"") != std::string::npos);
	CHECK(full.json(m).find("500001") != std::string::npos);
	CHECK(pub.json(m).find("\"card\"") == std::string::npos);
	CHECK(pub.json(m).find("500001") == std::string::npos);
}

TEST_CASE("V-TLS-10 HK API filters: club district sex and selection")
{
	fixture();
	// The pipeline compares clubs with seuratieto(0), the abbreviation when
	// abbreviations are on; the records here have full names only.
	kilpparam.seuralyh_on = false;
	std::string kilpBefore = readFile("KILP.DAT");
	// The program's own club list must stay as it is.
	wcscpy(seuranimi[0], L"XYZ");
	seuranimi[1][0] = 0;
	HkDocParams p;
	p.classes.push_back(0);
	p.restricted = false;
	std::string all = apiHtml(p);
	CHECK(all.find("Eklo") != std::string::npos);          // DNF is in the default list
	CHECK(all.find("Aalto") != std::string::npos);

	p.clubs.push_back(L"IF Berg");
	p.clubs.push_back(L"ok b");                             // case ignored as in the program
	std::string c = apiHtml(p);
	CHECK(c.find("Berg") != std::string::npos);
	CHECK(c.find("Dahl") != std::string::npos);
	CHECK(c.find("Aalto") == std::string::npos);
	CHECK(c.find("Cede") == std::string::npos);
	CHECK(wcscmp(seuranimi[0], L"XYZ") == 0);
	CHECK(seuranimi[1][0] == 0);

	p.clubs.clear();
	p.districts.push_back(3);
	std::string d = apiHtml(p);
	CHECK(d.find("Cede") != std::string::npos);
	CHECK(d.find("Aalto") == std::string::npos);
	CHECK(d.find("Berg") == std::string::npos);

	p.districts.clear();
	p.sex = L"N";
	std::string s = apiHtml(p);
	CHECK(s.find("Berg") != std::string::npos);
	CHECK(s.find("Dahl") != std::string::npos);
	CHECK(s.find("Aalto") == std::string::npos);

	p.sex.clear();
	p.rajaus = L'T';                                        // results only
	std::string r = apiHtml(p);
	CHECK(r.find("Aalto") != std::string::npos);
	CHECK(r.find("Eklo") == std::string::npos);
	p.rajaus = L'K';                                        // DNF only
	std::string k = apiHtml(p);
	CHECK(k.find("Eklo") != std::string::npos);
	CHECK(k.find("Aalto") == std::string::npos);
	// Every selection gives what the program prints with it (V-TLS-1).
	const wchar_t *sel = L"LTKHEA";
	for (int i = 0; sel[i]; i++) {
		p.rajaus = sel[i];
		std::string api = apiHtml(p);
		CHECK(api == programHtml(sel[i]));
	}
	CHECK(readFile("KILP.DAT") == kilpBefore);              // V-TLS-2
}

TEST_CASE("V-TST-4c HK API IOF XML is the program's IOF export")
{
	fixture();
	pvparam[0].Date = DateNo(2026, 12, 3);
	pvparam[0].laika = 8;                                   // as HkInit.cpp
	wcscpy(pvparam[0].RaceId, L"T1");
	wcscpy(pvparam[0].Title, L"Testikisa");
	kilpparam.kilpkoodi[0] = 0;
	// One course: the class (ClassResult) and Aalto (PersonResult) have it.
	static ratatp course;
	memset(&course, 0, sizeof(course));
	wcscpy(course.tunnus, L"H21");
	course.ratapit = 5200;
	course.nousu = 120;
	rata = &course;
	nrata = 1;
	std::string kilpBefore = readFile("KILP.DAT");
	HkIofParams p;
	p.classes.push_back(0);
	p.restricted = false;
	std::string api = apiIof(p);
	CHECK(readFile("KILP.DAT") == kilpBefore);              // V-TLS-2
	CHECK(kilpparam.kilpkoodi[0] == 0);                     // no setting changed (V-TLS-2)
	std::string prog = programIof(true);
	tp::info(tp::fmt("api %d bytes, program %d bytes", (int)api.size(), (int)prog.size()));
	// The same document except the header: the status (V-TLS-41) and the time.
	CHECK(iofcheck::attr(api, "status") == "Snapshot");
	CHECK(iofcheck::attr(prog, "status") == "Complete");
	CHECK(iofcheck::normalize(api) == iofcheck::setAttr(iofcheck::normalize(prog), "status", "Snapshot"));
	CHECK(iofcheck::count(api, "<PersonResult>") == 5);
	CHECK(api.find("OK \xC3\x84\xC3\xA4ni") != std::string::npos);  // UTF-8
	CHECK(api.find("<Id type=\"IOF\">50001</Id>") != std::string::npos);
	CHECK(api.find("<Id type=\"local\">1001</Id>") != std::string::npos);
	CHECK(api.find("<Status>DidNotFinish</Status>") != std::string::npos);
	// The climb is Climb, not a second Length (IOF XML 3.0).
	CHECK(iofcheck::count(api, "<Length>5200</Length>") == 2);
	CHECK(iofcheck::count(api, "<Climb>120</Climb>") == 2);
	CHECK(api.find("<FinishTime>2026-12-03T") != std::string::npos);

	// The public role gets no person ids (V-TLS-6); nothing else changes.
	p.restricted = true;
	std::string pub = apiIof(p);
	CHECK(pub.find("type=\"IOF\"") == std::string::npos);
	CHECK(pub.find("type=\"local\"") == std::string::npos);
	CHECK(iofcheck::normalize(pub) == iofcheck::withoutLines(iofcheck::withoutLines(iofcheck::normalize(api),
		"type=\"IOF\""), "type=\"local\""));

	// splits=false is the export without split times (tulostettava 'T');
	// a class can be left without them (hidden split points, V-TLS-6).
	// The data has no card reads, so all three are the same here.
	p.splits = false;
	CHECK(iofcheck::normalize(apiIof(p)) == iofcheck::normalize(pub));
	p.splits = true;
	p.noSplits.push_back(0);
	CHECK(iofcheck::normalize(apiIof(p)) == iofcheck::normalize(pub));
	p.noSplits.clear();

	// The sample validated against the IOF XML 3.0 schema
	// (Tests/iof/ValidateIof.java, V-TLS-44) is this list.
	std::string norm = iofcheck::withoutCr(iofcheck::normalize(pub));
	FILE *f = fopen("iof_actual.xml", "wb");
	REQUIRE(f != NULL);
	fwrite(norm.data(), 1, norm.size(), f);
	fclose(f);
	std::string sample = readFile("expected_iof.xml");
	REQUIRE(sample.size() > 0);
	CHECK(norm == iofcheck::withoutCr(sample));
}

namespace {

const wchar_t *PDF_PRINTER = L"Microsoft Print to PDF";

// The page text without the line of the print time ("Tulostettu ... klo
// ..."), which differs between two prints.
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

// The text of a capture into a UTF-8 file (the sandbox is kept when the
// test fails).
void saveText(const char *name, const std::wstring &w)
{
	int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), 0, 0, 0, 0);
	std::string s(n > 0 ? n : 0, '\0');
	if (n > 0)
		WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, 0, 0);
	FILE *f = fopen(name, "wb");
	if (f) {
		fwrite(s.data(), 1, s.size(), f);
		fclose(f);
	}
}

// The program's own printer list of class 0 as list() makes it (kohde P:
// tulosmuot, prtflds, the page texts, the main title), drawn on the PDF
// printer into file and recorded as well (a direct GDI print).
tp::GdiCapture programPdf(const wchar_t *file)
{
	tp::GdiCapture direct(true, file);
	tulostusparamtp &prm = g_prm;
	prm.nollaa();
	prm.lstf = openprfileGDIrec(PDF_PRINTER, &direct, 0);
	REQUIRE(prm.lstf != NULL);
	EnterCriticalSection(&print_CriticalSection);
	initgdiprinter(&prm);
	prm.kohde = L'P';
	prm.tulmuot = tulosmuot;
	prm.paa_alkuteksti = lsttulparam.paa_alkuteksti;
	prm.sivu_alkuteksti = lsttulparam.sivu_alkuteksti;
	prm.sivu_alateksti = lsttulparam.sivu_alateksti;
	prm.lopputeksti = lsttulparam.lopputeksti;
	prm.tulmuot.amarg = lsttulparam.tulmuot.amarg;
	prm.tulmuot.ymarg = lsttulparam.tulmuot.ymarg;
	prm.tulmuot.marg = lsttulparam.tulmuot.marg;
	prm.p_fld = prtflds;
	prm.n_fld = n_prtflds;
	prm.rajaus = L'L';
	prm.enssija = 1;
	prm.viimsija = 99999;
	prm.sj_raja = 0;
	INT l = 0, sv = 0, srj = 0;
	initpage(&prm, NULL);
	if (paaots[0] && wcscmpU(paaots, sarjaots)) {
		paaots_on(&prm);
		putfld(&prm, otsTeksti(NULL, paaots, 80, k_pv), 0, 80, 0, 0);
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

TEST_CASE("V-TST-4e HK API PDF: capture and replay equal the program's printer list")
{
	fixture();
	if (!tp::pdfPrinterAvailable(PDF_PRINTER)) {
		tp::reportSkip("Microsoft Print to PDF is not installed");
		return;
	}
	wcscpy(paaots, L"Testikisa");
	std::string kilpBefore = readFile("KILP.DAT");
	int inGDIdoc0 = inGDIdoc;
	GDIfontTp curr0 = CurrFnt;
	HkDocParams p;
	p.classes.push_back(0);
	p.restricted = false;
	std::string pdf, err;
	HkDocTimes t;
	bool unavailable = true;
	tp::GdiCapture cap;
	g_lockCalls = 0;
	bool built = hkTulosPdf(p, PDF_PRINTER, L"api_tmp.pdf", pdf, t, onLock, 0, err, unavailable, &cap);
	INFO("error: " << err);
	REQUIRE(built);
	CHECK(err.empty());
	CHECK_FALSE(unavailable);
	CHECK(g_lockCalls == 2);
	CHECK(tp::fileSize("api_tmp.pdf") < 0);                // removed
	CHECK(readFile("KILP.DAT") == kilpBefore);              // V-TLS-2
	CHECK(inGDIdoc == inGDIdoc0);                           // the program's print state is kept
	CHECK(memcmp(&CurrFnt, &curr0, sizeof(CurrFnt)) == 0);
	REQUIRE(pdf.size() > 100);
	CHECK(pdf.compare(0, 5, "%PDF-") == 0);
	int apiPages = tp::pdfPageCount(pdf);
	tp::info(tp::fmt("api pdf %d bytes, %d pages, %d commands, capture %ld ms, replay %ld ms", (int)pdf.size(),
		apiPages, (int)cap.commands().size(), t.captureMs, t.replayMs));
	CHECK(apiPages == cap.pages());
	CHECK(apiPages >= 1);
	std::wstring text = cap.pageText();
	CHECK(text.find(L"Aalto") != std::wstring::npos);
	CHECK(text.find(L"OK \x00c4\x00e4ni") != std::wstring::npos);   // Unicode as wide text (V-TLS-30)
	CHECK(text.find(L"Testikisa") != std::wstring::npos);

	// The program's own print of the same list on the same printer: the
	// same pages and the same text at the same places (V-TST-4 e).
	tp::GdiCapture direct = programPdf(L"direct.pdf");
	REQUIRE(tp::waitForPdf(L"direct.pdf", 30000));         // written by the spooler after EndDoc
	std::string directPdf = readFile("direct.pdf");
	REQUIRE(directPdf.size() > 100);
	tp::info(tp::fmt("direct pdf %d bytes, %d pages", (int)directPdf.size(), tp::pdfPageCount(directPdf)));
	CHECK(tp::pdfPageCount(directPdf) == apiPages);
	CHECK(direct.pages() == cap.pages());
	saveText("api_text.txt", text);
	saveText("direct_text.txt", direct.pageText());
	CHECK(text.find(L"Tulostettu") != std::wstring::npos);
	CHECK(direct.pageText().find(L"Tulostettu") != std::wstring::npos);
	CHECK(withoutPrintTime(direct.pageText()) == withoutPrintTime(text));

	// The card column, when on, is in the full list only (V-TLS-6).
	int badge = -1;
	for (int i = 0; i < n_prtflds; i++)
		if (prtflds[i].id == F_BADGE)
			badge = i;
	if (badge >= 0 && prtflds[badge].pos > 0) {
		prtflds[badge].len = 8;
		tp::GdiCapture full, pub;
		REQUIRE(hkTulosPdf(p, PDF_PRINTER, L"api_tmp.pdf", pdf, t, 0, 0, err, unavailable, &full));
		p.restricted = true;
		REQUIRE(hkTulosPdf(p, PDF_PRINTER, L"api_tmp.pdf", pdf, t, 0, 0, err, unavailable, &pub));
		saveText("full_text.txt", full.pageText());
		saveText("public_text.txt", pub.pageText());
		CHECK(full.pageText().find(L"500001") != std::wstring::npos);
		CHECK(pub.pageText().find(L"500001") == std::wstring::npos);
		CHECK(prtflds[badge].len == 8);                     // the program's list is unchanged
	}

	// A printer that does not exist: unavailable (503 pdf_unavailable).
	unavailable = false;
	CHECK_FALSE(hkTulosPdf(p, L"No such printer 1234", L"api_tmp.pdf", pdf, t, 0, 0, err, unavailable));
	CHECK(unavailable);
}

// Review of pull request #118, finding 1: a build that fails under the
// program's locks must leave neither lock held and must put docPrm, the
// field lists and the print state back. Unfixed code: the locks stay held
// (the other thread cannot take them) and the failing sink's exception
// passes out of the build.
TEST_CASE("HK API documents: an exception under the locks leaves no lock held")
{
	fixture();
	using docfailcheck::freeForOtherThread;
	HkDocParams p;
	p.classes.push_back(0);
	p.restricted = false;
	std::string html, err;
	HkDocTimes t;
	// 1. The lock callback throws right after both locks are taken.
	CHECK_THROWS_AS(hkTulosHtml(p, L"api_tmp.html", html, t, docfailcheck::throwingOnLock, 0, err),
		std::runtime_error);
	CHECK(freeForOtherThread(&tall_CriticalSection));
	CHECK(freeForOtherThread(&print_CriticalSection));
	_wremove(L"api_tmp.html");
	std::string again = apiHtml(p);              // the next build works
	CHECK(again.find("Aalto") != std::string::npos);

	// 2. The structured list fails inside the pipeline, which holds
	// tall_CriticalSection itself: the build ends with an error.
	docfailcheck::FailingSink failing;
	p.sink = &failing;
	CHECK_FALSE(hkTulosHtml(p, L"api_tmp.html", html, t, onLock, 0, err));
	CHECK(err.find("structured list") != std::string::npos);
	CHECK(tp::fileSize("api_tmp.html") < 0);
	CHECK(freeForOtherThread(&tall_CriticalSection));
	CHECK(freeForOtherThread(&print_CriticalSection));
	p.sink = 0;
	CHECK(apiHtml(p) == again);

	// 3. IOF XML.
	HkIofParams ip;
	ip.classes.push_back(0);
	std::string xml;
	CHECK_THROWS_AS(hkTulosIof(ip, L"api_tmp.xml", xml, t, docfailcheck::throwingOnLock, 0, err),
		std::runtime_error);
	CHECK(freeForOtherThread(&tall_CriticalSection));
	CHECK(freeForOtherThread(&print_CriticalSection));
	_wremove(L"api_tmp.xml");
	CHECK(apiIof(ip).find("ResultList") != std::string::npos);
}

TEST_CASE("HK API documents: the lock time leaves out the wait for the lock")
{
	// The load test (V-KUO-5a) reads the lock time of a capture: while a
	// timing save holds tall_CriticalSection, the build waits, and that
	// wait is in captureMs but not in lockMs.
	fixture();
	HkDocParams p;
	p.classes.push_back(0);
	p.restricted = false;
	std::string html, err;
	HkDocTimes t;
	{
		docfailcheck::LockHolder save(&tall_CriticalSection, 400);
		REQUIRE(hkTulosHtml(p, L"api_tmp.html", html, t, onLock, 0, err));
	}
	tp::info(tp::fmt("captureMs %ld, lockMs %ld", t.captureMs, t.lockMs));
	CHECK(t.captureMs >= 300);
	CHECK(t.lockMs >= 0);
	CHECK(t.lockMs < 200);
	CHECK(t.lockMs <= t.captureMs);
	CHECK(html.find("Aalto") != std::string::npos);
}

TEST_CASE("HK API PDF: an exception under the locks restores the print state")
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
	HkDocParams p;
	p.classes.push_back(0);
	p.restricted = true;                         // the card column is hidden for the build
	std::string pdf, err;
	HkDocTimes t;
	bool unavailable = false;
	CHECK_THROWS_AS(hkTulosPdf(p, PDF_PRINTER, L"api_tmp.pdf", pdf, t, docfailcheck::throwingOnLock, 0, err,
		unavailable), std::runtime_error);
	CHECK(freeForOtherThread(&tall_CriticalSection));
	CHECK(freeForOtherThread(&print_CriticalSection));
	CHECK(inGDIdoc == inGDIdoc0);
	CHECK(potsfl == potsfl0);
	CHECK(memcmp(&CurrFnt, &curr0, sizeof(CurrFnt)) == 0);
	if (badge >= 0)
		CHECK(prtflds[badge].len == 8);          // the program's list is put back
	p.restricted = false;
	bool built = hkTulosPdf(p, PDF_PRINTER, L"api_tmp.pdf", pdf, t, 0, 0, err, unavailable);
	INFO("error: " << err);
	REQUIRE(built);
	CHECK(pdf.compare(0, 5, "%PDF-") == 0);
}
