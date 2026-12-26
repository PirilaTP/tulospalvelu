// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila

// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.

// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.

// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

// REST API: the safety picture (V-TUR-1..6, V-TUR-9..15) computed from
// the read model of the whole competition (RestRoster.h) at the time of
// the request (V-VM-8):
// - the state of each competitor (relay: runner): not started, start
//   passed, in the forest, finished, dns, dnf, dsq; uncertain (V-TUR-4)
//   and overdue (V-TUR-3);
// - GET /api/v1/safety/summary, /in-forest, /last-seen and, in the relay,
//   /changeover (the changeover area estimate, V-TUR-10..15).
// The safety picture ignores visibility levels and hidden results
// (V-TUR-5); the routes need the safety role.
//
// Clock times in the model are ms of the day; a difference over 12 h
// backwards is taken as the next day, so a night race over midnight
// works (a race longer than 12 h does not). Pure unit, C++03. Tested in
// Tests/rest/RestSafetyTest.cpp.

#ifndef RESTSAFETY_DEFINED
#define RESTSAFETY_DEFINED

#include <string>
#include <vector>
#include "RestConfig.h"
#include "RestEvents.h"
#include "RestHttp.h"
#include "RestJson.h"
#include "RestRoster.h"
#include "RestService.h"

namespace rest {

// Fixed layout for all structures here: tputil.h sets 1-byte packing for
// bcc32 in the adapters that include this header (V-ARK-9).
#pragma pack(push, 8)

struct SafetyParams {
	long long maxTimeMs;      // safety.max_time_min
	double leaderFactor;      // safety.leader_factor
	long long startGraceMs;   // safety.start_grace_min
	bool cardsRead;           // the competition reads cards (badgelaji E or I): V-TUR-4 b
	SafetyParams() : maxTimeMs(240LL * 60000), leaderFactor(2.0), startGraceMs(10LL * 60000),
		cardsRead(true) {}
};

// From the configuration; max_time_min and leader_factor of the request
// (V-TUR-3) override it for that request. False with a message if a
// request value is invalid.
bool safetyParams(const SafetyConfig &cfg, bool cardsRead, const HttpRequest &req,
	SafetyParams &out, std::string &message);

enum SafetyState {
	SAFETY_NOT_STARTED = 0,   // start not passed yet (or no start time)
	SAFETY_IN_FOREST,         // start passed, no finish, no K/H/E
	SAFETY_FINISHED,
	SAFETY_DNS,               // E
	SAFETY_DNF,               // K
	SAFETY_DSQ,               // H
	SAFETY_NOT_COUNTED        // absent (P), vacant (V) or not counted in the stage
};

struct RowSafety {
	int state;                // SafetyState
	bool startPassed;
	long long startClockMs;   // the start used, ms of day; -1 = none
	long long runningMs;      // in the forest: now - start; else (or start unknown) -1
	bool uncertain;           // V-TUR-4
	const char *uncertainReason;  // "no_observation", "card_not_read" or "start_unknown"; 0 = none
	bool overdue;             // V-TUR-3
	long long limitMs;        // the limit used; -1 = none
	const char *limitSource;  // "class_limit", "max_time" or "leader"; 0 = none
	RowSafety() : state(SAFETY_NOT_STARTED), startPassed(false), startClockMs(-1), runningMs(-1),
		uncertain(false), uncertainReason(0), overdue(false), limitMs(-1), limitSource(0) {}
};

// later - earlier in ms of the day, with the midnight rule above.
long long clockDiff(long long laterMs, long long earlierMs);

// The clock of the safety rules (review of #116, R2). Anchored when the
// model has the stage date and the zero time: a clock time is taken as
// within 24 h after the zero time, as the program's own results
// (NORMTULOS), and now as the time since the zero time on the stage date.
// A runner out for over 12 h then stays in the forest, and a relay that
// starts at 23:00 is still started the next noon. Otherwise (no date or
// zero time) clockDiff's rule: within 12 h either side of now.
struct SafetyClock {
	long long nowClockMs;       // local ms of the day
	bool anchored;
	long long zeroClockMs;      // anchored: the zero time, ms of day
	long long nowSinceZeroMs;   // anchored: may be negative or over 24 h
	// Not anchored, at nowClockMs (also the implicit conversion the tests use).
	SafetyClock(long long nowClock = 0) : nowClockMs(nowClock), anchored(false), zeroClockMs(-1),
		nowSinceZeroMs(0) {}
	// now - the clock time, ms.
	long long since(long long clockMs) const;
	// Anchored and the zero time is still ahead.
	bool beforeZero() const { return anchored && nowSinceZeroMs < 0; }
};

// The state of one row at now. c may be null. An individual runner with no
// start time (own or the class's) who has not finished is in the forest
// and uncertain, "start_unknown" (decision 142), unless the zero time is
// still ahead.
RowSafety assessRow(const RosterRow &r, const RosterClass *c, const SafetyClock &now,
	const SafetyParams &p);

// Changeover area estimate of one relay runner (V-TUR-10..15).
enum ChangeoverRule {
	CHANGEOVER_NONE = 0,
	CHANGEOVER_BEFORE_START,      // V-TUR-11
	CHANGEOVER_WAITING,           // V-TUR-12
	CHANGEOVER_FINISHED_UNCHECKED // V-TUR-13
};
int changeoverRule(const RosterRow &r, const RosterClass *c, const SafetyClock &now);

// What a writer needs besides the model.
struct SafetyContext {
	long long nowMs;          // wall clock, ms since 1970 UTC
	int utcOffsetMin;
	bool stale;               // V-TUR-9
	SafetyParams params;
	// V-TUR-8: the status events of the event buffer (when a dnf or dsq
	// was recorded), or 0.
	const std::vector<Event> *statusEvents;
	SafetyContext() : nowMs(0), utcOffsetMin(0), stale(false), statusEvents(0) {}
	long long nowClockMs() const;   // local ms of the day
};

// The clock for a model: anchored if the model has its date and zero time.
SafetyClock safetyClock(const RosterModel &m, const SafetyContext &c);

// V-TUR-9 (decision 143): the picture is stale when the latest build of the
// model failed, or when the competition has changed since the model was
// built and the model is older than staleS seconds. A model of data that
// have not changed stays fresh however old it is. The link to the main
// computer (V-VKA-3) is not part of it yet.
bool safetyStale(const RosterModel &m, long long currentVersion, bool lastBuildFailed,
	long long nowMs, int staleS);

// GET /api/v1/safety/summary (V-TUR-1, V-TUR-6 by_last_seen).
void writeSafetySummary(JsonWriter &w, const RosterModel &m, const SafetyContext &c);

// GET /api/v1/safety/in-forest (V-TUR-2). Filters from the request:
// class (name or id), course, start, last_code ("start" = no split yet).
// False with status 400/404, an error code and a message.
bool writeInForest(JsonWriter &w, const RosterModel &m, const SafetyContext &c,
	const HttpRequest &req, int &status, std::string &errCode, std::string &message);

// GET /api/v1/safety/last-seen (V-TUR-6).
void writeLastSeen(JsonWriter &w, const RosterModel &m, const SafetyContext &c);

// GET /api/v1/safety/changeover (V-TUR-10..15), relay only. Filters class
// and leg; list=true adds the runners.
bool writeChangeover(JsonWriter &w, const RosterModel &m, const SafetyContext &c,
	const HttpRequest &req, int &status, std::string &errCode, std::string &message);

// GET /api/v1/safety/history (V-TUR-8): the number in the forest from
// the first start to now every interval: started, not finished and not
// dns; a dnf or dsq leaves at its status event in c.statusEvents, or,
// when the event is no longer in the buffer, at the last observation
// (counted in unknownExits). At most 1000 points, the newest kept.
struct HistoryPoint {
	long long clockMs;         // ms of the day
	long long inForest;
};
void safetyHistory(const RosterModel &m, const SafetyContext &c, long long intervalMs,
	std::vector<HistoryPoint> &points, long long &unknownExits);
// interval_min 1..60 (default 5).
bool writeHistory(JsonWriter &w, const RosterModel &m, const SafetyContext &c, const HttpRequest &req,
	int &status, std::string &errCode, std::string &message);

// The safety routes for the adapters: m null = 503 not_ready (the model
// is built after the initial load), changeover in an individual
// competition = 400. format=csv (V-TUR-7) answers with the CSV body in
// the result (HandlerResult::body, text/csv; delimiter=semicolon|comma).
HandlerResult handleSafety(RouteId id, const HttpRequest &req, const RosterModel *m,
	const SafetyContext &c, JsonWriter &out);

#pragma pack(pop)

} // namespace rest

#endif
