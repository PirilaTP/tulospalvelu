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
	ENTRY_OP_COUNT = 5
};

// "dns", "start_time", "badge", "penalties", "runner".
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
	ENTRY_CLEAR = 1     // dns: back to open (DELETE .../dns, POST .../open)
};

struct EntryRequest {
	EntryOp op;
	EntryAction action;
	int bib;
	int leg;                 // relay leg, 1-based; 0 = individual
	bool force;
	bool hasIfMatch;
	std::string ifMatch;     // the If-Match header when hasIfMatch
	EntryRequest() : op(ENTRY_DNS), action(ENTRY_SET), bib(0), leg(0), force(false),
		hasIfMatch(false) {}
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
