// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestService.h.

#include "doctest.h"
#include "RestService.h"
#include "RestHash.h"

using namespace rest;

namespace {

const long long NOW = 1781436725000LL;  // 2026-06-14T14:32:05+03:00

class FakeData : public DataProvider {
public:
	FakeData() : isReady(true), lastUpdate(NOW - 2000), calls(0), lastRoles(0) {}
	bool ready() { return isReady; }
	int stage() { return 1; }
	long long dataVersion() { return 18234; }
	SourceInfo source() { SourceInfo s; s.lastUpdateMs = lastUpdate; return s; }
	HandlerResult handle(RouteId id, const RouteMatch &m, const HttpRequest &req, RoleSet roles, JsonWriter &out)
	{
		calls++;
		lastRoles = roles;
		const std::string *f = req.param("format");
		if (f && *f == "csv") {                 // another format (V-TUR-7)
			HandlerResult r;
			r.body = "a;b\r\n1;2\r\n";
			r.contentType = "text/csv; charset=utf-8";
			r.filename = "x.csv";
			return r;
		}
		if (id == R_V1_CLASS_SPLITS) {
			if (*m.param("class") != "H21")
				return HandlerResult::fail(404, "class_not_found", "Unknown class.");
			out.field("class", "H21");
			return HandlerResult();
		}
		out.field("name", "Testikisa");
		return HandlerResult();
	}
	bool isReady;
	long long lastUpdate;
	int calls;
	RoleSet lastRoles;
};

HttpRequest get(const std::string &target, const char *key = 0)
{
	HttpRequestParser p((HttpLimits()));
	std::string text = "GET " + target + " HTTP/1.1\r\nHost: tulos\r\n";
	if (key)
		text += std::string("Authorization: Bearer ") + key + "\r\n";
	text += "\r\n";
	REQUIRE(p.feed(text.data(), text.size()) == HTTP_COMPLETE);
	return p.request();
}

RestConfig config()
{
	RestConfig c;
	ApiKey ops;
	ops.clientId = "ops";
	ops.sha256Hex = toHex(sha256("ops-key"));
	ops.roles = ROLE_OPERATIONS;
	c.auth.keys.push_back(ops);
	ApiKey cis;
	cis.clientId = "cis";
	cis.sha256Hex = toHex(sha256("cis-key"));
	cis.roles = ROLE_COMMENTATOR;
	c.auth.keys.push_back(cis);
	c.auth.anonymousRoles = ROLE_PUBLIC;
	return c;
}

AppInfo app()
{
	AppInfo a;
	a.application = "HkKisaWin";
	a.appVersion = "5.21";
	a.appBuild = "5.22.002/2026-07-31";
	a.gitCommit = "abc1234";
	a.startedAtMs = NOW - 3600 * 1000;
	return a;
}

ApiDescriptions docs()
{
	ApiDescriptions d;
	d.openapiYaml = "openapi: 3.1.0\n";
	d.openapiVersion = "1.0.0";
	return d;
}

const std::string *hdr(const HttpResponse &r, const char *name)
{
	for (size_t i = 0; i < r.headers.size(); i++)
		if (equalsIgnoreCase(r.headers[i].name, name))
			return &r.headers[i].value;
	return 0;
}

} // namespace

TEST_CASE("requests to unknown paths are rate limited per client (review of #113, finding 5)") {
	FakeData d;
	RestConfig c = config();
	c.rateLimitPerMinPerKey = 50;
	RestService s(c, app(), docs(), &d);
	int notFound = 0, limited = 0;
	for (int i = 0; i < 80; i++) {
		ServiceResult r = s.handle(get("/no/such/path/" + std::string(1500, 'a')), "10.0.0.7", NOW + i, 0);
		if (r.response.status == 404)
			notFound++;
		else if (r.response.status == 429) {
			limited++;
			CHECK(hdr(r.response, "Retry-After") != 0);
		}
	}
	CHECK(notFound == 50);
	CHECK(limited == 30);
	// A real route of the same client is not affected by the unknown-path bucket.
	CHECK(s.handle(get("/api/version"), "10.0.0.7", NOW + 100, 0).response.status == 200);
	// Another address has its own bucket.
	CHECK(s.handle(get("/no/such/path"), "10.0.0.8", NOW + 100, 0).response.status == 404);
	// An unlimited setting (0) does not limit.
	c.rateLimitPerMinPerKey = 0;
	RestService u(c, app(), docs(), &d);
	for (int i = 0; i < 100; i++)
		CHECK(u.handle(get("/nothing"), "10.0.0.9", NOW + i, 0).response.status == 404);
}

