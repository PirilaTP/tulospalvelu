// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestRouter.h.

#include "doctest.h"
#include "RestRouter.h"
#include <string.h>

using namespace rest;

TEST_CASE("static and parameterised routes") {
	RouteMatch m = matchRoute("GET", "/api/version");
	REQUIRE(m.status == MATCH_OK);
	CHECK(m.route->id == R_API_VERSION);

	m = matchRoute("GET", "/api/v1/classes/H21/splits");
	REQUIRE(m.status == MATCH_OK);
	CHECK(m.route->id == R_V1_CLASS_SPLITS);
	REQUIRE(m.param("class"));
	CHECK(*m.param("class") == "H21");

	m = matchRoute("GET", "/api/v1/classes/H21/legs/2/splits");
	REQUIRE(m.status == MATCH_OK);
	CHECK(m.route->id == R_V1_CLASS_LEG_SPLITS);
	CHECK(*m.param("leg") == "2");
}

TEST_CASE("segments are decoded after the split: %2F stays in a value (review of PR #118, finding 5)") {
	RouteMatch m = matchRoute("GET", "/api/v1/classes/H21%2FB/splits");
	REQUIRE(m.status == MATCH_OK);
	CHECK(m.route->id == R_V1_CLASS_SPLITS);
	CHECK(*m.param("class") == "H21/B");
	m = matchRoute("GET", "/api/v1/classes/H%2021/splits");
	REQUIRE(m.status == MATCH_OK);
	CHECK(*m.param("class") == "H 21");
	// An escaped literal segment matches too; a bad escape does not.
	CHECK(matchRoute("GET", "/api/v1/%63lasses").status == MATCH_OK);
	CHECK(matchRoute("GET", "/api/v1/classes/H%2/splits").status == MATCH_NOT_FOUND);
	// A decoded "/" in the class name was a new segment before: 404.
	CHECK(matchRoute("GET", "/api/v1/classes/H21/B/splits").status == MATCH_NOT_FOUND);
}

TEST_CASE("HEAD matches GET, other methods give 405 with Allow") {
	CHECK(matchRoute("HEAD", "/api/v1/classes").status == MATCH_OK);
	RouteMatch m = matchRoute("POST", "/api/v1/classes");
	CHECK(m.status == MATCH_METHOD_NOT_ALLOWED);
	CHECK(m.allow == "GET, HEAD");
}

TEST_CASE("unknown paths give 404") {
	CHECK(matchRoute("GET", "/api/v1/classes/").status == MATCH_NOT_FOUND);
	CHECK(matchRoute("GET", "/api/v1/classes//splits").status == MATCH_NOT_FOUND);
	CHECK(matchRoute("GET", "/api/v2/classes").status == MATCH_NOT_FOUND);
	CHECK(matchRoute("GET", "").status == MATCH_NOT_FOUND);
	CHECK(matchRoute("GET", "api").status == MATCH_NOT_FOUND);
}

TEST_CASE("role requirements") {
	const RouteDef *status = matchRoute("GET", "/api/v1/status").route;
	REQUIRE(status);
	CHECK_FALSE(routeAllows(*status, ROLE_PUBLIC));
	CHECK(routeAllows(*status, ROLE_COMMENTATOR));
	CHECK(routeAllows(*status, ROLE_SAFETY));       // includes commentator
	CHECK(routeAllows(*status, ROLE_OPERATIONS));
	CHECK_FALSE(routeAllows(*status, ROLE_ENTRY));
	const RouteDef *conn = matchRoute("GET", "/api/v1/status/connections").route;
	CHECK_FALSE(routeAllows(*conn, ROLE_SAFETY));
	CHECK(routeAllows(*conn, ROLE_OPERATIONS));
	const RouteDef *ver = matchRoute("GET", "/api/version").route;
	CHECK(routeAllows(*ver, 0));
}

TEST_CASE("route table is consistent") {
	size_t n;
	const RouteDef *rt = routeTable(n);
	CHECK(n == (size_t)R_ROUTE_COUNT);
	for (size_t i = 0; i < n; i++) {
		INFO(rt[i].pattern);
		CHECK(rt[i].id == (RouteId)i);
		CHECK(strncmp(rt[i].pattern, "/api", 4) == 0);  // V-PRX-3
		CHECK((rt[i].access == ACCESS_OPEN) == (rt[i].roles == 0));
		for (size_t j = 0; j < i; j++) {
			CHECK(strcmp(rt[i].operationId, rt[j].operationId) != 0);
			CHECK_FALSE((strcmp(rt[i].pattern, rt[j].pattern) == 0 && strcmp(rt[i].method, rt[j].method) == 0));
		}
	}
}
