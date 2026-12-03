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

void htmlalku(wchar_t *wtitle, wchar_t *wheader, int frame, tulostusparamtp *tulprm);   // Hk/HkTulostus.cpp
void htmlloppu(tulostusparamtp *tulprm);
int xmlots(tulostusparamtp *tulprm);                // Hk/HkXmlTulokset.cpp
int xmlloppu(tulostusparamtp *tulprm);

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

bool hkTulosHtml(const HkDocParams &p, const wchar_t *tempFile, std::string &html, HkDocTimes &t,
	HkDocLockFn onLock, void *ctx, std::string &error)
{
	html.clear();
	t.captureMs = 0;
	// The program's field list for the target, with the restricted columns
	// switched off in a copy (the global list is not touched).
	const FldFrmtTp *src = p.mobile ? mobilflds : fileflds;
	int nfld = p.mobile ? n_mobilflds : n_fileflds;
	std::vector<FldFrmtTp> flds(src, src + nfld + 1);
	if (p.restricted)
		for (int i = 0; i < nfld; i++)
			if (restrictedField(flds[i].id))
				flds[i].len = 0;      // a column is printed when len > 0

	EnterCriticalSection(&print_CriticalSection);
	tulostusparamtp &prm = docPrm;
	prm.nollaa();
	prm.kohde = p.mobile ? L'M' : L'H';
	prm.tulmuot = p.mobile ? mobiltulosmuot : filetulosmuot;
	prm.p_fld = &flds[0];
	prm.n_fld = nfld;
	prm.merkit = L'8';            // UTF-8 (V-TLS-21)
	prm.yksihtml = true;          // one page: class links are anchors (V-TLS-23)
	prm.vainluku = true;          // nothing is saved or sent (V-TLS-2)
	prm.docsink = p.sink;
	prm.piste = p.piste;
	prm.language = p.language;
	prm.rajaus = (p.fromRank || p.toRank) ? L'P' : p.rajaus;
	prm.enssija = p.fromRank ? p.fromRank : 1;
	prm.viimsija = p.toRank ? p.toRank : 99999;
	// Filters (V-TLS-10) as the print dialog sets them (list() in
	// HkTulostus.cpp); the club and district lists go through the
	// parameters, the program's own lists are not touched.
	prm.tarkastamattomat = p.unchecked;
	prm.sj_raja = 0;              // no "best N of every class" with a club or district list
	std::vector<wchar_t> clubRows((DOC_CLUB_ROWS) * (LSEURA + 1), 0);
	if (!p.clubs.empty()) {
		for (size_t i = 0; i < p.clubs.size() && i + 1 < DOC_CLUB_ROWS; i++)
			wcsncpy(&clubRows[i * (LSEURA + 1)], p.clubs[i].c_str(), LSEURA);
		prm.seuratulokset = true;
		prm.docseurat = (wchar_t (*)[LSEURA + 1])&clubRows[0];
	}
	std::vector<INT> districtFlags(200, 0);
	if (!p.districts.empty()) {
		for (size_t i = 0; i < p.districts.size(); i++)
			if (p.districts[i] >= 1 && p.districts[i] <= 200)
				districtFlags[p.districts[i] - 1] = 1;
		prm.piiritulokset = true;
		prm.docpiirit = &districtFlags[0];
	}
	std::wstring sex = p.sex;
	std::vector<INT16> ages(p.ageClasses.begin(), p.ageClasses.end());
	ages.push_back(0);
	if (!sex.empty() || p.ageClasses.size()) {
		prm.optiot |= DOC_OPTALISRJ;
		prm.sukuprajaus = sex.empty() ? NULL : (wchar_t *)sex.c_str();
		prm.ikasarjat = p.ageClasses.empty() ? NULL : &ages[0];
	}
	prm.kaikkiva = p.splitsAll;
	if (p.combined) {
		prm.yhttuljarj = true;
		prm.yhttulpaino = true;
	}
	prm.lstf = openprfile((wchar_t *)tempFile, -1, 1, 0, (char *)&prm.merkit, 0);
	if (!prm.lstf) {
		LeaveCriticalSection(&print_CriticalSection);
		error = "temporary file could not be written";
		return false;
	}
	DWORD t0 = GetTickCount();
	EnterCriticalSection(&tall_CriticalSection);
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
	LeaveCriticalSection(&tall_CriticalSection);
	t.captureMs = (long)(GetTickCount() - t0);
	closeprfile(prm.lstf);
	prm.lstf = NULL;
	prm.docsink = 0;
	prm.docseurat = 0;            // the buffers end here
	prm.docpiirit = 0;
	prm.sukuprajaus = 0;
	prm.ikasarjat = 0;
	LeaveCriticalSection(&print_CriticalSection);
	return readDocFile(tempFile, html, error);
}

bool hkTulosIof(const HkIofParams &p, const wchar_t *tempFile, std::string &xml, HkDocTimes &t,
	HkDocLockFn onLock, void *ctx, std::string &error)
{
	xml.clear();
	t.captureMs = 0;
	EnterCriticalSection(&print_CriticalSection);
	tulostusparamtp &prm = docPrm;
	prm.nollaa();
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
	prm.lstf = openprfile((wchar_t *)tempFile, -1, 1, 0, (char *)&prm.merkit, 0);
	if (!prm.lstf) {
		LeaveCriticalSection(&print_CriticalSection);
		error = "temporary file could not be written";
		return false;
	}
	DWORD t0 = GetTickCount();
	EnterCriticalSection(&tall_CriticalSection);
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
	LeaveCriticalSection(&tall_CriticalSection);
	t.captureMs = (long)(GetTickCount() - t0);
	closeprfile(prm.lstf);
	prm.lstf = NULL;
	prm.dociofstatus = 0;
	prm.docnoids = false;
	LeaveCriticalSection(&print_CriticalSection);
	return readDocFile(tempFile, xml, error);
}
