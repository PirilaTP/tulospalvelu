// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// REST API, phase 4 batch 3: HTML result lists of HkKisaWin from the
// program's own print pipeline (V-TLS-1, V-TLS-2, V-TLS-20). Used by the
// document builder in Hk/HkRest.cpp; separate so that the core tests
// (TpCoreHk) can run it without the REST server. Include after
// HkDeclare.h.

#ifndef HKRESTDOC_H
#define HKRESTDOC_H

#include <string>
#include <vector>

namespace tp { class DocSink; }
namespace rest { struct DocFieldName; }

#pragma pack(push, 8)

struct HkDocParams {
	std::vector<int> classes;   // srj, in this order (combinations allowed)
	int piste;                  // 0 = finish, i = split i (tulostusparamtp::piste)
	int fromRank;               // 0 = from the first
	int toRank;                 // 0 = to the last
	bool mobile;                // kohde M with the mobile format
	bool fragment;              // no htmlalku / htmlloppu
	bool restricted;            // card and licence columns left out (V-TLS-6)
	int language;               // tulostusparamtp::language
	tp::DocSink *sink;          // also gets the structured list (JSON, V-TLS-51), or 0
	// Filters (V-TLS-10, batch 3c), as in the program's print dialog
	wchar_t rajaus;             // 'L' finished (default), 'T', 'K', 'H', 'E', 'A'; 'P' set from the ranks
	bool unchecked;             // tarkastamattomat (with rajaus 'T')
	std::vector<std::wstring> clubs;  // seuratulokset with these clubs
	std::vector<int> districts;       // piiritulokset: 1-based district numbers
	std::wstring sex;           // sukuprajaus letters
	std::vector<int> ageClasses;      // ikasarjat codes
	bool splitsAll;             // kaikkiva
	bool combined;              // yhttuljarj (stage results with the totals)
	HkDocParams() : piste(0), fromRank(0), toRank(0), mobile(false), fragment(false), restricted(true),
		language(0), sink(0), rajaus(L'L'), unchecked(false), splitsAll(false), combined(false) {}
};

struct HkDocTimes {
	long captureMs;             // locks held
};

// Called with both locks held, before (after = false) and after the
// pipeline (after = true): the caller reads the versions there (V-TVM-13).
typedef void (*HkDocLockFn)(void *ctx, bool after);

// Writes the HTML of p into tempFile with the print pipeline in read-only
// mode, holding print_CriticalSection and then tall_CriticalSection
// (H-091 fixed), and returns the UTF-8 file content in html. The file is
// deleted. False with a message if the file could not be written or read.
bool hkTulosHtml(const HkDocParams &p, const wchar_t *tempFile, std::string &html, HkDocTimes &t,
	HkDocLockFn onLock, void *ctx, std::string &error);

// IOF XML 3.0 result list of the whole competition (V-TLS-40 - V-TLS-42,
// batch 4), with the program's own export (xmlIOF30*, kohde X, xmlstd I).
struct HkIofParams {
	std::vector<int> classes;   // srj in the program's order
	std::vector<int> noSplits;  // classes without SplitTime (hidden split points, V-TLS-6)
	bool splits;                // SplitTime from the card reads (tulostettava 'E', V-TLS-42)
	bool restricted;            // no Person Id (V-TLS-6)
	const wchar_t *status;      // ResultList status (V-TLS-41)
	HkIofParams() : splits(true), restricted(true), status(L"Snapshot") {}
};

// Writes the IOF XML of p into tempFile as hkTulosHtml does (read-only
// mode, print_CriticalSection then tall_CriticalSection) and returns the
// UTF-8 content in xml.
bool hkTulosIof(const HkIofParams &p, const wchar_t *tempFile, std::string &xml, HkDocTimes &t,
	HkDocLockFn onLock, void *ctx, std::string &error);

// Field table of the JSON list: F_* to the column keys (V-TLS-53).
const rest::DocFieldName *hkDocFields(void);

// Hash of the HTML format settings (filetulosmuot, fileflds, mobile
// variants): changes when the formatting changes (V-TVM-3).
unsigned long hkHtmlFormatHash(void);

#pragma pack(pop)

#endif
