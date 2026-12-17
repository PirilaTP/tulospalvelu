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

// REST API: plain data of the phase 1 operations and their JSON form
// (requirements 5.2, 5.3, 8.4). The HK and relay adapters copy the
// program's globals into these structures under tall_CriticalSection and
// call the functions here outside the lock (V-SUO-1). The split point
// rules (occurrences of a repeated code V-VAP-3, distance sources
// V-VAP-2, visibility V-JUL-1) are here so that they are tested without
// the program (V-TST-5). Strings are UTF-8. Pure unit, C++03. Tested in
// Tests/rest/RestModelTest.cpp.

#ifndef RESTMODEL_DEFINED
#define RESTMODEL_DEFINED

#include <string>
#include <vector>
#include "RestAuth.h"
#include "RestJson.h"

namespace rest {

#pragma pack(push, 8)

// A local clock time on a date. msOfDay may be negative or over 24 h; the
// date is moved accordingly (a start after midnight belongs to the next
// day).
struct LocalTime {
	bool valid;
	int year, month, day;
	long long msOfDay;
	LocalTime() : valid(false), year(0), month(0), day(0), msOfDay(0) {}
	static LocalTime at(int y, int m, int d, long long ms)
	{
		LocalTime t;
		t.valid = true;
		t.year = y;
		t.month = m;
		t.day = d;
		t.msOfDay = ms;
		return t;
	}
};

struct CompetitionInfo {
	std::string name;
	std::string date;       // "YYYY-MM-DD"; empty -> null
	std::string sport;      // empty -> null
	std::string subSport;   // empty -> null
	bool relay;
	int stages;
	int activeStage;        // 1-based
	int activeHeat;         // 0 -> null
	CompetitionInfo() : relay(false), stages(1), activeStage(1), activeHeat(0) {}
};

struct ClassInfo {
	int id;                 // stable within the run: index + 1
	std::string name;
	std::string longName;   // empty -> null
	std::string distance;   // as entered; empty -> null
	LocalTime firstStart;
	std::string startType;  // interval, pursuit, mass; empty -> null
	bool hiddenResults;
	int entries;
	int legs;               // relay only; 0 -> null
	std::vector<LocalTime> massStarts;   // relay only
	ClassInfo() : id(0), hiddenResults(false), entries(0), legs(0) {}
};

struct ClassCombination {
	std::string name;
	std::vector<std::string> classes;
};

// One split point as defined for the class (va_koodi, va_matka,
// va_piilota), in order.
struct SplitDef {
	int code;               // 0 = no code
	std::string name;       // va_matka text
	int visibility;         // 0 hidden, 1..8 level, >= 9 public
	SplitDef() : code(0), visibility(10) {}
};

// A course of the class: control codes in order and the cumulative
// distance from the start to each control in metres (ratatp.rastikoodi,
// ratatp.matka). finishM <= 0 = unknown.
struct CourseDef {
	std::vector<int> codes;
	std::vector<long> distancesM;
	long finishM;
	CourseDef() : finishM(0) {}
};

struct SplitPoint {
	int index;              // 1..n, finish last
	std::string code;       // control code or "finish"
	int occurrence;         // n-th passing of the code
	std::string point;      // "{code}", "{code}.{n}" or "finish"
	std::string name;       // empty -> null
	long distanceM;         // -1 -> null
	long distanceMinM;
	long distanceMaxM;
	std::string distanceSource;  // course, text, class, none
	int visibility;
	SplitPoint() : index(0), occurrence(1), distanceM(-1), distanceMinM(-1), distanceMaxM(-1),
		distanceSource("none"), visibility(10) {}
};

struct ControlUse {
	std::string className;
	int leg;                // 0 = individual competition
	int index;
	int occurrence;
	long distanceM;         // -1 -> null
	ControlUse() : leg(0), index(0), occurrence(1), distanceM(-1) {}
};

// Counts of GET /api/v1/status (V-STA-1).
struct StatusCounts {
	int registered;
	int results;   // accepted result
	int dnf;
	int dsq;
	int dns;
	int open;      // registered, none of the above yet
	StatusCounts() : registered(0), results(0), dnf(0), dsq(0), dns(0), open(0) {}
	void add(const StatusCounts &o);
	// finished = results + dnf + dsq (V-PRX-24)
	int finished() const { return results + dnf + dsq; }
};

struct ClassStatusInfo {
	std::string className;
	int leg;                // 0 = whole class (individual, or relay teams)
	StatusCounts counts;
	ClassStatusInfo() : leg(0) {}
};

#pragma pack(pop)

// Adds one competitor of the active stage by its status letter (kilptietue
// tark(): -TIHKOEVPXMB, lower case read as upper case, V-API-6) and by
// whether it has a finish time. Same grouping as the program's own counters
// (Hk/HkIx.cpp): H M = dsq; K O X = dnf; P V E B = dns; otherwise a result
// if there is a finish time, else open.
void countCompetitor(StatusCounts &c, wchar_t status, bool hasFinishTime);

// Status payload. cardSystem "emit", "sportident" or empty (null).
// Card counts are null in phase 1 (V-STA-2).
void writeStatus(JsonWriter &w, const std::string &cardSystem, const StatusCounts &totals,
	const std::vector<ClassStatusInfo> &byClass);

// Visibility of split points: the lowest va_piilota level the caller may
// see (V-JUL-1). public sees only public points (>= 9, shown as
// "Julkinen" in the program), commentator from commentatorMinLevel,
// safety everything (0). min_level can only make it stricter. Returns
// false for an invalid min_level (400).
bool visibilityLimit(RoleSet roles, int commentatorMinLevel, const std::string *minLevelParam,
	int &limit);

// Parses a distance text such as "3.2 km", "3200 m", "3,2" or "12" into
// metres. A plain number below 100 is kilometres, otherwise metres
// (V-VAP-2). False if no number is found.
bool parseDistanceText(const std::string &text, long &metres);

// Builds the split points of a class: the intermediate points in order,
// then the finish. A repeated code gets occurrence 2, 3, ... (V-VAP-3).
// The distance comes from the courses (several courses -> min and max,
// V-VAP-2), else from the point's text, else null. The finish distance is
// the course finish, else classDistance parsed ("class"), else null.
// Points below visibilityLimit are left out; index keeps the full order.
std::vector<SplitPoint> buildSplits(const std::vector<SplitDef> &defs,
	const std::vector<CourseDef> &courses, const std::string &classDistance, int visibilityLimit);

// Adds the control codes of one class to the use list (V-VAP-4); the
// finish is not a control.
void addControlUses(const std::string &className, int leg, const std::vector<SplitPoint> &splits,
	std::vector<std::pair<int, ControlUse> > &uses);

// "2026-06-14T10:00:00+03:00"; empty string if t is not valid.
std::string isoLocalTime(const LocalTime &t, int utcOffsetMin);

// Payload writers: fields only, into an object the service has opened.
void writeCompetition(JsonWriter &w, const CompetitionInfo &c, const std::string &serverTime);
void writeClasses(JsonWriter &w, const std::vector<ClassInfo> &classes,
	const std::vector<ClassCombination> &combinations, int utcOffsetMin);
void writeSplits(JsonWriter &w, const std::string &className, int leg,
	const std::vector<SplitPoint> &splits);
void writeControls(JsonWriter &w, const std::vector<std::pair<int, ControlUse> > &uses);

// info.version of an OpenAPI or AsyncAPI document in JSON form as
// generated by doc/api/tools/kuvaukset.py (V-SPEC-1). Empty if not found.
std::string jsonInfoVersion(const std::string &json);

// Finds a class by name (exact, then ASCII case-insensitive) or by id
// (V-API-8). names are the class names in id order (id = index + 1).
// Returns the index or -1.
int findClass(const std::vector<std::string> &names, const std::string &key);

} // namespace rest

#endif
