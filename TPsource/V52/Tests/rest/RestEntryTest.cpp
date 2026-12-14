// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// Phase 5 batch 1: rights, link check, record ETag and audit log of data
// entry (V-SYO-5, V-SYO-7, V-SYO-8, V-SYO-10, V-SYO-12, V-SYO-23,
// V-VKA-1..4, decisions 147 and 150-152).

#include "doctest.h"
#include "RestAudit.h"
#include "RestConfig.h"
#include "RestEntry.h"
#include "RestHash.h"
#include "RestJson.h"
#include "RestService.h"

#include <stdio.h>
#include <string>
#include <vector>

using namespace rest;

namespace {

const long long NOW = 1781436725000LL;  // 2026-06-14T14:32:05+03:00
const char *HASH_A = "2bb80d537b1da3e38bd30361aa855686bde0eacd7162fef6a25fe97bf527a25b";  // "secret"

EntryConfig entryOn()
{
	RestConfig c;
	c.entry.enabled = true;
	return c.entry;
}

EntryRights rights(RoleSet roles)
{
	EntryRights r;
	r.roles = expandRoles(roles);
	return r;
}

LinkSample link(int index, long long heardAgoMs, int queued = 0)
{
	LinkSample l;
	l.index = index;
	l.type = "udp";
	l.open = true;
	l.sends = true;
	l.receives = true;
	l.heardAgoMs = heardAgoMs;
	l.queued = queued;
	return l;
}

LinkContext context()
{
	LinkContext c;
	c.ownStage = 2;
	c.ownRecords = 1200;
	c.maxStaleMs = 5000;
	return c;
}

bool fileContains(const char *path, const std::string &text)
{
	FILE *f = fopen(path, "rb");
	if (!f)
		return false;
	std::string all;
	char buf[512];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
		all.append(buf, n);
	fclose(f);
	return all.find(text) != std::string::npos;
}

} // namespace

TEST_CASE("Entry: operation names (V-SYO-12)")
{
	EntryOp op = ENTRY_DNS;
	CHECK(parseEntryOp("start_time", op));
	CHECK(op == ENTRY_START_TIME);
	CHECK(parseEntryOp("runner", op));
	CHECK(op == ENTRY_RUNNER);
	CHECK_FALSE(parseEntryOp("DNS", op));
	CHECK_FALSE(parseEntryOp("", op));
	CHECK(std::string(entryOpName(ENTRY_PENALTIES)) == "penalties");
}

TEST_CASE("Entry: rights are checked in a fixed order (V-SYO-10, V-SYO-12)")
{
	EntryConfig off;
	{
		RestConfig c;
		off = c.entry;
	}
	// entry.enabled off wins over everything else.
	EntryCheck r = checkEntryRights(off, rights(ROLE_ENTRY), ENTRY_DNS, false);
	CHECK(r.status == 403);
	CHECK(r.error == "entry_disabled");

	EntryConfig on = entryOn();
	CHECK(checkEntryRights(on, rights(ROLE_ENTRY), ENTRY_DNS, false).ok());
	CHECK(checkEntryRights(on, rights(ROLE_OPERATIONS), ENTRY_DNS, false).error == "forbidden");

	// An operation switched off in entry.operations.
	EntryConfig some = on;
	some.operations.clear();
	some.operations.push_back("dns");
	CHECK(checkEntryRights(some, rights(ROLE_ENTRY), ENTRY_DNS, false).ok());
	CHECK(checkEntryRights(some, rights(ROLE_ENTRY), ENTRY_BADGE, false).error == "operation_not_allowed");

	// The key's entry_ops: a shooting range key for penalties only.
	EntryRights range = rights(ROLE_ENTRY);
	range.ops.push_back("penalties");
	CHECK(checkEntryRights(on, range, ENTRY_PENALTIES, false).ok());
	r = checkEntryRights(on, range, ENTRY_DNS, false);
	CHECK(r.status == 403);
	CHECK(r.error == "operation_not_allowed");

	// force needs both entry.allow_force and the key's entry_force.
	EntryRights forceKey = rights(ROLE_ENTRY);
	forceKey.force = true;
	CHECK(checkEntryRights(on, forceKey, ENTRY_DNS, true).error == "force_not_allowed");
	EntryConfig forceOn = on;
	forceOn.allowForce = true;
	CHECK(checkEntryRights(forceOn, forceKey, ENTRY_DNS, true).ok());
	CHECK(checkEntryRights(forceOn, rights(ROLE_ENTRY), ENTRY_DNS, true).error == "force_not_allowed");
	CHECK(checkEntryRights(forceOn, rights(ROLE_ENTRY), ENTRY_DNS, false).ok());
}

