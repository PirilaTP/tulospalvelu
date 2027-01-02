// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestService.h.

// Reloading restapi.xml without a restart (phase 6: V-KONF-3, V-AUT-4):
// POST /api/v1/admin/reload, RestService::reload and
// settingsNeedingRestart.

#include "doctest.h"
#include "RestService.h"
#include "RestHash.h"
#include <stdio.h>

using namespace rest;

namespace {

const long long NOW = 1781436725000LL;  // 2026-06-14T14:32:05+03:00

class ReloadData : public DataProvider {
public:
	bool ready() { return true; }
	int stage() { return 1; }
	long long dataVersion() { return 1; }
	SourceInfo source() { SourceInfo s; s.lastUpdateMs = NOW; return s; }
	HandlerResult handle(RouteId, const RouteMatch &, const HttpRequest &, RoleSet, JsonWriter &out)
	{
		out.field("name", "Testikisa");
		return HandlerResult();
	}
};

ApiKey key(const char *id, const char *secret, RoleSet roles)
{
	ApiKey k;
	k.clientId = id;
	k.sha256Hex = toHex(sha256(secret));
	k.roles = roles;
	return k;
}

RestConfig baseConfig()
{
	RestConfig c;
	c.auth.keys.push_back(key("ops", "ops-key", ROLE_OPERATIONS));
	c.auth.keys.push_back(key("cis", "cis-key", ROLE_COMMENTATOR));
	return c;
}

// The file the fake loader "reads".
struct FakeFile {
	bool valid;
	RestConfig cfg;
	int reads;
	FakeFile() : valid(true), reads(0) {}
};

bool fakeLoader(void *ctx, RestConfig &cfg, std::vector<std::string> &errors)
{
	FakeFile *f = (FakeFile *)ctx;
	f->reads++;
	if (!f->valid) {
		errors.push_back("line 7: auth.key x: sha256 must be 64 hex digits");
		return false;
	}
	cfg = f->cfg;
	return true;
}

HttpRequest request(const char *method, const std::string &target, const char *k)
{
	HttpRequestParser p((HttpLimits()));
	std::string text = std::string(method) + " " + target + " HTTP/1.1\r\nHost: tulos\r\n";
	if (k)
		text += std::string("X-Api-Key: ") + k + "\r\n";
	if (std::string(method) == "POST")
		text += "Content-Length: 0\r\n";
	text += "\r\n";
	REQUIRE(p.feed(text.data(), text.size()) == HTTP_COMPLETE);
	return p.request();
}

ServiceResult call(RestService &s, const char *method, const std::string &target, const char *k)
{
	return s.handle(request(method, target, k), "10.0.0.5", NOW, 180);
}

AppInfo app()
{
	AppInfo a;
	a.application = "HkKisaWin";
	a.startedAtMs = NOW - 60000;
	return a;
}

bool hasLine(const std::vector<std::string> &log, const std::string &part)
{
	for (size_t i = 0; i < log.size(); i++)
		if (log[i].find(part) != std::string::npos)
			return true;
	return false;
}

} // namespace

TEST_CASE("reload: a key added to the file works for the next request, a removed key is refused (V-AUT-4)")
{
	ReloadData d;
	FakeFile f;
	RestService s(baseConfig(), app(), ApiDescriptions(), &d);
	s.setConfigLoader(fakeLoader, &f);

	CHECK(call(s, "GET", "/api/v1/competition", "new-key").response.status == 401);
	CHECK(call(s, "GET", "/api/v1/competition", "cis-key").response.status == 200);

	// The file now has a new key and no longer the cis key.
	f.cfg = baseConfig();
	f.cfg.auth.keys.pop_back();
	f.cfg.auth.keys.push_back(key("grafiikka", "new-key", ROLE_COMMENTATOR));
	ServiceResult r = call(s, "POST", "/api/v1/admin/reload", "ops-key");
	CHECK(r.response.status == 200);
	CHECK(f.reads == 1);
	CHECK(r.response.body.find("\"reloaded\":true") != std::string::npos);
	CHECK(r.response.body.find("\"keys\":2") != std::string::npos);
	CHECK(r.response.body.find("\"restart_required\":[]") != std::string::npos);
	CHECK(hasLine(r.log, "config_reloaded by client=ops keys=2"));

	CHECK(call(s, "GET", "/api/v1/competition", "new-key").response.status == 200);
	CHECK(call(s, "GET", "/api/v1/competition", "cis-key").response.status == 401);
	CHECK(s.config().auth.keys.size() == 2);
}

