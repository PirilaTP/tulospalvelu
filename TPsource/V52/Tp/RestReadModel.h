// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestApp.h.

// Read models of the REST API (phase 2, batch 3; V-VM-2, V-VM-3, V-VM-4,
// V-VM-6, V-VM-9, V-VM-15, V-SUO-1).
//
// - ModelRow / ClassModel: an immutable copy of the fields the API needs
//   for one class (relay: class + leg), with ranks and gaps per point
//   computed outside the lock (computeStandings).
// - ModelStore: one current model per class (leg), built on request when
//   the change counter (RestChanges.h) has moved, at most once per
//   rebuild_min_interval_ms; concurrent requests use the previous model or
//   wait (decideBuild in RestSnapshot.h). Also holds the class membership
//   of the records so that a build copies only the class's records.
// - ModelLoader: the initial load and the processing of changed records
//   (V-VM-15), run by the adapter's background thread.
//
// The domain adapters (Hk/HkRest.cpp, Juk/VRest.cpp) supply the data
// through ClassSource and RecordProbe; the field extraction itself is in
// Hk/HkSeuranta.cpp and Juk/VSeuranta.cpp (V-ARK-1). Pure unit (V-TST-5).

#ifndef RESTREADMODEL_DEFINED
#define RESTREADMODEL_DEFINED

#include <set>
#include <string>
#include <vector>
#include "RestAtomic.h"
#include "RestChanges.h"
#include "RestModel.h"
#include "RestSnapshot.h"

