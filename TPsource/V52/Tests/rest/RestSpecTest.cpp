// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestRouter.h.

// V-TST-6: the route table and doc/api/openapi.yaml describe the same
// operations (path, method, operationId, roles) in both directions, and
// info.version of both descriptions equals REST_API_VERSION.
// The YAML is read line by line: it relies on the layout of openapi.yaml
// (two-space indent, paths at level 1, methods at level 2). A layout
// change that this reader does not understand fails the test instead of
// passing it silently.

#include "doctest.h"
#include "RestRouter.h"
#include "RestService.h"
#include "RestModel.h"
#include <stdio.h>
#include <string>
#include <vector>

#ifndef REST_SPEC_DIR
#define REST_SPEC_DIR "../../doc/api"
#endif

using namespace rest;

namespace {

struct SpecOp {
	std::string path, method, operationId, roles;
};

bool readFile(const std::string &name, std::string &out)
{
	FILE *f = fopen(name.c_str(), "rb");
	if (!f)
		return false;
	char buf[4096];
	size_t n;
	out.clear();
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
		out.append(buf, n);
	fclose(f);
	return true;
}

std::vector<std::string> lines(const std::string &t)
{
	std::vector<std::string> v;
	size_t pos = 0;
	while (pos < t.size()) {
		size_t e = t.find('\n', pos);
		if (e == std::string::npos)
			e = t.size();
		std::string l = t.substr(pos, e - pos);
		if (!l.empty() && l[l.size() - 1] == '\r')
			l.erase(l.size() - 1);
		v.push_back(l);
		pos = e + 1;
	}
	return v;
}

size_t indent(const std::string &l)
{
	size_t i = 0;
	while (i < l.size() && l[i] == ' ')
		i++;
	return i;
}

std::string upper(std::string s)
{
	for (size_t i = 0; i < s.size(); i++)
		if (s[i] >= 'a' && s[i] <= 'z')
			s[i] = (char)(s[i] - 'a' + 'A');
	return s;
}

// "[commentator, operations]" -> "commentator,operations" (sorted as in formatRoles)
std::string normaliseRoles(const std::string &v)
{
	std::string inner = v;
	size_t b = inner.find('['), e = inner.rfind(']');
	if (b == std::string::npos || e == std::string::npos)
		return "?" + v;
	inner = inner.substr(b + 1, e - b - 1);
	RoleSet r;
	if (!parseRoles(inner, r))
		return "?" + v;
	return formatRoles(r);
}

std::string infoVersion(const std::vector<std::string> &ls)
{
	bool inInfo = false;
	for (size_t i = 0; i < ls.size(); i++) {
		const std::string &l = ls[i];
		if (l == "info:")
			inInfo = true;
		else if (inInfo && indent(l) == 0 && !l.empty())
			inInfo = false;
		else if (inInfo && l.compare(0, 11, "  version: ") == 0)
			return l.substr(11);
	}
	return "";
}

std::vector<SpecOp> specOperations(const std::vector<std::string> &ls, std::string &problem)
{
	std::vector<SpecOp> ops;
	bool inPaths = false;
	std::string path;
	SpecOp *cur = 0;
	for (size_t i = 0; i < ls.size(); i++) {
		const std::string &l = ls[i];
		if (l.empty())
			continue;
		size_t ind = indent(l);
		if (ind == 0) {
			inPaths = (l == "paths:");
			cur = 0;
			continue;
		}
		if (!inPaths)
			continue;
		if (ind == 2) {
			if (l[2] != '/' || l[l.size() - 1] != ':')
				problem = "unexpected line in paths: " + l;
			path = l.substr(2, l.size() - 3);
			cur = 0;
		}
		else if (ind == 4) {
			std::string m = l.substr(4);
			if (m == "get:" || m == "post:" || m == "put:" || m == "delete:" || m == "patch:") {
				SpecOp op;
				op.path = path;
				op.method = upper(m.substr(0, m.size() - 1));
				ops.push_back(op);
				cur = &ops.back();
			}
			else
				cur = 0;  // path-level parameters etc.
		}
		else if (ind == 6 && cur) {
			std::string kv = l.substr(6);
			if (kv.compare(0, 13, "operationId: ") == 0)
				cur->operationId = kv.substr(13);
			else if (kv.compare(0, 9, "x-roles: ") == 0)
				cur->roles = normaliseRoles(kv.substr(9));
		}
	}
	return ops;
}

} // namespace

