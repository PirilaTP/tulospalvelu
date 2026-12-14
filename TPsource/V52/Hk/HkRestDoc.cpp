// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// HTML result lists for the REST API (phase 4 batch 3); see HkRestDoc.h.

#include <stdio.h>
#include <string>
#include <vector>
#include "HkDeclare.h"
#include "HkMuotoilu.h"
#include "HkRestDoc.h"
#include "RestDocJson.h"
#include "PdfOutput.h"
#include "RestLock.h"

void htmlalku(wchar_t *wtitle, wchar_t *wheader, int frame, tulostusparamtp *tulprm);   // Hk/HkTulostus.cpp
void htmlloppu(tulostusparamtp *tulprm);
int xmlots(tulostusparamtp *tulprm);                // Hk/HkXmlTulokset.cpp
int xmlloppu(tulostusparamtp *tulprm);
void kirjPaaAlku(tulostusparamtp *tulprm, int *l);  // Hk/HkTulostus.cpp
void kirjSivuAla(tulostusparamtp *tulprm, int *l);
void kirjLoppu(tulostusparamtp *tulprm, int *l);
extern INT potsfl;
extern lisatxttp lisatxt[4];

// The program's own list print passes autotl FALSE (from_rank applies).
// In a console build (only the core tests) FALSE makes tulostasarja poll
// the keyboard, which has no console there; TRUE is used instead.
#ifdef _CONSOLE
#define LIST_AUTOTL TRUE
#else
#define LIST_AUTOTL FALSE
#endif

