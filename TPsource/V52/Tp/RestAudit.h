// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// REST API, phase 5 batch 1: audit log of data entry (V-SYO-8, decision
// 150). Every entry request that passed authentication and the role check
// gets one entry: time, the key's client_id and the client address, the
// operation and its target, old and new value, reason and outcome. The
// entries go as JSON lines to a file with a size limit and one backup
// (entry.audit_file, default restapi-audit.log in the competition folder),
// and the latest ones stay in memory for GET /api/v1/audit. The key itself
// is never written. Not thread safe: RestService calls it under its lock.
// Pure unit, C++03. Tested in Tests/rest/RestAuditTest.cpp.

#ifndef RESTAUDIT_DEFINED
#define RESTAUDIT_DEFINED

#include <deque>
#include <string>
#include <vector>
#include "RestLog.h"

namespace rest {

class JsonWriter;

#pragma pack(push, 8)

struct AuditEntry {
	long long seq;              // set by AuditLog::add, 1, 2, ...
	long long timeMs;           // ms since 1970 UTC
	std::string clientId;       // the key's client_id; "" = anonymous
	std::string client;         // client address (V-SEC-5)
	std::string operation;      // dns, open, start_time, badge, penalties, runner
	std::string method;         // HTTP method and path of the request
	std::string path;
	int bib;                    // competitor or team; 0 = none (batch request)
	int leg;                    // relay leg, 1-based; 0 = none
	std::string oldValue;       // as the API shows it; "" = not read
	std::string newValue;
	std::string reason;
	bool force;
	bool changed;
	int status;                 // HTTP status of the answer
	std::string result;         // "ok" or the error code
	AuditEntry() : seq(0), timeMs(0), bib(0), leg(0), force(false), changed(false), status(0) {}
};

class AuditLog {
public:
	explicit AuditLog(size_t keep = 1000);
	// Opens the file (appending); "" = memory only. False if it cannot be
	// opened; the entries are then kept in memory only.
	bool open(const std::string &path, long maxBytes);
	void close() { file_.close(); }
	bool fileOpen() const { return file_.isOpen(); }
	const std::string &path() const { return file_.path(); }
	// Gives the entry the next seq, writes its line and keeps it in memory.
	// Returns the seq.
	long long add(const AuditEntry &e, int utcOffsetMin);
	// since > 0: entries after seq since, oldest first, at most limit.
	// since <= 0: the latest limit entries, oldest first.
	std::vector<AuditEntry> query(long long since, size_t limit) const;
	long long lastSeq() const { return seq_; }
	size_t size() const { return entries_.size(); }
	// One entry as a JSON object (the same fields as the file line).
	static void writeEntry(JsonWriter &w, const AuditEntry &e, int utcOffsetMin);
private:
	size_t keep_;
	long long seq_;
	std::deque<AuditEntry> entries_;
	LogFile file_;
};

#pragma pack(pop)

} // namespace rest

#endif