TEST_CASE("openapi.yaml and the route table agree (V-TST-6)") {
	std::string text;
	REQUIRE_MESSAGE(readFile(REST_SPEC_DIR "/openapi.yaml", text),
		"run the tests from TPsource/V52 or define REST_SPEC_DIR");
	std::vector<std::string> ls = lines(text);
	CHECK(infoVersion(ls) == REST_API_VERSION);
	std::string problem;
	std::vector<SpecOp> ops = specOperations(ls, problem);
	CHECK_MESSAGE(problem.empty(), problem);

	size_t n;
	const RouteDef *rt = routeTable(n);
	CHECK(ops.size() == n);

	// Table -> description.
	for (size_t i = 0; i < n; i++) {
		INFO(rt[i].method << " " << rt[i].pattern);
		const SpecOp *found = 0;
		for (size_t j = 0; j < ops.size(); j++)
			if (ops[j].path == rt[i].pattern && ops[j].method == rt[i].method)
				found = &ops[j];
		REQUIRE(found);
		CHECK(found->operationId == rt[i].operationId);
		std::string want = rt[i].access == ACCESS_OPEN ? std::string() : formatRoles(rt[i].roles);
		CHECK(found->roles == want);
	}
	// Description -> table.
	for (size_t j = 0; j < ops.size(); j++) {
		INFO(ops[j].method << " " << ops[j].path);
		bool found = false;
		for (size_t i = 0; i < n; i++)
			if (ops[j].path == rt[i].pattern && ops[j].method == rt[i].method)
				found = true;
		CHECK(found);
		CHECK_FALSE(ops[j].operationId.empty());
	}
}

TEST_CASE("asyncapi.yaml version equals the API version") {
	std::string text;
	REQUIRE(readFile(REST_SPEC_DIR "/asyncapi.yaml", text));
	CHECK(infoVersion(lines(text)) == REST_API_VERSION);
}

TEST_CASE("generated JSON descriptions are embedded with the right version (V-TST-6)") {
	// doc/api/gen/*.json are what Tp/RestApi.rc embeds; kuvaukset.py checks
	// that they equal the YAML sources.
	std::string oj, aj;
	REQUIRE(readFile(REST_SPEC_DIR "/gen/openapi.json", oj));
	REQUIRE(readFile(REST_SPEC_DIR "/gen/asyncapi.json", aj));
	CHECK(rest::jsonInfoVersion(oj) == REST_API_VERSION);
	CHECK(rest::jsonInfoVersion(aj) == REST_API_VERSION);
	CHECK(oj.find("\"/api/v1/competition\"") != std::string::npos);
	CHECK(rest::isValidUtf8(oj));
}

TEST_CASE("generated /api/docs page lists every route and has no scripts (V-SPEC-6)") {
	std::string h;
	REQUIRE(readFile(REST_SPEC_DIR "/gen/docs.html", h));
	CHECK(rest::isValidUtf8(h));
	CHECK(h.find(DOCS_APP_MARK) != std::string::npos);
	CHECK(h.find("<script") == std::string::npos);
	CHECK(h.find("API " REST_API_VERSION) != std::string::npos);
	size_t n;
	const RouteDef *rt = routeTable(n);
	for (size_t i = 0; i < n; i++) {
		std::string cell = std::string("<td class=\"m\">") + rt[i].pattern + "</td>";
		CHECK_MESSAGE(h.find(cell) != std::string::npos, rt[i].pattern);
	}
	const char *messages[] = { "hello", "subscribe", "passing", "gap", "error" };
	for (size_t i = 0; i < sizeof(messages) / sizeof(messages[0]); i++)
		CHECK(h.find(std::string("<td class=\"m\">") + messages[i] + "</td>") != std::string::npos);
}
