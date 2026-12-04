// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// REST API, phase 4 batch 3: result list requests (requirements 5.11).
// The parts that do not need the competition data:
// - parseResultDocQuery: the path and query parameters of
//   /api/v1/results/... (V-TLS-10, first part; V-TLS-7, V-TLS-20, V-TLS-22),
// - ResultDocSpec: what the domain builder needs, as one string for the
//   document queue (Tp/RestDocs.h); also the cache key (V-TVM-1),
// - resultDocFilename and the response headers (V-TLS-7, V-TVM-4,
//   V-TVM-12).
// Pure unit, C++03. Tested in Tests/rest/RestResultDocsTest.cpp.

#ifndef RESTRESULTDOCS_DEFINED
#define RESTRESULTDOCS_DEFINED

#include <string>
#include <vector>
#include "RestDocs.h"
#include "RestHttp.h"
#include "RestRouter.h"

namespace rest {

#pragma pack(push, 8)

// Result list routes: the format (DOC_IOF for /api/v1/results/iof.xml,
// batch 4), a relay leg list, several classes.
bool isResultDocRoute(RouteId id);
int resultDocRouteFormat(RouteId id);
bool resultDocRouteLeg(RouteId id);
bool resultDocRouteMulti(RouteId id);

// Which competitors a list shows (V-TLS-10 include, and only). The domain
// adapters map these to the selections of the program's print dialog
// (tulostusparamtp::rajaus, tarkastamattomat).
enum DocSelect {
	SEL_FINISHED = 0,   // results, DNF and DSQ (the default)
	SEL_RESULTS,        // results only (include= empty)
	SEL_DNF,            // only=dnf
	SEL_DSQ,            // only=dsq
	SEL_DNS,            // only=dns
	SEL_OPEN,           // only=open
	SEL_UNCHECKED       // only=unchecked
};

// Most clubs in one list: the print pipeline's club list (SEURALISTA).
const int MAX_DOC_CLUBS = 15;

// The request as given (names, codes), checked but not resolved.
struct ResultDocQuery {
	int format;                         // DOC_HTML, DOC_JSON
	std::vector<std::string> classes;   // {class} or ?classes=a,b; order kept
	std::string leg;                    // {leg} of the relay leg list; "" = teams
	std::string point;                  // "" or "finish" = finish, else a control code
	int fromRank;                       // 0 = from the first
	int toRank;                         // 0 = to the last
	bool mobile;                        // style=mobile (V-TLS-20)
	bool fragment;                      // fragment=true (V-TLS-22)
	bool download;                      // download=false: inline (V-TLS-7)
	std::string lang;                   // "" = the application's language
	// Batch 3c (V-TLS-10, V-TLS-11)
	std::vector<std::string> clubs;     // club=a,b (names)
	std::vector<std::string> districts; // district=a,b (numbers or names)
	std::string sex;                    // sex=M,N: the letters, upper case
	std::vector<std::string> ageClasses;// age_class=Y,A,35
	int select;                         // DocSelect
	bool splitsAll;                     // splits=all
	bool startTimes;                    // start_times=true
	int stage;                          // stage=N; 0 = not given
	bool combined;                      // combined=true
	bool legsAll;                       // legs=all (relay team results)
	// Batch 4: IOF XML of the whole competition (V-TLS-40 - V-TLS-42); it
	// takes stage, splits and download only.
	bool splits;                        // splits=true|false: SplitTime (the default true)
	// Batch 5: PDF (V-TLS-12)
	bool pageBreak;                     // page_break=class: every class on a new page
	ResultDocQuery() : format(DOC_HTML), fromRank(0), toRank(0), mobile(false), fragment(false),
		download(true), select(SEL_FINISHED), splitsAll(false), startTimes(false), stage(0), combined(false),
		legsAll(false), splits(true), pageBreak(false) {}
};

// Reads the parameters of a result list operation. False with an error
// code (400 invalid_parameter or not_supported) and a message. Parameters
// of V-TLS-10 that this version does not implement are refused with
// not_supported rather than ignored.
bool parseResultDocQuery(RouteId id, const RouteMatch &m, const HttpRequest &req, ResultDocQuery &q,
	std::string &code, std::string &message);

// What the builder needs, resolved by the domain adapter. The string form
// is the job spec and, with the format, the cache key (V-TVM-1).
struct ResultDocSpec {
	int format;
	std::vector<int> classes;           // class indexes of the program (srj)
	int leg;                            // relay: 0-based leg, -1 = team results
	int point;                          // print pipeline piste: 0 = finish
	int fromRank;
	int toRank;
	bool mobile;
	bool fragment;
	int language;                       // tulostusparamtp::language
	bool restricted;                    // columns hidden from the role (V-TLS-6)
	// Batch 3c: the filters, resolved by the adapter
	std::vector<std::string> clubs;     // UTF-8 club names
	std::vector<int> districts;         // 1-based district numbers
	std::string sex;                    // letters
	std::vector<int> ageClasses;        // the program's age class codes
	int select;                         // DocSelect
	bool splitsAll;
	bool startTimes;
	bool combined;
	bool legsAll;
	// Batch 4: IOF XML (classes = every class with entries)
	bool splits;                        // SplitTime (V-TLS-42)
	std::vector<int> noSplits;          // classes with a split point hidden from the role (V-TLS-6)
	bool pageBreak;                     // batch 5, PDF: every class on a new page (V-TLS-12)
	ResultDocSpec() : format(DOC_HTML), leg(-1), point(0), fromRank(0), toRank(0), mobile(false),
		fragment(false), language(0), restricted(true), select(SEL_FINISHED), splitsAll(false),
		startTimes(false), combined(false), legsAll(false), splits(false), pageBreak(false) {}
	std::string encode() const;
	static bool decode(const std::string &s, ResultDocSpec &out);
};

// Cache key: format and spec (V-TVM-1).
std::string resultDocKey(const ResultDocSpec &s);

// "tulokset_H21.html", "tulokset_H21_101.html", "tulokset_H21_osuus2.html",
// "tulokset.html" for several classes. Characters other than ASCII
// letters, digits, '-' and '_' become '_' (V-TLS-7).
std::string resultDocFilename(const std::vector<std::string> &classNames, const std::string &leg,
	const std::string &point, int format);

// Content-Type of a result list format.
const char *resultDocContentType(int format);

// The line that tells when the list was made and that the results are
// preliminary (V-TLS-8), as HTML: inserted after the <body> tag, or at
// the start when there is none (fragment). Also makes a charset
// declaration of the head say utf-8 (a custom HTMLALK*.TXT may name
// another one; the document is always UTF-8, V-TLS-21).
std::string addDocStatusLine(const std::string &html, const std::string &utf8Line);
// "Tulosluettelo muodostettu 3.12.2026 klo 18.04.05. Tulokset ovat
// alustavia." (lang 0) or the English text (lang 1); local time parts.
std::string docStatusText(int lang, int year, int month, int day, int hour, int minute, int second);

// RFC 9110 date, e.g. "Thu, 03 Dec 2026 18:04:05 GMT".
std::string httpDate(long long msUtc);

// Sets the headers and body of a document answer: ETag, Last-Modified,
// Cache-Control no-cache, Content-Type, Content-Disposition,
// X-Result-Version; for an old version also Age and X-Stale (V-TVM-4).
// If-None-Match matching the ETag gives 304 without a body (V-TVM-12).
void writeDocResponse(HttpResponse &r, const HttpRequest &req, const Document &d, const std::string &filename,
	bool download, bool stale, long long ageMs);

#pragma pack(pop)

} // namespace rest

#endif
