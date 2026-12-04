// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// Tp/RestDocJson: JSON result lists from the print pipeline's sink
// (V-TLS-50 - V-TLS-53), and the .json routes.

#include "doctest.h"
#include "RestDocJson.h"
#include "RestJsonReader.h"
#include "RestResultDocs.h"

#include <string>
#include <vector>

using namespace rest;

namespace {

enum { F_SJ = 0, F_NIMI = 2, F_BADGE = 8, F_TLS = 15, F_OSATLS = 22 };

const DocFieldName FIELDS[] = {
	{ F_SJ, "rank", "F_SJ" },
	{ F_NIMI, "name", "F_NIMI" },
	{ F_TLS, "result", "F_TLS" },
	{ F_OSATLS, "stage_result", "F_OSATLS" },
	{ 0, 0, 0 }
};

JsonRef parsed(JsonDocument &d, const std::string &text)
{
	REQUIRE(d.parse(text));
	return d.root();
}

DocJsonMeta meta()
{
	DocJsonMeta m;
	m.title = "Testikisat";
	m.texts.push_back("Alustava");
	m.generated = "2026-12-03T18:04:05+02:00";
	m.status = "preliminary";
	m.version = "v1";
	return m;
}

// Labels split points like the HK adapter: 1 -> "101", 2 -> "102".
struct Labels : DocJsonSink {
	Labels() : DocJsonSink(FIELDS) { setMaxPoint(2); }
	std::string pointLabel(int srj, int point) const
	{
		if (point >= 1 && point <= 2)
			return point == 1 ? "101" : "102";
		return DocJsonSink::pointLabel(srj, point);
	}
};

RouteId route(const char *path)
{
	RouteMatch m = matchRoute("GET", path);
	REQUIRE(m.status == MATCH_OK);
	return m.route->id;
}

} // namespace

TEST_CASE("docPlainText: markup and entities removed, spaces collapsed")
{
	CHECK(docPlainText("<p><span class='srjnm'>H21 - (5 + 6 km)") == "H21 - (5 + 6 km)");
	CHECK(docPlainText("  a&amp;b&nbsp;&lt;c&gt;  ") == "a&b <c>");
	CHECK(docPlainText("<p>L\xC3\xA4hti : 10,   Keskeytti : 1\n") == "L\xC3\xA4hti : 10, Keskeytti : 1");
	CHECK(docPlainText("&copy;") == "&copy;");
	CHECK(docPlainText("") == "");
}

TEST_CASE("DocJsonSink: one class, header, columns, rows (V-TLS-52)")
{
	DocJsonSink s(FIELDS);
	CHECK(s.wantColumns());
	s.classBegin(3, L"H21");
	s.header("distance", L"5,2 km");
	s.header("subclass", L"");                    // empty parts are left out
	s.counts(12, 1, 2, -1);
	CHECK(s.wantColumns());
	s.column(F_SJ, L"Sj", 0, 0);
	s.column(F_NIMI, L"Nimi", 0, 0);
	s.column(F_TLS, L"Tulos", 0, 0);
	s.column(-1, L"", 0, 0);                      // relay padding column: dropped
	s.rowBegin();
	CHECK_FALSE(s.wantColumns());
	s.column(F_SJ, L"late", 0, 0);                // ignored after the first row
	s.cell(0, L"1");
	s.cell(1, L"Meik\x00e4l\x00e4inen Matti");
	s.cell(2, L"  42.23");                         // padding of the fixed form removed
	s.cell(7, L"x");                               // out of range: ignored
	s.rowEnd();
	s.rowBegin();
	s.cell(1, L"Virtanen Ville");
	s.cell(2, L"Hyl.");
	s.rowEnd();
	CHECK(s.classCount() == 1);
	CHECK(s.rowCount() == 2);

	JsonDocument d;
	JsonRef r = parsed(d, s.json(meta()));
	JsonRef doc = r.member("document");
	CHECK(doc.member("title").asString() == "Testikisat");
	CHECK(doc.member("texts").at(0).asString() == "Alustava");
	CHECK(doc.member("generated").asString() == "2026-12-03T18:04:05+02:00");
	CHECK(doc.member("status").asString() == "preliminary");
	CHECK(doc.member("version").asString() == "v1");
	REQUIRE(r.member("classes").size() == 1);
	JsonRef c = r.member("classes").at(0);
	CHECK(c.member("name").asString() == "H21");
	CHECK_FALSE(c.member("leg").exists());
	JsonRef h = c.member("header");
	CHECK(h.member("distance").asString() == "5,2 km");
	CHECK_FALSE(h.member("subclass").exists());
	long long v = 0;
	CHECK((h.member("started").asInteger(v) && v == 12));
	CHECK((h.member("dq").asInteger(v) && v == 2));
	CHECK_FALSE(h.member("open").exists());
	JsonRef cols = c.member("columns");
	REQUIRE(cols.size() == 3);
	CHECK(cols.at(0).member("key").asString() == "rank");
	CHECK(cols.at(0).member("title").asString() == "Sj");
	CHECK(cols.at(0).member("field").asString() == "F_SJ");
	CHECK((cols.at(0).member("stage").asInteger(v) && v == 1));
	CHECK(cols.at(0).member("point").asString() == "finish");
	JsonRef sec = c.member("sections");
	REQUIRE(sec.size() == 1);
	CHECK(sec.at(0).member("title").asString() == "");
	JsonRef rows = sec.at(0).member("rows");
	REQUIRE(rows.size() == 2);
	CHECK(rows.at(0).size() == 3);
	CHECK(rows.at(0).keyAt(0) == "rank");
	CHECK(rows.at(0).member("name").asString() == "Meik\xC3\xA4l\xC3\xA4inen Matti");
	CHECK(rows.at(0).member("result").asString() == "42.23");
	// A column without a value is an empty string, so every row has every key.
	CHECK(rows.at(1).member("rank").asString() == "");
	CHECK(rows.at(1).member("result").asString() == "Hyl.");
}

