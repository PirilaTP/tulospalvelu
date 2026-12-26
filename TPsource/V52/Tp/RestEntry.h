// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// REST API, phase 5 batch 1: the checks every data entry request passes
// before it touches a record (requirements chapter 7 and section 2.5).
// - Rights (V-SYO-10, V-SYO-12): entry.enabled, the operations switched on
//   in entry.operations, the key's own entry_ops and the force right
//   (entry.allow_force and the key's entry_force, decision 152).
// - The link to the main computer (V-SYO-7, V-VKA-1..4, decision 151):
//   the API computer holds a copy of the main computer's data, so an entry
//   is refused when no outgoing link is alive or the peer is in another
//   stage or has another record count.
// - The record ETag and If-Match (V-SYO-5, V-VKA-4 c).
// Pure unit, C++03. Tested in Tests/rest/RestEntryTest.cpp.

#ifndef RESTENTRY_DEFINED
#define RESTENTRY_DEFINED

#include <string>
#include <vector>
#include "RestAtomic.h"
#include "RestAuth.h"
#include "RestConfig.h"

namespace rest {

class JsonWriter;

enum EntryOp {
	ENTRY_DNS = 0,
	ENTRY_START_TIME = 1,
	ENTRY_BADGE = 2,
	ENTRY_PENALTIES = 3,
	ENTRY_RUNNER = 4,
	ENTRY_PENALTY_LAPS = 5,
	ENTRY_OP_COUNT = 6
};

// "dns", "start_time", "badge", "penalties", "runner", "penalty_laps".
const char *entryOpName(EntryOp op);
bool parseEntryOp(const std::string &name, EntryOp &op);

#pragma pack(push, 8)

// Outcome of a check: status 200 = passed, else the error to answer with.
struct EntryCheck {
	int status;
	std::string error;
	std::string message;
	EntryCheck() : status(200) {}
	bool ok() const { return status == 200; }
	static EntryCheck fail(int st, const char *code, const std::string &msg)
	{
		EntryCheck c;
		c.status = st;
		c.error = code;
		c.message = msg;
		return c;
	}
};

// Entry rights of one request, from the matched key (AuthResult).
struct EntryRights {
	RoleSet roles;                  // expanded roles
	std::vector<std::string> ops;   // the key's entry_ops; empty = no limit
	bool force;                     // the key's entry_force
	EntryRights() : roles(0), force(false) {}
};

// V-SYO-10 and V-SYO-12, in this order:
// - entry.enabled off: 403 entry_disabled;
// - no entry role: 403 forbidden;
// - operation not in entry.operations or not in the key's entry_ops:
//   403 operation_not_allowed;
// - force requested without entry.allow_force or the key's entry_force:
//   403 force_not_allowed.
EntryCheck checkEntryRights(const EntryConfig &cfg, const EntryRights &rights, EntryOp op,
	bool forceRequested);

// One data transfer link of the program (yhteys<n> in laskenta.cfg) as
// the adapter sees it at the time of the request.
struct LinkSample {
	int index;               // 1-based link number
	std::string type;        // udp, tcp, tcp-server, tcp-xml, serial, ...
	std::string target;      // peer address and port, or ""
	bool open;               // the port is open (and a TCP link connected)
	bool sends;              // the program sends its changes over this link
	bool receives;           // the program accepts changes from this link
	// The link carries every message class: not XML, a log or import
	// link, and not limited to the clock or to card codes (V-VKA-5).
	bool full;
	int queued;              // messages waiting to be sent or acknowledged
	long long sent;          // messages sent and acknowledged since the start
	long long heardAgoMs;    // since the last frame or ack from the peer; -1 = never
	int peerStage;           // stage in the peer's opening message; -1 = none yet
	int peerRecords;         // record count in it; -1 = none yet
	bool refused;            // the program refused the peer's opening message
	LinkSample() : index(0), open(false), sends(false), receives(false), full(true), queued(0),
		sent(0), heardAgoMs(-1), peerStage(-1), peerRecords(-1), refused(false) {}
};

struct LinkContext {
	bool primary;            // entry.source = primary: no upstream to check
	int ownStage;            // 1-based; 0 = do not compare stages (relay)
	int ownRecords;          // record count of KILP.DAT
	long long maxStaleMs;    // entry.max_stale_s * 1000
	LinkContext() : primary(false), ownStage(0), ownRecords(0), maxStaleMs(5000) {}
};

struct LinkVerdict {
	EntryCheck check;        // 200 or 503 stale_replica / stage_mismatch
	bool connected;          // for GET /api/v1/ping (V-SYO-23)
	int link;                // index of a link that passed; 0 = none
	LinkVerdict() : connected(false), link(0) {}
};

// Decision 151. A link counts when it is open, the program sends over it
// and it carries every message class. It is in step when the peer's opening message, if one has come, was
// accepted and gives the same stage and record count. It is alive when
// the peer has been heard at least once and, if anything waits in the
// queue, within maxStaleMs: the protocol has no keep-alive message, so an
// idle link with an empty queue stays alive. One link that counts, is in
// step and is alive passes. Otherwise 503 stage_mismatch if a counting
// link is out of step, else 503 stale_replica.
LinkVerdict judgeLinks(const std::vector<LinkSample> &links, const LinkContext &c);

// "connections": [...] of GET /api/v1/status/connections (V-STA-4).
void writeConnections(JsonWriter &w, const std::vector<LinkSample> &links);

// Phase 5 batch 2: one entry on one record, done by the adapter under the
// program's lock (V-VKA-4, V-ARK-6: lock -> GETREC -> change -> tallenna).
enum EntryAction {
	ENTRY_SET = 0,      // dns: mark not started
	ENTRY_CLEAR = 1,    // dns: back to open (DELETE .../dns, POST .../open)
	ENTRY_READ = 2      // start_time: read only (GET .../start-time)
};

struct EntryRequest {
	EntryOp op;
	EntryAction action;
	int bib;
	int leg;                 // relay leg, 1-based; 0 = individual
	bool force;
	bool hasIfMatch;
	std::string ifMatch;     // the If-Match header when hasIfMatch
	long long startMs;       // start_time ENTRY_SET: the new start, ms of the day
	long long card;          // badge: the new card number
	int slot;                // badge: 0 = first card, 1 = second card
	int rental;              // badge: 1 rental, 0 own card, -1 keep as it is
	int shooting;            // penalties: 0 = the whole table, 1.. = one shooting
	std::string shootings;   // penalties ENTRY_SET: '0'..'9' or '-' per shooting;
	                         // one character with shooting > 0
	int laps;                // penalty_laps ENTRY_SET: laps to add; negative takes
	                         // earlier laps off (batch 7)
	// runner: the fields given; a missing one is kept (V-SYO-19)
	bool hasFirstName, hasLastName, hasClub, hasLicense;
	std::string firstName, lastName, club;  // UTF-8
	long long license;       // 0 = none
	EntryRequest() : op(ENTRY_DNS), action(ENTRY_SET), bib(0), leg(0), force(false),
		hasIfMatch(false), startMs(-1), card(0), slot(0), rental(-1), shooting(0), laps(0),
		hasFirstName(false), hasLastName(false), hasClub(false), hasLicense(false), license(0) {}
};

// Runner of a relay leg before and after a runner request (batch 6).
struct RunnerInfo {
	std::string firstName, lastName, club;  // UTF-8, as the program shows them
	long long license;       // 0 = none
	RunnerInfo() : license(0) {}
};

struct EntryRunner {
	RunnerInfo before, after;
};

// Shooting penalties of a competitor or a relay leg (batch 5).
// Shootings in the program's form: one character per shooting, '0'..'9'
// misses or '-' not yet recorded.
struct EntryPenalties {
	int support;             // PENALTIES_*
	int maxMisses;
	std::string shootings;   // after the request
	std::string previous;    // before the request
	EntryPenalties() : support(0), maxMisses(9) {}
};

// Where the program keeps the count of skied penalty laps (batch 7).
enum LapStore {
	LAPS_LOCAL_LOG = 0,      // individual: the lap log SakkoKierr.txt of this
	                         // computer (HkKisaWin penalty loop window, H-183);
	                         // not in the record and not sent to other computers
	LAPS_RECORD = 1          // relay: the counter ampsakot[LSAKOT] of the leg in
	                         // the record; saved and sent like any change
};

// Penalty laps of a competitor or a relay leg (batch 7).
struct EntryLaps {
	int store;               // LapStore
	int skied;               // after the request
	int previous;            // before the request
	EntryLaps() : store(LAPS_LOCAL_LOG), skied(0), previous(0) {}
};

// Card of a competitor or a relay runner after a badge request (batch 4).
struct EntryBadge {
	long long card;          // card in the slot after the request; 0 = none
	bool rental;
	long long previousCard;  // before the request; 0 = none
	bool previousRental;
	bool readoutKept;        // force over readout_exists: the read data stays (V-SYO-15)
	int holder;              // 409 card_in_use: bib of the holder
	int holderLeg;           // and its leg in a relay; 0 = individual
	std::vector<int> stages; // individual: changed stages, 1-based
	EntryBadge() : card(0), rental(false), previousCard(0), previousRental(false),
		readoutKept(false), holder(0), holderLeg(0) {}
};

// Start time of a competitor in the active stage (batch 3, GET and PUT
// .../start-time). Times are ms of the day; -1 = none.
struct EntryStart {
	bool interval;           // interval start in this stage (V-SYO-3a)
	bool gate;               // start gate or start punch (hiihtolahto)
	long long drawnMs;       // drawn start (tlahto)
	long long actualMs;      // actual start (va[0]); -1 = none
	long long previousMs;    // PUT: the drawn start before the request
	bool api;                // the drawn start was set through the API (V-SYO-3b)
	EntryStart() : interval(false), gate(false), drawnMs(-1), actualMs(-1), previousMs(-1),
		api(false) {}
};

struct EntryOutcome {
	EntryCheck check;        // 200, or the error (a 409 keeps the record fields)
	bool found;              // the record exists: name and status are set
	std::string name;        // UTF-8
	std::string status;      // status code after the request: "E", "-", ...
	bool changed;
	std::string oldValue;    // as written to the audit log
	std::string newValue;
	std::string message;     // for the answer (the DNS contract's message)
	std::string etag;        // record ETag after the request; "" = none
	EntryStart start;        // start_time only
	EntryBadge badge;        // badge only
	EntryPenalties penalties; // penalties only
	EntryRunner runner;      // runner only
	EntryLaps laps;          // penalty_laps only; penalties holds the shootings
	EntryOutcome() : found(false), changed(false) {}
};

// What decides a DNS request (V-SYO-1, -2, -4, -22, -25; K27): the status
// of the competitor or leg in the active stage and the signs that it has
// started.
struct DnsFacts {
	char status;             // '-' open, 'E' not started, other: decided
	bool finish;             // finish time or result
	bool splits;             // a split time
	bool started;            // an actual start time that differs from the drawn one
	bool cardRead;           // the card has been read
	DnsFacts() : status('-'), finish(false), splits(false), started(false), cardRead(false) {}
};

struct DnsDecision {
	EntryCheck check;        // 200, or 409 state_conflict
	bool change;             // set newStatus and save
	char newStatus;
	std::string message;     // Finnish, as in the DNS contract (decision 149)
	DnsDecision() : change(false), newStatus('-') {}
};

// ENTRY_SET: 'E' already -> 200 unchanged; open (status '-' and no finish,
// split, actual start or read card) -> 'E'; otherwise 409 state_conflict,
// or 'E' with force. ENTRY_CLEAR: '-' already -> 200 unchanged; 'E' -> '-'
// always (K27); any other status -> 409 (force does not reopen a decided
// status).
DnsDecision decideDns(EntryAction action, const DnsFacts &f, bool force);

// Common fields of an entry body: {"reason": "...", "force": true}. An
// empty body is allowed (the DNS app sends none). 400 invalid_body for
// invalid JSON, a body that is not an object, a wrong type, an unknown
// member or a reason over 200 bytes. extraMembers: other allowed member
// names, NULL-terminated, or NULL.
struct EntryBody {
	std::string reason;
	bool force;
	EntryBody() : force(false) {}
};
EntryCheck parseEntryBody(const std::string &body, const char *const *extraMembers,
	EntryBody &out);

// POST /api/v1/dns (V-SYO-11): {"entries": [101, {"bib": 12, "leg": 2}],
// "reason": "..."}. A number is a bib; a leg is required in a relay and
// not allowed in an individual competition. 400 invalid_body for a wrong
// form or a duplicate, 422 too_many_entries over maxEntries.
struct DnsBatchItem {
	int bib;
	int leg;
	DnsBatchItem() : bib(0), leg(0) {}
};
EntryCheck parseDnsBatch(const std::string &body, bool relay, size_t maxEntries,
	std::vector<DnsBatchItem> &items, EntryBody &common);

// Batch 3: new start time (V-SYO-3, -3a, -3b, -4).
//
// What decides a start time request, in the units of the record (times
// relative to the program's base time; the adapter converts). Finish and
// split times are stored from the start, so a new start shifts them; the
// request keeps their clock times, as the program's competitor dialog
// does for the finish time.
struct StartFacts {
	char status;             // '-' open, other: decided or not started
	bool interval;           // interval start in this stage (V-SYO-3a)
	bool gate;               // the actual start comes from a gate or a punch
	bool hasDrawn;
	long long drawn;         // drawn start
	bool hasActual;
	long long actual;        // actual start; with gate == false the same as drawn
	bool hasTimes;
	long long minTime;       // smallest finish or split time (from the start)
	StartFacts() : status('-'), interval(false), gate(false), hasDrawn(false), drawn(0),
		hasActual(false), actual(0), hasTimes(false), minTime(0) {}
};

struct StartDecision {
	EntryCheck check;        // 200, 409 or 422
	bool change;             // store newStart as the drawn start
	bool setActual;          // and as the actual start
	long long shift;         // subtract from every finish and split time
	StartDecision() : change(false), setActual(false), shift(0) {}
};

// In this order:
// - not an interval start: 422 not_interval_start (force does not help);
// - status other than '-': 409 state_conflict (reopen first; force does
//   not help);
// - an actual start that differs from the drawn one (gate): 409
//   actual_start_exists, unless force (K23: the latest start wins, so
//   both are then replaced);
// - the same start again: 200 without a change;
// - a finish or split time that would not come after the new start:
//   409 time_conflict (force does not help: the time would be negative).
// Without a gate the actual start follows the drawn one; with a gate it
// is replaced only when it was the same as the drawn one or with force.
// dayMs is the length of a day in the record's units, for the shift over
// midnight.
StartDecision decideStart(const StartFacts &f, long long newStart, bool force, long long dayMs);

// "13:42:30", "9:05:00" or with 1..3 decimals ("13:42:30.5"): ms of the
// day. False for anything else (hours 0..23, minutes and seconds 0..59).
bool parseClockTime(const std::string &s, long long &msOfDay);
// "13:42:30", decimals only when needed ("13:42:30.25").
std::string formatClockTime(long long msOfDay);

// PUT .../start-time: {"start": "13:42:30", "reason": "...", "force": false}.
// 400 invalid_body without a valid start (null is not allowed: the API
// does not clear a start time).
EntryCheck parseStartBody(const std::string &body, EntryBody &common, long long &startMs);

// Batch 4: card change (V-SYO-13, -14, -15).
//
// PUT .../badge: {"card": 2045678, "slot": 0, "rental": false, "reason":
// "...", "force": false}. card 1..2147483647 as the program stores and
// shows it; slot 0 or 1 (default 0); rental optional (missing = keep).
// 400 invalid_body otherwise.
EntryCheck parseBadgeBody(const std::string &body, EntryBody &common, long long &card, int &slot,
	int &rental);

struct BadgeFacts {
	bool slotAllowed;        // slot 1 needs two cards in the competition (kaksibadge)
	long long current;       // card now in the slot; 0 = none
	bool currentRental;
	int holder;              // another competitor or team, or this team on another
	int holderLeg;           // leg, that has the card; holder 0 = nobody
	bool readout;            // a card has been read for this competitor or runner
	BadgeFacts() : slotAllowed(true), current(0), currentRental(false), holder(0), holderLeg(0),
		readout(false) {}
};

struct BadgeDecision {
	EntryCheck check;        // 200, 409 or 422
	bool change;
	bool readoutKept;
	BadgeDecision() : change(false), readoutKept(false) {}
};

// In this order:
// - slot 1 without two cards: 422 second_card_not_used;
// - the card is held by someone else: 409 card_in_use (force does not
//   help: free the card from its holder first, V-SYO-14);
// - the same card and rental again: 200 without a change;
// - a card has been read: 409 readout_exists, unless force; with force the
//   read data stays with the competitor (readoutKept, V-SYO-15).
// rental: 1, 0 or -1 (keep).
BadgeDecision decideBadge(const BadgeFacts &f, long long card, int rental, bool force);

// Batch 5: shooting penalties (V-SYO-16, -17, -18).

enum PenaltySupport {
	PENALTIES_OK = 0,
	PENALTIES_NOT_USED = 1,      // no shooting penalties in the competition or class
	PENALTIES_UNSUPPORTED = 2    // another penalty type than biathlon (asakkolaji > 1, ...)
};

// PUT .../penalties: {"shootings": [1, 0, 2, null]}; null = not recorded.
// Each item an integer 0..99 or null, at most 16 items; the count and the
// range are checked against the competition by decidePenalties (422).
// shootings gets '0'..'9', '-', or '?' for a number over 9. 400
// invalid_body otherwise.
EntryCheck parsePenaltiesBody(const std::string &body, EntryBody &common, std::string &shootings);

// PUT .../penalties/{n}: {"misses": 2} or {"misses": null}.
EntryCheck parseMissesBody(const std::string &body, EntryBody &common, std::string &shooting);

struct PenaltyFacts {
	int support;             // PENALTIES_*
	int count;               // shootings of the class or leg
	int maxMisses;           // per shooting
	std::string current;     // count characters
	PenaltyFacts() : support(PENALTIES_OK), count(0), maxMisses(9) {}
};

struct PenaltyDecision {
	EntryCheck check;        // 200 or 422
	bool change;
	std::string shootings;   // the new table, count characters
	PenaltyDecision() : change(false) {}
};

// In this order: 422 penalties_not_used, 422 unsupported_penalty_type;
// 422 invalid_penalty for a shooting number outside 1..count, a table of
// another length than count, or misses over maxMisses; the same values
// again: 200 without a change. shooting 0 = the whole table.
PenaltyDecision decidePenalties(const PenaltyFacts &f, int shooting, const std::string &values);

// '1', '0', '2', '-' -> [1, 0, 2, null] into the writer.
void writePenaltyArray(JsonWriter &w, const std::string &shootings);

// Sum of the recorded misses.
int penaltyTotal(const std::string &shootings);

// Batch 7: penalty laps (V-SYO-26..29).

enum { MAX_LAPS_PER_ENTRY = 20, MAX_LAPS_SKIED = 99 };

// POST .../penalty-laps: {"laps": 1}; laps an integer -20..20 other than
// 0, a negative number takes earlier laps off. 400 invalid_body otherwise.
EntryCheck parsePenaltyLapsBody(const std::string &body, EntryBody &common, int &laps);

struct LapDecision {
	EntryCheck check;        // 200 or 422
	bool change;
	int skied;               // the new count
	LapDecision() : change(false), skied(0) {}
};

// In this order: 422 penalties_not_used and unsupported_penalty_type as
// decidePenalties (f: the shootings of the class or leg); 422 invalid_laps
// when skied + add would be below 0 or over MAX_LAPS_SKIED. More laps than
// recorded misses are allowed: a miss can still be corrected afterwards,
// and the open count then shows a negative number.
LapDecision decidePenaltyLaps(const PenaltyFacts &f, int skied, int add);

// One row of GET /api/v1/penalties: a competitor, or a leg of a team.
struct PenaltyRow {
	int bib;
	int leg;                 // relay leg, 1-based; 0 = individual
	std::string name;        // UTF-8
	std::string className;   // UTF-8
	std::string status;      // status code: "-", "E", "H", ...
	std::string shootings;   // '0'..'9' or '-' per shooting
	int skied;               // penalty laps skied
	PenaltyRow() : bib(0), leg(0), skied(0) {}
};

enum PenaltyListFilter {
	PENALTY_LIST_RECORDED = 0,   // a shooting or a lap recorded (default)
	PENALTY_LIST_OPEN = 1,       // laps still to ski (misses > laps skied)
	PENALTY_LIST_ALL = 2         // every competitor or leg with shootings
};

// "recorded", "open", "all".
bool parsePenaltyListFilter(const std::string &s, int &filter);
bool penaltyRowListed(const PenaltyRow &r, int filter);
// {"bib", "leg"?, "name", "class", "status", "shootings", "total",
// "laps_skied", "laps_open"} into the writer.
void writePenaltyRow(JsonWriter &w, const PenaltyRow &r, bool relay);
// "local_log" or "record".
const char *lapStoreName(int store);

// Batch 6: runner of a relay leg (V-SYO-19, -20, -21).

// PUT .../runner: {"first_name": "Matti", "last_name": "Meikalainen",
// "license": 123456, "club": "KyS"}. At least one of the four; a missing
// or null field is kept. last_name not empty; license 0..2147483647 (0 =
// none); club "" clears it. Fills the has* fields of r. 400 invalid_body
// otherwise.
EntryCheck parseRunnerBody(const std::string &body, EntryBody &common, EntryRequest &r);

// UTF-8 -> cp1252 bytes. False for a character outside cp1252, a control
// character, or one of the bytes 0x82 0x84 0x86 0x8E 0x94 0x99 0x9A that
// the program reads back as another letter (oemtoansi, when char is
// unsigned as in the bcc32 build).
bool runnerCp1252(const std::string &utf8, std::string &out);

// The stored name "Last|First" (osrec::setNimi) in the program's
// encoding: cp1252, or UTF-8 when utf8 (kilpparam.chars '8'). 422
// unsupported_characters for '|', a control character or a character the
// encoding cannot hold; 422 too_long when it does not fit nameBytes
// (OSNIMIL) the way setNimi stores it, or the club (UTF-8) clubBytes
// (OSSEURAL). Nothing is cut or converted silently (V-SYO-20).
// lastRaw / firstRaw: that part is already in the stored form (the part
// of the record that the request does not change) and is taken as is.
EntryCheck runnerName(const std::string &last, bool lastRaw, const std::string &first, bool firstRaw,
	bool utf8, int nameBytes, std::string &stored);
EntryCheck runnerClub(const std::string &club, int clubBytes);

// A start time set through the API that later changed from another source
// (V-SYO-3b): the adapter queues it on the save path and the service
// writes it to the audit log.
struct StartOverride {
	long long atMs;          // ms since 1970 UTC
	int bib;
	long long apiMs;         // the start the API set, ms of the day
	long long newMs;         // the new start, ms of the day; -1 = cleared
	StartOverride() : atMs(0), bib(0), apiMs(-1), newMs(-1) {}
};

// Which records have a start time set through the API, and the overrides
// waiting for the audit log. Fixed size, no allocation under the lock: the
// save path calls it under the program's locks. When full, the oldest
// note is forgotten (that override is then not reported). Thread safe.
class StartSources {
public:
	enum { CAPACITY = 2048, PENDING = 256 };
	StartSources();
	// The API stored start on record in stage.
	void noteApi(int record, int stage, long long start);
	// The current start of record is the one the API set.
	bool isApi(int record, int stage, long long start) const;
	// The start of record changed from oldStart by another source: true if
	// the API had set oldStart. The note of the record is dropped.
	bool takeApi(int record, int stage, long long oldStart);
	// Queues an override; dropped (and counted) when PENDING are waiting.
	void addOverride(const StartOverride &o);
	// Appends the waiting overrides to out, oldest first, and empties the
	// queue. Allocates only outside the lock.
	void drain(std::vector<StartOverride> &out);
	// Stage change: forgets every note (the queue is kept).
	void reset();
	size_t size() const;
	long long dropped() const;
private:
	StartSources(const StartSources &);
	StartSources &operator=(const StartSources &);
	struct Note {
		int record;          // 0 = free
		int stage;
		long long start;
	};
	int find(int record, int stage) const;
	mutable SpinLock lock_;
	Note notes_[CAPACITY];
	size_t next_;            // slot to overwrite when full
	StartOverride pending_[PENDING];
	size_t pendingCount_;
	long long dropped_;
};

#pragma pack(pop)

// ETag of a record for If-Match (V-SYO-5): derived from the stored bytes
// of the record, so it changes with any change from any source.
std::string recordEtag(const std::string &recordBytes);

// If-Match against the record's current ETag. Missing header: passes
// unless required (428 precondition_required). "*" passes. A weak tag
// never matches (RFC 9110 strong comparison). No match: 412
// precondition_failed.
EntryCheck checkIfMatch(const std::string *ifMatch, const std::string &etag, bool required);

} // namespace rest

#endif
