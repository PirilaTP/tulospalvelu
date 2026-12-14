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

// REST API: read model of the whole competition (V-VM-5). One light row
// per competitor (relay: per leg runner) with what the safety picture
// (V-TUR-*), the changeover estimate, the controls of all classes and the
// search need, and one entry per class (relay: per class and leg). Built
// by the adapter's background thread at most once per
// cache.snapshot_interval_ms when the competition has changed, published
// whole (V-VM-6); requests read it without touching the record table.
// Only clock instants are stored; running times, overdue and the like are
// computed when the answer is written (V-VM-8).
//
// The rows come from Hk/HkSeuranta.cpp and Juk/VSeuranta.cpp (V-ARK-1).
// Pure unit, C++03. Tested in Tests/rest/RestRosterTest.cpp.

#ifndef RESTROSTER_DEFINED
#define RESTROSTER_DEFINED

#include <string>
#include <vector>
#include "RestJson.h"
#include "RestModel.h"
#include "RestSnapshot.h"

namespace rest {

// Fixed layout for all structures here: tputil.h sets 1-byte packing for
// bcc32 in the adapters that include this header (V-ARK-9).
#pragma pack(push, 8)

// One competitor or relay leg runner.
struct RosterRow {
	int record;               // record number (DATAREF)
	int bib;                  // competitor or team number
	int classIdx;             // class index (0-based)
	int leg;                  // relay leg 1..n (yosuus + 1); 0 = individual
	int runner;               // relay runner index (ostiet), -1 = individual
	int slot;                 // index into RosterModel::classes
	char status;              // status letter (tark; relay: the runner's)
	bool counted;             // counted in the stage (absent competitors are not)
	std::string name;         // UTF-8, as the program shows it
	std::string club;         // relay: the team as shown
	std::string country;
	std::string course;       // course name (rata); empty if none
	std::string startPlace;   // start place as the Maastossa form shows it
	long long startClockMs;   // actual or assigned start, ms of day; -1 = none
	bool startFromClass;      // startClockMs is the class's first start (no own start)
	long long finishClockMs;  // -1 = no finish time or punch
	long long resultMs;       // time from start at the finish as shown; -1 = none
	int splitsDone;           // split points with a time
	int lastSplit;            // index of the last split with a time (course order); 0 = none
	int lastCode;             // its control code; 0 = none or no code
	long long lastClockMs;    // clock time of that split, ms of day; -1 = unknown
	int card;                 // card number; 0 = none
	bool cardRead;            // the card has been read (emit record exists)
	// Relay only.
	long long legStartClockMs;    // mass start of the leg (ylahto), -1 = none
	char prevLegStatus;           // team status of the previous leg (tTark(yosuus-1)); 0 = first leg
	RosterRow() : record(0), bib(0), classIdx(-1), leg(0), runner(-1), slot(-1), status('-'),
		counted(true), startClockMs(-1), startFromClass(false), finishClockMs(-1), resultMs(-1),
		splitsDone(0), lastSplit(0), lastCode(0), lastClockMs(-1), card(0), cardRead(false),
		legStartClockMs(-1), prevLegStatus(0) {}
};

// One class (relay: one class and leg).
struct RosterClass {
	int classIdx;
	int leg;                  // relay leg 1..n; 0 = individual
	std::string name;
	std::string distance;
	int splits;               // split points (course order)
	std::vector<SplitDef> splitDefs;
	std::vector<CourseDef> courses;
	long long timeLimitMs;    // class time limit (tul_raja); -1 = none (V-TUR-3)
	long long classStartClockMs;  // first start / class start, ms of day; -1 = none
	int startArea;            // lno; 0 = none (V-TUR-16)
	int finishArea;           // mno; 0 = none
	bool hidden;              // piilotatulos (results hidden from the public)
	// Filled by finishRoster.
	long long leaderMs;       // best accepted result; -1 = none yet (V-TUR-3)
	int rows;
	RosterClass() : classIdx(-1), leg(0), splits(0), timeLimitMs(-1), classStartClockMs(-1),
		startArea(0), finishArea(0), hidden(false), leaderMs(-1), rows(0) {}
};

class RosterModel : public Snapshot {
public:
	RosterModel() : relay(false), stage(1), year(0), month(0), day(0), zeroClockMs(-1),
		timeDecimals(0), version(0), builtAtMs(0), buildMs(0), lockMs(0) {}
	bool relay;
	int stage;                // 1-based
	int year, month, day;     // date of the stage, for clock times
	long long zeroClockMs;    // the program's zero time (t0), ms of day; -1 = unknown
	int timeDecimals;
	long long version;        // competition change counter at the copy
	long long builtAtMs;      // wall clock, ms since 1970 UTC
	long long buildMs;
	long long lockMs;
	std::vector<RosterClass> classes;
	std::vector<RosterRow> rows;
	// Slot of a class and leg (leg 0 for individual); -1 if absent.
	int slotOf(int classIdx, int leg) const;
};

// Links the rows to their class slots, counts the rows per slot and finds
// the leader's result (the best resultMs of a counted row whose status is
// a running one, isRunningStatus: '-', 'T', 'I', 'B'). Rows of an unknown
// class get slot -1.
void finishRoster(RosterModel &m);

// When to build the next model (V-VM-5): the version has changed and at
// least intervalMs has passed since the previous build started.
bool rosterDue(long long version, long long builtVersion, long long nowMs, long long lastStartMs,
	long long intervalMs);

// Build statistics for status/api.
struct RosterStats {
	long long builds;
	long long failures;
	long long lastBuildMs;
	long long maxBuildMs;
	long long lastLockMs;
	long long maxLockMs;
	long long rows;
	long long version;
	bool lastFailed;          // the latest build failed (V-TUR-9, decision 143)
	RosterStats() : builds(0), failures(0), lastBuildMs(0), maxBuildMs(0), lastLockMs(0),
		maxLockMs(0), rows(0), version(-1), lastFailed(false) {}
};

// "competition_model" object of status/api.
void writeRosterStats(JsonWriter &w, const RosterStats &s);

#pragma pack(pop)

} // namespace rest

#endif