namespace {

// The print pipeline's club list has SEURALISTA (15) names and an empty
// row after them; OPTALISRJ switches the sex and age filters on
// (HkTulostus.cpp).
const size_t DOC_CLUB_ROWS = 16;
const int DOC_OPTALISRJ = 0x01000000;

// Columns that the public role does not see (V-TLS-6).
bool restrictedField(int id)
{
	return id == F_BADGE || id == F_LISNO || id == F_LISNO2;
}

unsigned long fnv(unsigned long h, const void *p, size_t n)
{
	const unsigned char *b = (const unsigned char *)p;
	for (size_t i = 0; i < n; i++) {
		h ^= b[i];
		h *= 16777619UL;
	}
	return h;
}

// Large: kept off the worker's stack. Used only under print_CriticalSection.
tulostusparamtp docPrm;

// The restricted columns switched off in a global field list and restored
// (as in Juk/VRestDoc.cpp); used under print_CriticalSection.
// openprfile shows an error dialog when the file cannot be opened. On the
// worker thread the dialog would wait for the operator while the print lock
// is held, so the file is checked first without one (review of PR #118,
// finding 3).
bool tempWritable(const wchar_t *path)
{
	FILE *f = _wfopen(path, L"wb");
	if (!f)
		return false;
	fclose(f);
	return true;
}

struct FieldMask {
	std::vector<std::pair<FldFrmtTp *, int> > saved;
	void hide(FldFrmtTp *flds, int n)
	{
		for (int i = 0; i < n; i++)
			if (restrictedField(flds[i].id) && flds[i].len > 0) {
				saved.push_back(std::make_pair(&flds[i], flds[i].len));
				flds[i].len = 0;
			}
	}
	void restore()
	{
		for (size_t i = 0; i < saved.size(); i++)
			saved[i].first->len = saved[i].second;
		saved.clear();
	}
	~FieldMask()
	{
		restore();
	}
};

// The program's GDI print state (globals of HkTulostus.cpp), kept as it
// was when a PDF build ends, also through an exception.
struct PrintStateKeep {
	int inGDIdoc0;
	int potsfl0;
	GDIfontTp currFnt0;
	PrintStateKeep() : inGDIdoc0(inGDIdoc), potsfl0(potsfl), currFnt0(CurrFnt) {}
	~PrintStateKeep()
	{
		inGDIdoc = inGDIdoc0;
		potsfl = potsfl0;
		CurrFnt = currFnt0;
	}
};

// Buffers of the club, district, sex and age filters; they must live as
// long as the pipeline runs.
struct FilterBuffers {
	std::vector<wchar_t> clubRows;
	std::vector<INT> districtFlags;
	std::wstring sex;
	std::vector<INT16> ages;
};

// Rank range and filters (V-TLS-10) as the print dialog sets them (list()
// in HkTulostus.cpp); the club and district lists go through the
// parameters, the program's own lists are not touched.
void setFilters(tulostusparamtp &prm, const HkDocParams &p, FilterBuffers &b)
{
	prm.piste = p.piste;
	prm.language = p.language;
	prm.rajaus = (p.fromRank || p.toRank) ? L'P' : p.rajaus;
	prm.enssija = p.fromRank ? p.fromRank : 1;
	prm.viimsija = p.toRank ? p.toRank : 99999;
	prm.tarkastamattomat = p.unchecked;
	prm.sj_raja = 0;              // no "best N of every class" with a club or district list
	b.clubRows.assign(DOC_CLUB_ROWS * (LSEURA + 1), 0);
	if (!p.clubs.empty()) {
		for (size_t i = 0; i < p.clubs.size() && i + 1 < DOC_CLUB_ROWS; i++)
			wcsncpy(&b.clubRows[i * (LSEURA + 1)], p.clubs[i].c_str(), LSEURA);
		prm.seuratulokset = true;
		prm.docseurat = (wchar_t (*)[LSEURA + 1])&b.clubRows[0];
	}
	b.districtFlags.assign(200, 0);
	if (!p.districts.empty()) {
		for (size_t i = 0; i < p.districts.size(); i++)
			if (p.districts[i] >= 1 && p.districts[i] <= 200)
				b.districtFlags[p.districts[i] - 1] = 1;
		prm.piiritulokset = true;
		prm.docpiirit = &b.districtFlags[0];
	}
	b.sex = p.sex;
	b.ages.assign(p.ageClasses.begin(), p.ageClasses.end());
	b.ages.push_back(0);
	if (!b.sex.empty() || p.ageClasses.size()) {
		prm.optiot |= DOC_OPTALISRJ;
		prm.sukuprajaus = b.sex.empty() ? NULL : (wchar_t *)b.sex.c_str();
		prm.ikasarjat = p.ageClasses.empty() ? NULL : &b.ages[0];
	}
	prm.kaikkiva = p.splitsAll;
	if (p.combined) {
		prm.yhttuljarj = true;
		prm.yhttulpaino = true;
	}
}

// The pointers to the buffers, cleared when the buffers end.
void clearFilters(tulostusparamtp &prm)
{
	prm.docseurat = 0;
	prm.docpiirit = 0;
	prm.sukuprajaus = 0;
	prm.ikasarjat = 0;
}

// Ends a build's use of docPrm: closes the output file and clears the API
// fields and the filter pointers. Runs at the end of the scope, also when
// an exception leaves the build, before print_CriticalSection is released
// (review of PR #118, finding 1).
struct DocPrmReset {
	tulostusparamtp &prm;
	explicit DocPrmReset(tulostusparamtp &p) : prm(p) {}
	~DocPrmReset()
	{
		if (prm.lstf) {
			closeprfile(prm.lstf);
			prm.lstf = NULL;
		}
		prm.docsink = 0;
		prm.dociofstatus = 0;
		prm.docnoids = false;
		clearFilters(prm);
	}
private:
	DocPrmReset(const DocPrmReset &);
	DocPrmReset &operator=(const DocPrmReset &);
};

// Reads the UTF-8 file the pipeline wrote, without a BOM, and deletes it.
bool readDocFile(const wchar_t *tempFile, std::string &out, std::string &error)
{
	FILE *f = _wfopen(tempFile, L"rb");
	if (!f) {
		error = "temporary file could not be read";
		return false;
	}
	char buf[8192];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
		out.append(buf, n);
	fclose(f);
	_wremove(tempFile);
	if (out.size() >= 3 && (unsigned char)out[0] == 0xEF && (unsigned char)out[1] == 0xBB &&
		(unsigned char)out[2] == 0xBF)
		out.erase(0, 3);
	return true;
}

// Column keys of the JSON list (V-TLS-53), documented in doc/api/openapi.yaml.
const rest::DocFieldName FIELDS[] = {
	{ F_SJ, "rank", "F_SJ" },
	{ F_KNO, "bib", "F_KNO" },
	{ F_NIMI, "name", "F_NIMI" },
	{ F_ETUNIMI, "first_name", "F_ETUNIMI" },
	{ F_SUKUNIMI, "last_name", "F_SUKUNIMI" },
	{ F_ARVO, "title", "F_ARVO" },
	{ F_LISNO, "national_id", "F_LISNO" },
	{ F_LISNO2, "iof_id", "F_LISNO2" },
	{ F_BADGE, "card", "F_BADGE" },
	{ F_SRA, "club", "F_SRA" },
	{ F_SRALYH, "club_short", "F_SRALYH" },
	{ F_MAA, "country", "F_MAA" },
	{ F_YHD, "organisation", "F_YHD" },
	{ F_JOUK, "team", "F_JOUK" },
	{ F_ALISRJ, "subclass", "F_ALISRJ" },
	{ F_TLS, "result", "F_TLS" },
	{ F_ERO, "behind", "F_ERO" },
	{ F_SAK, "penalty", "F_SAK" },
	{ F_TARK, "status", "F_TARK" },
	{ F_AIKA, "time", "F_AIKA" },
	{ F_PIST, "points", "F_PIST" },
	{ F_OSASJ, "stage_rank", "F_OSASJ" },
	{ F_OSATLS, "stage_result", "F_OSATLS" },
	{ 0, 0, 0 }
};

} // namespace

