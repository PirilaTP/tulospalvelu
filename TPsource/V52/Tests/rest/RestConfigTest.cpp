// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestConfig.h.

#include "doctest.h"
#include "RestConfig.h"
#include "RestHash.h"
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <time.h>

using namespace rest;

static const char *HASH_A = "2bb80d537b1da3e38bd30361aa855686bde0eacd7162fef6a25fe97bf527a25b";  // "secret"

// Sets the process time zone for one test and restores it afterwards.
struct TimeZone {
	std::string old;
	bool had;
	explicit TimeZone(const char *tz) {
		const char *o = getenv("TZ");
		had = o != 0;
		old = o ? o : "";
		set(tz);
	}
	~TimeZone() { set(had ? old.c_str() : 0); }
	static void set(const char *tz) {
#ifdef _WIN32
		_putenv_s("TZ", tz ? tz : "");
		_tzset();
#else
		if (tz)
			setenv("TZ", tz, 1);
		else
			unsetenv("TZ");
		tzset();
#endif
	}
};

TEST_CASE("defaults match V-KONF-2") {
	RestConfig c;
	CHECK(c.server.port == 8080);
	CHECK(c.server.bindAddress == "127.0.0.1");   // K33
	CHECK(c.server.maxConnections == 64);
	CHECK(c.server.maxRequestBytes == 16384);
	CHECK(c.server.corsOrigins.empty());
	CHECK(c.docs.isPublic);
	CHECK_FALSE(c.docs.publicDetails);
	CHECK(c.auth.enabled);
	CHECK(c.auth.anonymousRoles == ROLE_PUBLIC);   // K33
	CHECK(c.visibility.commentatorMinLevel == 1);
	CHECK(c.eventsBufferSize == 5000);
	CHECK(c.websocket.maxClients == 32);
	CHECK(c.safety.maxTimeMin == 240);
	CHECK(c.safety.leaderFactor == doctest::Approx(2.0));
	CHECK(c.safety.startGraceMin == 10);
	CHECK(c.safety.staleS == 60);
	CHECK_FALSE(c.entry.enabled);
	CHECK(c.entry.operations.size() == 6);
	CHECK(c.entry.operations.back() == "penalty_laps");
	CHECK(c.rateLimitPerMinPerKey == 600);
	CHECK(c.cache.maxBytes == 16L * 1024 * 1024);
	CHECK(c.documents.pdfPrinter == "Microsoft Print to PDF");
	CHECK(c.documents.cacheMaxBytes == 32L * 1024 * 1024);
}

TEST_CASE("the sha256 constant in this test is right") {
	CHECK(toHex(sha256("secret")) == HASH_A);
}

TEST_CASE("full file is read") {
	TimeZone utc("UTC0");  // expires="2026-12-31" is local time
	std::string xml = std::string(
		"\xEF\xBB\xBF<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!-- test -->\n"
		"<restapi version=\"1\">\n"
		"  <server port=\"9090\" bind_address=\"127.0.0.1\" trusted_proxies=\"127.0.0.1, ::1\"\n"
		"          public_base_url=\"https://tulos.example/\"/>\n"
		"  <docs public=\"no\" public_details=\"yes\"/>\n"
		"  <auth mode=\"on\" anonymous_roles=\"public\">\n"
		"    <key client_id=\"cis-1\" description=\"Kuuluttaja &amp; CIS\" sha256=\"") + HASH_A + "\"\n"
		"         roles=\"commentator\" ip=\"10.0.0.5,10.0.0.6\" expires=\"2026-12-31\"/>\n"
		"  </auth>\n"
		"  <safety leader_factor=\"2,5\" stale_s=\"30\"/>\n"
		"  <entry enabled=\"yes\" operations=\"dns, badge\"/>\n"
		"</restapi>\n";
	RestConfig c;
	std::vector<std::string> err;
	bool ok = parseRestConfig(xml, c, err);
	for (size_t i = 0; i < err.size(); i++)
		MESSAGE(err[i]);
	REQUIRE(ok);
	CHECK(c.server.port == 9090);
	CHECK(c.server.bindAddress == "127.0.0.1");
	REQUIRE(c.server.trustedProxies.size() == 2);
	CHECK(c.server.trustedProxies[1] == "::1");
	CHECK_FALSE(c.docs.isPublic);
	CHECK(c.auth.anonymousRoles == ROLE_PUBLIC);
	REQUIRE(c.auth.keys.size() == 1);
	CHECK(c.auth.keys[0].description == "Kuuluttaja & CIS");
	CHECK(c.auth.keys[0].allowedIps.size() == 2);
	CHECK(c.auth.keys[0].expiresAt == 1798761599LL);  // 2026-12-31T23:59:59Z
	CHECK(c.safety.leaderFactor == doctest::Approx(2.5));
	CHECK(c.safety.staleS == 30);
	CHECK(c.entry.enabled);
	CHECK(c.entry.operations.size() == 2);
	// Untouched sections keep their defaults.
	CHECK(c.websocket.maxClients == 32);
	// describe() never contains key hashes (V-KONF-4).
	std::vector<std::string> d = c.describe();
	for (size_t i = 0; i < d.size(); i++)
		CHECK(d[i].find(HASH_A) == std::string::npos);
}