TEST_CASE("DocJsonSink: repeated fields get a qualifier (V-TLS-53)")
{
	Labels s;
	s.classBegin(0, L"H21");
	s.column(F_SJ, L"Sj", 1, 0);
	s.column(F_OSATLS, L"Tls 1", 0, 0);   // stage 1
	s.column(F_OSATLS, L"Tls 2", 1, 0);   // stage 2 = the current one
	s.column(F_OSATLS, L"Yht.", 1, 3);    // the total (above the last split)
	s.column(F_TLS, L"101", 1, 1);
	s.column(F_TLS, L"102", 1, 2);
	s.column(F_TLS, L"Tulos", 1, 0);
	s.column(99, L"Muu", 1, 0);           // not in the table
	s.column(99, L"Muu", 1, 0);
	s.rowBegin();
	for (int i = 0; i < 9; i++)
		s.cell(i, L"v");
	s.rowEnd();
	JsonDocument d;
	JsonRef cols = parsed(d, s.json(meta())).member("classes").at(0).member("columns");
	REQUIRE(cols.size() == 9);
	const char *keys[] = { "rank", "stage_result@stage1", "stage_result", "stage_result@total", "result@101",
		"result@102", "result", "field_99", "field_99@2" };
	for (int i = 0; i < 9; i++)
		CHECK(cols.at(i).member("key").asString() == keys[i]);
	CHECK(cols.at(4).member("point").asString() == "101");
	CHECK(cols.at(3).member("point").asString() == "total");
	CHECK(cols.at(7).member("field").asString() == "99");
	long long v = 0;
	CHECK((cols.at(1).member("stage").asInteger(v) && v == 1));
	CHECK((cols.at(2).member("stage").asInteger(v) && v == 2));
}

TEST_CASE("DocJsonSink: several classes, relay leg, rows before a heading")
{
	DocJsonSink s(FIELDS);
	s.rowBegin();                                  // no heading: a class without a name
	s.rowEnd();
	s.classBegin(0, L"<b>H21</b>");
	s.column(F_SJ, L"Sj", 0, 0);
	s.rowBegin();
	s.cell(0, L"1");
	s.rowEnd();
	s.classBegin(1, L"D21");
	CHECK(s.wantColumns());                        // each class gives its own columns
	s.column(F_NIMI, L"Nimi", 0, 0);
	s.rowBegin();
	s.cell(0, L"A");
	s.rowEnd();
	DocJsonMeta m = meta();
	m.leg = 2;
	JsonDocument d;
	JsonRef cl = parsed(d, s.json(m)).member("classes");
	REQUIRE(cl.size() == 3);
	CHECK(cl.at(0).member("name").asString() == "");
	CHECK(cl.at(1).member("name").asString() == "H21");
	long long v = 0;
	CHECK((cl.at(1).member("leg").asInteger(v) && v == 2));
	CHECK(cl.at(2).member("columns").at(0).member("key").asString() == "name");
	CHECK(cl.at(2).member("sections").at(0).member("rows").at(0).member("name").asString() == "A");
}

