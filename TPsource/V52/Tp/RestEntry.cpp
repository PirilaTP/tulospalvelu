// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

#include <stdio.h>
#include "RestEntry.h"
#include "RestHash.h"
#include "RestJson.h"
#include "RestJsonReader.h"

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

// ---------------------------------------------------------------------
// DNS (batch 2). The messages are Finnish UTF-8 as in the DNS app's
// contract (webadmin/API.md of the poc branch); written with escapes to
// keep the source ASCII. A string is split after an escape so that the
// next letter is not read as a hex digit.

#define FI_AE "\xC3\xA4"   // a with diaeresis
#define FI_OE "\xC3\xB6"   // o with diaeresis

static std::string statusName(char s)
{
	const char *n;
	switch (s) {
		case '-': n = "Avoin"; break;
		case 'T': n = "Tark."; break;
		case 'I': n = "Hyl.es."; break;
		case 'O': n = "Ohit."; break;
		case 'K': n = "Kesk."; break;
		case 'H': n = "Hyl."; break;
		case 'E': n = "Ei l" FI_AE "ht."; break;
		case 'P': n = "Poissa"; break;
		case 'X': n = "Ei aikaa"; break;
		case 'V': n = "Virhe"; break;
		case 'M': n = "Puuttuu"; break;
		default: n = 0;
	}
	std::string r = "\"";
	if (n)
		r += n;
	else
		r += s;
	r += "\" (";
	r += s;
	r += ")";
	return r;
}

DnsDecision decideDns(EntryAction action, const DnsFacts &f, bool force)
{
	DnsDecision d;
	if (action == ENTRY_SET) {
		if (f.status == 'E') {
			d.message = "Oli jo merkitty ei l" FI_AE "hteneeksi (DNS)";
			return d;
		}
		std::string why;
		if (f.status != '-')
			why = "kilpailijan nykyinen tila on " + statusName(f.status);
		else if (f.finish)
			why = "kilpailijalla on maaliaika";
		else if (f.splits)
			why = "kilpailijalla on v" FI_AE "liaika";
		else if (f.started)
			why = "kilpailijalla on toteutunut l" FI_AE "ht" FI_OE "aika";
		else if (f.cardRead)
			why = "kilpailijan kortti on luettu";
		if (!why.empty() && !force) {
			d.check = EntryCheck::fail(409, "state_conflict",
				"Ei voitu merkit" FI_AE " ei l" FI_AE "hteneeksi: " + why);
			d.message = d.check.message;
			return d;
		}
		d.change = true;
		d.newStatus = 'E';
		if (why.empty())
			d.message = "Merkitty ei l" FI_AE "hteneeksi (DNS)";
		else
			d.message = "Merkitty ei l" FI_AE "hteneeksi (DNS, pakotettu: " + why + ")";
		return d;
	}
	if (f.status == '-') {
		d.message = "Oli jo avoin";
		return d;
	}
	if (f.status != 'E') {
		d.check = EntryCheck::fail(409, "state_conflict",
			"Ei voitu palauttaa avoimeksi: kilpailijan nykyinen tila on " + statusName(f.status));
		d.message = d.check.message;
		return d;
	}
	d.change = true;
	d.newStatus = '-';
	d.message = "Palautettu avoimeksi";
	return d;
}

#undef FI_AE
#undef FI_OE

static const size_t MAX_REASON = 200;

static bool allowedMember(const std::string &k, const char *const *extra)
{
	if (k == "reason" || k == "force")
		return true;
	for (; extra && *extra; extra++)
		if (k == *extra)
			return true;
	return false;
}

