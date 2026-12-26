// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestAuth.h.

#include "doctest.h"
#include "RestAuth.h"
#include "RestHash.h"

using namespace rest;

static HttpRequest requestWith(const char *header, const char *value, const char *query = 0)
{
	HttpRequest r;
	r.method = "GET";
	r.path = "/api/v1/status";
	r.versionMinor = 1;
	if (header) {
		HttpHeader h;
		h.name = header;
		h.value = value;
		r.headers.push_back(h);
	}
	if (query)
		parseQuery(query, r.query);
	return r;
}

static AuthSettings settings()
{
	AuthSettings s;
	ApiKey a;
	a.clientId = "cis";
	a.sha256Hex = toHex(sha256("cis-secret"));
	a.roles = ROLE_COMMENTATOR;
	s.keys.push_back(a);
	ApiKey b;
	b.clientId = "safety-hq";
	b.sha256Hex = toHex(sha256("safety-secret"));
	b.roles = ROLE_SAFETY;
	b.allowedIps.push_back("10.0.0.7");
	b.expiresAt = 2000000000LL;
	s.keys.push_back(b);
	return s;
}

TEST_CASE("role expansion and names (section 4.1)") {
	CHECK(expandRoles(ROLE_SAFETY) == (ROLE_SAFETY | ROLE_COMMENTATOR | ROLE_PUBLIC));
	CHECK(expandRoles(ROLE_COMMENTATOR) == (ROLE_COMMENTATOR | ROLE_PUBLIC));
	CHECK(expandRoles(ROLE_OPERATIONS) == ROLE_OPERATIONS);
	CHECK(expandRoles(ROLE_ENTRY) == ROLE_ENTRY);  // no read rights of its own
	RoleSet r;
	CHECK(parseRoles(" public, safety ", r));
	CHECK(r == (ROLE_PUBLIC | ROLE_SAFETY));
	CHECK(formatRoles(r) == "public,safety");
	CHECK_FALSE(parseRoles("public,admin", r));
	CHECK(parseRoles("", r));
	CHECK(r == 0);
}

TEST_CASE("key sources (V-AUT-2)") {
	std::string k;
	CHECK(extractKey(requestWith("Authorization", "Bearer abc"), false, k));
	CHECK(k == "abc");
	CHECK(extractKey(requestWith("authorization", "bearer  abc"), false, k));
	CHECK(k == "abc");
	CHECK(extractKey(requestWith("X-API-Key", "xyz"), false, k));
	CHECK(k == "xyz");
	CHECK_FALSE(extractKey(requestWith(0, 0, "key=q"), false, k));  // only for WebSocket
	CHECK(extractKey(requestWith(0, 0, "key=q"), true, k));
	CHECK(k == "q");
	CHECK_FALSE(extractKey(requestWith("Authorization", "Basic Zm9v"), false, k));
}

TEST_CASE("authentication outcomes") {
	AuthSettings s = settings();
	AuthResult r = authenticate(s, requestWith(0, 0), false, "1.2.3.4", 1000);
	CHECK(r.outcome == AUTH_ANONYMOUS);
	CHECK(r.roles == (ROLE_PUBLIC | ROLE_COMMENTATOR));

	r = authenticate(s, requestWith("X-Api-Key", "cis-secret"), false, "1.2.3.4", 1000);
	CHECK(r.outcome == AUTH_OK);
	CHECK(r.clientId == "cis");
	CHECK(r.roles == (ROLE_COMMENTATOR | ROLE_PUBLIC));

	r = authenticate(s, requestWith("X-Api-Key", "wrong"), false, "1.2.3.4", 1000);
	CHECK(r.outcome == AUTH_INVALID_KEY);
	CHECK(r.status() == 401);
	CHECK(r.roles == 0);

	r = authenticate(s, requestWith("X-Api-Key", ""), false, "1.2.3.4", 1000);
	CHECK(r.outcome == AUTH_INVALID_KEY);

	r = authenticate(s, requestWith("X-Api-Key", "safety-secret"), false, "1.2.3.4", 1000);
	CHECK(r.outcome == AUTH_IP_NOT_ALLOWED);
	CHECK(r.status() == 403);

	r = authenticate(s, requestWith("X-Api-Key", "safety-secret"), false, "10.0.0.7", 1000);
	CHECK(r.outcome == AUTH_OK);
	CHECK((r.roles & ROLE_SAFETY));

	r = authenticate(s, requestWith("X-Api-Key", "safety-secret"), false, "10.0.0.7", 2000000000LL);
	CHECK(r.outcome == AUTH_EXPIRED_KEY);
	CHECK(r.status() == 401);
}

TEST_CASE("auth off: anonymous roles for everyone, a valid key adds its roles") {
	AuthSettings s = settings();
	s.enabled = false;
	s.anonymousRoles = ROLE_PUBLIC;
	AuthResult r = authenticate(s, requestWith(0, 0), false, "1.2.3.4", 1000);
	CHECK(r.roles == ROLE_PUBLIC);
	r = authenticate(s, requestWith("X-Api-Key", "cis-secret"), false, "1.2.3.4", 1000);
	CHECK(r.roles == (ROLE_PUBLIC | ROLE_COMMENTATOR));
	// A wrong key still fails so the client notices the mistake.
	r = authenticate(s, requestWith("X-Api-Key", "nope"), false, "1.2.3.4", 1000);
	CHECK(r.failed());
}

TEST_CASE("rate limiter fixed window (V-SEC-2)") {
	RateLimiter rl(3);
	int retry;
	CHECK(rl.allow("a", 0, retry));
	CHECK(rl.allow("a", 100, retry));
	CHECK(rl.allow("a", 200, retry));
	CHECK_FALSE(rl.allow("a", 1000, retry));
	CHECK(retry == 59);
	CHECK(rl.allow("b", 1000, retry));       // other clients unaffected
	CHECK(rl.allow("a", 60000, retry));      // new window
	rl.prune(300000);
	CHECK(rl.size() == 0);
	RateLimiter off(0);
	for (int i = 0; i < 1000; i++)
		CHECK(off.allow("a", 0, retry));
}