TEST_CASE("4xx request lines go through the log budget and are summarised (finding 5)") {
	FakeData d;
	RestConfig c = config();
	c.rateLimitPerMinPerKey = 0;
	c.log.maxRejectLinesPerMin = 5;
	RestService s(c, app(), docs(), &d);
	int lines = 0;
	for (int i = 0; i < 100; i++) {
		ServiceResult r = s.handle(get("/nothing"), "10.0.0.1", NOW + i, 0);
		lines += (int)r.log.size();
	}
	CHECK(lines == 5);

	// 2xx lines are never held back.
	for (int i = 0; i < 20; i++)
		CHECK(s.handle(get("/api/version"), "10.0.0.1", NOW + 200, 0).log.size() == 1);

	// The next minute starts with the summary of the 95 suppressed lines.
	ServiceResult r = s.handle(get("/nothing"), "10.0.0.1", NOW + 61000, 0);
	REQUIRE(r.log.size() == 2);
	CHECK(r.log[0] == "log_suppressed 95 request lines in the last minute");
	CHECK(r.log[1].find("GET /nothing 404") != std::string::npos);
}

TEST_CASE("the logged request target is cut (finding 5)") {
	FakeData d;
	RestService s(config(), app(), docs(), &d);
	std::string target = "/api/version?x=" + std::string(2000, 'b');
	ServiceResult r = s.handle(get(target), "10.0.0.1", NOW, 0);
	REQUIRE(r.log.size() == 1);
	CHECK(r.log[0].size() < 300);
	CHECK(r.log[0].find("...") != std::string::npos);
	CHECK(r.log[0].find(" 200") == r.log[0].size() - 4);

	// The key in the query string is hidden before the cut.
	RestConfig c = config();
	c.log.maxTarget = 20;
	RestService t(c, app(), docs(), &d);
	ServiceResult k = t.handle(get("/api/v1/ws?key=SECRETSECRETSECRET"), "10.0.0.1", NOW, 0);
	for (size_t i = 0; i < k.log.size(); i++)
		CHECK(k.log[i].find("SECRETSECRET") == std::string::npos);
}

TEST_CASE("a rejected request line is budgeted too") {
	FakeData d;
	RestConfig c = config();
	c.log.maxRejectLinesPerMin = 2;
	RestService s(c, app(), docs(), &d);
	int lines = 0;
	for (int i = 0; i < 10; i++)
		lines += (int)s.parseError(400, "bad_request", "10.0.0.1", NOW + i).log.size();
	CHECK(lines == 2);
}

TEST_CASE("iso time with offset (V-API-5)") {
	CHECK(RestService::isoTime(NOW, 180) == "2026-06-14T14:32:05+03:00");
	CHECK(RestService::isoTime(0, 0) == "1970-01-01T00:00:00+00:00");
	CHECK(RestService::isoTime(NOW, -330) == "2026-06-14T06:02:05-05:30");
	CHECK(RestService::isoTime(951782400000LL, 0) == "2000-02-29T00:00:00+00:00");
}

TEST_CASE("every response has X-Api-Version; errors use the common body (V-VER-3, V-API-7)") {
	FakeData d;
	RestService s(config(), app(), docs(), &d);
	ServiceResult r = s.handle(get("/api/v1/nothing"), "10.0.0.1", NOW, 180);
	CHECK(r.response.status == 404);
	REQUIRE(hdr(r.response, "X-Api-Version"));
	CHECK(*hdr(r.response, "X-Api-Version") == REST_API_VERSION);
	CHECK(r.response.body == "{\"error\":\"not_found\",\"message\":\"Unknown path.\"}");
}