TEST_CASE("Entry: link check of the API computer (decision 151)")
{
	LinkContext c = context();
	std::vector<LinkSample> links;

	// No link at all, or none that sends (V-SYO-7).
	LinkVerdict v = judgeLinks(links, c);
	CHECK(v.check.status == 503);
	CHECK(v.check.error == "stale_replica");
	CHECK_FALSE(v.connected);
	LinkSample in = link(1, 100);
	in.sends = false;
	links.push_back(in);
	CHECK(judgeLinks(links, c).check.error == "stale_replica");
	LinkSample closed = link(2, 100);
	closed.open = false;
	links.push_back(closed);
	CHECK(judgeLinks(links, c).check.error == "stale_replica");
	LinkSample xml = link(3, 100);
	xml.full = false;                 // XML-TCP does not carry every message (V-VKA-5)
	links.push_back(xml);
	CHECK(judgeLinks(links, c).check.error == "stale_replica");

	// Never heard from the peer.
	links.clear();
	links.push_back(link(1, -1));
	v = judgeLinks(links, c);
	CHECK(v.check.error == "stale_replica");
	CHECK(v.check.message.find("nothing has been received") != std::string::npos);

	// An idle link with an empty queue stays alive: there is no keep-alive.
	links.clear();
	links.push_back(link(1, 600000, 0));
	v = judgeLinks(links, c);
	CHECK(v.check.ok());
	CHECK(v.connected);
	CHECK(v.link == 1);

	// Messages waiting and the peer silent for longer than max_stale_s.
	links.clear();
	links.push_back(link(1, 6000, 3));
	v = judgeLinks(links, c);
	CHECK(v.check.error == "stale_replica");
	CHECK(v.check.message.find("3 messages wait") != std::string::npos);
	links[0].heardAgoMs = 4000;
	CHECK(judgeLinks(links, c).check.ok());

	// Stage and record count of the peer's opening message (V-VKA-1).
	links.clear();
	links.push_back(link(1, 100));
	links[0].peerStage = 1;
	links[0].peerRecords = 1200;
	v = judgeLinks(links, c);
	CHECK(v.check.error == "stage_mismatch");
	CHECK(v.check.message.find("stage 1") != std::string::npos);
	links[0].peerStage = 2;
	CHECK(judgeLinks(links, c).check.ok());
	links[0].peerRecords = 1000;
	CHECK(judgeLinks(links, c).check.error == "stage_mismatch");
	links[0].peerRecords = 1200;
	links[0].refused = true;
	CHECK(judgeLinks(links, c).check.error == "stage_mismatch");

	// A relay does not compare stages (ownStage 0).
	links[0].refused = false;
	links[0].peerStage = 0;
	LinkContext relay = c;
	relay.ownStage = 0;
	CHECK(judgeLinks(links, relay).check.ok());

	// One good link is enough.
	links.clear();
	links.push_back(link(1, -1));
	links.push_back(link(2, 100));
	v = judgeLinks(links, c);
	CHECK(v.check.ok());
	CHECK(v.link == 2);

	// entry.source = primary: nothing to check (decision 147).
	LinkContext p = c;
	p.primary = true;
	v = judgeLinks(std::vector<LinkSample>(), p);
	CHECK(v.check.ok());
	CHECK(v.connected);
}