const rest::DocFieldName *hkDocFields(void)
{
	return FIELDS;
}

unsigned long hkHtmlFormatHash(void)
{
	unsigned long h = 2166136261UL;
	h = fnv(h, &filetulosmuot, sizeof(filetulosmuot));
	h = fnv(h, fileflds, (n_fileflds + 1) * sizeof(FldFrmtTp));
	h = fnv(h, &mobiltulosmuot, sizeof(mobiltulosmuot));
	h = fnv(h, mobilflds, (n_mobilflds + 1) * sizeof(FldFrmtTp));
	return h;
}

namespace {

unsigned long fontHash(unsigned long h, const GDIfontTp &f)
{
	// The settings only: the handle and the metrics change with the printer.
	int v[6] = { f.fontfamily, f.pitch, f.size, f.bold, f.italic, f.line };
	return fnv(h, v, sizeof(v));
}

// The page texts (kirjPaaAlku, kirjSivuAla, kirjLoppu; HkTulostus.cpp).
unsigned long pageTextHash(unsigned long h)
{
	for (int i = 0; i < 4; i++) {
		const lisatxttp &t = lisatxt[i];
		int v[3] = { t.ytila, t.ypos, t.n_txt };
		h = fnv(h, v, sizeof(v));
		if (t.txts && t.n_txt > 0)
			h = fnv(h, t.txts, t.n_txt * sizeof(txtTp));
	}
	return h;
}

} // namespace

unsigned long hkPrintFormatHash(void)
{
	unsigned long h = 2166136261UL;
	h = fnv(h, &tulosmuot, sizeof(tulosmuot));
	h = fnv(h, prtflds, (n_prtflds + 1) * sizeof(FldFrmtTp));
	h = fnv(h, &lsttulparam.tulmuot.amarg, sizeof(lsttulparam.tulmuot.amarg));
	h = fnv(h, &lsttulparam.tulmuot.ymarg, sizeof(lsttulparam.tulmuot.ymarg));
	h = fnv(h, &lsttulparam.tulmuot.marg, sizeof(lsttulparam.tulmuot.marg));
	bool texts[4] = { lsttulparam.paa_alkuteksti, lsttulparam.sivu_alkuteksti, lsttulparam.sivu_alateksti,
		lsttulparam.lopputeksti };
	h = fnv(h, texts, sizeof(texts));
	h = pageTextHash(h);
	h = fontHash(h, DefFnt);
	h = fontHash(h, TitleFnt);
	h = fontHash(h, HeaderFnt);
	h = fontHash(h, CourFnt);
	return h;
}

