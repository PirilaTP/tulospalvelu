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

#include "RestRouter.h"
#include "RestHttp.h"   // percentDecode

namespace rest {

static const RoleSet READ = ROLE_PUBLIC;
static const RoleSet STATUS_ROLES = ROLE_COMMENTATOR | ROLE_OPERATIONS;  // V-STA-1

// Operations of phases 1 to 6 (requirements chapter 11). Keep in step with
// doc/api/openapi.yaml; Tests/rest/RestSpecTest.cpp checks it.
static const RouteDef ROUTES[] = {
	{ R_API_ROOT,            "GET", "/api",                           "getApiRoot",          ACCESS_OPEN,  0, DOMAIN_ANY },
	{ R_API_VERSION,         "GET", "/api/version",                   "getVersion",          ACCESS_OPEN,  0, DOMAIN_ANY },
	{ R_API_HEALTH,          "GET", "/api/health",                    "getHealth",           ACCESS_OPEN,  0, DOMAIN_ANY },
	{ R_API_DOCS,            "GET", "/api/docs",                      "getDocsPage",         ACCESS_OPEN,  0, DOMAIN_ANY },
	{ R_V1_ROOT,             "GET", "/api/v1",                        "getV1Root",           ACCESS_OPEN,  0, DOMAIN_ANY },
	{ R_V1_VERSION,          "GET", "/api/v1/version",                "getV1Version",        ACCESS_OPEN,  0, DOMAIN_ANY },
	{ R_V1_OPENAPI_JSON,     "GET", "/api/v1/openapi.json",           "getOpenApiJson",      ACCESS_OPEN,  0, DOMAIN_ANY },
	{ R_V1_OPENAPI_YAML,     "GET", "/api/v1/openapi.yaml",           "getOpenApiYaml",      ACCESS_OPEN,  0, DOMAIN_ANY },
	{ R_V1_ASYNCAPI_JSON,    "GET", "/api/v1/asyncapi.json",          "getAsyncApiJson",     ACCESS_OPEN,  0, DOMAIN_ANY },
	{ R_V1_ASYNCAPI_YAML,    "GET", "/api/v1/asyncapi.yaml",          "getAsyncApiYaml",     ACCESS_OPEN,  0, DOMAIN_ANY },
	{ R_V1_COMPETITION,      "GET", "/api/v1/competition",            "getCompetition",      ACCESS_ROLES, READ, DOMAIN_ANY },
	{ R_V1_CLASSES,          "GET", "/api/v1/classes",                "getClasses",          ACCESS_ROLES, READ, DOMAIN_ANY },
	{ R_V1_CLASS_SPLITS,     "GET", "/api/v1/classes/{class}/splits", "getClassSplits",      ACCESS_ROLES, READ, DOMAIN_ANY },
	{ R_V1_CLASS_LEG_SPLITS, "GET", "/api/v1/classes/{class}/legs/{leg}/splits", "getClassLegSplits", ACCESS_ROLES, READ, DOMAIN_RELAY_ONLY },
	{ R_V1_CONTROLS,         "GET", "/api/v1/controls",               "getControls",         ACCESS_ROLES, READ, DOMAIN_ANY },
	{ R_V1_STATUS,           "GET", "/api/v1/status",                 "getStatus",           ACCESS_ROLES, STATUS_ROLES, DOMAIN_ANY },
	{ R_V1_STATUS_CONNECTIONS, "GET", "/api/v1/status/connections",   "getStatusConnections", ACCESS_ROLES, ROLE_OPERATIONS, DOMAIN_ANY },
	// Phase 2 (requirements chapter 11, CIS).
	{ R_V1_CLASS_STANDINGS,  "GET", "/api/v1/classes/{class}/standings", "getClassStandings", ACCESS_ROLES, READ, DOMAIN_ANY },
	{ R_V1_CLASS_LEG_STANDINGS, "GET", "/api/v1/classes/{class}/legs/{leg}/standings", "getClassLegStandings", ACCESS_ROLES, READ, DOMAIN_RELAY_ONLY },
	{ R_V1_CONTROL_PASSINGS, "GET", "/api/v1/controls/{code}/passings", "getControlPassings", ACCESS_ROLES, ROLE_COMMENTATOR, DOMAIN_ANY },
	{ R_V1_CONTROL_EXPECTED, "GET", "/api/v1/controls/{code}/expected", "getControlExpected", ACCESS_ROLES, ROLE_COMMENTATOR, DOMAIN_ANY },
	{ R_V1_CONTROL_BEST,     "GET", "/api/v1/controls/{code}/best",   "getControlBest",      ACCESS_ROLES, ROLE_COMMENTATOR, DOMAIN_ANY },
	{ R_V1_COMPETITORS,      "GET", "/api/v1/competitors",            "searchCompetitors",   ACCESS_ROLES, ROLE_COMMENTATOR, DOMAIN_ANY },
	{ R_V1_COMPETITORS_COMPARE, "GET", "/api/v1/competitors/compare", "compareCompetitors", ACCESS_ROLES, READ, DOMAIN_ANY },
	{ R_V1_COMPETITOR,       "GET", "/api/v1/competitors/{bib}",      "getCompetitor",       ACCESS_ROLES, READ, DOMAIN_INDIVIDUAL_ONLY },
	{ R_V1_TEAM,             "GET", "/api/v1/teams/{bib}",            "getTeam",             ACCESS_ROLES, READ, DOMAIN_RELAY_ONLY },
	{ R_V1_TEAM_LEG,         "GET", "/api/v1/teams/{bib}/legs/{leg}", "getTeamLeg",          ACCESS_ROLES, READ, DOMAIN_RELAY_ONLY },
	{ R_V1_STATUS_API,       "GET", "/api/v1/status/api",             "getStatusApi",        ACCESS_ROLES, ROLE_OPERATIONS, DOMAIN_ANY },
	{ R_V1_WS,               "GET", "/api/v1/ws",                     "openWebSocket",       ACCESS_ROLES, ROLE_COMMENTATOR, DOMAIN_ANY },
	{ R_V1_SAFETY_SUMMARY,   "GET", "/api/v1/safety/summary",         "getSafetySummary",    ACCESS_ROLES, ROLE_SAFETY, DOMAIN_ANY },
	{ R_V1_SAFETY_IN_FOREST, "GET", "/api/v1/safety/in-forest",       "getSafetyInForest",   ACCESS_ROLES, ROLE_SAFETY, DOMAIN_ANY },
	{ R_V1_SAFETY_LAST_SEEN, "GET", "/api/v1/safety/last-seen",       "getSafetyLastSeen",   ACCESS_ROLES, ROLE_SAFETY, DOMAIN_ANY },
	{ R_V1_SAFETY_CHANGEOVER, "GET", "/api/v1/safety/changeover",     "getSafetyChangeover", ACCESS_ROLES, ROLE_SAFETY, DOMAIN_RELAY_ONLY },
	{ R_V1_SAFETY_HISTORY,  "GET", "/api/v1/safety/history",          "getSafetyHistory",    ACCESS_ROLES, ROLE_SAFETY, DOMAIN_ANY },
	// Phase 4: result lists (requirements 5.11). A segment "{class}.html" is
	// the parameter followed by a fixed suffix.
	{ R_V1_RESULTS_CLASS_HTML, "GET", "/api/v1/results/classes/{class}.html", "getClassResultsHtml", ACCESS_ROLES, READ, DOMAIN_ANY },
	{ R_V1_RESULTS_LEG_HTML, "GET", "/api/v1/results/classes/{class}/legs/{leg}.html", "getLegResultsHtml", ACCESS_ROLES, READ, DOMAIN_RELAY_ONLY },
	{ R_V1_RESULTS_HTML,      "GET", "/api/v1/results.html",           "getResultsHtml",      ACCESS_ROLES, READ, DOMAIN_ANY },
	{ R_V1_RESULTS_CLASS_JSON, "GET", "/api/v1/results/classes/{class}.json", "getClassResultsJson", ACCESS_ROLES, READ, DOMAIN_ANY },
	{ R_V1_RESULTS_LEG_JSON, "GET", "/api/v1/results/classes/{class}/legs/{leg}.json", "getLegResultsJson", ACCESS_ROLES, READ, DOMAIN_RELAY_ONLY },
	{ R_V1_RESULTS_JSON,      "GET", "/api/v1/results.json",           "getResultsJson",      ACCESS_ROLES, READ, DOMAIN_ANY },
	{ R_V1_RESULTS_IOF,       "GET", "/api/v1/results/iof.xml",        "getResultsIofXml",    ACCESS_ROLES, READ, DOMAIN_ANY },
	{ R_V1_RESULTS_CLASS_PDF, "GET", "/api/v1/results/classes/{class}.pdf", "getClassResultsPdf", ACCESS_ROLES, READ, DOMAIN_ANY },
	{ R_V1_RESULTS_LEG_PDF,  "GET", "/api/v1/results/classes/{class}/legs/{leg}.pdf", "getLegResultsPdf", ACCESS_ROLES, READ, DOMAIN_RELAY_ONLY },
	{ R_V1_RESULTS_PDF,       "GET", "/api/v1/results.pdf",            "getResultsPdf",       ACCESS_ROLES, READ, DOMAIN_ANY },
	// Phase 5: data entry (requirements chapter 7).
	{ R_V1_PING,              "GET", "/api/v1/ping",                   "getPing",             ACCESS_KEY,   ROLES_ALL, DOMAIN_ANY },
	{ R_V1_AUDIT,             "GET", "/api/v1/audit",                  "getAuditLog",         ACCESS_ROLES, ROLE_OPERATIONS, DOMAIN_ANY },
	{ R_V1_COMPETITOR_DNS,    "POST", "/api/v1/competitors/{bib}/dns", "markCompetitorDns",   ACCESS_ROLES, ROLE_ENTRY, DOMAIN_INDIVIDUAL_ONLY },
	{ R_V1_COMPETITOR_DNS_CLEAR, "DELETE", "/api/v1/competitors/{bib}/dns", "clearCompetitorDns", ACCESS_ROLES, ROLE_ENTRY, DOMAIN_INDIVIDUAL_ONLY },
	{ R_V1_COMPETITOR_OPEN,   "POST", "/api/v1/competitors/{bib}/open", "reopenCompetitor",   ACCESS_ROLES, ROLE_ENTRY, DOMAIN_INDIVIDUAL_ONLY },
	{ R_V1_TEAM_LEG_DNS,      "POST", "/api/v1/teams/{bib}/legs/{leg}/dns", "markLegDns",     ACCESS_ROLES, ROLE_ENTRY, DOMAIN_RELAY_ONLY },
	{ R_V1_TEAM_LEG_DNS_CLEAR, "DELETE", "/api/v1/teams/{bib}/legs/{leg}/dns", "clearLegDns", ACCESS_ROLES, ROLE_ENTRY, DOMAIN_RELAY_ONLY },
	{ R_V1_TEAM_LEG_OPEN,     "POST", "/api/v1/teams/{bib}/legs/{leg}/open", "reopenLeg",     ACCESS_ROLES, ROLE_ENTRY, DOMAIN_RELAY_ONLY },
	{ R_V1_DNS_BATCH,         "POST", "/api/v1/dns",                   "markDnsBatch",        ACCESS_ROLES, ROLE_ENTRY, DOMAIN_ANY },
	{ R_V1_COMPETITOR_START,  "GET", "/api/v1/competitors/{bib}/start-time", "getStartTime",  ACCESS_ROLES, ROLE_ENTRY, DOMAIN_INDIVIDUAL_ONLY },
	{ R_V1_COMPETITOR_START_SET, "PUT", "/api/v1/competitors/{bib}/start-time", "setStartTime", ACCESS_ROLES, ROLE_ENTRY, DOMAIN_INDIVIDUAL_ONLY },
	{ R_V1_COMPETITOR_BADGE,  "PUT", "/api/v1/competitors/{bib}/badge", "setCompetitorBadge",  ACCESS_ROLES, ROLE_ENTRY, DOMAIN_INDIVIDUAL_ONLY },
	{ R_V1_TEAM_LEG_BADGE,    "PUT", "/api/v1/teams/{bib}/legs/{leg}/badge", "setLegBadge",   ACCESS_ROLES, ROLE_ENTRY, DOMAIN_RELAY_ONLY },
	{ R_V1_COMPETITOR_PENALTIES,     "GET", "/api/v1/competitors/{bib}/penalties", "getPenalties", ACCESS_ROLES, ROLE_ENTRY, DOMAIN_INDIVIDUAL_ONLY },
	{ R_V1_COMPETITOR_PENALTIES_SET, "PUT", "/api/v1/competitors/{bib}/penalties", "setPenalties", ACCESS_ROLES, ROLE_ENTRY, DOMAIN_INDIVIDUAL_ONLY },
	{ R_V1_COMPETITOR_PENALTY,       "PUT", "/api/v1/competitors/{bib}/penalties/{n}", "setShootingPenalty", ACCESS_ROLES, ROLE_ENTRY, DOMAIN_INDIVIDUAL_ONLY },
	{ R_V1_TEAM_LEG_PENALTIES,       "GET", "/api/v1/teams/{bib}/legs/{leg}/penalties", "getLegPenalties", ACCESS_ROLES, ROLE_ENTRY, DOMAIN_RELAY_ONLY },
	{ R_V1_TEAM_LEG_PENALTIES_SET,   "PUT", "/api/v1/teams/{bib}/legs/{leg}/penalties", "setLegPenalties", ACCESS_ROLES, ROLE_ENTRY, DOMAIN_RELAY_ONLY },
	{ R_V1_TEAM_LEG_PENALTY,         "PUT", "/api/v1/teams/{bib}/legs/{leg}/penalties/{n}", "setLegShootingPenalty", ACCESS_ROLES, ROLE_ENTRY, DOMAIN_RELAY_ONLY },
	{ R_V1_TEAM_LEG_RUNNER,          "PUT", "/api/v1/teams/{bib}/legs/{leg}/runner", "setLegRunner", ACCESS_ROLES, ROLE_ENTRY, DOMAIN_RELAY_ONLY },
	{ R_V1_COMPETITOR_PENALTY_LAPS,  "GET", "/api/v1/competitors/{bib}/penalty-laps", "getPenaltyLaps", ACCESS_ROLES, ROLE_ENTRY, DOMAIN_INDIVIDUAL_ONLY },
	{ R_V1_COMPETITOR_PENALTY_LAPS_ADD, "POST", "/api/v1/competitors/{bib}/penalty-laps", "addPenaltyLaps", ACCESS_ROLES, ROLE_ENTRY, DOMAIN_INDIVIDUAL_ONLY },
	{ R_V1_TEAM_LEG_PENALTY_LAPS,    "GET", "/api/v1/teams/{bib}/legs/{leg}/penalty-laps", "getLegPenaltyLaps", ACCESS_ROLES, ROLE_ENTRY, DOMAIN_RELAY_ONLY },
	{ R_V1_TEAM_LEG_PENALTY_LAPS_ADD, "POST", "/api/v1/teams/{bib}/legs/{leg}/penalty-laps", "addLegPenaltyLaps", ACCESS_ROLES, ROLE_ENTRY, DOMAIN_RELAY_ONLY },
	{ R_V1_PENALTIES_LIST,           "GET", "/api/v1/penalties", "listPenalties", ACCESS_ROLES, ROLE_ENTRY, DOMAIN_ANY },
	{ R_V1_ADMIN_RELOAD,             "POST", "/api/v1/admin/reload", "reloadConfig", ACCESS_ROLES, ROLE_OPERATIONS, DOMAIN_ANY }
};

typedef char route_table_complete[sizeof(ROUTES) / sizeof(ROUTES[0]) == R_ROUTE_COUNT ? 1 : -1];

const RouteDef *routeTable(size_t &count)
{
	count = sizeof(ROUTES) / sizeof(ROUTES[0]);
	return ROUTES;
}

const std::string *RouteMatch::param(const char *name) const
{
	for (size_t i = 0; i < params.size(); i++)
		if (params[i].name == name)
			return &params[i].value;
	return 0;
}

static void splitPath(const std::string &p, std::vector<std::string> &out)
{
	out.clear();
	size_t pos = 1;  // skip the leading '/'
	while (pos <= p.size()) {
		size_t slash = p.find('/', pos);
		if (slash == std::string::npos)
			slash = p.size();
		out.push_back(p.substr(pos, slash - pos));
		pos = slash + 1;
	}
}

static bool matchPattern(const char *pattern, const std::vector<std::string> &segs,
	std::vector<PathParam> &params)
{
	std::vector<std::string> pat;
	splitPath(pattern, pat);
	if (pat.size() != segs.size())
		return false;
	params.clear();
	for (size_t i = 0; i < pat.size(); i++) {
		const std::string &ps = pat[i];
		size_t close = ps.find('}');
		if (ps.size() > 2 && ps[0] == '{' && close != std::string::npos && close > 1) {
			// "{name}" or "{name}.suffix": the value is what precedes the
			// fixed suffix and must not be empty.
			std::string suffix = ps.substr(close + 1);
			const std::string &s = segs[i];
			if (s.size() <= suffix.size() || s.compare(s.size() - suffix.size(), suffix.size(), suffix) != 0)
				return false;
			PathParam pp;
			pp.name = ps.substr(1, close - 1);
			pp.value = s.substr(0, s.size() - suffix.size());
			params.push_back(pp);
		}
		else if (ps != segs[i])
			return false;
	}
	return true;
}

RouteMatch matchRoute(const std::string &method, const std::string &path)
{
	RouteMatch m;
	if (path.empty() || path[0] != '/')
		return m;
	// Split before decoding, then decode each segment: a class name with
	// "/" (sent as %2F) stays one segment (review of PR #118, finding 5).
	std::vector<std::string> segs;
	splitPath(path, segs);
	for (size_t i = 0; i < segs.size(); i++) {
		std::string d;
		if (!percentDecode(segs[i], false, d))
			return m;
		segs[i] = d;
	}
	std::string effective = method == "HEAD" ? std::string("GET") : method;
	bool pathKnown = false;
	std::vector<std::string> allowed;
	for (size_t i = 0; i < sizeof(ROUTES) / sizeof(ROUTES[0]); i++) {
		std::vector<PathParam> params;
		if (!matchPattern(ROUTES[i].pattern, segs, params))
			continue;
		pathKnown = true;
		if (effective == ROUTES[i].method) {
			m.status = MATCH_OK;
			m.route = &ROUTES[i];
			m.params = params;
			return m;
		}
		allowed.push_back(ROUTES[i].method);
	}
	if (pathKnown) {
		m.status = MATCH_METHOD_NOT_ALLOWED;
		for (size_t i = 0; i < allowed.size(); i++) {
			if (i)
				m.allow += ", ";
			m.allow += allowed[i];
			if (allowed[i] == "GET")
				m.allow += ", HEAD";
		}
	}
	return m;
}

bool routeAllows(const RouteDef &r, RoleSet roles)
{
	if (r.access == ACCESS_OPEN || r.access == ACCESS_KEY)
		return true;
	return (expandRoles(roles) & r.roles) != 0;
}

} // namespace rest
