// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

#include <stdio.h>
#include "RestEntry.h"
#include "RestHash.h"
#include "RestJson.h"

namespace rest {

static const char *const OP_NAMES[ENTRY_OP_COUNT] = { "dns", "start_time", "badge", "penalties", "runner" };

const char *entryOpName(EntryOp op)
{
	return op >= 0 && op < ENTRY_OP_COUNT ? OP_NAMES[op] : "";
}

bool parseEntryOp(const std::string &name, EntryOp &op)
{
	for (int i = 0; i < ENTRY_OP_COUNT; i++)
		if (name == OP_NAMES[i]) {
			op = (EntryOp)i;
			return true;
		}
	return false;
}

static bool listed(const std::vector<std::string> &list, const char *name)
{
	for (size_t i = 0; i < list.size(); i++)
		if (list[i] == name)
			return true;
	return false;
}

EntryCheck checkEntryRights(const EntryConfig &cfg, const EntryRights &rights, EntryOp op,
	bool forceRequested)
{
	const char *name = entryOpName(op);
	if (!cfg.enabled)
		return EntryCheck::fail(403, "entry_disabled", "Data entry is switched off (entry.enabled).");
	if (!(rights.roles & ROLE_ENTRY))
		return EntryCheck::fail(403, "forbidden", "The key's roles do not allow this operation.");
	if (!listed(cfg.operations, name))
		return EntryCheck::fail(403, "operation_not_allowed",
			std::string("The operation ") + name + " is switched off (entry.operations).");
	if (!rights.ops.empty() && !listed(rights.ops, name))
		return EntryCheck::fail(403, "operation_not_allowed",
			std::string("The key does not allow the operation ") + name + ".");
	if (forceRequested && !cfg.allowForce)
		return EntryCheck::fail(403, "force_not_allowed", "force is switched off (entry.allow_force).");
	if (forceRequested && !rights.force)
		return EntryCheck::fail(403, "force_not_allowed", "The key does not allow force.");
	return EntryCheck();
}

static std::string num(long long v)
{
	char b[24];
	sprintf(b, "%lld", v);
	return b;
}

static bool inStep(const LinkSample &l, const LinkContext &c)
{
	if (l.refused)
		return false;
	if (l.peerStage >= 0 && c.ownStage > 0 && l.peerStage != c.ownStage)
		return false;
	if (l.peerRecords >= 0 && l.peerRecords != c.ownRecords)
		return false;
	return true;
}

static bool alive(const LinkSample &l, const LinkContext &c)
{
	if (l.heardAgoMs < 0)
		return false;
	return l.queued <= 0 || l.heardAgoMs <= c.maxStaleMs;
}

LinkVerdict judgeLinks(const std::vector<LinkSample> &links, const LinkContext &c)
{
	LinkVerdict v;
	if (c.primary) {
		v.connected = true;
		return v;
	}
	const LinkSample *mismatch = 0;
	const LinkSample *silent = 0;
	bool any = false;
	for (size_t i = 0; i < links.size(); i++) {
		const LinkSample &l = links[i];
		if (!l.open || !l.sends || !l.full)
			continue;
		any = true;
		if (!inStep(l, c)) {
			if (!mismatch)
				mismatch = &l;
			continue;
		}
		if (!alive(l, c)) {
			if (!silent)
				silent = &l;
			continue;
		}
		v.connected = true;
		v.link = l.index;
		return v;
	}
	if (!any) {
		v.check = EntryCheck::fail(503, "stale_replica",
			"No open link sends every change to the main computer.");
	}
	else if (mismatch) {
		std::string m = "Link " + num(mismatch->index) + ": ";
		if (mismatch->refused)
			m += "the program refused the peer's opening message";
		else if (mismatch->peerStage >= 0 && c.ownStage > 0 && mismatch->peerStage != c.ownStage)
			m += "the peer is in stage " + num(mismatch->peerStage) + ", this computer in stage " +
				num(c.ownStage);
		else
			m += "the peer has " + num(mismatch->peerRecords) + " records, this computer " +
				num(c.ownRecords);
		v.check = EntryCheck::fail(503, "stage_mismatch", m + ".");
	}
	else {
		std::string m = "Link " + num(silent->index) + ": ";
		if (silent->heardAgoMs < 0)
			m += "nothing has been received from the main computer yet.";
		else
			m += num(silent->queued) + " messages wait and the main computer was last heard " +
				num(silent->heardAgoMs / 1000) + " s ago.";
		v.check = EntryCheck::fail(503, "stale_replica", m);
	}
	return v;
}

void writeConnections(JsonWriter &w, const std::vector<LinkSample> &links)
{
	w.key("connections").beginArray();
	for (size_t i = 0; i < links.size(); i++) {
		const LinkSample &l = links[i];
		w.beginObject()
			.field("index", l.index)
			.field("type", l.type)
			.field("target", l.target)
			.field("direction", l.sends && l.receives ? "both" : l.sends ? "out" : "in")
			.field("state", l.open ? "open" : "closed")
			.field("queued", l.queued)
			.field("sent", l.sent)
			.field("full", l.full);
		if (l.heardAgoMs >= 0)
			w.field("heard_age_s", (long long)(l.heardAgoMs / 1000));
		else
			w.fieldNull("heard_age_s");
		if (l.peerStage >= 0)
			w.field("peer_stage", l.peerStage);
		else
			w.fieldNull("peer_stage");
		if (l.peerRecords >= 0)
			w.field("peer_records", l.peerRecords);
		else
			w.fieldNull("peer_records");
		w.field("refused", l.refused);
		w.endObject();
	}
	w.endArray();
}

std::string recordEtag(const std::string &recordBytes)
{
	return "\"r" + toHex(sha256(recordBytes)).substr(0, 32) + "\"";
}

static std::string trimmed(const std::string &s)
{
	size_t b = s.find_first_not_of(" \t");
	if (b == std::string::npos)
		return std::string();
	size_t e = s.find_last_not_of(" \t");
	return s.substr(b, e - b + 1);
}

EntryCheck checkIfMatch(const std::string *ifMatch, const std::string &etag, bool required)
{
	if (!ifMatch) {
		if (required)
			return EntryCheck::fail(428, "precondition_required",
				"This operation needs the record's ETag in If-Match.");
		return EntryCheck();
	}
	const std::string &h = *ifMatch;
	size_t pos = 0;
	while (pos <= h.size()) {
		size_t comma = h.find(',', pos);
		if (comma == std::string::npos)
			comma = h.size();
		std::string item = trimmed(h.substr(pos, comma - pos));
		if (item == "*" || (!item.empty() && item == etag))
			return EntryCheck();
		pos = comma + 1;
	}
	return EntryCheck::fail(412, "precondition_failed",
		"The record has changed; read it again and retry.");
}

} // namespace rest