TEST_CASE("Entry: connections in JSON (V-STA-4)")
{
	std::vector<LinkSample> links;
	links.push_back(link(1, 2500, 4));
	links[0].target = "10.0.0.2:15900";
	links[0].peerStage = 1;
	links[0].peerRecords = 800;
	LinkSample l2 = link(2, -1);
	l2.sends = false;
	l2.open = false;
	l2.type = "tcp";
	links.push_back(l2);
	JsonWriter w;
	w.beginObject();
	writeConnections(w, links);
	w.endObject();
	REQUIRE(w.ok());
	CHECK(w.str() == "{\"connections\":["
		"{\"index\":1,\"type\":\"udp\",\"target\":\"10.0.0.2:15900\",\"direction\":\"both\",\"state\":\"open\","
		"\"queued\":4,\"sent\":0,\"full\":true,\"heard_age_s\":2,\"peer_stage\":1,\"peer_records\":800,\"refused\":false},"
		"{\"index\":2,\"type\":\"tcp\",\"target\":\"\",\"direction\":\"in\",\"state\":\"closed\","
		"\"queued\":0,\"sent\":0,\"full\":true,\"heard_age_s\":null,\"peer_stage\":null,\"peer_records\":null,\"refused\":false}]}");
}

TEST_CASE("Entry: record ETag and If-Match (V-SYO-5)")
{
	std::string a = recordEtag(std::string("record\0one", 10));
	std::string b = recordEtag(std::string("record\0two", 10));
	CHECK(a != b);
	CHECK(a == recordEtag(std::string("record\0one", 10)));
	CHECK(a.size() == 35);
	CHECK(a[0] == '"');

	CHECK(checkIfMatch(0, a, false).ok());
	EntryCheck r = checkIfMatch(0, a, true);
	CHECK(r.status == 428);
	CHECK(r.error == "precondition_required");
	std::string h = a;
	CHECK(checkIfMatch(&h, a, true).ok());
	h = "*";
	CHECK(checkIfMatch(&h, a, true).ok());
	h = b + ", " + a;
	CHECK(checkIfMatch(&h, a, true).ok());
	h = b;
	r = checkIfMatch(&h, a, true);
	CHECK(r.status == 412);
	CHECK(r.error == "precondition_failed");
	h = "W/" + a;                     // strong comparison
	CHECK(checkIfMatch(&h, a, false).status == 412);
}

TEST_CASE("Entry: audit log keeps the latest entries (V-SYO-8, decision 150)")
{
	AuditLog log(3);
	for (int i = 1; i <= 5; i++) {
		AuditEntry e;
		e.timeMs = NOW + i;
		e.bib = 100 + i;
		CHECK(log.add(e, 180) == i);
	}
	CHECK(log.size() == 3);
	CHECK(log.lastSeq() == 5);
	std::vector<AuditEntry> all = log.query(0, 10);
	REQUIRE(all.size() == 3);
	CHECK(all[0].seq == 3);
	CHECK(all[2].seq == 5);
	std::vector<AuditEntry> last = log.query(0, 2);
	REQUIRE(last.size() == 2);
	CHECK(last[0].seq == 4);
	std::vector<AuditEntry> after = log.query(3, 10);
	REQUIRE(after.size() == 2);
	CHECK(after[0].seq == 4);
	CHECK(log.query(5, 10).empty());
	CHECK(log.query(1, 1).size() == 1);
	CHECK(log.query(1, 1)[0].seq == 3);   // the older ones are gone
}