namespace rest {

#pragma pack(push, 8)

// One point of a row: index 0 = finish, 1..n = splits in course order.
struct ModelPoint {
	long long timeMs;     // time from start as shown; -1 = none
	long long rankKey;    // the program's ranking key at the point (HK
	                      // tulos2, relay jtulos); -1 = not ranked here
	long long clockMs;    // clock time of the passing, ms of day; -1 = unknown
	ModelPoint() : timeMs(-1), rankKey(-1), clockMs(-1) {}
};

// Phase 6 fields of a row (V-SRJ-9..12, V-KLP-5, V-KLP-6), copied by the
// adapters with the rest of the row. Values that the program does not
// have are left at the "none" value.
struct RowExtra {
	std::string subclass;      // as the program prints it (F_ALISRJ); "" = none
	int heat;                  // heat of the stage (kilppvtp.era); 0 = none
	std::string course;        // course id (ratatp.tunnus, relay hajonta); "" = none
	int vip;                   // highlight class 0..3 (VIP lines of korostus<pv>.lst)
	long long totalMs;         // multi-stage total time (HK ytulos); -1 = none
	bool totalRanked;          // the total counts for a rank (y_hyv)
	long long pursuitBehindMs; // pursuit: start behind the first start of the class; -1 = none
	long long legTimeMs;       // relay: the runner's own leg time (osTulos); -1 = none
	bool legRanked;            // the leg time counts for a leg rank
	std::string shootings;     // misses per shooting, '0'..'9' or '-' (not recorded); "" = none
	long long points;          // points of the stage (kilppvtp.pvpisteet[0]); -1 = none
	long long personalBestMs;  // V-KLP-5 (kilppvtp.enn); -1 = none
	long long targetMs;        // V-KLP-5 (kilppvtp.tav); -1 = none
	std::vector<long long> ranking;   // V-KLP-6: kilptietue.pisteet[0..2]; empty = none
	int drawGroup;             // V-KLP-6: draw group (arvryhma); 0 = none
	std::string title;         // kilptietue.arvo (title); "" = none
	RowExtra() : heat(0), vip(0), totalMs(-1), totalRanked(false), pursuitBehindMs(-1), legTimeMs(-1),
		legRanked(false), points(-1), personalBestMs(-1), targetMs(-1), drawGroup(0) {}
};

struct ModelRow {
	int record;           // record number (DATAREF)
	int bib;
	int leg;              // relay leg 1..n, 0 = individual
	int runner;           // relay runner index (ostiet), -1 = individual
	char status;          // status letter (tark)
	bool counted;         // counted in the stage (absent competitors are not)
	std::string name;     // UTF-8, as the program shows it (search, events)
	std::string firstName;
	std::string lastName;
	std::string club;     // relay: the team's club
	std::string clubShort;
	std::string country;
	std::string teamName; // relay: club and team number as shown; else empty
	int teamNo;           // relay: team number within the club; else 0
	std::string textId;   // wrkoodi (V-KLP-2)
	long long iofId;      // 0 = none
	long long nationalId; // 0 = none
	long long startClockMs;   // -1 = none
	std::vector<ModelPoint> points;
	RowExtra extra;
	// Filled by computeStandings, one entry per point.
	std::vector<int> rank;          // 0 = none
	std::vector<long long> gapMs;   // -1 = none
	// Filled by computeStandings from extra (V-SRJ-9): rank and gap of the
	// total and of the relay leg time; 0 / -1 = none.
	int totalRank;
	long long totalGapMs;
	int legRank;
	long long legGapMs;
	ModelRow() : record(0), bib(0), leg(0), runner(-1), status('-'), counted(true), teamNo(0),
		iofId(0), nationalId(0), startClockMs(-1), totalRank(0), totalGapMs(-1), legRank(0), legGapMs(-1) {}
};

class ClassModel : public Snapshot {
public:
	ClassModel() : classIdx(-1), leg(0), pointCount(0), year(0), month(0), day(0),
		timeDecimals(0), hasTotals(false), pursuit(false), copyMs(0), lockMs(0) {}
	int classIdx;
	int leg;              // 0-based leg slot (always 0 in HK)
	int pointCount;       // 1 + number of splits
	// Class data copied in the same lock (V-VM-2), so that a request needs
	// no second lock: the split points (RestModel.h buildSplits), the date
	// of the stage for clock times and the display precision of times.
	std::string className;
	std::string distance;
	std::vector<SplitDef> splitDefs;
	std::vector<CourseDef> courses;
	int year, month, day;
	int timeDecimals;     // 0..3 (kilpparam.laika)
	bool hasTotals;       // multi-stage competition with a time total (V-SRJ-9)
	bool pursuit;         // pursuit start: rows carry the start gap (V-SRJ-9)
	std::vector<ModelRow> rows;
	// Per point: indexes of the ranked rows, best first (ties by bib).
	std::vector<std::vector<int> > order;
	long long copyMs;     // time spent copying (V-VM-10)
	long long lockMs;     // time the program's lock was held (V-SUO-1)
};

// Ranks and gaps of every point, from rankKey (V-VM-3). Rows without a
// key at a point are not ranked there. The rank rule is the program's
// (equal key = previous rank, rankOrdered in RestRank.h); the order of
// equal keys is by bib. gapMs is the difference of the shown times
// (timeMs) to the leader's; the key is not used for it because the relay
// key (jtulos) is a scaled number, not a time.
void computeStandings(ClassModel &m);

// Gives the records of a class (relay: of a class, all legs) to a build.
class ClassSource {
public:
	virtual ~ClassSource() {}
	// Fills m (rows, pointCount = 1 + splits of the class (leg), and the
	// class data) for the given records under the program's lock; records
	// that are no longer in the class are skipped. Returns false if the
	// data cannot be read now (stage change); lockMs = time the lock was
	// held.
	virtual bool copyClass(int classIdx, int leg, const std::vector<int> &records,
		ClassModel &m, long long &lockMs) = 0;
};

struct StoreConfig {
	long long minIntervalMs;   // cache.rebuild_min_interval_ms (250)
	long long staleMaxMs;      // cache.stale_max_ms (1000)
	long long waitMaxMs;       // longest wait for another build (then fail)
	StoreConfig() : minIntervalMs(250), staleMaxMs(1000), waitMaxMs(5000) {}
};

// Build statistics for status/api (V-VM-10, V-KUO-4).
struct StoreStats {
	long long builds;
	long long failures;
	long long staleAnswers;
	long long waits;
	long long totalBuildMs;
	long long maxBuildMs;
	long long totalLockMs;
	long long maxLockMs;
	StoreStats() : builds(0), failures(0), staleAnswers(0), waits(0), totalBuildMs(0),
		maxBuildMs(0), totalLockMs(0), maxLockMs(0) {}
};

// Clock for the store (ms, any epoch); a function pointer so that tests
// can drive time.
typedef long long (*StoreClock)();

class ModelStore {
public:
	// classes x legs model slots, records = record numbers 0..records-1.
	ModelStore(ChangeTracker &changes, int classes, int legs, int records,
		const StoreConfig &cfg, StoreClock clock);
	~ModelStore();