static std::vector<std::string> errorsOf(const std::string &xml)
{
	RestConfig c;
	std::vector<std::string> err;
	CHECK_FALSE(parseRestConfig(xml, c, err));
	return err;
}

TEST_CASE("invalid files are rejected as a whole (V-KONF-3)") {
	CHECK(errorsOf("<restapi><server prot=\"1\"/></restapi>")[0].find("unknown setting server.prot") != std::string::npos);
	CHECK(errorsOf("<restapi><sever/></restapi>")[0].find("unknown section") != std::string::npos);
	CHECK(errorsOf("<restapi><server port=\"0\"/></restapi>")[0].find("server.port") != std::string::npos);
	CHECK(errorsOf("<restapi><server port=\"80x\"/></restapi>").size() == 1);
	CHECK(errorsOf("<restapi><docs public=\"maybe\"/></restapi>").size() == 1);
	CHECK(errorsOf("<restapi><auth mode=\"maybe\"/></restapi>").size() == 1);
	CHECK(errorsOf("<config/>")[0].find("<restapi>") != std::string::npos);
	CHECK(errorsOf("<restapi version=\"2\"/>").size() == 1);
	CHECK(errorsOf("<restapi><server/><server/></restapi>")[0].find("repeated") != std::string::npos);
	CHECK(errorsOf("<restapi><server port=\"1\" port=\"2\"/></restapi>").size() == 1);
	CHECK(errorsOf("<restapi><server>8080</server></restapi>").size() == 1);
	CHECK(errorsOf("<restapi><server port=\"1\">").size() == 1);
	CHECK(errorsOf("<restapi/><x/>").size() == 1);
	CHECK(errorsOf("<restapi a=\"&bogus;\"/>").size() == 1);
	CHECK(errorsOf(std::string("<restapi a=\"\xff\"/>")).size() == 1);
	CHECK(errorsOf("<restapi><entry operations=\"dns,reboot\"/></restapi>").size() == 1);
}

