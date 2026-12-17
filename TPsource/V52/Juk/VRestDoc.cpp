// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// HTML result lists for the REST API (phase 4 batch 3); see VRestDoc.h.

#include <stdio.h>
#include <string>
#include <vector>
#include "VRestDoc.h"
#include "RestDocJson.h"   // before VDeclare.h (VDef.h redefines __fastcall)
#include "VDeclare.h"
#include "VMuotoilu.h"
#include "PdfOutput.h"         // after VDeclare.h: needs tputil.h
#include "RestLock.h"

void htmlalku(wchar_t *wtitle, wchar_t *wheader, int frame, tulostusparamtp *tulprm);   // Juk/VTulostus.cpp
void htmlloppu(tulostusparamtp *tulprm);
int xmlots(tulostusparamtp *tulprm);                // Juk/XMLtulos.cpp
int xmlloppu(tulostusparamtp *tulprm);
void kirjSivuAla(tulostusparamtp *tulprm, int *l);  // Juk/VTulostus.cpp
void kirjLoppu(tulostusparamtp *tulprm, int *l);
void paaots_on(tulostusparamtp *tulprm);
void paaots_pois(tulostusparamtp *tulprm);
extern INT potsfl;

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
// row after them (VTulostus.cpp).
const size_t DOC_CLUB_ROWS = 16;