TEST_CASE("reload: an invalid file is rejected and the running keys stay (V-KONF-3)")
{
	ReloadData d;
	FakeFile f;
	f.valid = false;
	RestService s(baseConfig(), app(), ApiDescriptions(), &d);
	s.setConfigLoader(fakeLoader, &f);

	ServiceResult r = call(s, "POST", "/api/v1/admin/reload", "ops-key");
	CHECK(r.response.status == 422);
	CHECK(r.response.body.find("\"error\":\"invalid_config\"") != std::string::npos);
	CHECK(r.response.body.find("line 7") != std::string::npos);
	CHECK(hasLine(r.log, "config_error line 7"));
	CHECK(hasLine(r.log, "config_reload_rejected by client=ops"));
	CHECK(call(s, "GET", "/api/v1/competition", "cis-key").response.status == 200);
	CHECK(s.config().auth.keys.size() == 2);
}

TEST_CASE("reload: operations role only; 503 without a loader")
{
	ReloadData d;
	FakeFile f;
	f.cfg = baseConfig();
	RestService s(baseConfig(), app(), ApiDescriptions(), &d);
	CHECK(call(s, "POST", "/api/v1/admin/reload", "ops-key").response.status == 503);
	s.setConfigLoader(fakeLoader, &f);
	CHECK(call(s, "POST", "/api/v1/admin/reload", 0).response.status == 401);
	CHECK(call(s, "POST", "/api/v1/admin/reload", "cis-key").response.status == 403);
	CHECK(call(s, "GET", "/api/v1/admin/reload", "ops-key").response.status == 405);
	CHECK(f.reads == 0);
	CHECK(call(s, "POST", "/api/v1/admin/reload", "ops-key").response.status == 200);
}

TEST_CASE("reload: settings that need a restart keep their running values and are reported")
{
	ReloadData d;
	FakeFile f;
	RestConfig running = baseConfig();
	RestService s(running, app(), ApiDescriptions(), &d);
	s.setConfigLoader(fakeLoader, &f);

	f.cfg = baseConfig();
	f.cfg.server.port = running.server.port + 1;
	f.cfg.eventsBufferSize = running.eventsBufferSize * 2;
	f.cfg.documents.queueMax = running.documents.queueMax + 3;
	f.cfg.visibility.commentatorMinLevel = 5;      // applies at once
	f.cfg.rateLimitPerMinPerKey = 7;               // applies at once
	std::vector<std::string> log;
	ReloadOutcome o = s.reload("file_change", log);
	REQUIRE(o.ok);
	REQUIRE(o.restartRequired.size() == 3);
	CHECK(o.restartRequired[0] == "server.port");
	CHECK(o.restartRequired[1] == "events.buffer_size");
	CHECK(o.restartRequired[2] == "documents.queue_max");
	CHECK(hasLine(log, "config_reloaded by file_change"));
	CHECK(hasLine(log, "warning config server.port changed: takes effect at the next start"));
	CHECK(s.config().server.port == running.server.port);
	CHECK(s.config().eventsBufferSize == running.eventsBufferSize);
	CHECK(s.config().documents.queueMax == running.documents.queueMax);
	CHECK(s.config().visibility.commentatorMinLevel == 5);
	CHECK(s.config().rateLimitPerMinPerKey == 7);
}

TEST_CASE("reload: an exposed configuration is warned about (K33)")
{
	ReloadData d;
	FakeFile f;
	RestService s(baseConfig(), app(), ApiDescriptions(), &d);
	s.setConfigLoader(fakeLoader, &f);
	f.cfg = baseConfig();
	f.cfg.auth.enabled = false;
	std::vector<std::string> log;
	// The bind address needs a restart; the warning is about the running one.
	REQUIRE(s.reload("file_change", log).ok);
	CHECK_FALSE(hasLine(log, "open_api"));
	RestConfig exposed = baseConfig();
	exposed.server.bindAddress = "0.0.0.0";
	RestService s2(exposed, app(), ApiDescriptions(), &d);
	s2.setConfigLoader(fakeLoader, &f);
	log.clear();
	REQUIRE(s2.reload("file_change", log).ok);
	CHECK(hasLine(log, "warning open_api"));
}

TEST_CASE("settingsNeedingRestart lists only the start-up settings")
{
	RestConfig a, b;
	CHECK(settingsNeedingRestart(a, b).empty());
	b.auth.keys.push_back(key("x", "x-key", ROLE_PUBLIC));
	b.visibility.allowBirthYear = !a.visibility.allowBirthYear;
	b.websocket.maxClients = a.websocket.maxClients + 1;
	b.cache.maxBytes = a.cache.maxBytes + 1;
	CHECK(settingsNeedingRestart(a, b).empty());
	b.server.bindAddress = "0.0.0.0";
	b.cache.staleMaxMs = a.cache.staleMaxMs + 1;
	b.documents.diskCache = !a.documents.diskCache;
	std::vector<std::string> v = settingsNeedingRestart(a, b);
	REQUIRE(v.size() == 3);
	CHECK(v[0] == "server.bind_address");
	CHECK(v[1] == "cache.stale_max_ms");
	CHECK(v[2] == "documents.disk_cache");
}