TEST_CASE("Entry: audit log line (V-SYO-8)")
{
	const char *path = "RestEntryTest-audit.tmp";
	remove(path);
	remove((std::string(path) + ".1").c_str());
	{
		AuditLog log;
		REQUIRE(log.open(path, 64 * 1024));
		AuditEntry e;
		e.timeMs = NOW;
		e.clientId = "start";
		e.client = "10.0.0.5";
		e.operation = "dns";
		e.method = "POST";
		e.path = "/api/v1/competitors/101/dns";
		e.bib = 101;
		e.oldValue = "-";
		e.newValue = "E";
		e.reason = "late";
		e.changed = true;
		e.status = 200;
		e.result = "ok";
		log.add(e, 180);
		JsonWriter w;
		AuditLog::writeEntry(w, log.query(0, 1)[0], 180);
		CHECK(w.str() == "{\"seq\":1,\"time\":\"2026-06-14T14:32:05+03:00\",\"client_id\":\"start\","
			"\"client\":\"10.0.0.5\",\"operation\":\"dns\",\"method\":\"POST\","
			"\"path\":\"/api/v1/competitors/101/dns\",\"bib\":101,\"leg\":null,\"old\":\"-\",\"new\":\"E\","
			"\"reason\":\"late\",\"force\":false,\"changed\":true,\"status\":200,\"result\":\"ok\"}");
		log.close();
		CHECK(fileContains(path, w.str() + "\n"));
	}
	remove(path);
	AuditLog mem;
	CHECK(mem.open("", 0));
	CHECK_FALSE(mem.fileOpen());
}

TEST_CASE("Entry: settings and key rights in restapi.xml (decisions 147, 150, 152)")
{
	RestConfig d;
	CHECK_FALSE(d.entry.primary);
	CHECK(d.entry.auditFile == "restapi-audit.log");
	CHECK(d.entry.maxStaleS == 5);

	std::string xml = std::string("<restapi>"
		"<auth><key client_id=\"range\" sha256=\"") + HASH_A + "\" roles=\"entry\" entry_ops=\"penalties\""
		" entry_force=\"yes\"/></auth>"
		"<entry enabled=\"yes\" source=\"primary\" audit_file=\"audit.log\" audit_max_bytes=\"100000\""
		" retries=\"3\" ack_timeout_s=\"10\"/></restapi>";
	RestConfig c;
	std::vector<std::string> err;
	REQUIRE(parseRestConfig(xml, c, err));
	CHECK(c.entry.enabled);
	CHECK(c.entry.primary);
	CHECK(c.entry.auditFile == "audit.log");
	CHECK(c.entry.auditMaxBytes == 100000);
	REQUIRE(c.auth.keys.size() == 1);
	REQUIRE(c.auth.keys[0].entryOps.size() == 1);
	CHECK(c.auth.keys[0].entryOps[0] == "penalties");
	CHECK(c.auth.keys[0].entryForce);
	bool described = false;
	std::vector<std::string> lines = c.describe();
	for (size_t i = 0; i < lines.size(); i++)
		if (lines[i].find("entry_ops=penalties entry_force=yes") != std::string::npos)
			described = true;
	CHECK(described);

	// Errors: unknown source and operation, entry rights without the role.
	CHECK_FALSE(parseRestConfig("<restapi><entry source=\"main\"/></restapi>", c, err));
	CHECK_FALSE(parseRestConfig("<restapi><entry operations=\"dns,delete\"/></restapi>", c, err));
	CHECK_FALSE(parseRestConfig(std::string("<restapi><auth><key client_id=\"a\" sha256=\"") + HASH_A +
		"\" roles=\"entry\" entry_ops=\"dns,shoot\"/></auth></restapi>", c, err));
	CHECK_FALSE(parseRestConfig(std::string("<restapi><auth><key client_id=\"a\" sha256=\"") + HASH_A +
		"\" roles=\"public\" entry_force=\"yes\"/></auth></restapi>", c, err));
	CHECK_FALSE(parseRestConfig("<restapi><entry audit_file=\"\xC3\xA4.log\"/></restapi>", c, err));
}