	// Class membership (ModelLoader). -1 = in no class.
	void setMember(int record, int classIdx);
	void clearMembers();
	int memberClass(int record) const;
	void members(int classIdx, std::vector<int> &out) const;

	// The model of class classIdx, leg slot leg (V-VM-4): the current one
	// if up to date, else built now, the previous one (at most staleMaxMs
	// behind) or the result of another thread's build. Empty if the data
	// could not be read (stage change) or the slot is out of range.
	SnapshotRef get(int classIdx, int leg, ClassSource &src);

	// Drops every model (stage change): no reader gets data of the old
	// stage after this returns.
	void dropAll();

	StoreStats stats() const;
	int classSlots() const { return classes_; }
	int legSlots() const { return legs_; }

private:
	ModelStore(const ModelStore &);
	ModelStore &operator=(const ModelStore &);

	struct Slot {
		SnapshotSlot model;
		bool have;
		long long modelVersion;
		bool building;
		long long buildChangedAtMs;   // changedAtMs while a build runs
		long long lastBuildStartMs;
		Slot() : have(false), modelVersion(0), building(false), buildChangedAtMs(0),
			lastBuildStartMs(0) {}
	};

	SnapshotRef build(Slot &s, int classIdx, int leg, ClassSource &src, long long now);

	ChangeTracker &changes_;
	int classes_;
	int legs_;
	StoreConfig cfg_;
	StoreClock clock_;
	Slot *slots_;                           // [classes_ * legs_]

	mutable SpinLock lock_;                 // guards the members below and Slot flags
	std::vector<int> memberOf_;             // [records]
	std::vector<std::set<int> > classMembers_;
	StoreStats stats_;
};

// Per-record look-ups for the loader; each call takes the program's lock
// for that record only (V-VM-15).
class RecordProbe {
public:
	virtual ~RecordProbe() {}
	// Highest record number + 1 now.
	virtual int recordCount() = 0;
	// Class of record d in the active stage, -1 if the record is free or
	// in no class.
	virtual int classOf(int d) = 0;
	// True while a stage change is running (the load waits).
	virtual bool busy() = 0;
};

class ModelLoader {
public:
	ModelLoader(ModelStore &store, ChangeTracker &changes);

	// One round of the background thread: a full scan if the tracker asks
	// for one (start, stage change), otherwise the changed records only.
	// Changes during a full scan stay marked and are handled next round.
	void runOnce(RecordProbe &probe);

	// True after the first full scan, false again during a full scan
	// (requests answer 503 not_ready meanwhile, V-VKA-2).
	bool ready() const { return atomicLoad(const_cast<volatile long *>(&ready_)) != 0; }
	long long fullScans() const { return fullScans_; }

private:
	ModelLoader(const ModelLoader &);
	ModelLoader &operator=(const ModelLoader &);
	ModelStore &store_;
	ChangeTracker &changes_;
	volatile long ready_;
	long long fullScans_;
	std::vector<int> dirty_;
};

#pragma pack(pop)

} // namespace rest

#endif
