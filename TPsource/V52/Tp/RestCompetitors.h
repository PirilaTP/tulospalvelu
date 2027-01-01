// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestApp.h.

// Competitors and teams from the read models (phase 2, batch 4; V-KLP-1..3,
// V-KLP-8, V-API-9, V-API-11):
//   GET /api/v1/competitors/{bib}            (individual)
//   GET /api/v1/competitors?iof_id=&national_id=&text_id=&name=
//   GET /api/v1/teams/{bib}, /api/v1/teams/{bib}/legs/{leg}   (relay)
// Pure unit (V-TST-5), C++03.

#ifndef RESTCOMPETITORS_DEFINED
#define RESTCOMPETITORS_DEFINED

#include <string>
#include <vector>
#include "RestHttp.h"
#include "RestJson.h"
#include "RestReadModel.h"

namespace rest {

#pragma pack(push, 8)

struct CompetitorContext {
	long long nowMs;          // ms since 1970 UTC
	int utcOffsetMin;
	int visibilityLimit;      // split point visibility (V-JUL-1)
	bool relay;
	bool showIds;             // commentator role or higher (V-KLP-2)
	bool background;          // detail: write background_url (V-KLP-4)
	std::string backgroundUrl;  // "" = null
	int minSamples;           // estimate.min_samples (V-ARV-1) for expected
	CompetitorContext() : nowMs(0), utcOffsetMin(0), visibilityLimit(9), relay(false),
		showIds(false), background(false), minSamples(3) {}
};

// Index of the row of record d in the model, -1 if not there.
int findRow(const ClassModel &m, int record);

// Detail of one competitor (relay: one team at one leg): identity, ids,
// start, status, every visible point with time, rank and gap, the result,
// and for one still on the course the running time and the virtual rank
// among the finished (V-KLP-1).
void writeCompetitorDetail(JsonWriter &w, const ClassModel &m, int row, const CompetitorContext &c);

// One leg of a team in the team summary: leg, runner, time, rank, gap and
// status at the leg's finish (V-API-11).
void writeTeamLeg(JsonWriter &w, const ClassModel &m, int row, const CompetitorContext &c);

struct CompetitorSearch {
	long long iofId;          // 0 = not given
	long long nationalId;
	std::string textId;
	std::string name;         // case-insensitive part of the name (ASCII letters folded)
	CompetitorSearch() : iofId(0), nationalId(0) {}
};

// iof_id, national_id, text_id, name; at least one is required. False
// with a message (400).
bool parseCompetitorSearch(const HttpRequest &req, CompetitorSearch &s, std::string &message);

// All given criteria must match (V-KLP-3).
bool searchMatches(const ModelRow &r, const CompetitorSearch &s);

// One search hit: bib, name parts, club, class, leg (relay), status, ids.
void writeSearchHit(JsonWriter &w, const ClassModel &m, int row, const CompetitorContext &c);

#pragma pack(pop)

} // namespace rest

#endif