bool hkTulosHtml(const HkDocParams &p, const wchar_t *tempFile, std::string &html, HkDocTimes &t,
	HkDocLockFn onLock, void *ctx, std::string &error)
{
	html.clear();
	t.captureMs = 0;
	t.lockMs = 0;
	// The program's field list for the target, with the restricted columns
	// switched off in a copy (the global list is not touched).
	const FldFrmtTp *src = p.mobile ? mobilflds : fileflds;
	int nfld = p.mobile ? n_mobilflds : n_fileflds;
	std::vector<FldFrmtTp> flds(src, src + nfld + 1);
	if (p.restricted)
		for (int i = 0; i < nfld; i++)
			if (restrictedField(flds[i].id))
				flds[i].len = 0;      // a column is printed when len > 0

	// The locks are taken through guards, and the levels that an exception
	// passing through the pipeline leaves held are given back at the end
	// (review of PR #118, finding 1). The sink keeps its exceptions inside.
	rest::CsOwnedRestore tallRestore(&tall_CriticalSection);
	rest::CsOwnedRestore printRestore(&print_CriticalSection);
	tp::SafeDocSink sink(p.sink);
	{
		rest::CsGuard printLock(&print_CriticalSection);
		tulostusparamtp &prm = docPrm;
		prm.nollaa();
		DocPrmReset reset(prm);
		prm.kohde = p.mobile ? L'M' : L'H';
		prm.tulmuot = p.mobile ? mobiltulosmuot : filetulosmuot;
		prm.p_fld = &flds[0];
		prm.n_fld = nfld;
		prm.merkit = L'8';            // UTF-8 (V-TLS-21)
		prm.yksihtml = true;          // one page: class links are anchors (V-TLS-23)
		prm.vainluku = true;          // nothing is saved or sent (V-TLS-2)
		prm.docsink = p.sink ? &sink : 0;
		FilterBuffers buf;
		setFilters(prm, p, buf);
		prm.lstf = tempWritable(tempFile) ?
			openprfile((wchar_t *)tempFile, -1, 1, 0, (char *)&prm.merkit, 0) : 0;
		if (!prm.lstf) {
			error = "temporary file could not be written";
			return false;
		}
		DWORD t0 = GetTickCount();
		{
			rest::CsGuard tallLock(&tall_CriticalSection);
			DWORD tLock = GetTickCount();     // lockMs: held, the wait not included
			if (onLock)
				onLock(ctx, false);
			if (!p.fragment)
				htmlalku(kilpailu, kilpailu, 0, &prm);
			for (size_t i = 0; i < p.classes.size(); i++) {
				INT srj = (INT)p.classes[i];
				INT l = 0, sv = 0;
				tulostasarja(&srj, &prm, &l, &sv, LIST_AUTOTL);
			}
			if (!p.fragment)
				htmlloppu(&prm);
			if (onLock)
				onLock(ctx, true);
			t.lockMs = (long)(GetTickCount() - tLock);
		}
		t.captureMs = (long)(GetTickCount() - t0);
	}                                 // file closed, filters cleared, print lock left
	if (sink.failed()) {
		_wremove(tempFile);
		error = "the structured list could not be made";
		return false;
	}
	return readDocFile(tempFile, html, error);
}