TEST_CASE("version is open and hides details without operations (V-VER-1, V-VER-6)") {
	FakeData d;
	RestService s(config(), app(), docs(), &d);
	ServiceResult r = s.handle(get("/api/version"), "10.0.0.1", NOW, 180);
	REQUIRE(r.response.status == 200);
	const std::string &b = r.response.body;
	CHECK(b.find("\"service\":\"tulospalvelu-rest\"") != std::string::npos);
	CHECK(b.find("\"domain\":\"individual\"") != std::string::npos);
	CHECK(b.find("\"git_commit\":null") != std::string::npos);
	CHECK(b.find("\"uptime_s\":null") != std::string::npos);
	CHECK(b.find("\"openapi_version\":\"1.0.0\"") != std::string::npos);
	CHECK(b.find("\"asyncapi_version\":null") != std::string::npos);
	CHECK(b.find("\"auth\":\"on\"") != std::string::npos);

	r = s.handle(get("/api/v1/version", "ops-key"), "10.0.0.1", NOW, 180);
	CHECK(r.response.body.find("\"git_commit\":\"abc1234\"") != std::string::npos);
	CHECK(r.response.body.find("\"uptime_s\":3600") != std::string::npos);
	CHECK(r.response.body.find("\"started_at\":\"2026-06-14T13:32:05+03:00\"") != std::string::npos);
}

TEST_CASE("docs.public = no requires a key for descriptions, not for health") {
	FakeData d;
	RestConfig c = config();
	c.docs.isPublic = false;
	RestService s(c, app(), docs(), &d);
	CHECK(s.handle(get("/api/version"), "10.0.0.1", NOW, 0).response.status == 401);
	CHECK(s.handle(get("/api/version", "cis-key"), "10.0.0.1", NOW, 0).response.status == 200);
	CHECK(s.handle(get("/api/health"), "10.0.0.1", NOW, 0).response.status == 200);
}

TEST_CASE("/api/docs: the generated page with the program name, else the route table (V-SPEC-6)") {
	FakeData d;
	ApiDescriptions g = docs();
	g.docsHtml = "<p>" DOCS_APP_MARK ", API 1.0.0</p>";
	AppInfo a = app();
	a.application = "Hk<Win>";
	RestService s(config(), a, g, &d);
	ServiceResult r = s.handle(get("/api/docs"), "10.0.0.1", NOW, 0);
	CHECK(r.response.status == 200);
	CHECK(r.response.body == "<p>Hk&lt;Win&gt; 5.21, API 1.0.0</p>");
	const std::string *t = hdr(r.response, "Content-Type");
	REQUIRE(t);
	CHECK(*t == "text/html; charset=utf-8");

	RestService m(config(), app(), docs(), &d);   // no generated page in the build
	r = m.handle(get("/api/docs"), "10.0.0.1", NOW, 0);
	CHECK(r.response.status == 200);
	CHECK(r.response.body.find("/api/v1/safety/history") != std::string::npos);
}

TEST_CASE("health reports not_ready and stale (V-VER-7)") {
	FakeData d;
	RestService s(config(), app(), docs(), &d);
	ServiceResult r = s.handle(get("/api/health"), "10.0.0.1", NOW, 0);
	CHECK(r.response.status == 200);
	CHECK(r.response.body == "{\"status\":\"ok\"}");
	d.isReady = false;
	d.lastUpdate = NOW - 61000;
	r = s.handle(get("/api/health"), "10.0.0.1", NOW, 0);
	CHECK(r.response.status == 503);
	CHECK(r.response.body == "{\"status\":\"degraded\",\"reasons\":[\"not_ready\",\"stale\"]}");
}

