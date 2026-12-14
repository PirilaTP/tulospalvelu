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
