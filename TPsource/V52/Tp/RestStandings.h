// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestApp.h.

// Class standings from a read model (phase 2, batch 4; V-SRJ-1..6,
// V-API-4..6, V-API-9, V-API-11): status codes, display times, point ids,
// the query parameters and the JSON payload of
//   GET /api/v1/classes/{class}/standings
//   GET /api/v1/classes/{class}/legs/{leg}/standings
// Works on a ClassModel only (RestReadModel.h), so it runs outside every
// program lock (V-SUO-1). Pure unit (V-TST-5), C++03.

#ifndef RESTSTANDINGS_DEFINED
#define RESTSTANDINGS_DEFINED

#include <string>
#include <vector>
#include "RestHttp.h"
#include "RestJson.h"
#include "RestModel.h"
#include "RestReadModel.h"

namespace rest {

#pragma pack(push, 8)

// Groups of the status letters, as countCompetitor (RestModel.h) and the
// program's counters: H M = dsq; K O X = dnf; P V E B = dns; others
// running or accepted. Lower case is read as upper case (V-API-6).
enum StatusGroup {
	STATUS_GROUP_RUNNING,
	STATUS_GROUP_DNF,
	STATUS_GROUP_DSQ,
	STATUS_GROUP_DNS
};
StatusGroup statusGroup(char st);

// IOF 3.0 ResultStatus of a status letter as the program writes it to IOF
// XML (IOFStatus in Hk/HkApu.cpp, Juk/vApu.cpp): T = OK, - and I =
// Finished, H = Disqualified, K = DidNotFinish, E B = DidNotStart,
// P V = DidNotEnter. The program leaves M, O and X as Active; here they
// are MissingPunch, OverTime and NotCompeting (V-API-6). A competitor
// without a finish time and without an outcome is Active.
const char *iofStatus(char st, bool hasFinishTime);

// Display form of a duration (V-API-5): "M:SS" below an hour, else
// "H:MM:SS"; decimals 0..3 digits after a '.', truncated. withSign gives
// "+" (or "-") in front, for gaps. Empty for a negative duration without
// withSign.
std::string formatDuration(long long ms, int decimals, bool withSign);

// A point of a standings request.
enum {
	POINT_START = -1,
	POINT_DNF = -2
};
struct PointRef {
	int modelPoint;       // 0 finish, 1..n split, POINT_START, POINT_DNF
	std::string id;       // "finish", "start", "dnf", "{code}", "{code}.{n}", "va{index}"
	int index;            // split index 1..n+1 (finish n+1); 0 for start and dnf
	std::string name;     // va_matka text; empty -> null
	PointRef() : modelPoint(0), index(0) {}
};

// Finds a point id among the visible split points (buildSplits). "start"
// and "dnf" are always known. False if not found (404 point_not_found).
bool resolvePoint(const std::string &id, const std::vector<SplitPoint> &splits, int pointCount,
	PointRef &out);

struct StandingsQuery {
	std::string point;                 // default "finish"
	bool upcoming;                     // point=start&upcoming=true (V-SRJ-6)
	bool includeDnf, includeDsq, includeDns;   // include= (V-SRJ-3)
	bool splitsAll;                    // splits=all
	std::vector<std::string> splits;   // splits={id},{id} (V-SRJ-4)
	bool splitModeLeg;                 // split_mode=leg
	bool smart;                        // order=smart (V-SRJ-7): finished, on the course, not started
	int heat;                          // heat=n (V-SRJ-11); 0 = every heat
	StandingsQuery() : point("finish"), upcoming(false), includeDnf(false), includeDsq(false),
		includeDns(false), splitsAll(false), splitModeLeg(false), smart(false), heat(0) {}
};

// Reads point, upcoming, include, splits, split_mode, order and heat.
// order=smart needs point=finish. False with a
// message for an invalid value (400 invalid_parameter).
bool parseStandingsQuery(const HttpRequest &req, StandingsQuery &q, std::string &message);

struct StandingsContext {
	long long nowMs;          // ms since 1970 UTC
	int utcOffsetMin;
	int visibilityLimit;      // visibilityLimit() of the caller (V-JUL-1)
	bool relay;
	int minSamples;           // estimate.min_samples (V-ARV-1) for expected
	StandingsContext() : nowMs(0), utcOffsetMin(0), visibilityLimit(9), relay(false), minSamples(3) {}
};

// Writes the payload fields. Returns 200, or 404 / 400 with errCode and
// errMsg set (point_not_found, invalid_parameter). Every row carries the
// extra fields of writeRowExtra (RestCis.h); with order=smart the rows on
// the course also carry expected (V-SRJ-8).
int writeStandings(JsonWriter &w, const ClassModel &m, const StandingsQuery &q,
	const StandingsContext &c, std::string &errCode, std::string &errMsg);

#pragma pack(pop)

} // namespace rest

#endif