TEST_CASE("data responses carry the envelope (V-API-10)") {
	FakeData d;
	RestService s(config(), app(), docs(), &d);
	ServiceResult r = s.handle(get("/api/v1/competition"), "10.0.0.1", NOW, 180);
	REQUIRE(r.response.status == 200);
	CHECK(r.response.body == "{\"generated\":\"2026-06-14T14:32:05+03:00\",\"stage\":1,\"data_version\":18234,"
		"\"source\":{\"mode\":\"network-client\",\"last_update\":\"2026-06-14T14:32:03+03:00\","
		"\"last_update_age_s\":2},\"name\":\"Testikisa\"}");
	CHECK(d.lastRoles == ROLE_PUBLIC);
}

TEST_CASE("a handler's own format is sent without the envelope (V-TUR-7)") {
	FakeData d;
	RestService s(config(), app(), docs(), &d);
	ServiceResult r = s.handle(get("/api/v1/competition?format=csv"), "10.0.0.1", NOW, 180);
	REQUIRE(r.response.status == 200);
	CHECK(r.response.body == "a;b\r\n1;2\r\n");
	CHECK(*hdr(r.response, "Content-Type") == "text/csv; charset=utf-8");
	CHECK(*hdr(r.response, "Content-Disposition") == "attachment; filename=\"x.csv\"");
	CHECK(*hdr(r.response, "Cache-Control") == "no-cache");
}

TEST_CASE("handler errors and not_ready") {
	FakeData d;
	RestService s(config(), app(), docs(), &d);
	ServiceResult r = s.handle(get("/api/v1/classes/D99/splits"), "10.0.0.1", NOW, 0);
	CHECK(r.response.status == 404);
	CHECK(r.response.body.find("class_not_found") != std::string::npos);
	d.isReady = false;
	r = s.handle(get("/api/v1/classes"), "10.0.0.1", NOW, 0);
	CHECK(r.response.status == 503);
	CHECK(r.response.body.find("not_ready") != std::string::npos);
}

TEST_CASE("roles: anonymous 401, wrong role 403, invalid key 401 and logged (V-SEC-4)") {
	FakeData d;
	RestService s(config(), app(), docs(), &d);
	ServiceResult r = s.handle(get("/api/v1/status"), "10.0.0.1", NOW, 0);
	CHECK(r.response.status == 401);
	CHECK(hdr(r.response, "WWW-Authenticate"));
	CHECK(s.handle(get("/api/v1/status", "cis-key"), "10.0.0.1", NOW, 0).response.status == 200);
	CHECK(s.handle(get("/api/v1/status/connections", "cis-key"), "10.0.0.1", NOW, 0).response.status == 403);
	CHECK(s.handle(get("/api/v1/status/connections", "ops-key"), "10.0.0.1", NOW, 0).response.status == 200);
	r = s.handle(get("/api/v1/classes", "bad"), "10.0.0.1", NOW, 0);
	CHECK(r.response.status == 401);
	bool logged = false;
	for (size_t i = 0; i < r.log.size(); i++)
		if (r.log[i].find("auth_failure 10.0.0.1 invalid_key") == 0)
			logged = true;
	CHECK(logged);
}

TEST_CASE("failed key attempts are limited per address, log stays bounded") {
	FakeData d;
	RestService s(config(), app(), docs(), &d);
	size_t lines = 0;
	for (int i = 0; i < 10; i++) {
		ServiceResult r = s.handle(get("/api/v1/classes", "bad"), "10.0.0.1", NOW + i, 0);
		CHECK(r.response.status == 401);
		for (size_t k = 0; k < r.log.size(); k++)
			if (r.log[k].find("auth_failure") == 0)
				lines++;
	}
	CHECK(lines == 11);  // ten auth_failure lines and one auth_failure_limit
	// Used up: even a valid key from this address gets 429, nothing logged.
	ServiceResult r = s.handle(get("/api/v1/status", "ops-key"), "10.0.0.1", NOW + 20, 0);
	CHECK(r.response.status == 429);
	REQUIRE(hdr(r.response, "Retry-After"));
	r = s.handle(get("/api/v1/classes", "bad"), "10.0.0.1", NOW + 30, 0);
	CHECK(r.response.status == 429);
	for (size_t i = 0; i < r.log.size(); i++)
		CHECK(r.log[i].find("auth_failure") == std::string::npos);
	// Anonymous reads and other addresses are not affected.
	CHECK(s.handle(get("/api/v1/classes"), "10.0.0.1", NOW + 40, 0).response.status == 200);
	CHECK(s.handle(get("/api/v1/status", "ops-key"), "10.0.0.2", NOW + 40, 0).response.status == 200);
	// The next window starts over.
	CHECK(s.handle(get("/api/v1/status", "ops-key"), "10.0.0.1", NOW + 60000, 0).response.status == 200);
}