bool restrictedField(int id)
{
	return id == F_BADGE || id == F_LISNO;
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

// The relay HTML functions read the global field lists. The restricted
// columns are switched off there for the build and restored afterwards,
// under print_CriticalSection (V-TLS-6).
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

// The program's GDI print state (globals of VTulostus.cpp), kept as it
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

tulostusparamtp docPrm;   // large; used only under print_CriticalSection

// The IOF XML choice of the print dialog in tulostusparamtp::optiot
// (Juk/XMLtulos.cpp).
const UINT32 IOF_OPTION = 0x00400000;

// Buffers of the club and district filters, alive while the pipeline runs.
struct FilterBuffers {
	std::vector<wchar_t> clubRows;
	std::vector<INT> districtFlags;
};

// Rank range and filters (V-TLS-10) as the print dialog sets them (list()
// in VTulostus.cpp); club and district lists through the parameters.
void setFilters(tulostusparamtp &prm, const VDocParams &p, FilterBuffers &b)
{
	prm.piste = p.piste;
	prm.language = p.language;
	prm.rajaus = (p.fromRank || p.toRank) ? L'P' : p.rajaus;
	prm.tarkastamattomat = p.unchecked;
	prm.sj_raja = 0;              // no "best N of every class" with a club or district list
	prm.lahtoajat = p.startTimes;
	b.clubRows.assign(DOC_CLUB_ROWS * (LSEURA + 1), 0);
	if (!p.clubs.empty()) {
		for (size_t i = 0; i < p.clubs.size() && i + 1 < DOC_CLUB_ROWS; i++) {
			wchar_t *row = &b.clubRows[i * (LSEURA + 1)];
			wcsncpy(row, p.clubs[i].c_str(), LSEURA);
			upcasewstr(row);       // the pipeline compares upper case names
		}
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
	prm.enssija = p.fromRank ? p.fromRank : 1;
	prm.viimsija = p.toRank ? p.toRank : 9999;
}

void clearFilters(tulostusparamtp &prm)
{
	prm.docseurat = 0;
	prm.docpiirit = 0;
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

// Team results (osuus 0, the final leg or every leg, V-TLS-11) or the
// results of one leg.
void setLeg(tulostusparamtp &prm, const VDocParams &p)
{
	if (p.leg < 0) {
		prm.osuus = 0;            // team results (list default)
		prm.viimos = p.legsAll ? L'K' : L'V';   // legs=all (V-TLS-11)
	}
	else {
		prm.osuus = p.leg;
		prm.viimos = 0;
	}
}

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
	{ F_BADGE, "card", "F_BADGE" },
	{ F_SRA, "club", "F_SRA" },
	{ F_MAA, "country", "F_MAA" },
	{ F_JOUK, "team", "F_JOUK" },
	{ F_TLS, "result", "F_TLS" },
	{ F_ERO, "behind", "F_ERO" },
	{ F_SAK, "penalty", "F_SAK" },
	{ F_TARK, "status", "F_TARK" },
	{ F_PIST, "points", "F_PIST" },
	{ F_OSASJ, "stage_rank", "F_OSASJ" },
	{ F_OSATLS, "stage_result", "F_OSATLS" },
	{ F_EDSJ, "previous_rank", "F_EDSJ" },
	{ F_JOUKNM, "team_name", "F_JOUKNM" },
	{ F_JOUKID, "team_id", "F_JOUKID" },
	{ F_RATA, "course", "F_RATA" },
	{ F_OSSRA, "runner_club", "F_OSSRA" },
	{ F_SEURSJ, "club_rank", "F_SEURSJ" },
	{ F_VSJ, "leg_rank", "F_VSJ" },
	{ F_OSOTS, "leg_title", "F_OSOTS" },
	{ 0, 0, 0 }
};

} // namespace

const rest::DocFieldName *vDocFields(void)
{
	return FIELDS;
}

unsigned long vHtmlFormatHash(void)
{
	unsigned long h = 2166136261UL;
	h = fnv(h, &filetulosmuot, sizeof(filetulosmuot));
	h = fnv(h, fileflds, (n_fileflds + 1) * sizeof(FldFrmtTp));
	h = fnv(h, filefldsk, (n_filefldsk + 1) * sizeof(FldFrmtTp));
	return h;
}

bool vTulosHtml(const VDocParams &p, const wchar_t *tempFile, std::string &html, VDocTimes &t,
	VDocLockFn onLock, void *ctx, std::string &error)
{
	html.clear();
	t.captureMs = 0;
	t.lockMs = 0;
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
		prm.kohde = L'H';
		prm.tulmuot = filetulosmuot;
		prm.merkit = L'8';            // UTF-8 (V-TLS-21)
		prm.yksihtml = true;
		prm.vainluku = true;          // nothing is changed or sent (V-TLS-2)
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
			// The restricted columns are switched off in the program's global field
			// lists only under tall_CriticalSection, which the automatic file output
			// holds while it reads them (review of PR #118, finding 1). Restored
			// before the lock is left.
			FieldMask mask;
			if (p.restricted) {
				mask.hide(fileflds, n_fileflds);
				mask.hide(filefldsk, n_filefldsk);
			}
			if (onLock)
				onLock(ctx, false);
			if (!p.fragment)
				htmlalku(kilpailu, kilpailu, 0, &prm);
			for (size_t i = 0; i < p.classes.size(); i++) {
				INT srj = (INT)p.classes[i];
				INT l = 0, sv = 0;
				setLeg(prm, p);
				tulostasarja(&srj, &prm, &l, &sv, LIST_AUTOTL);
			}
			if (!p.fragment)
				htmlloppu(&prm);
			if (onLock)
				onLock(ctx, true);
			t.lockMs = (long)(GetTickCount() - tLock);
		}
		t.captureMs = (long)(GetTickCount() - t0);
	}                                 // file closed, lists restored, print lock left
	if (sink.failed()) {
		_wremove(tempFile);
		error = "the structured list could not be made";
		return false;
	}
	return readDocFile(tempFile, html, error);
}

