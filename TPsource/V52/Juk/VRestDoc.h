// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// REST API, phase 4 batch 3: HTML result lists of ViestiWin from the
// program's own print pipeline (V-TLS-1, V-TLS-2, V-TLS-11, V-TLS-20).
// Used by the document builder in Juk/VRest.cpp; separate so that the core
// tests (TpCoreJuk) can run it. Include after VDeclare.h.

#ifndef VRESTDOC_H
#define VRESTDOC_H

#include <string>
#include <vector>

#pragma pack(push, 8)

namespace tp { class DocSink; class GdiCapture; }
namespace rest { struct DocFieldName; }

struct VDocParams {
	std::vector<int> classes;   // srj, in this order
	int leg;                    // -1 = team results, else 0-based leg (osuus)
	int piste;                  // 0 = finish of the leg, i = split i
	int fromRank;
	int toRank;
	bool fragment;
	bool restricted;            // card and licence columns left out (V-TLS-6)
	int language;
	tp::DocSink *sink;          // also gets the structured list (JSON, V-TLS-51), or 0
	// Filters (V-TLS-10, V-TLS-11; batch 3c), as in the program's print dialog
	wchar_t rajaus;             // 'L' finished (default), 'H', 'K', 'Y', 'E', 'A'; 'P' set from the ranks
	bool unchecked;             // tarkastamattomat (with rajaus 'T')
	std::vector<std::wstring> clubs;  // seuratulokset; compared in upper case
	std::vector<int> districts;       // piiritulokset: 1-based district numbers
	bool startTimes;            // lahtoajat
	bool legsAll;               // team results with every leg (viimos 'K')
	bool pageBreak;             // PDF: every class on a new page (V-TLS-12, batch 5)
	VDocParams() : leg(-1), piste(0), fromRank(0), toRank(0), fragment(false), restricted(true), language(0),
		sink(0), rajaus(L'L'), unchecked(false), startTimes(false), legsAll(false), pageBreak(false) {}
};

struct VDocTimes {
	long captureMs;             // the capture, the wait for tall_CriticalSection included
	long lockMs;                // tall_CriticalSection held (from getting it to leaving it)
	long replayMs;              // PDF: the replay on the printer, no locks
	VDocTimes() : captureMs(0), lockMs(0), replayMs(0) {}
};

typedef void (*VDocLockFn)(void *ctx, bool after);

// As hkTulosHtml (Hk/HkRestDoc.h) for the relay: team results with the
// final leg (viimos 'V') or the results of one leg.
bool vTulosHtml(const VDocParams &p, const wchar_t *tempFile, std::string &html, VDocTimes &t,
	VDocLockFn onLock, void *ctx, std::string &error);

// IOF XML 3.0 result list of the whole competition, TeamResult (V-TLS-40 -
// V-TLS-42, batch 4), with the program's own export (xmlIOF30*, kohde X,
// optiot 0x00400000).
struct VIofParams {
	std::vector<int> classes;   // srj in the program's order
	std::vector<int> noSplits;  // classes without SplitTime (hidden split points, V-TLS-6)
	bool splits;                // SplitTime from the card reads (tulostettava 'E', V-TLS-42)
	bool restricted;            // no Person Id (V-TLS-6)
	const wchar_t *status;      // ResultList status (V-TLS-41)
	VIofParams() : splits(true), restricted(true), status(L"Snapshot") {}
};

bool vTulosIof(const VIofParams &p, const wchar_t *tempFile, std::string &xml, VDocTimes &t,
	VDocLockFn onLock, void *ctx, std::string &error);

// As hkTulosPdf (Hk/HkRestDoc.h) for the relay: the program's printer
// list (kohde P, tulosmuot, prtflds) captured under the locks and replayed
// on the PDF printer without them (V-TLS-30, V-TVM-8).
bool vTulosPdf(const VDocParams &p, const wchar_t *printer, const wchar_t *tempFile, std::string &pdf,
	VDocTimes &t, VDocLockFn onLock, void *ctx, std::string &error, bool &unavailable,
	tp::GdiCapture *captured = 0);

// Hash of the printer format (tulosmuot, prtflds, prtfldsk, the fonts;
// V-TVM-3).
unsigned long vPrintFormatHash(void);

// Field table of the JSON list: F_* to the column keys (V-TLS-53).
const rest::DocFieldName *vDocFields(void);

// Hash of the HTML format settings (filetulosmuot, fileflds, filefldsk).
unsigned long vHtmlFormatHash(void);

#pragma pack(pop)

#endif