TEST_CASE("relay-only path in an individual competition is 400 (V-API-11)") {
	FakeData d;
	RestService s(config(), app(), docs(), &d);
	ServiceResult r = s.handle(get("/api/v1/classes/H21/legs/1/splits"), "10.0.0.1", NOW, 0);
	CHECK(r.response.status == 400);
	CHECK(d.calls == 0);
}

TEST_CASE("405 with Allow") {
	FakeData d;
	RestService s(config(), app(), docs(), &d);
	HttpRequest req = get("/api/v1/classes");
	req.method = "DELETE";
	ServiceResult r = s.handle(req, "10.0.0.1", NOW, 0);
	CHECK(r.response.status == 405);
	REQUIRE(hdr(r.response, "Allow"));
	CHECK(*hdr(r.response, "Allow") == "GET, HEAD");
}

TEST_CASE("rate limit per key, health not counted (V-SEC-2, V-VER-7)") {
	FakeData d;
	RestConfig c = config();
	c.rateLimitPerMinPerKey = 2;
	RestService s(c, app(), docs(), &d);
	CHECK(s.handle(get("/api/v1/classes"), "10.0.0.1", NOW, 0).response.status == 200);
	CHECK(s.handle(get("/api/v1/classes"), "10.0.0.1", NOW, 0).response.status == 200);
	ServiceResult r = s.handle(get("/api/v1/classes"), "10.0.0.1", NOW, 0);
	CHECK(r.response.status == 429);
	CHECK(hdr(r.response, "Retry-After"));
	CHECK(s.handle(get("/api/v1/classes"), "10.0.0.2", NOW, 0).response.status == 200);  // other client
	CHECK(s.handle(get("/api/health"), "10.0.0.1", NOW, 0).response.status == 200);
}

TEST_CASE("descriptions: ETag and 304, 503 when not embedded (V-SPEC-5)") {
	FakeData d;
	RestService s(config(), app(), docs(), &d);
	ServiceResult r = s.handle(get("/api/v1/openapi.yaml"), "10.0.0.1", NOW, 0);
	REQUIRE(r.response.status == 200);
	CHECK(r.response.body == "openapi: 3.1.0\n");
	REQUIRE(hdr(r.response, "ETag"));
	std::string etag = *hdr(r.response, "ETag");
	CHECK(*hdr(r.response, "Cache-Control") == "no-cache");
	HttpRequest cond = get("/api/v1/openapi.yaml");
	HttpHeader h;
	h.name = "If-None-Match";
	h.value = "W/" + etag;
	cond.headers.push_back(h);
	CHECK(s.handle(cond, "10.0.0.1", NOW, 0).response.status == 304);
	CHECK(s.handle(get("/api/v1/asyncapi.json"), "10.0.0.1", NOW, 0).response.status == 503);
}

TEST_CASE("key is not written to the access log (V-PRX-12)") {
	FakeData d;
	RestService s(config(), app(), docs(), &d);
	ServiceResult r = s.handle(get("/api/v1/classes?key=cis-key"), "10.0.0.1", NOW, 0);
	for (size_t i = 0; i < r.log.size(); i++)
		CHECK(r.log[i].find("cis-key") == std::string::npos);
}

