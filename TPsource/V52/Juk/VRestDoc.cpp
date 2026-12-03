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

void htmlalku(wchar_t *wtitle, wchar_t *wheader, int frame, tulostusparamtp *tulprm);   // Juk/VTulostus.cpp
void htmlloppu(tulostusparamtp *tulprm);
int xmlots(tulostusparamtp *tulprm);                // Juk/XMLtulos.cpp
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
};

tulostusparamtp docPrm;   // large; used only under print_CriticalSection

// The IOF XML choice of the print dialog in tulostusparamtp::optiot
// (Juk/XMLtulos.cpp).
const UINT32 IOF_OPTION = 0x00400000;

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
	EnterCriticalSection(&print_CriticalSection);
	FieldMask mask;
	if (p.restricted) {
		mask.hide(fileflds, n_fileflds);
		mask.hide(filefldsk, n_filefldsk);
	}
	tulostusparamtp &prm = docPrm;
	prm.nollaa();
	prm.kohde = L'H';
	prm.tulmuot = filetulosmuot;
	prm.merkit = L'8';            // UTF-8 (V-TLS-21)
	prm.yksihtml = true;
	prm.vainluku = true;          // nothing is changed or sent (V-TLS-2)
	prm.docsink = p.sink;
	prm.piste = p.piste;
	prm.language = p.language;
	prm.rajaus = (p.fromRank || p.toRank) ? L'P' : p.rajaus;
	// Filters (V-TLS-10) as the print dialog sets them (list() in
	// VTulostus.cpp); club and district lists through the parameters.
	prm.tarkastamattomat = p.unchecked;
	prm.sj_raja = 0;              // no "best N of every class" with a club or district list
	prm.lahtoajat = p.startTimes;
	std::vector<wchar_t> clubRows(DOC_CLUB_ROWS * (LSEURA + 1), 0);
	if (!p.clubs.empty()) {
		for (size_t i = 0; i < p.clubs.size() && i + 1 < DOC_CLUB_ROWS; i++) {
			wchar_t *row = &clubRows[i * (LSEURA + 1)];
			wcsncpy(row, p.clubs[i].c_str(), LSEURA);
			upcasewstr(row);       // the pipeline compares upper case names
		}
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
	prm.enssija = p.fromRank ? p.fromRank : 1;
	prm.viimsija = p.toRank ? p.toRank : 9999;
	prm.lstf = openprfile((wchar_t *)tempFile, -1, 1, 0, (char *)&prm.merkit, 0);
	if (!prm.lstf) {
		mask.restore();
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
		if (p.leg < 0) {
			prm.osuus = 0;            // team results (list default)
			prm.viimos = p.legsAll ? L'K' : L'V';   // legs=all (V-TLS-11)
		}
		else {
			prm.osuus = p.leg;
			prm.viimos = 0;
		}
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
	mask.restore();
	LeaveCriticalSection(&print_CriticalSection);
	return readDocFile(tempFile, html, error);
}

bool vTulosIof(const VIofParams &p, const wchar_t *tempFile, std::string &xml, VDocTimes &t,
	VDocLockFn onLock, void *ctx, std::string &error)
{
	xml.clear();
	t.captureMs = 0;
	EnterCriticalSection(&print_CriticalSection);
	tulostusparamtp &prm = docPrm;
	prm.nollaa();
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
	LeaveCriticalSection(&tall_CriticalSection);
	t.captureMs = (long)(GetTickCount() - t0);
	closeprfile(prm.lstf);
	prm.lstf = NULL;
	prm.dociofstatus = 0;
	prm.docnoids = false;
	LeaveCriticalSection(&print_CriticalSection);
	return readDocFile(tempFile, xml, error);
}