bool hkTulosPdf(const HkDocParams &p, const wchar_t *printer, const wchar_t *tempFile, std::string &pdf,
	HkDocTimes &t, HkDocLockFn onLock, void *ctx, std::string &error, bool &unavailable, tp::GdiCapture *captured)
{
	pdf.clear();
	t.captureMs = 0;
	t.lockMs = 0;
	t.replayMs = 0;
	unavailable = false;
	tp::GdiCapture cap;

	// 1. Capture (V-TVM-8): the pipeline runs as the program's printer
	// list (list() with kohde P), drawing into the command list and
	// measuring text on the PDF printer's information context. Locks,
	// docPrm, the field lists and the print state are given back at the
	// end of the scope, also through an exception (review of PR #118,
	// finding 1); the capture keeps its exceptions inside (cap.failed()).
	rest::CsOwnedRestore tallRestore(&tall_CriticalSection);
	rest::CsOwnedRestore printRestore(&print_CriticalSection);
	{
		rest::CsGuard printLock(&print_CriticalSection);
		tulostusparamtp &prm = docPrm;
		prm.nollaa();
		DocPrmReset reset(prm);
		prm.lstf = openprfileGDIrec(printer, &cap, 1);
		if (!prm.lstf) {
			unavailable = true;
			error = "the PDF printer could not be opened";
			return false;
		}
		PRFILE *pf = prm.lstf;
		// The printer rows (prttulos) read the global field lists by field
		// id, not tulprm->p_fld: the restricted columns are switched off
		// there for the build under tall_CriticalSection below (V-TLS-6).
		// Print state shared with the program's own prints (globals of
		// HkTulostus.cpp): kept as they were.
		PrintStateKeep keep;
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
		prm.vainluku = true;          // nothing is saved or sent (V-TLS-2)
		FilterBuffers buf;
		setFilters(prm, p, buf);
		inGDIdoc = 0;
		DWORD t0 = GetTickCount();
		{
			rest::CsGuard tallLock(&tall_CriticalSection);
			DWORD tLock = GetTickCount();     // lockMs: held, the wait not included
			// The restricted columns are switched off in the program's global field
			// lists only under tall_CriticalSection, which the automatic file output
			// holds while it reads them (review of PR #118, finding 1). Restored
			// before the lock is left.
			FieldMask mask;
			if (p.restricted) {
				mask.hide(prtflds, n_prtflds);
				mask.hide(prtfldsm, n_prtfldsm);
				mask.hide(prtflds1, n_prtflds1);
			}
			if (onLock)
				onLock(ctx, false);
			INT l = 0, sv = 0;
			initpage(&prm, NULL);
			if (prm.paa_alkuteksti) {
				kirjPaaAlku(&prm, &l);
				potsfl = TRUE;
			}
			else if (paaots[0] && wcscmpU(paaots, sarjaots)) {
				if (prm.tulmuot.esirivit) {
					newline(&prm, prm.tulmuot.esirivit);
					l = prm.tulmuot.esirivit;
				}
				paaots_on(&prm);
				putfld(&prm, otsTeksti(NULL, paaots, 80, k_pv), 0, 80, 0, 0);
				endline(&prm, -1);
				paaots_pois(&prm);
				if (tulostus_lisateksti_tul[0]) {
					aliots_on(&prm);
					putfld(&prm, tulostus_lisateksti_tul, 0, (int)wcslen(tulostus_lisateksti_tul), 0, 0);
					endline(&prm, -1);
					aliots_pois(&prm);
				}
				potsfl = TRUE;
				l += 2;
			}
			bool pageClosed = false;
			for (size_t i = 0; i < p.classes.size(); i++) {
				INT srj = (INT)p.classes[i];
				if (pageClosed)
					initpage(&prm, NULL);
				pageClosed = false;
				if (nilm[srj])
					tulostasarja(&srj, &prm, &l, &sv, LIST_AUTOTL);
				// page_break=class (V-TLS-12): as the dialog's "every class on
				// its own page".
				if (p.pageBreak && l != 0 && i + 1 < p.classes.size()) {
					if (prm.sivu_alateksti)
						kirjSivuAla(&prm, &l);
					endpage(&prm);
					pageClosed = true;
					l = 0;
				}
			}
			if (l != 0) {
				if (prm.sivu_alateksti)
					kirjSivuAla(&prm, &l);
				if (prm.lopputeksti)
					kirjLoppu(&prm, &l);
				endpage(&prm);
			}
			else if (prm.lopputeksti) {
				kirjLoppu(&prm, &l);
				endpage(&prm);
			}
			enddocGDI(pf);
			if (onLock)
				onLock(ctx, true);
			t.lockMs = (long)(GetTickCount() - tLock);
		}
		t.captureMs = (long)(GetTickCount() - t0);
	}                                 // printer closed, state restored, print lock left
	if (captured)
		*captured = cap;
	if (cap.failed()) {
		error = "the print could not be recorded";
		return false;
	}

	// 2. Replay outside the locks (V-TVM-8): the commands on the PDF
	// printer into tempFile (V-TLS-30, V-TLS-31).
	DWORD t1 = GetTickCount();
	if (cap.aborted() || cap.pages() == 0) {
		error = "the print made no pages";
		return false;
	}
	if (!tp::replayGdi(cap, printer, tempFile, error)) {
		_wremove(tempFile);
		unavailable = true;
		return false;
	}
	t.replayMs = (long)(GetTickCount() - t1);
	if (!readDocFile(tempFile, pdf, error))
		return false;
	if (pdf.size() < 5 || pdf.compare(0, 5, "%PDF-") != 0) {
		error = "the PDF printer did not write a PDF file";
		unavailable = true;
		return false;
	}
	return true;
}