TEST_CASE("CORS only for configured origins (V-SEC-3)") {
	FakeData d;
	RestConfig c = config();
	c.server.corsOrigins.push_back("https://cis.example");
	RestService s(c, app(), docs(), &d);
	HttpRequest req = get("/api/v1/classes");
	HttpHeader o;
	o.name = "Origin";
	o.value = "https://cis.example";
	req.headers.push_back(o);
	ServiceResult r = s.handle(req, "10.0.0.1", NOW, 0);
	REQUIRE(hdr(r.response, "Access-Control-Allow-Origin"));
	req.headers.back().value = "https://evil.example";
	r = s.handle(req, "10.0.0.1", NOW, 0);
	CHECK_FALSE(hdr(r.response, "Access-Control-Allow-Origin"));
	HttpRequest pre = get("/api/v1/classes");
	pre.method = "OPTIONS";
	o.value = "https://cis.example";
	pre.headers.push_back(o);
	r = s.handle(pre, "10.0.0.1", NOW, 0);
	CHECK(r.response.status == 204);
	CHECK(hdr(r.response, "Access-Control-Allow-Methods"));
}

TEST_CASE("forwarded client address used for key IP checks (V-SEC-5)") {
	FakeData d;
	RestConfig c = config();
	c.server.trustedProxies.push_back("127.0.0.1");
	c.auth.keys[1].allowedIps.push_back("192.168.1.20");
	RestService s(c, app(), docs(), &d);
	HttpRequest req = get("/api/v1/status", "cis-key");
	HttpHeader h;
	h.name = "X-Forwarded-For";
	h.value = "192.168.1.20";
	req.headers.push_back(h);
	CHECK(s.handle(req, "127.0.0.1", NOW, 0).response.status == 200);
	CHECK(s.handle(req, "10.9.9.9", NOW, 0).response.status == 403);  // untrusted peer
}

namespace {

// A provider whose class splits come from a read model of version 7.
struct ModelData : public FakeData {
	ModelData() : prepares(0), dones(0), modelVersion(7), clock(false), fail(false) {}
	PrepareResult prepare(RouteId, const RouteMatch &, const HttpRequest &, RoleSet)
	{
		prepares++;
		PrepareResult p;
		if (fail) {
			p.result = HandlerResult::fail(404, "class_not_found", "Unknown class.");
			return p;
		}
		p.dataVersion = modelVersion;
		p.cacheable = true;
		p.clockDependent = clock;
		return p;
	}
	void done() { dones++; }
	int prepares, dones;
	long long modelVersion;
	bool clock, fail;
};

} // namespace