bool vTulosPdf(const VDocParams &p, const wchar_t *printer, const wchar_t *tempFile, std::string &pdf,
	VDocTimes &t, VDocLockFn onLock, void *ctx, std::string &error, bool &unavailable, tp::GdiCapture *captured)
{
	pdf.clear();
	t.captureMs = 0;
	t.lockMs = 0;
	t.replayMs = 0;
	unavailable = false;
	tp::GdiCapture cap;

	// 1. Capture (V-TVM-8): as the program's printer list (list() with
	// kohde P), drawing into the command list and measuring text on the PDF
	// printer's information context. Locks, docPrm, the field lists and the
	// print state are given back at the end of the scope, also through an
	// exception (review of PR #118, finding 1); the capture keeps its
	// exceptions inside (cap.failed()).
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
		// The printer rows read the global field lists: the restricted
		// columns are switched off there under tall below (V-TLS-6).
		PrintStateKeep keep;
		prm.printer = GDIPRINTER;
		prm.tulmuot = tulosmuot;
		initgdiprinter(&prm);
		prm.kohde = L'P';
		prm.p_fld = prtflds;
		prm.vainluku = true;          // nothing is changed or sent (V-TLS-2)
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
				mask.hide(prtfldsk, n_prtfldsk);
			}
			if (onLock)
				onLock(ctx, false);
			INT l = 0, sv = 0;
			initpage(&prm, NULL);
			if (paaots[0] && wcscmpU(paaots, sarjaots)) {
				if (prm.tulmuot.esirivit) {
					newline(&prm, prm.tulmuot.esirivit);
					l = prm.tulmuot.esirivit;
				}
				paaots_on(&prm);
				putfld(&prm, paaots, 0, 80, 0, 0);
				endline(&prm, -1);
				paaots_pois(&prm);
				potsfl = TRUE;
				l += 2;
			}
			bool pageClosed = false;
			for (size_t i = 0; i < p.classes.size(); i++) {
				INT srj = (INT)p.classes[i];
				if (pageClosed)
					initpage(&prm, NULL);
				pageClosed = false;
				if (nilm[srj]) {
					setLeg(prm, p);
					tulostasarja(&srj, &prm, &l, &sv, LIST_AUTOTL);
				}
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

	// 2. Replay outside the locks (V-TVM-8, V-TLS-30, V-TLS-31).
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

unsigned long vPrintFormatHash(void)
{
	unsigned long h = 2166136261UL;
	h = fnv(h, &tulosmuot, sizeof(tulosmuot));
	h = fnv(h, prtflds, (n_prtflds + 1) * sizeof(FldFrmtTp));
	h = fnv(h, prtfldsk, (n_prtfldsk + 1) * sizeof(FldFrmtTp));
	const GDIfontTp *fonts[4] = { &DefFnt, &TitleFnt, &HeaderFnt, &CourFnt };
	for (int i = 0; i < 4; i++) {
		// The settings only: the handle and the metrics change with the printer.
		int v[6] = { fonts[i]->fontfamily, fonts[i]->pitch, fonts[i]->size, fonts[i]->bold, fonts[i]->italic,
			fonts[i]->line };
		h = fnv(h, v, sizeof(v));
	}
	return h;
}

bool vTulosIof(const VIofParams &p, const wchar_t *tempFile, std::string &xml, VDocTimes &t,
	VDocLockFn onLock, void *ctx, std::string &error)
{
	xml.clear();
	t.captureMs = 0;
	t.lockMs = 0;
	// Guards and the end of the scope as in vTulosHtml (review of PR #118,
	// finding 1).
	rest::CsOwnedRestore tallRestore(&tall_CriticalSection);
	rest::CsOwnedRestore printRestore(&print_CriticalSection);
	{
		rest::CsGuard printLock(&print_CriticalSection);
		tulostusparamtp &prm = docPrm;
		prm.nollaa();
		DocPrmReset reset(prm);
		// As list() sets the file print of IOF XML (kohde I, tiedlaji X, the
		// IOF option): team results of the finished, all legs in TeamResult.
		prm.kohde = L'X';
		prm.optiot = IOF_OPTION;
		prm.tulmuot = filetulosmuot;
		prm.rajaus = L'L';
		prm.osuus = 0;
		prm.merkit = L'8';            // UTF-8, as the XML declaration says
		prm.vainluku = true;          // nothing is changed or sent (V-TLS-2)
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
				// SplitTime comes from the card reads (tulostettava 'E'); list()
				// then lists the teams with every leg (viimos 'K').
				prm.tulostettava = splits ? L'E' : L'T';
				prm.viimos = splits ? L'K' : L'V';
				prm.hksijafl = splits;
				prm.emitva = splits;
				prm.poistanollat = splits;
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
