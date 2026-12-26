// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

#include <stdio.h>
#include "RestEntry.h"
#include "RestHash.h"
#include "RestJson.h"
#include "RestJsonReader.h"

namespace rest {

static const char *const OP_NAMES[ENTRY_OP_COUNT] = { "dns", "start_time", "badge", "penalties", "runner",
	"penalty_laps" };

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

// ---------------------------------------------------------------------
// Batch 3: new start time.

StartDecision decideStart(const StartFacts &f, long long newStart, bool force, long long dayMs)
{
	StartDecision d;
	if (!f.interval) {
		d.check = EntryCheck::fail(422, "not_interval_start",
			"A start time can be set only in an interval start.");
		return d;
	}
	if (f.status != '-') {
		d.check = EntryCheck::fail(409, "state_conflict",
			std::string("The competitor's status is ") + f.status + "; reopen the competitor first.");
		return d;
	}
	bool differs = f.gate && f.hasActual && (!f.hasDrawn || f.actual != f.drawn);
	if (differs && !force) {
		d.check = EntryCheck::fail(409, "actual_start_exists",
			"The competitor has an actual start time that differs from the drawn one.");
		return d;
	}
	d.setActual = !f.gate || (f.hasActual && (!differs || force));
	bool same = f.hasDrawn && f.drawn == newStart &&
		(!d.setActual || (f.hasActual && f.actual == newStart));
	if (same) {
		d.setActual = false;
		return d;
	}
	// The times are stored from the start that counts: the actual start
	// with a gate, else the drawn one.
	bool hasOld = f.gate ? f.hasActual : f.hasDrawn;
	long long old = f.gate ? f.actual : f.drawn;
	if (d.setActual && hasOld) {
		d.shift = newStart - old;
		if (dayMs > 0) {
			while (d.shift > dayMs / 2)
				d.shift -= dayMs;
			while (d.shift <= -dayMs / 2)
				d.shift += dayMs;
		}
	}
	if (f.hasTimes && f.minTime - d.shift <= 0) {
		d.check = EntryCheck::fail(409, "time_conflict",
			"The competitor has a split or finish time before the new start time.");
		d.setActual = false;
		d.shift = 0;
		return d;
	}
	d.change = true;
	return d;
}

static bool digits(const std::string &s, size_t pos, size_t n, int &out)
{
	if (pos + n > s.size())
		return false;
	out = 0;
	for (size_t i = pos; i < pos + n; i++) {
		if (s[i] < '0' || s[i] > '9')
			return false;
		out = out * 10 + (s[i] - '0');
	}
	return true;
}

bool parseClockTime(const std::string &s, long long &msOfDay)
{
	size_t c = s.find(':');
	if (c != 1 && c != 2)
		return false;
	int h, m, sec;
	if (!digits(s, 0, c, h) || !digits(s, c + 1, 2, m) || s.size() < c + 6 || s[c + 3] != ':' ||
		!digits(s, c + 4, 2, sec))
		return false;
	size_t p = c + 6;
	int frac = 0;
	if (p < s.size()) {
		size_t n = s.size() - p - 1;
		if (s[p] != '.' || n < 1 || n > 3 || !digits(s, p + 1, n, frac))
			return false;
		for (size_t i = n; i < 3; i++)
			frac *= 10;
	}
	if (h > 23 || m > 59 || sec > 59)
		return false;
	msOfDay = ((long long)h * 3600 + m * 60 + sec) * 1000 + frac;
	return true;
}

std::string formatClockTime(long long msOfDay)
{
	if (msOfDay < 0)
		return std::string();
	long long s = msOfDay / 1000;
	int ms = (int)(msOfDay % 1000);
	char buf[32];
	sprintf(buf, "%02d:%02d:%02d", (int)(s / 3600 % 24), (int)(s / 60 % 60), (int)(s % 60));
	std::string out(buf);
	if (ms) {
		sprintf(buf, ".%03d", ms);
		std::string f(buf);
		while (f[f.size() - 1] == '0')
			f.erase(f.size() - 1);
		out += f;
	}
	return out;
}

EntryCheck parseStartBody(const std::string &body, EntryBody &common, long long &startMs)
{
	common = EntryBody();
	startMs = -1;
	JsonDocument doc;
	if (blank(body) || !doc.parse(body))
		return EntryCheck::fail(400, "invalid_body",
			"The body must be a JSON object with start, e.g. {\"start\": \"13:42:30\"}.");
	static const char *const extra[] = { "start", 0 };
	JsonRef root = doc.root();
	EntryCheck c = commonMembers(root, extra, common);
	if (!c.ok())
		return c;
	JsonRef st = root.member("start");
	if (!st.isString() || !parseClockTime(st.asString(), startMs))
		return EntryCheck::fail(400, "invalid_body",
			"start must be a time of day hh:mm:ss, with at most 3 decimals.");
	return EntryCheck();
}

// ---------------------------------------------------------------------
// Batch 4: card change.

EntryCheck parseBadgeBody(const std::string &body, EntryBody &common, long long &card, int &slot,
	int &rental)
{
	common = EntryBody();
	card = 0;
	slot = 0;
	rental = -1;
	JsonDocument doc;
	if (blank(body) || !doc.parse(body))
		return EntryCheck::fail(400, "invalid_body",
			"The body must be a JSON object with card, e.g. {\"card\": 2045678}.");
	static const char *const extra[] = { "card", "slot", "rental", 0 };
	JsonRef root = doc.root();
	EntryCheck c = commonMembers(root, extra, common);
	if (!c.ok())
		return c;
	JsonRef v = root.member("card");
	long long n = 0;
	if (!v.isNumber() || !v.asInteger(n) || n < 1 || n > 2147483647LL)
		return EntryCheck::fail(400, "invalid_body", "card must be a card number 1..2147483647.");
	card = n;
	v = root.member("slot");
	if (v.exists() && !v.isNull()) {
		if (!v.isNumber() || !v.asInteger(n) || n < 0 || n > 1)
			return EntryCheck::fail(400, "invalid_body", "slot must be 0 or 1.");
		slot = (int)n;
	}
	v = root.member("rental");
	if (v.exists() && !v.isNull()) {
		if (!v.isBool())
			return EntryCheck::fail(400, "invalid_body", "rental must be true or false.");
		rental = v.asBool() ? 1 : 0;
	}
	return EntryCheck();
}

BadgeDecision decideBadge(const BadgeFacts &f, long long card, int rental, bool force)
{
	BadgeDecision d;
	if (!f.slotAllowed) {
		d.check = EntryCheck::fail(422, "second_card_not_used",
			"The competition does not use a second card.");
		return d;
	}
	if (f.holder) {
		d.check = EntryCheck::fail(409, "card_in_use", f.holderLeg ?
			"The card is in use on team " + num(f.holder) + ", leg " + num(f.holderLeg) + "." :
			"The card is in use by competitor " + num(f.holder) + ".");
		return d;
	}
	if (card == f.current && (rental < 0 || (rental == 1) == f.currentRental))
		return d;
	if (f.readout && !force) {
		d.check = EntryCheck::fail(409, "readout_exists",
			"A card has already been read for this competitor.");
		return d;
	}
	d.change = true;
	d.readoutKept = f.readout;
	return d;
}

// ---------------------------------------------------------------------
// Batch 5: shooting penalties.

// One item of a penalty body: an integer 0..99 or null.
static bool penaltyChar(const JsonRef &v, char &out)
{
	if (v.isNull()) {
		out = '-';
		return true;
	}
	long long n = 0;
	if (!v.isNumber() || !v.asInteger(n) || n < 0 || n > 99)
		return false;
	out = n <= 9 ? (char)('0' + n) : '?';
	return true;
}

EntryCheck parsePenaltiesBody(const std::string &body, EntryBody &common, std::string &shootings)
{
	common = EntryBody();
	shootings.clear();
	JsonDocument doc;
	if (blank(body) || !doc.parse(body))
		return EntryCheck::fail(400, "invalid_body",
			"The body must be a JSON object with shootings, e.g. {\"shootings\": [1, 0, null]}.");
	static const char *const extra[] = { "shootings", 0 };
	JsonRef root = doc.root();
	EntryCheck c = commonMembers(root, extra, common);
	if (!c.ok())
		return c;
	JsonRef v = root.member("shootings");
	if (!v.isArray() || v.size() < 1 || v.size() > 16)
		return EntryCheck::fail(400, "invalid_body", "shootings must be an array of 1..16 items.");
	for (size_t i = 0; i < v.size(); i++) {
		char ch = 0;
		if (!penaltyChar(v.at(i), ch))
			return EntryCheck::fail(400, "invalid_body",
				"Each shooting must be the number of misses 0..99 or null.");
		shootings += ch;
	}
	return EntryCheck();
}

EntryCheck parseMissesBody(const std::string &body, EntryBody &common, std::string &shooting)
{
	common = EntryBody();
	shooting.clear();
	JsonDocument doc;
	if (blank(body) || !doc.parse(body))
		return EntryCheck::fail(400, "invalid_body",
			"The body must be a JSON object with misses, e.g. {\"misses\": 2}.");
	static const char *const extra[] = { "misses", 0 };
	JsonRef root = doc.root();
	EntryCheck c = commonMembers(root, extra, common);
	if (!c.ok())
		return c;
	JsonRef v = root.member("misses");
	char ch = 0;
	if (!v.exists() || !penaltyChar(v, ch))
		return EntryCheck::fail(400, "invalid_body", "misses must be the number of misses 0..99 or null.");
	shooting = std::string(1, ch);
	return EntryCheck();
}

PenaltyDecision decidePenalties(const PenaltyFacts &f, int shooting, const std::string &values)
{
	PenaltyDecision d;
	if (f.support == PENALTIES_NOT_USED || (f.support == PENALTIES_OK && f.count <= 0)) {
		d.check = EntryCheck::fail(422, "penalties_not_used",
			"There are no shooting penalties in this competition or class.");
		return d;
	}
	if (f.support != PENALTIES_OK) {
		d.check = EntryCheck::fail(422, "unsupported_penalty_type",
			"Only biathlon shooting penalties can be entered through the API.");
		return d;
	}
	std::string cur = f.current;
	cur.resize((size_t)f.count, '-');
	std::string next = cur;
	if (shooting > 0) {
		if (shooting > f.count || values.size() != 1) {
			d.check = EntryCheck::fail(422, "invalid_penalty",
				"The shooting number must be 1.." + num(f.count) + ".");
			return d;
		}
		next[(size_t)shooting - 1] = values[0];
	}
	else {
		if ((int)values.size() != f.count) {
			d.check = EntryCheck::fail(422, "invalid_penalty",
				"The class has " + num(f.count) + " shootings.");
			return d;
		}
		next = values;
	}
	for (size_t i = 0; i < next.size(); i++)
		if (next[i] != '-' && (next[i] < '0' || next[i] - '0' > f.maxMisses)) {
			d.check = EntryCheck::fail(422, "invalid_penalty",
				"The misses of a shooting must be 0.." + num(f.maxMisses) + ".");
			return d;
		}
	d.shootings = next;
	d.change = next != cur;
	return d;
}

void writePenaltyArray(JsonWriter &w, const std::string &shootings)
{
	w.beginArray();
	for (size_t i = 0; i < shootings.size(); i++) {
		char c = shootings[i];
		if (c >= '0' && c <= '9')
			w.value(c - '0');
		else
			w.null();
	}
	w.endArray();
}

int penaltyTotal(const std::string &shootings)
{
	int n = 0;
	for (size_t i = 0; i < shootings.size(); i++)
		if (shootings[i] >= '0' && shootings[i] <= '9')
			n += shootings[i] - '0';
	return n;
}

// ---------------------------------------------------------------------
// Batch 7: penalty laps.

EntryCheck parsePenaltyLapsBody(const std::string &body, EntryBody &common, int &laps)
{
	common = EntryBody();
	laps = 0;
	JsonDocument doc;
	if (blank(body) || !doc.parse(body))
		return EntryCheck::fail(400, "invalid_body",
			"The body must be a JSON object with laps, e.g. {\"laps\": 1}.");
	static const char *const extra[] = { "laps", 0 };
	JsonRef root = doc.root();
	EntryCheck c = commonMembers(root, extra, common);
	if (!c.ok())
		return c;
	JsonRef v = root.member("laps");
	long long n = 0;
	if (!v.exists() || !v.isNumber() || !v.asInteger(n) || n == 0 || n < -MAX_LAPS_PER_ENTRY ||
		n > MAX_LAPS_PER_ENTRY)
		return EntryCheck::fail(400, "invalid_body",
			"laps must be an integer " + num(-MAX_LAPS_PER_ENTRY) + ".." + num(MAX_LAPS_PER_ENTRY) +
			" other than 0.");
	laps = (int)n;
	return EntryCheck();
}

LapDecision decidePenaltyLaps(const PenaltyFacts &f, int skied, int add)
{
	LapDecision d;
	d.skied = skied;
	if (f.support == PENALTIES_NOT_USED || (f.support == PENALTIES_OK && f.count <= 0)) {
		d.check = EntryCheck::fail(422, "penalties_not_used",
			"There are no shooting penalties in this competition or class.");
		return d;
	}
	if (f.support != PENALTIES_OK) {
		d.check = EntryCheck::fail(422, "unsupported_penalty_type",
			"Only biathlon penalty laps can be entered through the API.");
		return d;
	}
	int next = skied + add;
	if (next < 0) {
		d.check = EntryCheck::fail(422, "invalid_laps",
			"Only " + num(skied < 0 ? 0 : skied) + " laps have been recorded.");
		return d;
	}
	if (next > MAX_LAPS_SKIED) {
		d.check = EntryCheck::fail(422, "invalid_laps",
			"At most " + num(MAX_LAPS_SKIED) + " laps can be recorded.");
		return d;
	}
	d.skied = next;
	d.change = next != skied;
	return d;
}

bool parsePenaltyListFilter(const std::string &s, int &filter)
{
	if (s == "recorded")
		filter = PENALTY_LIST_RECORDED;
	else if (s == "open")
		filter = PENALTY_LIST_OPEN;
	else if (s == "all")
		filter = PENALTY_LIST_ALL;
	else
		return false;
	return true;
}

bool penaltyRowListed(const PenaltyRow &r, int filter)
{
	if (filter == PENALTY_LIST_ALL)
		return true;
	if (filter == PENALTY_LIST_OPEN)
		return penaltyTotal(r.shootings) > r.skied;
	if (r.skied != 0)
		return true;
	for (size_t i = 0; i < r.shootings.size(); i++)
		if (r.shootings[i] >= '0' && r.shootings[i] <= '9')
			return true;
	return false;
}

void writePenaltyRow(JsonWriter &w, const PenaltyRow &r, bool relay)
{
	int total = penaltyTotal(r.shootings);
	w.beginObject().field("bib", r.bib);
	if (relay)
		w.field("leg", r.leg);
	w.field("name", r.name).field("class", r.className).field("status", r.status);
	w.key("shootings");
	writePenaltyArray(w, r.shootings);
	w.field("total", total).field("laps_skied", r.skied).field("laps_open", total - r.skied);
	w.endObject();
}

const char *lapStoreName(int store)
{
	return store == LAPS_RECORD ? "record" : "local_log";
}

// ---------------------------------------------------------------------
// Batch 6: runner of a relay leg.

EntryCheck parseRunnerBody(const std::string &body, EntryBody &common, EntryRequest &r)
{
	common = EntryBody();
	r.hasFirstName = r.hasLastName = r.hasClub = r.hasLicense = false;
	JsonDocument doc;
	if (blank(body) || !doc.parse(body))
		return EntryCheck::fail(400, "invalid_body",
			"The body must be a JSON object, e.g. {\"first_name\": \"Matti\", \"last_name\": \"Virtanen\"}.");
	static const char *const extra[] = { "first_name", "last_name", "license", "club", 0 };
	JsonRef root = doc.root();
	EntryCheck c = commonMembers(root, extra, common);
	if (!c.ok())
		return c;
	static const char *const texts[] = { "first_name", "last_name", "club" };
	std::string *dst[] = { &r.firstName, &r.lastName, &r.club };
	bool *has[] = { &r.hasFirstName, &r.hasLastName, &r.hasClub };
	for (int i = 0; i < 3; i++) {
		JsonRef v = root.member(texts[i]);
		if (!v.exists() || v.isNull())
			continue;
		if (!v.isString())
			return EntryCheck::fail(400, "invalid_body", std::string(texts[i]) + " must be a string.");
		*dst[i] = v.asString();
		*has[i] = true;
	}
	if (r.hasLastName && r.lastName.empty())
		return EntryCheck::fail(400, "invalid_body", "last_name must not be empty.");
	JsonRef v = root.member("license");
	if (v.exists() && !v.isNull()) {
		long long n = 0;
		if (!v.isNumber() || !v.asInteger(n) || n < 0 || n > 2147483647LL)
			return EntryCheck::fail(400, "invalid_body", "license must be a number 0..2147483647.");
		r.license = n;
		r.hasLicense = true;
	}
	if (!r.hasFirstName && !r.hasLastName && !r.hasClub && !r.hasLicense)
		return EntryCheck::fail(400, "invalid_body",
			"Give at least one of first_name, last_name, license and club.");
	return EntryCheck();
}

// Next code point of UTF-8 text from i; -1 for an invalid sequence.
static long nextCodePoint(const std::string &s, size_t &i)
{
	unsigned char c = (unsigned char)s[i++];
	if (c < 0x80)
		return c;
	int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : -1;
	if (n < 0 || c > 0xF4)
		return -1;
	long cp = c & (0x3F >> n);
	for (int k = 0; k < n; k++) {
		if (i >= s.size() || ((unsigned char)s[i] & 0xC0) != 0x80)
			return -1;
		cp = (cp << 6) | ((unsigned char)s[i++] & 0x3F);
	}
	return cp;
}

static bool controlChar(long cp)
{
	return cp < 0x20 || (cp >= 0x7F && cp < 0xA0);
}

bool runnerCp1252(const std::string &utf8, std::string &out)
{
	// cp1252 0x80..0x9F; 0 = undefined or refused (see RestEntry.h).
	static const unsigned short high[32] = {
		0x20AC, 0, 0, 0x0192, 0, 0x2026, 0, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0, 0,
		0, 0x2018, 0x2019, 0x201C, 0, 0x2022, 0x2013, 0x2014, 0x02DC, 0, 0, 0x203A, 0x0153, 0, 0x017E,
		0x0178 };
	out.clear();
	for (size_t i = 0; i < utf8.size();) {
		long cp = nextCodePoint(utf8, i);
		if (cp < 0)
			return false;
		if (cp >= 0x20 && cp < 0x7F) {
			out += (char)cp;
			continue;
		}
		if (cp >= 0xA0 && cp <= 0xFF) {
			out += (char)(unsigned char)cp;
			continue;
		}
		int b = -1;
		for (int k = 0; k < 32 && b < 0; k++)
			if (high[k] && high[k] == cp)
				b = 0x80 + k;
		if (b < 0)
			return false;
		out += (char)(unsigned char)b;
	}
	return true;
}

// Control characters and '|' are refused in every encoding; the UTF-8
// text from the JSON reader is valid.
static bool plainText(const std::string &s, bool allowBar)
{
	for (size_t i = 0; i < s.size();) {
		long cp = nextCodePoint(s, i);
		if (cp < 0 || controlChar(cp) || (!allowBar && cp == '|'))
			return false;
	}
	return true;
}

EntryCheck runnerName(const std::string &last, bool lastRaw, const std::string &first, bool firstRaw,
	bool utf8, int nameBytes, std::string &stored)
{
	stored.clear();
	std::string l = last, f = first;
	if ((!lastRaw && (!plainText(last, false) || (!utf8 && !runnerCp1252(last, l)))) ||
		(!firstRaw && (!plainText(first, false) || (!utf8 && !runnerCp1252(first, f)))))
		return EntryCheck::fail(422, "unsupported_characters",
			"The name has a character the program cannot store.");
	// osrec::setNimi: the last name, then '|' and the first name if they
	// fit. In UTF-8 each part also needs room for its terminator.
	int ls = (int)l.size(), le = (int)f.size();
	bool fits = f.empty() ? ls <= nameBytes - (utf8 ? 1 : 0) :
		ls <= nameBytes - 2 && ls + 1 + le <= nameBytes - (utf8 ? 1 : 0);
	if (!fits)
		return EntryCheck::fail(422, "too_long",
			"The name is too long: last and first name together at most " +
			num(nameBytes - (utf8 ? 2 : 1)) + (utf8 ? " bytes." : " characters."));
	stored = f.empty() ? l : l + "|" + f;
	return EntryCheck();
}

EntryCheck runnerClub(const std::string &club, int clubBytes)
{
	if (!plainText(club, true))
		return EntryCheck::fail(422, "unsupported_characters",
			"The club has a character the program cannot store.");
	if ((int)club.size() > clubBytes)
		return EntryCheck::fail(422, "too_long",
			"The club is too long: at most " + num(clubBytes) + " bytes.");
	return EntryCheck();
}

StartSources::StartSources() : next_(0), pendingCount_(0), dropped_(0)
{
	for (size_t i = 0; i < CAPACITY; i++) {
		notes_[i].record = 0;
		notes_[i].stage = 0;
		notes_[i].start = 0;
	}
}

int StartSources::find(int record, int stage) const
{
	for (size_t i = 0; i < CAPACITY; i++)
		if (notes_[i].record == record && notes_[i].stage == stage)
			return (int)i;
	return -1;
}

void StartSources::noteApi(int record, int stage, long long start)
{
	if (record <= 0)
		return;
	SpinGuard g(lock_);
	int i = find(record, stage);
	if (i < 0)
		i = find(0, 0);
	if (i < 0) {
		i = (int)next_;
		next_ = (next_ + 1) % CAPACITY;
	}
	notes_[i].record = record;
	notes_[i].stage = stage;
	notes_[i].start = start;
}

bool StartSources::isApi(int record, int stage, long long start) const
{
	if (record <= 0)
		return false;
	SpinGuard g(lock_);
	int i = find(record, stage);
	return i >= 0 && notes_[i].start == start;
}

bool StartSources::takeApi(int record, int stage, long long oldStart)
{
	if (record <= 0)
		return false;
	SpinGuard g(lock_);
	int i = find(record, stage);
	if (i < 0)
		return false;
	bool was = notes_[i].start == oldStart;
	notes_[i].record = 0;
	notes_[i].stage = 0;
	return was;
}

void StartSources::addOverride(const StartOverride &o)
{
	SpinGuard g(lock_);
	if (pendingCount_ >= PENDING) {
		dropped_++;
		return;
	}
	pending_[pendingCount_++] = o;
}

void StartSources::drain(std::vector<StartOverride> &out)
{
	StartOverride local[PENDING];
	size_t n;
	{
		SpinGuard g(lock_);
		n = pendingCount_;
		for (size_t i = 0; i < n; i++)
			local[i] = pending_[i];
		pendingCount_ = 0;
	}
	for (size_t i = 0; i < n; i++)
		out.push_back(local[i]);
}

void StartSources::reset()
{
	SpinGuard g(lock_);
	for (size_t i = 0; i < CAPACITY; i++) {
		notes_[i].record = 0;
		notes_[i].stage = 0;
	}
	next_ = 0;
}

size_t StartSources::size() const
{
	SpinGuard g(lock_);
	size_t n = 0;
	for (size_t i = 0; i < CAPACITY; i++)
		if (notes_[i].record)
			n++;
	return n;
}

long long StartSources::dropped() const
{
	SpinGuard g(lock_);
	return dropped_;
}

} // namespace rest