// The common members of an object; doc must stay alive while root is used.
static EntryCheck commonMembers(const JsonRef &root, const char *const *extra, EntryBody &out)
{
	if (!root.isObject())
		return EntryCheck::fail(400, "invalid_body", "The body must be a JSON object.");
	for (size_t i = 0; i < root.size(); i++)
		if (!allowedMember(root.keyAt(i), extra))
			return EntryCheck::fail(400, "invalid_body", "Unknown member " + root.keyAt(i) + ".");
	JsonRef r = root.member("reason");
	if (r.exists() && !r.isNull()) {
		if (!r.isString())
			return EntryCheck::fail(400, "invalid_body", "reason must be a string.");
		if (r.asString().size() > MAX_REASON)
			return EntryCheck::fail(400, "invalid_body", "reason is longer than 200 bytes.");
		out.reason = r.asString();
	}
	JsonRef f = root.member("force");
	if (f.exists() && !f.isNull()) {
		if (!f.isBool())
			return EntryCheck::fail(400, "invalid_body", "force must be true or false.");
		out.force = f.asBool();
	}
	return EntryCheck();
}

static bool blank(const std::string &s)
{
	return s.find_first_not_of(" \t\r\n") == std::string::npos;
}

EntryCheck parseEntryBody(const std::string &body, const char *const *extraMembers,
	EntryBody &out)
{
	out = EntryBody();
	if (blank(body))
		return EntryCheck();
	JsonDocument doc;
	if (!doc.parse(body))
		return EntryCheck::fail(400, "invalid_body", "The body is not valid JSON: " + doc.error());
	return commonMembers(doc.root(), extraMembers, out);
}

static bool positiveInt(const JsonRef &v, int max, int &out)
{
	long long n;
	if (!v.isNumber() || !v.asInteger(n) || n < 1 || n > max)
		return false;
	out = (int)n;
	return true;
}

EntryCheck parseDnsBatch(const std::string &body, bool relay, size_t maxEntries,
	std::vector<DnsBatchItem> &items, EntryBody &common)
{
	items.clear();
	common = EntryBody();
	JsonDocument doc;
	if (blank(body) || !doc.parse(body))
		return EntryCheck::fail(400, "invalid_body", "The body must be a JSON object with entries.");
	static const char *const extra[] = { "entries", 0 };
	JsonRef root = doc.root();
	EntryCheck c = commonMembers(root, extra, common);
	if (!c.ok())
		return c;
	JsonRef list = root.member("entries");
	if (!list.isArray() || list.size() == 0)
		return EntryCheck::fail(400, "invalid_body", "entries must be a non-empty array.");
	if (list.size() > maxEntries)
		return EntryCheck::fail(422, "too_many_entries",
			"At most " + num((long long)maxEntries) + " entries in one request.");
	for (size_t i = 0; i < list.size(); i++) {
		JsonRef e = list.at(i);
		DnsBatchItem it;
		std::string where = "entries[" + num((long long)i) + "]";
		if (e.isNumber()) {
			if (!positiveInt(e, 99999, it.bib))
				return EntryCheck::fail(400, "invalid_body", where + " is not a bib number.");
		}
		else if (e.isObject()) {
			for (size_t k = 0; k < e.size(); k++)
				if (e.keyAt(k) != "bib" && e.keyAt(k) != "leg")
					return EntryCheck::fail(400, "invalid_body", where + ": unknown member " + e.keyAt(k) + ".");
			if (!positiveInt(e.member("bib"), 99999, it.bib))
				return EntryCheck::fail(400, "invalid_body", where + ".bib is not a bib number.");
			JsonRef l = e.member("leg");
			if (l.exists() && !l.isNull() && !positiveInt(l, 999, it.leg))
				return EntryCheck::fail(400, "invalid_body", where + ".leg is not a leg number.");
		}
		else
			return EntryCheck::fail(400, "invalid_body", where + " must be a number or an object.");
		if (relay && it.leg == 0)
			return EntryCheck::fail(400, "invalid_body", where + ": a relay entry needs a leg.");
		if (!relay && it.leg != 0)
			return EntryCheck::fail(400, "leg_not_applicable", where + ": legs exist only in relays.");
		for (size_t k = 0; k < items.size(); k++)
			if (items[k].bib == it.bib && items[k].leg == it.leg)
				return EntryCheck::fail(400, "invalid_body", where + " repeats an earlier entry.");
		items.push_back(it);
	}
	return EntryCheck();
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