TEST_CASE("Entry: authentication carries the key's entry rights (V-SYO-12)")
{
	AuthSettings s;
	ApiKey k;
	k.clientId = "start";
	k.sha256Hex = HASH_A;
	k.roles = ROLE_ENTRY;
	k.entryOps.push_back("dns");
	k.entryForce = true;
	s.keys.push_back(k);
	HttpRequestParser p((HttpLimits()));
	std::string text = "GET /api/v1/ping HTTP/1.1\r\nHost: tulos\r\nX-Api-Key: secret\r\n\r\n";
	REQUIRE(p.feed(text.data(), text.size()) == HTTP_COMPLETE);
	AuthResult a = authenticate(s, p.request(), false, "10.0.0.5", NOW / 1000);
	CHECK(a.outcome == AUTH_OK);
	REQUIRE(a.entryOps.size() == 1);
	CHECK(a.entryOps[0] == "dns");
	CHECK(a.entryForce);
}

namespace {

class LinkData : public DataProvider {
public:
	LinkData() : isReady(true), haveLinks(true) {}
	bool ready() { return isReady; }
	int stage() { return 2; }
	long long dataVersion() { return 77; }
	SourceInfo source() { SourceInfo s; s.lastUpdateMs = NOW - 1000; return s; }
	HandlerResult handle(RouteId, const RouteMatch &, const HttpRequest &, RoleSet, JsonWriter &)
	{
		return HandlerResult::fail(500, "unexpected", "not used");
	}
	bool links(std::vector<LinkSample> &out, LinkContext &ctx)
	{
		out = samples;
		ctx.ownStage = 2;
		ctx.ownRecords = 1200;
		return haveLinks;
	}
	bool isReady;
	bool haveLinks;
	std::vector<LinkSample> samples;
};

HttpRequest get(const std::string &target, const char *key)
{
	HttpRequestParser p((HttpLimits()));
	std::string text = "GET " + target + " HTTP/1.1\r\nHost: tulos\r\n";
	if (key)
		text += std::string("X-Api-Key: ") + key + "\r\n";
	text += "\r\n";
	REQUIRE(p.feed(text.data(), text.size()) == HTTP_COMPLETE);
	return p.request();
}

RestConfig serviceConfig()
{
	RestConfig c;
	const char *ids[] = { "start", "ops", "cis" };
	RoleSet roles[] = { ROLE_ENTRY, ROLE_OPERATIONS, ROLE_COMMENTATOR };
	for (int i = 0; i < 3; i++) {
		ApiKey k;
		k.clientId = ids[i];
		k.sha256Hex = toHex(sha256(std::string(ids[i]) + "-key"));
		k.roles = roles[i];
		c.auth.keys.push_back(k);
	}
	return c;
}

AppInfo appInfo()
{
	AppInfo a;
	a.application = "HkKisaWin";
	a.startedAtMs = NOW - 1000;
	return a;
}

} // namespace

TEST_CASE("Entry: GET /api/v1/ping answers any valid key (V-SYO-23)")
{
	LinkData d;
	RestService s(serviceConfig(), appInfo(), ApiDescriptions(), &d);

	ServiceResult r = s.handle(get("/api/v1/ping", 0), "10.0.0.5", NOW, 180);
	CHECK(r.response.status == 401);
	r = s.handle(get("/api/v1/ping", "wrong"), "10.0.0.5", NOW, 180);
	CHECK(r.response.status == 401);

	// Every role, also one without entry: the client tells a wrong key from
	// a missing link.
	r = s.handle(get("/api/v1/ping", "cis-key"), "10.0.0.5", NOW, 180);
	CHECK(r.response.status == 200);
	CHECK(r.response.body == "{\"ok\":true,\"connected\":false}");

	d.samples.push_back(link(1, 1000));
	r = s.handle(get("/api/v1/ping", "start-key"), "10.0.0.5", NOW, 180);
	CHECK(r.response.status == 200);
	CHECK(r.response.body == "{\"ok\":true,\"connected\":true}");

	// Also before the data are loaded.
	d.isReady = false;
	r = s.handle(get("/api/v1/ping", "start-key"), "10.0.0.5", NOW, 180);
	CHECK(r.response.status == 200);

	// Authentication off: no key needed.
	RestConfig open = serviceConfig();
	open.auth.enabled = false;
	RestService s2(open, appInfo(), ApiDescriptions(), &d);
	CHECK(s2.handle(get("/api/v1/ping", 0), "10.0.0.5", NOW, 180).response.status == 200);

	// entry.source = primary: always connected.
	RestConfig prim = serviceConfig();
	prim.entry.primary = true;
	d.samples.clear();
	RestService s3(prim, appInfo(), ApiDescriptions(), &d);
	CHECK(s3.handle(get("/api/v1/ping", "ops-key"), "10.0.0.5", NOW, 180).response.body ==
		"{\"ok\":true,\"connected\":true}");
}

