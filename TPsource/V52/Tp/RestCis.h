// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestApp.h.

// REST API phase 6: commentator features on the read models
// (requirements 5.5-5.7):
// - smart order of the class standings (V-SRJ-7, order=smart);
// - arrival estimates for competitors on the course (V-SRJ-8, V-PST-7,
//   V-ARV-1) with the virtual rank;
// - the extra fields of a row (V-SRJ-9..12) and of a competitor
//   (V-KLP-5, V-KLP-6);
// - GET /api/v1/controls/{code}/expected (V-PST-7) and .../best (V-PST-8);
// - GET /api/v1/competitors/compare (V-KLP-7).
// Works on ClassModel copies only, outside every program lock (V-SUO-1).
// Pure unit (V-TST-5), C++03. Tested in Tests/rest/RestCisTest.cpp.

#ifndef RESTCIS_DEFINED
#define RESTCIS_DEFINED

#include <map>
#include <string>
#include <utility>
#include <vector>
#include "RestHttp.h"
#include "RestJson.h"
#include "RestModel.h"
#include "RestRank.h"
#include "RestReadModel.h"

namespace rest {

#pragma pack(push, 8)

// The split points of a class visible to the caller (V-JUL-1), in course
// order, finish last, with the model point of each (0 = finish).
struct VisiblePoints {
	std::vector<SplitPoint> splits;
	std::vector<int> modelPoint;
};

VisiblePoints visiblePointsOf(const ClassModel &m, int visibilityLimit);

// Furthest visible position (index into v) at which the row has a time;
// -1 if none.
int lastPassedPos(const ClassModel &m, const VisiblePoints &v, int row);

// True for a row that is on the course at nowLocalMs (ms of the local
// day): counted, running status (not dnf, dsq or dns), no finish time, and
// started (a time at some point, or a start time not after now).
bool onCourse(const ClassModel &m, int row, long long nowLocalMs);

// Smart order (V-SRJ-7), the rule of the program's standings window
// (SmartJarj, cbHk/TulosUnit.cpp) on the visible points: the finished
// rows in finish order; then, from the last split point back to the first,
// each row on the course is placed by its rank at its most recent split
// just before the first row already in the list that has a worse rank at
// that split; then the rows that have no time yet, in start order. Rows
// with an outcome (dnf, dsq, dns) and rows that are not counted are left
// out. Returns row indexes. The program also breaks ties of equal ranks by
// the start time; here equal ranks keep the order of the point's ranking.
std::vector<int> smartOrder(const ClassModel &m, const VisiblePoints &v, long long nowLocalMs);

// Estimated arrival of a row at a visible point (V-ARV-1).
struct ArrivalEstimate {
	bool valid;             // an estimate could be made (toPos >= 0 also without one)
	int fromPos;            // position of the last passed point; -1 = the start
	int toPos;              // position of the target point
	long long durationMs;   // from the last passed point to the target
	long long timeMs;       // estimated time at the target as the point's times
	                        // count it; -1 if not known (relay leg without a
	                        // split yet: the team time at the changeover is
	                        // not in the model)
	long long clockMs;      // estimated clock time, ms of the local day; -1 = unknown
	int virtualRank;        // rank that timeMs would get at the target; 0 = unknown
	Estimate estimate;      // method and samples
	ArrivalEstimate() : valid(false), fromPos(-1), toPos(-1), durationMs(-1), timeMs(-1),
		clockMs(-1), virtualRank(0) {}
};

// Estimates of one class model, with the samples of each point pair
// computed once.
class ArrivalEstimator {
public:
	// relay: the times of the model are team times (Juk, kilptietue::Tulos);
	// a leg without a split is then measured from the runner's start clock.
	ArrivalEstimator(const ClassModel &m, const VisiblePoints &v, int minSamples, bool relay);
	// Estimate at position toPos for a row that has not passed it. Invalid
	// if the row already has a time there, or no method applies.
	ArrivalEstimate at(int row, int toPos) const;
	// Estimate at the next visible point after the row's last passed one.
	ArrivalEstimate next(int row) const;
private:
	Estimate pair(int fromPos, int toPos) const;
	long long elapsed(const ModelRow &r, int fromPos, int toPos) const;
	const ClassModel &m_;
	const VisiblePoints &v_;
	int minSamples_;
	bool relay_;
	mutable std::map<std::pair<int, int>, Estimate> cache_;
	mutable std::map<int, std::vector<long long> > sortedTimes_;
	mutable std::vector<PaceSample> pace_;
	mutable bool paceReady_;
};

// "expected": {"point", "index", "from", "time_ms", "time", "duration_ms",
// "clock_time", "rank", "estimate_method", "estimate_samples"}. The time
// fields are null and the method "none" when no method applies (V-ARV-1);
// expected is null when there is no next visible point.
void writeExpected(JsonWriter &w, const ClassModel &m, const VisiblePoints &v,
	const ArrivalEstimate &e, int utcOffsetMin);

// The extra fields of a standings row (V-SRJ-9..12): subclass, heat,
// course, vip, shootings and points; total (when the model has totals),
// start_behind (pursuit) and, in a relay, leg_result (the runner's own leg
// time and rank).
void writeRowExtra(JsonWriter &w, const ClassModel &m, const ModelRow &row, bool relay);

// The competitor fields of V-KLP-5 and V-KLP-6: personal_best, target,
// ranking {points, draw_group} and title; null when not stored.
void writeCompetitorExtra(JsonWriter &w, const ClassModel &m, const ModelRow &row);

// Query of the control operations (V-PST-7, V-PST-8).
struct ControlQuery {
	int code;                     // control code
	std::vector<int> classIdx;    // class indexes; empty = every class
	long long windowS;            // expected: arrivals up to now + window; -1 = all
	ControlQuery() : code(0), windowS(-1) {}
};

// code (1..999999), classes= (names or ids, V-API-8) and, for expected,
// window_s= (1..86400). False with status (400 or 404), error code and
// message.
bool parseControlQuery(const std::string &code, const HttpRequest &req,
	const std::vector<std::string> &classNames, bool expected, ControlQuery &q, int &status,
	std::string &errCode, std::string &message);

struct CisContext {
	long long nowMs;          // ms since 1970 UTC
	int utcOffsetMin;
	int visibilityLimit;      // visibilityLimit() of the caller (V-JUL-1)
	bool relay;
	int minSamples;           // estimate.min_samples (V-ARV-1)
	CisContext() : nowMs(0), utcOffsetMin(0), visibilityLimit(9), relay(false), minSamples(3) {}
};

// True if a class of the query (all when none given) has a visible pass
// of the code; false = 404 control_not_found.
bool controlUsed(const std::vector<const ClassModel *> &models, const ControlQuery &q,
	int visibilityLimit);

// Payload of GET /api/v1/controls/{code}/expected (V-PST-7): the rows on
// the course that have not yet passed the control, with the estimated
// arrival and the virtual rank, soonest first; rows without an estimate
// last (left out when window_s is given). models: the class models (relay:
// every leg) in class order.
void writeControlExpected(JsonWriter &w, const std::vector<const ClassModel *> &models,
	const ControlQuery &q, const CisContext &c);

// Payload of GET /api/v1/controls/{code}/best (V-PST-8): per class (and
// leg) and pass of the code, the best time and the leader(s) at the point
// and the best leg time from the previous visible point.
void writeControlBest(JsonWriter &w, const std::vector<const ClassModel *> &models,
	const ControlQuery &q, const CisContext &c);

// bibs=a,b (two different bibs) and, in a relay, leg=n. False with a
// message (400).
bool parseCompareQuery(const HttpRequest &req, bool relay, int &bibA, int &bibB, int &leg,
	std::string &message);

// Payload of GET /api/v1/competitors/compare (V-KLP-7): both competitors
// and, for every visible point the two have in common (same point id, so
// also across classes), both times, the difference b - a, and the leg
// times from the previous common point with their difference.
void writeCompare(JsonWriter &w, const ClassModel &ma, int ra, const ClassModel &mb, int rb,
	const CisContext &c);

#pragma pack(pop)

} // namespace rest

#endif