bool hkTulosIof(const HkIofParams &p, const wchar_t *tempFile, std::string &xml, HkDocTimes &t,
	HkDocLockFn onLock, void *ctx, std::string &error)
{
	xml.clear();
	t.captureMs = 0;
	t.lockMs = 0;
	// Guards and the end of the scope as in hkTulosHtml (review of PR #118,
	// finding 1).
	rest::CsOwnedRestore tallRestore(&tall_CriticalSection);
	rest::CsOwnedRestore printRestore(&print_CriticalSection);
	{
		rest::CsGuard printLock(&print_CriticalSection);
		tulostusparamtp &prm = docPrm;
		prm.nollaa();
		DocPrmReset reset(prm);
		// As list() sets the file print of IOF XML (kohde I, tiedlaji X):
		// results of the finished (the dialog's default), order by result.
		prm.kohde = L'X';
		prm.xmlstd = L'I';
		prm.tulmuot = filetulosmuot;
		prm.p_fld = fileflds;
		prm.n_fld = n_fileflds;
		prm.rajaus = L'L';
		prm.enssija = 1;
		prm.viimsija = 99999;
		wcscpy(prm.muottied, lsttulparam.muottied);
		prm.merkit = L'8';            // UTF-8, as the XML declaration says
		prm.vainluku = true;          // nothing is saved or sent (V-TLS-2)
		prm.dociofstatus = p.status;
		prm.docnoids = p.restricted;
		prm.lstf = tempWritable(tempFile) ?
			openprfile((wchar_t *)tempFile, -1, 1, 0, (char *)&prm.merkit, 0) : 0;
		if (!prm.lstf) {
			error = "temporary file could not be written";
			return false;
		}
		DWORD t0 = GetTickCount();
		{
			rest::CsGuard tallLock(&tall_CriticalSection);
			DWORD tLock = GetTickCount();     // lockMs: held, the wait not included
			if (onLock)
				onLock(ctx, false);
			xmlots(&prm);
			for (size_t i = 0; i < p.classes.size(); i++) {
				INT srj = (INT)p.classes[i];
				INT l = 0, sv = 0;
				bool splits = p.splits;
				for (size_t k = 0; k < p.noSplits.size(); k++)
					if (p.noSplits[k] == srj)
						splits = false;
				// SplitTime comes from the card reads (tulostettava 'E').
				prm.tulostettava = splits ? L'E' : L'T';
				prm.xmlva = splits ? L'E' : L'M';
				tulostasarja(&srj, &prm, &l, &sv, LIST_AUTOTL);
			}
			xmlloppu(&prm);
			if (onLock)
				onLock(ctx, true);
			t.lockMs = (long)(GetTickCount() - tLock);
		}
		t.captureMs = (long)(GetTickCount() - t0);
	}                                 // file closed, print lock left
	return readDocFile(tempFile, xml, error);
}