TEST_CASE("Entry: GET /api/v1/status/connections (V-STA-4, decision 151)")
{
	LinkData d;
	d.samples.push_back(link(1, 9000, 2));
	RestService s(serviceConfig(), appInfo(), ApiDescriptions(), &d);
	CHECK(s.handle(get("/api/v1/status/connections", "cis-key"), "10.0.0.5", NOW, 180).response.status == 403);
	ServiceResult r = s.handle(get("/api/v1/status/connections", "ops-key"), "10.0.0.5", NOW, 180);
	CHECK(r.response.status == 200);
	const std::string &b = r.response.body;
	CHECK(b.find("\"stage\":2,\"data_version\":77") != std::string::npos);
	CHECK(b.find("\"connections\":[{\"index\":1,") != std::string::npos);
	CHECK(b.find("\"upstream\":{\"source\":\"replica\",\"connected\":false,\"error\":\"stale_replica\"") !=
		std::string::npos);

	d.samples[0].queued = 0;
	r = s.handle(get("/api/v1/status/connections", "ops-key"), "10.0.0.5", NOW, 180);
	CHECK(r.response.body.find("\"upstream\":{\"source\":\"replica\",\"connected\":true,\"error\":null,"
		"\"message\":null}") != std::string::npos);

	d.haveLinks = false;
	r = s.handle(get("/api/v1/status/connections", "ops-key"), "10.0.0.5", NOW, 180);
	CHECK(r.response.body.find("\"connections\":[]") != std::string::npos);

	d.isReady = false;
	CHECK(s.handle(get("/api/v1/status/connections", "ops-key"), "10.0.0.5", NOW, 180).response.status == 503);
}

TEST_CASE("Entry: GET /api/v1/audit (V-SYO-8)")
{
	LinkData d;
	RestService s(serviceConfig(), appInfo(), ApiDescriptions(), &d);
	CHECK(s.handle(get("/api/v1/audit", "start-key"), "10.0.0.5", NOW, 180).response.status == 403);
	ServiceResult r = s.handle(get("/api/v1/audit", "ops-key"), "10.0.0.5", NOW, 180);
	CHECK(r.response.status == 200);
	CHECK(r.response.body == "{\"generated\":\"2026-06-14T14:32:05+03:00\",\"last_seq\":0,\"file\":false,"
		"\"entries\":[]}");
	CHECK(s.handle(get("/api/v1/audit?limit=0", "ops-key"), "10.0.0.5", NOW, 180).response.status == 400);
	CHECK(s.handle(get("/api/v1/audit?limit=1001", "ops-key"), "10.0.0.5", NOW, 180).response.status == 400);
	CHECK(s.handle(get("/api/v1/audit?since=x", "ops-key"), "10.0.0.5", NOW, 180).response.status == 400);
	CHECK(s.handle(get("/api/v1/audit?since=5&limit=1000", "ops-key"), "10.0.0.5", NOW, 180).response.status == 200);
}