TEST_CASE("model operations: version in the envelope, ETag, 304 and cache (V-VM-4, V-VM-7, V-PAIV-1)") {
	ModelData d;
	RestService s(config(), app(), docs(), &d);
	ServiceResult r = s.handle(get("/api/v1/classes/H21/splits"), "10.0.0.1", NOW, 180);
	REQUIRE(r.response.status == 200);
	CHECK(r.response.body.find("\"data_version\":7,") != std::string::npos);
	REQUIRE(hdr(r.response, "ETag"));
	std::string etag = *hdr(r.response, "ETag");
	CHECK(etag.find("\"v7-") == 0);
	CHECK(d.calls == 1);
	CHECK(d.dones == 1);

	// Same version: from the cache, the handler is not called.
	r = s.handle(get("/api/v1/classes/H21/splits"), "10.0.0.1", NOW + 5000, 180);
	CHECK(r.response.status == 200);
	CHECK(d.calls == 1);
	CHECK(d.dones == 2);
	CHECK(s.cacheStats().hits == 1);

	// If-None-Match: 304 without a body.
	HttpRequest req = get("/api/v1/classes/H21/splits");
	HttpHeader h;
	h.name = "If-None-Match";
	h.value = etag;
	req.headers.push_back(h);
	r = s.handle(req, "10.0.0.1", NOW, 180);
	CHECK(r.response.status == 304);
	CHECK(r.response.body.empty());
	CHECK(d.calls == 1);

	// A new version: new ETag, built again.
	d.modelVersion = 8;
	r = s.handle(req, "10.0.0.1", NOW, 180);
	CHECK(r.response.status == 200);
	CHECK(*hdr(r.response, "ETag") != etag);
	CHECK(d.calls == 2);

	// Another parameter or role is another key.
	r = s.handle(get("/api/v1/classes/H21/splits?min_level=5"), "10.0.0.1", NOW, 180);
	CHECK(d.calls == 3);
	r = s.handle(get("/api/v1/classes/H21/splits", "cis-key"), "10.0.0.1", NOW, 180);
	CHECK(d.calls == 4);

	// Clock-dependent answers change ETag every second (V-VM-8).
	d.clock = true;
	r = s.handle(get("/api/v1/classes/H21/splits"), "10.0.0.1", NOW, 180);
	std::string e1 = *hdr(r.response, "ETag");
	r = s.handle(get("/api/v1/classes/H21/splits"), "10.0.0.1", NOW + 1000, 180);
	CHECK(*hdr(r.response, "ETag") != e1);

	// A failed prepare is answered as an error, and done() still runs.
	d.fail = true;
	int dones = d.dones;
	r = s.handle(get("/api/v1/classes/H21/splits"), "10.0.0.1", NOW, 180);
	CHECK(r.response.status == 404);
	CHECK(d.dones == dones + 1);

	// status/api: operations only, with the cache statistics (V-STA-5, V-VM-10).
	CHECK(s.handle(get("/api/v1/status/api"), "10.0.0.1", NOW, 180).response.status == 401);
	CHECK(s.handle(get("/api/v1/status/api", "cis-key"), "10.0.0.1", NOW, 180).response.status == 403);
	r = s.handle(get("/api/v1/status/api", "ops-key"), "10.0.0.1", NOW, 180);
	REQUIRE(r.response.status == 200);
	CHECK(r.response.body.find("\"uptime_s\":3600,\"ready\":true,\"response_cache\":{\"hits\":") !=
		std::string::npos);
	CHECK(r.response.body.find("\"max_bytes\":16777216") != std::string::npos);
	CHECK(r.response.body.find("\"documents\"") == std::string::npos);   // no store set
	// Document statistics when a store is set (V-TVM-14).
	DocStore store(DocSettings::from(config().documents));
	store.lookup("k", DOC_PDF, "", "v", NOW);
	s.setDocStore(&store);
	r = s.handle(get("/api/v1/status/api", "ops-key"), "10.0.0.1", NOW, 180);
	CHECK(r.response.body.find("\"documents\":{\"disabled\":false,\"cache\":{\"entries\":0") != std::string::npos);
	CHECK(r.response.body.find("\"pdf\":{\"requests\":1,") != std::string::npos);
	// The PDF printer (V-TLS-32): not found unless set.
	CHECK(r.response.body.find("\"pdf_printer\":{\"available\":false,\"printer\":\"Microsoft Print to PDF\"}") !=
		std::string::npos);
	s.setDocStore(0);
	d.isReady = false;
	r = s.handle(get("/api/v1/status/api", "ops-key"), "10.0.0.1", NOW, 180);
	CHECK(r.response.status == 200);   // answered also before the data are loaded
	CHECK(r.response.body.find("\"ready\":false") != std::string::npos);
}

TEST_CASE("domain restrictions of the phase 2 operations (V-API-11)") {
	FakeData d;
	RestService s(config(), app(), docs(), &d);
	ServiceResult r = s.handle(get("/api/v1/teams/5"), "10.0.0.1", NOW, 180);
	CHECK(r.response.status == 400);
	CHECK(r.response.body.find("relay_only") != std::string::npos);
	r = s.handle(get("/api/v1/classes/H21/legs/1/standings"), "10.0.0.1", NOW, 180);
	CHECK(r.response.body.find("leg_not_applicable") != std::string::npos);
	AppInfo relay = app();
	relay.relay = true;
	RestService v(config(), relay, docs(), &d);
	r = v.handle(get("/api/v1/competitors/5"), "10.0.0.1", NOW, 180);
	CHECK(r.response.status == 400);
	CHECK(r.response.body.find("individual_only") != std::string::npos);
	// The commentator operations need that role.
	CHECK(s.handle(get("/api/v1/controls/31/passings"), "10.0.0.1", NOW, 180).response.status == 401);
	CHECK(s.handle(get("/api/v1/controls/31/passings", "cis-key"), "10.0.0.1", NOW, 180).response.status == 200);
}
