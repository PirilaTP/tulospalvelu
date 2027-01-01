// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila

// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.

// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.

// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

// REST API: route table and matching (V-API-1, V-API-2, V-API-7, V-SPEC-4).
// The table is the single list of implemented operations; the unit test
// compares it with doc/api/openapi.yaml in both directions (V-TST-6).
// Pure unit, C++03. Tested in Tests/rest/RestRouterTest.cpp.

#ifndef RESTROUTER_DEFINED
#define RESTROUTER_DEFINED

#include <string>
#include <vector>
#include "RestAuth.h"

namespace rest {

// Operation identifiers; the same names are the operationId values in
// openapi.yaml.
enum RouteId {
	R_API_ROOT,
	R_API_VERSION,
	R_API_HEALTH,
	R_API_DOCS,
	R_V1_ROOT,
	R_V1_VERSION,
	R_V1_OPENAPI_JSON,
	R_V1_OPENAPI_YAML,
	R_V1_ASYNCAPI_JSON,
	R_V1_ASYNCAPI_YAML,
	R_V1_COMPETITION,
	R_V1_CLASSES,
	R_V1_CLASS_SPLITS,
	R_V1_CLASS_LEG_SPLITS,
	R_V1_CONTROLS,
	R_V1_STATUS,
	R_V1_STATUS_CONNECTIONS,
	R_V1_CLASS_STANDINGS,       // phase 2 (V-SRJ-1..6)
	R_V1_CLASS_LEG_STANDINGS,
	R_V1_CONTROL_PASSINGS,      // V-PST-1..5
	R_V1_CONTROL_EXPECTED,      // phase 6: approaching the control (V-PST-7)
	R_V1_CONTROL_BEST,          // best time and leader at the control (V-PST-8)
	R_V1_COMPETITORS,           // V-KLP-3
	R_V1_COMPETITORS_COMPARE,   // phase 6: two competitors' splits (V-KLP-7); before {bib}
	R_V1_COMPETITOR,            // V-KLP-1
	R_V1_TEAM,                  // V-KLP-1, V-API-11
	R_V1_TEAM_LEG,
	R_V1_STATUS_API,            // V-STA-5, V-VM-10
	R_V1_WS,                    // phase 3: WebSocket upgrade (V-WS-1, V-WS-2)
	R_V1_SAFETY_SUMMARY,        // V-TUR-1, V-TUR-6
	R_V1_SAFETY_IN_FOREST,      // V-TUR-2..4
	R_V1_SAFETY_LAST_SEEN,      // V-TUR-6
	R_V1_SAFETY_CHANGEOVER,     // V-TUR-10..15 (relay)
	R_V1_SAFETY_HISTORY,        // V-TUR-8: in the forest over time
	R_V1_RESULTS_CLASS_HTML,    // phase 4: result lists (V-TLS-1, V-TLS-20)
	R_V1_RESULTS_LEG_HTML,      // relay leg results (V-TLS-11)
	R_V1_RESULTS_HTML,          // several classes (?classes=, V-TLS-12)
	R_V1_RESULTS_CLASS_JSON,    // the same as JSON (V-TLS-50 - V-TLS-53)
	R_V1_RESULTS_LEG_JSON,
	R_V1_RESULTS_JSON,
	R_V1_RESULTS_IOF,           // IOF XML 3.0 of the whole competition (V-TLS-40)
	R_V1_RESULTS_CLASS_PDF,     // PDF through the program's printer pipeline (V-TLS-30)
	R_V1_RESULTS_LEG_PDF,
	R_V1_RESULTS_PDF,
	R_V1_PING,                  // phase 5: key and link check (V-SYO-23)
	R_V1_AUDIT,                 // audit log of data entry (V-SYO-8)
	R_V1_COMPETITOR_DNS,        // batch 2: POST .../dns (V-SYO-1, V-SYO-22)
	R_V1_COMPETITOR_DNS_CLEAR,  // DELETE .../dns (V-SYO-2)
	R_V1_COMPETITOR_OPEN,       // POST .../open (V-SYO-2, V-SYO-22)
	R_V1_TEAM_LEG_DNS,          // relay leg (V-SYO-1)
	R_V1_TEAM_LEG_DNS_CLEAR,
	R_V1_TEAM_LEG_OPEN,
	R_V1_DNS_BATCH,             // POST /api/v1/dns (V-SYO-11)
	R_V1_COMPETITOR_START,      // batch 3: GET .../start-time (record ETag)
	R_V1_COMPETITOR_START_SET,  // PUT .../start-time (V-SYO-3, -3a, -4)
	R_V1_COMPETITOR_BADGE,      // batch 4: PUT .../badge (V-SYO-13..15)
	R_V1_TEAM_LEG_BADGE,        // relay leg
	R_V1_COMPETITOR_PENALTIES,      // batch 5: GET .../penalties (V-SYO-16..18)
	R_V1_COMPETITOR_PENALTIES_SET,  // PUT .../penalties
	R_V1_COMPETITOR_PENALTY,        // PUT .../penalties/{n}
	R_V1_TEAM_LEG_PENALTIES,        // relay leg
	R_V1_TEAM_LEG_PENALTIES_SET,
	R_V1_TEAM_LEG_PENALTY,
	R_V1_TEAM_LEG_RUNNER,           // batch 6: PUT .../runner (V-SYO-19..21)
	R_V1_COMPETITOR_PENALTY_LAPS,   // batch 7: GET .../penalty-laps (V-SYO-26..29)
	R_V1_COMPETITOR_PENALTY_LAPS_ADD, // POST .../penalty-laps
	R_V1_TEAM_LEG_PENALTY_LAPS,     // relay leg
	R_V1_TEAM_LEG_PENALTY_LAPS_ADD,
	R_V1_PENALTIES_LIST,            // GET /api/v1/penalties (V-SYO-29)
	R_V1_ADMIN_RELOAD,              // phase 6: reread restapi.xml (V-KONF-3, V-AUT-4)
	R_ROUTE_COUNT
};

enum RouteAccess {
	ACCESS_OPEN,      // no key needed (version, health, descriptions; V-VER-6, V-VER-7)
	ACCESS_ROLES,     // one of minRoles needed
	ACCESS_KEY        // any valid key, whatever its roles; without a key
	                  // only when authentication is off (V-SYO-23)
};

// Domain restriction of an operation (V-API-11).
enum RouteDomain {
	DOMAIN_ANY,
	DOMAIN_RELAY_ONLY,
	DOMAIN_INDIVIDUAL_ONLY
};

#pragma pack(push, 8)

struct RouteDef {
	RouteId id;
	const char *method;       // "GET"
	const char *pattern;      // "/api/v1/classes/{class}/splits"
	const char *operationId;  // "getClassSplits"
	RouteAccess access;
	RoleSet roles;            // any one of these (after expandRoles)
	RouteDomain domain;
};

struct PathParam {
	std::string name;
	std::string value;
};

enum MatchStatus {
	MATCH_OK = 0,
	MATCH_NOT_FOUND = 404,
	MATCH_METHOD_NOT_ALLOWED = 405
};

struct RouteMatch {
	MatchStatus status;
	const RouteDef *route;            // set when MATCH_OK
	std::vector<PathParam> params;
	std::string allow;                // "GET, HEAD" for 405
	RouteMatch() : status(MATCH_NOT_FOUND), route(0) {}
	const std::string *param(const char *name) const;
};

#pragma pack(pop)

// The route table of this build. count receives the number of entries.
const RouteDef *routeTable(size_t &count);

// Matches method and path. The path is split on "/" first and each segment
// is then percent-decoded, so %2F stays inside a parameter value; a path
// without escapes matches as before. HEAD matches GET routes. A trailing
// slash is not ignored: "/api/v1/classes/" is 404. Path parameters
// match one non-empty segment.
RouteMatch matchRoute(const std::string &method, const std::string &path);

// True if roles (expanded) permit the route.
bool routeAllows(const RouteDef &r, RoleSet roles);

} // namespace rest

#endif