TEST_CASE("key validation") {
	CHECK(errorsOf("<restapi><auth><key client_id=\"a\" sha256=\"abc\" roles=\"public\"/></auth></restapi>").size() == 1);
	CHECK(errorsOf(std::string("<restapi><auth><key sha256=\"") + HASH_A + "\" roles=\"public\"/></auth></restapi>").size() == 1);
	CHECK(errorsOf(std::string("<restapi><auth><key client_id=\"a\" sha256=\"") + HASH_A + "\" roles=\"root\"/></auth></restapi>").size() == 1);
	CHECK(errorsOf(std::string("<restapi><auth><key client_id=\"a\" sha256=\"") + HASH_A +
		"\" roles=\"public\" expires=\"31.12.2026\"/></auth></restapi>").size() == 1);
	std::string dup = std::string("<restapi><auth><key client_id=\"a\" sha256=\"") + HASH_A +
		"\" roles=\"public\"/><key client_id=\"a\" sha256=\"" + HASH_A + "\" roles=\"public\"/></auth></restapi>";
	CHECK(errorsOf(dup).size() == 2);  // same id and same key
	CHECK(errorsOf("<restapi><auth><user/></auth></restapi>").size() == 1);
	// Upper-case hex is accepted and normalised.
	std::string upper(HASH_A);
	for (size_t i = 0; i < upper.size(); i++)
		if (upper[i] >= 'a' && upper[i] <= 'f')
			upper[i] = (char)(upper[i] - 'a' + 'A');
	RestConfig c;
	std::vector<std::string> err;
	CHECK(parseRestConfig("<restapi><auth><key client_id=\"a\" sha256=\"" + upper + "\" roles=\"public\"/></auth></restapi>", c, err));
	CHECK(c.auth.keys[0].sha256Hex == HASH_A);
}

TEST_CASE("privileged anonymous roles need explicit permission (V-AUT-3)") {
	CHECK(errorsOf("<restapi><auth anonymous_roles=\"public,safety\"/></restapi>").size() == 1);
	RestConfig c;
	std::vector<std::string> err;
	CHECK(parseRestConfig("<restapi><auth mode=\"off\" anonymous_roles=\"public,safety\" "
		"allow_anonymous_privileged=\"yes\"/></restapi>", c, err));
}

#ifndef REST_SPEC_DIR
#define REST_SPEC_DIR "../../doc/api"
#endif

TEST_CASE("the example doc/api/deploy/restapi.xml is valid") {
	FILE *f = fopen(REST_SPEC_DIR "/deploy/restapi.xml", "rb");
	REQUIRE_MESSAGE(f, "run the tests from TPsource/V52 or define REST_SPEC_DIR");
	std::string xml;
	char buf[4096];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
		xml.append(buf, n);
	fclose(f);
	RestConfig c;
	std::vector<std::string> err;
	bool ok = parseRestConfig(xml, c, err);
	for (size_t i = 0; i < err.size(); i++)
		MESSAGE(err[i]);
	CHECK(ok);
	CHECK(c.server.bindAddress == "127.0.0.1");  // K30: only the proxy reaches the program
	REQUIRE(c.auth.keys.size() == 2);
	CHECK(c.auth.keys[0].sha256Hex == toHex(sha256("example-cis")));
	CHECK(c.auth.keys[1].sha256Hex == toHex(sha256("example-safety")));
}

TEST_CASE("a date alone ends at local midnight") {
	long long t;
	{
		TimeZone fi("EET-2EEST");  // Finland in winter: UTC+2
		CHECK(parseIsoTime("2026-12-31", t));
		CHECK(t == 1798754399LL);  // 2026-12-31T23:59:59+02:00
	}
	{
		TimeZone utc("UTC0");
		CHECK(parseIsoTime("2024-02-29", t));
		CHECK(t == 1709251199LL);
	}
}

TEST_CASE("the defaults are safe: loopback only and public without a key (K33, review of #113, finding 2)") {
	RestConfig c;
	CHECK(isLoopbackAddress(c.server.bindAddress));
	CHECK(c.auth.anonymousRoles == ROLE_PUBLIC);
	CHECK(c.auth.enabled);
	CHECK(c.exposureWarning().empty());

	// A restapi.xml without <server> and <auth> keeps them.
	std::vector<std::string> err;
	REQUIRE(parseRestConfig("<restapi version=\"1\"><cache max_bytes=\"2097152\"/></restapi>", c, err));
	CHECK(c.server.bindAddress == "127.0.0.1");
	CHECK(c.auth.anonymousRoles == ROLE_PUBLIC);
	CHECK(c.exposureWarning().empty());
}