TEST_CASE("DocJsonSink: empty document is valid JSON")
{
	DocJsonSink s(FIELDS);
	JsonDocument d;
	JsonRef r = parsed(d, s.json(DocJsonMeta()));
	CHECK(r.member("classes").size() == 0);
	CHECK(r.member("document").member("texts").size() == 0);
}

TEST_CASE("results routes: .json variants (V-TLS-50)")
{
	CHECK(route("/api/v1/results/classes/H21.json") == R_V1_RESULTS_CLASS_JSON);
	CHECK(route("/api/v1/results/classes/H21/legs/2.json") == R_V1_RESULTS_LEG_JSON);
	CHECK(route("/api/v1/results.json") == R_V1_RESULTS_JSON);
	CHECK(route("/api/v1/results/classes/H21.html") == R_V1_RESULTS_CLASS_HTML);
	CHECK(resultDocRouteFormat(R_V1_RESULTS_CLASS_JSON) == DOC_JSON);
	CHECK(resultDocRouteFormat(R_V1_RESULTS_JSON) == DOC_JSON);
	CHECK(resultDocRouteFormat(R_V1_RESULTS_LEG_HTML) == DOC_HTML);
	CHECK(resultDocRouteLeg(R_V1_RESULTS_LEG_JSON));
	CHECK_FALSE(resultDocRouteLeg(R_V1_RESULTS_CLASS_JSON));
	CHECK(resultDocRouteMulti(R_V1_RESULTS_JSON));
	CHECK(isResultDocRoute(R_V1_RESULTS_LEG_JSON));
	CHECK_FALSE(isResultDocRoute(R_V1_STATUS_API));
}

TEST_CASE("parseResultDocQuery: JSON lists")
{
	HttpRequest req;
	req.method = "GET";
	ResultDocQuery q;
	std::string code, msg;

	req.path = "/api/v1/results/classes/H21/legs/3.json";
	RouteMatch m = matchRoute("GET", req.path);
	REQUIRE(parseResultDocQuery(m.route->id, m, req, q, code, msg));
	CHECK(q.format == DOC_JSON);
	CHECK(q.leg == "3");
	REQUIRE(q.classes.size() == 1);
	CHECK(q.classes[0] == "H21");

	req.path = "/api/v1/results.json";
	QueryParam p;
	p.name = "classes";
	p.value = "H21,D21";
	req.query.push_back(p);
	m = matchRoute("GET", req.path);
	REQUIRE(parseResultDocQuery(m.route->id, m, req, q, code, msg));
	CHECK(q.format == DOC_JSON);
	CHECK(q.classes.size() == 2);

	// fragment is an HTML option.
	p.name = "fragment";
	p.value = "true";
	req.query.push_back(p);
	CHECK_FALSE(parseResultDocQuery(m.route->id, m, req, q, code, msg));
	CHECK(code == "invalid_parameter");

	// typed (V-TLS-54) is not in this version.
	req.query.pop_back();
	p.name = "typed";
	req.query.push_back(p);
	CHECK_FALSE(parseResultDocQuery(m.route->id, m, req, q, code, msg));
	CHECK(code == "not_supported");

	// classes is not for a one-class path.
	req.query.clear();
	p.name = "classes";
	p.value = "H21";
	req.query.push_back(p);
	req.path = "/api/v1/results/classes/H21.json";
	m = matchRoute("GET", req.path);
	CHECK_FALSE(parseResultDocQuery(m.route->id, m, req, q, code, msg));

	// Filename and type.
	std::vector<std::string> one(1, "H21");
	CHECK(resultDocFilename(one, "", "", DOC_JSON) == "tulokset_H21.json");
	CHECK(std::string(resultDocContentType(DOC_JSON)) == "application/json; charset=utf-8");
}