TEST_CASE("loopback addresses") {
	CHECK(isLoopbackAddress("127.0.0.1"));
	CHECK(isLoopbackAddress("127.1.2.3"));
	CHECK(isLoopbackAddress("localhost"));
	CHECK(isLoopbackAddress("::1"));
	CHECK_FALSE(isLoopbackAddress("0.0.0.0"));
	CHECK_FALSE(isLoopbackAddress("192.168.0.10"));
	CHECK_FALSE(isLoopbackAddress("1127.0.0.1"));
	CHECK_FALSE(isLoopbackAddress(""));
}

TEST_CASE("start-up warning when the API is open to other machines (K33)") {
	RestConfig c;
	c.server.bindAddress = "0.0.0.0";
	CHECK(c.exposureWarning().empty());        // public only: nothing private to expose

	c.auth.anonymousRoles = ROLE_PUBLIC | ROLE_COMMENTATOR;
	std::string w = c.exposureWarning();
	CHECK(w.find("warning open_api") == 0);
	CHECK(w.find("0.0.0.0") != std::string::npos);
	CHECK(w.find("commentator") != std::string::npos);

	c.server.bindAddress = "127.0.0.1";
	CHECK(c.exposureWarning().empty());        // loopback: only the same machine

	c.server.bindAddress = "192.168.0.5";
	c.auth.enabled = false;                    // auth=off with public only is still open
	c.auth.anonymousRoles = ROLE_PUBLIC;
	w = c.exposureWarning();
	CHECK(w.find("authentication is off") != std::string::npos);
}

TEST_CASE("log section (review of #113, finding 5)") {
	RestConfig d;
	CHECK(d.log.file == "restapi.log");
	CHECK(d.log.maxBytes == 10 * 1024 * 1024);
	CHECK(d.log.maxTarget == 200);
	CHECK(d.log.maxRejectLinesPerMin == 120);

	RestConfig c;
	std::vector<std::string> err;
	REQUIRE(parseRestConfig("<restapi><log file=\"logs\\api.log\" max_bytes=\"1048576\" max_target=\"80\" "
		"max_reject_lines_per_min=\"30\"/></restapi>", c, err));
	CHECK(c.log.file == "logs\\api.log");
	CHECK(c.log.maxBytes == 1048576);
	CHECK(c.log.maxTarget == 80);
	CHECK(c.log.maxRejectLinesPerMin == 30);

	// An empty file name switches the log off.
	REQUIRE(parseRestConfig("<restapi><log file=\"\"/></restapi>", c, err));
	CHECK(c.log.file.empty());

	CHECK(errorsOf("<restapi><log max_bytes=\"100\"/></restapi>").size() == 1);       // under 64 KB
	CHECK(errorsOf("<restapi><log max_target=\"5\"/></restapi>").size() == 1);
	CHECK(errorsOf("<restapi><log max_reject_lines_per_min=\"-1\"/></restapi>").size() == 1);
	CHECK(errorsOf("<restapi><log file=\"loki\xc3\xa4.log\"/></restapi>").size() == 1);   // not ASCII
	CHECK(errorsOf("<restapi><log unknown=\"1\"/></restapi>").size() == 1);

	bool seen = false;
	std::vector<std::string> lines = d.describe();
	for (size_t i = 0; i < lines.size(); i++)
		if (lines[i] == "log.max_bytes = 10485760")
			seen = true;
	CHECK(seen);
}

TEST_CASE("ISO 8601 times") {
	long long t;
	CHECK(parseIsoTime("1970-01-01T00:00:00Z", t));
	CHECK(t == 0);
	CHECK(parseIsoTime("2026-06-14T14:32:05+03:00", t));
	CHECK(t == 1781436725LL);
	CHECK(parseIsoTime("2024-02-29T23:59:59Z", t));
	CHECK(t == 1709251199LL);
	CHECK_FALSE(parseIsoTime("2023-02-29", t));
	CHECK_FALSE(parseIsoTime("2026-13-01", t));
	CHECK_FALSE(parseIsoTime("2026-06-14T14:32:05", t));  // zone required with a time
	CHECK_FALSE(parseIsoTime("2026-06-14 14:32:05Z", t));
	CHECK_FALSE(parseIsoTime("", t));
}
