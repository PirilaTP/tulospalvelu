// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// Tp/RestResultDocs: result list requests (requirements 5.11).

#include "doctest.h"
#include "RestResultDocs.h"

#include <string>
#include <vector>

using namespace rest;

namespace {

HttpRequest get(const std::string &target)
{
	HttpRequest r;
	r.method = "GET";
	r.target = target;
	size_t q = target.find('?');
	r.path = target.substr(0, q);
	if (q != std::string::npos) {
		std::string qs = target.substr(q + 1);
		size_t pos = 0;
		while (pos <= qs.size()) {
			size_t amp = qs.find('&', pos);
			if (amp == std::string::npos)
				amp = qs.size();
			std::string kv = qs.substr(pos, amp - pos);
			size_t eq = kv.find('=');
			QueryParam p;
			p.name = kv.substr(0, eq);
			p.value = eq == std::string::npos ? std::string() : kv.substr(eq + 1);
			r.query.push_back(p);
			pos = amp + 1;
		}
	}
	return r;
}

const std::string *rh(const HttpResponse &r, const char *name)
{
	for (size_t i = 0; i < r.headers.size(); i++)
		if (equalsIgnoreCase(r.headers[i].name, name))
			return &r.headers[i].value;
	return 0;
}

bool parse(const std::string &target, ResultDocQuery &q, std::string &code, std::string &msg)
{
	HttpRequest req = get(target);
	RouteMatch m = matchRoute("GET", req.path);
	REQUIRE(m.status == MATCH_OK);
	return parseResultDocQuery(m.route->id, m, req, q, code, msg);
}

} // namespace

TEST_CASE("results routes: {class}.html suffix in the path")
{
	RouteMatch m = matchRoute("GET", "/api/v1/results/classes/H21.html");
	REQUIRE(m.status == MATCH_OK);
	CHECK(m.route->id == R_V1_RESULTS_CLASS_HTML);
	CHECK(*m.param("class") == "H21");
	m = matchRoute("GET", "/api/v1/results/classes/D.21.html");
	REQUIRE(m.status == MATCH_OK);
	CHECK(*m.param("class") == "D.21");
	m = matchRoute("GET", "/api/v1/results/classes/H21/legs/2.html");
	REQUIRE(m.status == MATCH_OK);
	CHECK(m.route->id == R_V1_RESULTS_LEG_HTML);
	CHECK(*m.param("leg") == "2");
	CHECK(matchRoute("GET", "/api/v1/results/classes/.html").status == MATCH_NOT_FOUND);
	CHECK(matchRoute("GET", "/api/v1/results/classes/H21").status == MATCH_NOT_FOUND);
	CHECK(matchRoute("GET", "/api/v1/results/classes/H21.txt").status == MATCH_NOT_FOUND);
	CHECK(matchRoute("GET", "/api/v1/results.html").route->id == R_V1_RESULTS_HTML);
	CHECK(matchRoute("POST", "/api/v1/results.html").status == MATCH_METHOD_NOT_ALLOWED);
	// The other routes are not affected.
	m = matchRoute("GET", "/api/v1/classes/H21/standings");
	REQUIRE(m.status == MATCH_OK);
	CHECK(*m.param("class") == "H21");
}

TEST_CASE("parseResultDocQuery: parameters and checks (V-TLS-10)")
{
	ResultDocQuery q;
	std::string code, msg;
	REQUIRE(parse("/api/v1/results/classes/H21.html", q, code, msg));
	CHECK(q.format == DOC_HTML);
	REQUIRE(q.classes.size() == 1);
	CHECK(q.classes[0] == "H21");
	CHECK(q.leg.empty());
	CHECK(q.point.empty());
	CHECK(q.download);
	CHECK_FALSE(q.mobile);

	REQUIRE(parse("/api/v1/results/classes/H21.html?point=101&from_rank=1&to_rank=10&style=mobile"
		"&fragment=true&download=false&lang=en&key=abc", q, code, msg));
	CHECK(q.point == "101");
	CHECK(q.fromRank == 1);
	CHECK(q.toRank == 10);
	CHECK(q.mobile);
	CHECK(q.fragment);
	CHECK_FALSE(q.download);
	CHECK(q.lang == "en");
	REQUIRE(parse("/api/v1/results/classes/H21.html?point=finish", q, code, msg));
	CHECK(q.point.empty());

	REQUIRE(parse("/api/v1/results/classes/H21/legs/3.html", q, code, msg));
	CHECK(q.leg == "3");
	CHECK_FALSE(parse("/api/v1/results/classes/H21/legs/0.html", q, code, msg));
	CHECK(code == "invalid_parameter");

	REQUIRE(parse("/api/v1/results.html?classes=H21,D21,1", q, code, msg));
	REQUIRE(q.classes.size() == 3);
	CHECK(q.classes[1] == "D21");
	CHECK_FALSE(parse("/api/v1/results.html", q, code, msg));
	CHECK(msg.find("classes") != std::string::npos);
	CHECK_FALSE(parse("/api/v1/results.html?classes=H21,,D21", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?classes=D21", q, code, msg));

	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?from_rank=0", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?from_rank=x", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?from_rank=5&to_rank=4", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?style=print", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?fragment=yes", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?lang=sv", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?point=", q, code, msg));

	// Parameters of V-TLS-10 not implemented yet are refused, not ignored.
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?typed=true", q, code, msg));
	CHECK(code == "not_supported");
	CHECK(msg.find("typed") != std::string::npos);
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?subclass=x", q, code, msg));
	CHECK(code == "not_supported");
}

TEST_CASE("ResultDocSpec: encode and decode; key")
{
	ResultDocSpec s;
	s.format = DOC_HTML;
	s.classes.push_back(3);
	s.classes.push_back(0);
	s.leg = 1;
	s.point = 2;
	s.fromRank = 1;
	s.toRank = 20;
	s.mobile = true;
	s.fragment = true;
	s.language = 1;
	s.restricted = false;
	std::string e = s.encode();
	CHECK(e == "f=0;c=3,0;l=1;p=2;r=1-20;m=1;g=1;k=1;x=0;s=0;a=0;t=0;y=0;o=0;sx=;ag=;di=;pb=0;sp=0;ns=;cl=");
	ResultDocSpec d;
	REQUIRE(ResultDocSpec::decode(e, d));
	CHECK(d.encode() == e);
	CHECK(d.classes.size() == 2);
	CHECK(d.restricted == false);
	ResultDocSpec def;
	REQUIRE(ResultDocSpec::decode(def.encode(), d));
	CHECK(d.leg == -1);
	CHECK(d.classes.empty());
	CHECK_FALSE(ResultDocSpec::decode("", d));
	CHECK_FALSE(ResultDocSpec::decode(e + ";", d));
	CHECK_FALSE(ResultDocSpec::decode("f=0;c=x;l=1", d));
	// The role restriction and the classes are part of the key (V-TVM-1).
	ResultDocSpec other = s;
	other.restricted = true;
	CHECK(resultDocKey(other) != resultDocKey(s));
	other = s;
	other.classes[0] = 4;
	CHECK(resultDocKey(other) != resultDocKey(s));
}

TEST_CASE("resultDocFilename and content types (V-TLS-7)")
{
	std::vector<std::string> one(1, "H21");
	CHECK(resultDocFilename(one, "", "", DOC_HTML) == "tulokset_H21.html");
	CHECK(resultDocFilename(one, "", "101", DOC_HTML) == "tulokset_H21_101.html");
	CHECK(resultDocFilename(one, "2", "", DOC_JSON) == "tulokset_H21_osuus2.json");
	std::vector<std::string> odd(1, "D 21/\xC3\xA4\"");
	CHECK(resultDocFilename(odd, "", "", DOC_PDF) == "tulokset_D_21____.pdf");
	std::vector<std::string> two;
	two.push_back("H21");
	two.push_back("D21");
	CHECK(resultDocFilename(two, "", "", DOC_HTML) == "tulokset.html");
	CHECK(std::string(resultDocContentType(DOC_HTML)) == "text/html; charset=utf-8");
	CHECK(std::string(resultDocContentType(DOC_JSON)) == "application/json; charset=utf-8");
}

TEST_CASE("addDocStatusLine and docStatusText (V-TLS-8, V-TLS-21)")
{
	CHECK(docStatusText(0, 2026, 12, 3, 8, 4, 5) ==
		"Tulosluettelo muodostettu 3.12.2026 klo 8.04.05. Tulokset ovat alustavia.");
	CHECK(docStatusText(1, 2026, 12, 3, 8, 4, 5) == "Result list made 2026-12-03 08:04:05. The results are preliminary.");
	std::string h = "<html><head><meta http-equiv=\"content-type\" content=\"text/html; charset=iso-8859-1\" />"
		"</head><BODY class='x'>\n<H2>Kisa</H2></body></html>";
	std::string o = addDocStatusLine(h, "Made <now> & then");
	CHECK(o.find("charset=utf-8\"") != std::string::npos);
	CHECK(o.find("iso-8859-1") == std::string::npos);
	CHECK(o.find("<BODY class='x'>\n<p class=\"api-status\">Made &lt;now&gt; &amp; then</p>\n<H2>") !=
		std::string::npos);
	// Fragment: at the start; a charset in the body text is not touched.
	std::string f = addDocStatusLine("<table><tr><td>charset=latin1</td></tr></table>", "x");
	CHECK(f.find("<p class=\"api-status\">x</p>\n<table>") == 0);
	CHECK(f.find("charset=latin1") != std::string::npos);
}

TEST_CASE("httpDate (RFC 9110)")
{
	CHECK(httpDate(0) == "Thu, 01 Jan 1970 00:00:00 GMT");
	CHECK(httpDate(784111777000LL) == "Sun, 06 Nov 1994 08:49:37 GMT");
	CHECK(httpDate(951782400000LL) == "Tue, 29 Feb 2000 00:00:00 GMT");
	CHECK(httpDate(1796366400999LL) == "Fri, 04 Dec 2026 06:40:00 GMT");
}

TEST_CASE("writeDocResponse: headers, 304, stale (V-TVM-4, V-TVM-12)")
{
	Document d;
	d.body = "<html></html>";
	d.contentType = "text/html; charset=utf-8";
	d.version = "f1.i0.c1:5";
	d.etag = "\"d-abc\"";
	d.builtAtMs = 0;
	HttpRequest req = get("/api/v1/results/classes/H21.html");
	HttpResponse r;
	writeDocResponse(r, req, d, "tulokset_H21.html", true, false, 0);
	CHECK(r.status == 200);
	CHECK(r.body == d.body);
	CHECK(*rh(r, "ETag") == "\"d-abc\"");
	CHECK(*rh(r, "Last-Modified") == "Thu, 01 Jan 1970 00:00:00 GMT");
	CHECK(*rh(r, "Cache-Control") == "no-cache");
	CHECK(*rh(r, "X-Result-Version") == "f1.i0.c1:5");
	CHECK(*rh(r, "Content-Disposition") == "attachment; filename=\"tulokset_H21.html\"");
	CHECK(rh(r, "X-Stale") == 0);

	HttpResponse s;
	writeDocResponse(s, req, d, "x.html", false, true, 42500);
	CHECK(*rh(s, "Content-Disposition") == "inline; filename=\"x.html\"");
	CHECK(*rh(s, "X-Stale") == "true");
	CHECK(*rh(s, "Age") == "42");

	HttpHeader h;
	h.name = "If-None-Match";
	h.value = "W/\"d-abc\"";
	req.headers.push_back(h);
	HttpResponse n;
	writeDocResponse(n, req, d, "x.html", true, false, 0);
	CHECK(n.status == 304);
	CHECK(n.body.empty());
	CHECK(*rh(n, "ETag") == "\"d-abc\"");
}

// ---------------------------------------------------------------- service

#include "RestHash.h"
#include "RestService.h"

namespace {

const long long T0 = 1796366400000LL;

class DocData : public DataProvider {
public:
	std::string version;
	int prepares;
	RoleSet lastRoles;
	DocData() : version("v1"), prepares(0), lastRoles(0) {}
	bool ready() { return true; }
	int stage() { return 1; }
	long long dataVersion() { return 1; }
	SourceInfo source() { return SourceInfo(); }
	HandlerResult handle(RouteId, const RouteMatch &, const HttpRequest &, RoleSet, JsonWriter &)
	{
		return HandlerResult();
	}
	HandlerResult prepareDocument(RouteId id, const ResultDocQuery &q, RoleSet roles, ResultDocSpec &spec,
		std::string &v, std::vector<std::string> &names)
	{
		(void)id;
		prepares++;
		lastRoles = roles;
		for (size_t i = 0; i < q.classes.size(); i++) {
			if (q.classes[i] != "H21" && q.classes[i] != "D21")
				return HandlerResult::fail(404, "class_not_found", "Unknown class.");
			spec.classes.push_back(q.classes[i] == "H21" ? 0 : 1);
			names.push_back(q.classes[i]);
		}
		spec.format = q.format;
		spec.restricted = !(roles & ROLE_COMMENTATOR);
		v = version;
		return HandlerResult();
	}
};

struct Html : DocBuilder {
	int builds;
	Html() : builds(0) {}
	DocBuildResult build(const DocJob &j)
	{
		builds++;
		ResultDocSpec s;
		REQUIRE(ResultDocSpec::decode(j.spec, s));
		DocBuildResult r;
		r.body = "<html>" + std::string(s.restricted ? "public" : "full") + "</html>";
		r.contentType = resultDocContentType(s.format);
		r.version = "v1";
		return r;
	}
};

HttpRequest req(const std::string &target, const char *key = 0, const char *inm = 0)
{
	HttpRequestParser p((HttpLimits()));
	std::string text = "GET " + target + " HTTP/1.1\r\nHost: tulos\r\n";
	if (key)
		text += std::string("Authorization: Bearer ") + key + "\r\n";
	if (inm)
		text += std::string("If-None-Match: ") + inm + "\r\n";
	text += "\r\n";
	REQUIRE(p.feed(text.data(), text.size()) == HTTP_COMPLETE);
	return p.request();
}

RestConfig docConfig()
{
	RestConfig c;
	ApiKey cis;
	cis.clientId = "cis";
	cis.sha256Hex = toHex(sha256("cis-key"));
	cis.roles = ROLE_COMMENTATOR;
	c.auth.keys.push_back(cis);
	c.auth.anonymousRoles = ROLE_PUBLIC;
	return c;
}

long long g_clock = T0;
long long clockNow() { return g_clock; }

} // namespace

TEST_CASE("RestService result lists: wait, build, then cached; 304; stale; errors")
{
	DocData d;
	RestService s(docConfig(), AppInfo(), ApiDescriptions(), &d);
	HttpRequest r1 = req("/api/v1/results/classes/H21.html");

	// Without a store: 503 not_available, and features.documents.html false.
	ServiceResult a = s.handle(r1, "10.0.0.1", T0, 120);
	CHECK(a.response.status == 503);
	CHECK(a.response.body.find("not_available") != std::string::npos);
	CHECK(s.handle(req("/api/v1/version"), "10.0.0.1", T0, 120).response.body.find("\"html\":false") !=
		std::string::npos);

	DocSettings ds;
	DocStore store(ds);
	s.setDocStore(&store);
	CHECK(s.handle(req("/api/v1/version"), "10.0.0.1", T0, 120).response.body.find("\"html\":true") !=
		std::string::npos);
	Html b;

	// First request: nothing cached, the request waits (docWait) and is
	// not logged yet.
	g_clock = T0;
	ServiceResult w = s.handle(r1, "10.0.0.1", T0, 120);
	REQUIRE(w.docWait);
	CHECK(w.docStore == &store);
	CHECK(w.log.empty());
	CHECK(w.docFilename == "tulokset_H21.html");
	CHECK(store.poll(w.docKey, w.docTicket, w.docSinceMs, T0).state == DOC_PENDING);
	REQUIRE(store.runOnce(b, clockNow));
	DocOutcome o = store.poll(w.docKey, w.docTicket, w.docSinceMs, T0 + 5);
	REQUIRE(o.state == DOC_READY);
	RestService::finishDocument(w, r1, o);
	CHECK(w.response.status == 200);
	CHECK(w.response.body == "<html>public</html>");
	CHECK(rh(w.response, "ETag") != 0);
	CHECK(*rh(w.response, "Content-Type") == "text/html; charset=utf-8");
	CHECK(*rh(w.response, "Content-Disposition") == "attachment; filename=\"tulokset_H21.html\"");
	CHECK(*rh(w.response, "X-Api-Version") == REST_API_VERSION);
	REQUIRE(w.log.size() == 1);
	CHECK(w.log[0] == "10.0.0.1 GET /api/v1/results/classes/H21.html 200");

	// Second request: from the cache at once.
	ServiceResult f = s.handle(r1, "10.0.0.1", T0 + 10, 120);
	CHECK_FALSE(f.docWait);
	CHECK(f.response.status == 200);
	CHECK(f.response.body == "<html>public</html>");
	std::string etag = *rh(f.response, "ETag");
	CHECK(b.builds == 1);

	// Conditional request: 304.
	ServiceResult n = s.handle(req("/api/v1/results/classes/H21.html", 0, etag.c_str()), "10.0.0.1",
		T0 + 20, 120);
	CHECK(n.response.status == 304);
	CHECK(n.response.body.empty());

	// Another role is another document (V-TLS-6, V-TVM-1).
	ServiceResult c = s.handle(req("/api/v1/results/classes/H21.html", "cis-key"), "10.0.0.1", T0 + 30, 120);
	CHECK(c.docWait);
	CHECK((d.lastRoles & ROLE_COMMENTATOR) != 0);
	g_clock = T0 + 30;
	REQUIRE(store.runOnce(b, clockNow));

	// New version of the inputs: the old one at once, marked stale.
	d.version = "v2";
	ServiceResult st = s.handle(r1, "10.0.0.1", T0 + 2000, 120);
	CHECK(st.response.status == 200);
	CHECK(*rh(st.response, "X-Stale") == "true");
	CHECK(*rh(st.response, "Age") == "2");

	// Errors.
	CHECK(s.handle(req("/api/v1/results/classes/X99.html"), "10.0.0.1", T0, 120).response.status == 404);
	ServiceResult bad = s.handle(req("/api/v1/results/classes/H21.html?typed=true"), "10.0.0.1", T0, 120);
	CHECK(bad.response.status == 400);
	CHECK(bad.response.body.find("not_supported") != std::string::npos);
	// Relay only.
	CHECK(s.handle(req("/api/v1/results/classes/H21/legs/1.html"), "10.0.0.1", T0, 120).response.status ==
		400);

	// A timeout and a failed build reach the waiting request.
	ServiceResult t = s.handle(req("/api/v1/results.html?classes=H21,D21"), "10.0.0.1", T0, 120);
	REQUIRE(t.docWait);
	DocOutcome to;
	to.state = DOC_TIMEOUT;
	RestService::finishDocument(t, req("/api/v1/results.html?classes=H21,D21"), to);
	CHECK(t.response.status == 503);
	CHECK(*rh(t.response, "Retry-After") == "5");
	CHECK(t.response.body.find("timeout") != std::string::npos);
	CHECK(t.log[0].find(" 503") != std::string::npos);
	DocOutcome fo;
	fo.state = DOC_FAILED;
	fo.status = 500;
	fo.error = "internal_error";
	fo.message = "boom";
	ServiceResult t2 = t;
	RestService::finishDocument(t2, req("/api/v1/results.html?classes=H21,D21"), fo);
	CHECK(t2.response.status == 500);
	s.setDocStore(0);
}

TEST_CASE("RestService result lists: JSON is its own document (V-TLS-50)")
{
	DocData d;
	RestService s(docConfig(), AppInfo(), ApiDescriptions(), &d);
	DocSettings ds;
	DocStore store(ds);
	s.setDocStore(&store);
	CHECK(s.handle(req("/api/v1/version"), "10.0.0.1", T0, 120).response.body.find("\"json\":true") !=
		std::string::npos);
	Html b;
	g_clock = T0;
	HttpRequest rj = req("/api/v1/results/classes/H21.json?download=false");
	ServiceResult w = s.handle(rj, "10.0.0.1", T0, 120);
	REQUIRE(w.docWait);
	CHECK(w.docFilename == "tulokset_H21.json");
	ServiceResult wh = s.handle(req("/api/v1/results/classes/H21.html"), "10.0.0.1", T0, 120);
	REQUIRE(wh.docWait);
	CHECK(wh.docKey != w.docKey);
	REQUIRE(store.runOnce(b, clockNow));
	REQUIRE(store.runOnce(b, clockNow));
	DocOutcome o = store.poll(w.docKey, w.docTicket, w.docSinceMs, T0 + 5);
	REQUIRE(o.state == DOC_READY);
	RestService::finishDocument(w, rj, o);
	CHECK(w.response.status == 200);
	CHECK(*rh(w.response, "Content-Type") == "application/json; charset=utf-8");
	CHECK(*rh(w.response, "Content-Disposition") == "inline; filename=\"tulokset_H21.json\"");
	CHECK(s.handle(req("/api/v1/results/classes/H21.json?fragment=true"), "10.0.0.1", T0, 120).response.status ==
		400);
	s.setDocStore(0);
}

TEST_CASE("parseResultDocQuery: filters of batch 3c (V-TLS-10, V-TLS-11)")
{
	ResultDocQuery q;
	std::string code, msg;
	REQUIRE(parse("/api/v1/results/classes/H21.html?club=OK%20A,IF%20Berg&district=3,Uusimaa&sex=m,N"
		"&age_class=y,35&splits=all&start_times=true&stage=2&combined=true", q, code, msg));
	REQUIRE(q.clubs.size() == 2);
	CHECK(q.clubs[0] == "OK%20A");          // the test helper does not decode; the server does
	REQUIRE(q.districts.size() == 2);
	CHECK(q.districts[1] == "Uusimaa");
	CHECK(q.sex == "MN");
	REQUIRE(q.ageClasses.size() == 2);
	CHECK(q.ageClasses[0] == "Y");
	CHECK(q.ageClasses[1] == "35");
	CHECK(q.splitsAll);
	CHECK(q.startTimes);
	CHECK(q.stage == 2);
	CHECK(q.combined);
	CHECK(q.select == SEL_FINISHED);

	// include: dnf,dsq (the default) or empty (results only); only= one group.
	REQUIRE(parse("/api/v1/results/classes/H21.html?include=dsq,dnf", q, code, msg));
	CHECK(q.select == SEL_FINISHED);
	REQUIRE(parse("/api/v1/results/classes/H21.html?include=", q, code, msg));
	CHECK(q.select == SEL_RESULTS);
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?include=dnf", q, code, msg));
	CHECK(code == "not_supported");
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?include=dns,dnf,dsq", q, code, msg));
	CHECK(code == "not_supported");
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?include=xyz", q, code, msg));
	CHECK(code == "invalid_parameter");
	const char *only[] = { "dnf", "dsq", "dns", "open", "unchecked" };
	const int sel[] = { SEL_DNF, SEL_DSQ, SEL_DNS, SEL_OPEN, SEL_UNCHECKED };
	for (int i = 0; i < 5; i++) {
		REQUIRE(parse(std::string("/api/v1/results/classes/H21.html?only=") + only[i], q, code, msg));
		CHECK(q.select == sel[i]);
	}
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?only=dnf&include=", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?only=x", q, code, msg));
	// A rank range goes with the default selection only.
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?only=dnf&to_rank=3", q, code, msg));

	// legs=all: team results only.
	REQUIRE(parse("/api/v1/results/classes/H21.html?legs=all", q, code, msg));
	CHECK(q.legsAll);
	CHECK_FALSE(parse("/api/v1/results/classes/H21/legs/2.html?legs=all", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?legs=2", q, code, msg));

	// Bad values.
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?club=", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?club=a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,p", q, code, msg));
	CHECK(parse("/api/v1/results/classes/H21.html?club=a,b,c,d,e,f,g,h,i,j,k,l,m,n,o", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?sex=MN", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?sex=1", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?age_class=X", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?age_class=0", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?splits=some", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?stage=0", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?combined=maybe", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.html?start_times=x", q, code, msg));
}

TEST_CASE("ResultDocSpec: filters in the spec and the key (V-TVM-1)")
{
	ResultDocSpec s;
	s.classes.push_back(1);
	s.select = SEL_DNS;
	s.splitsAll = true;
	s.startTimes = true;
	s.combined = true;
	s.legsAll = true;
	s.sex = "MN";
	s.ageClasses.push_back(1);
	s.ageClasses.push_back(35);
	s.districts.push_back(3);
	s.clubs.push_back("OK \xC3\x84\xC3\xA4ni;x");
	s.clubs.push_back("IF,Berg%");
	std::string e = s.encode();
	CHECK(e.find(";s=4;a=1;t=1;y=1;o=1;sx=MN;ag=1,35;di=3;pb=0;sp=0;ns=;cl=OK%20%C3%84%C3%A4ni%3Bx,IF%2CBerg%25") !=
		std::string::npos);
	ResultDocSpec d;
	REQUIRE(ResultDocSpec::decode(e, d));
	CHECK(d.encode() == e);
	REQUIRE(d.clubs.size() == 2);
	CHECK(d.clubs[0] == "OK \xC3\x84\xC3\xA4ni;x");
	CHECK(d.clubs[1] == "IF,Berg%");
	CHECK(d.ageClasses.size() == 2);
	CHECK(d.select == SEL_DNS);
	CHECK(d.legsAll);
	CHECK_FALSE(ResultDocSpec::decode(e.substr(0, e.size() - 1) + "%G", d));
	CHECK_FALSE(ResultDocSpec::decode(e + "%2", d));
	// Every filter is part of the key.
	ResultDocSpec base;
	base.classes.push_back(1);
	std::string k = resultDocKey(base);
	ResultDocSpec o = base;
	o.clubs.push_back("A");
	CHECK(resultDocKey(o) != k);
	o = base;
	o.districts.push_back(1);
	CHECK(resultDocKey(o) != k);
	o = base;
	o.select = SEL_RESULTS;
	CHECK(resultDocKey(o) != k);
	o = base;
	o.legsAll = true;
	CHECK(resultDocKey(o) != k);
}

TEST_CASE("IOF XML route: whole competition, stage and splits only (V-TLS-40, V-TLS-42)")
{
	RouteMatch m = matchRoute("GET", "/api/v1/results/iof.xml");
	REQUIRE(m.status == MATCH_OK);
	CHECK(m.route->id == R_V1_RESULTS_IOF);
	CHECK(isResultDocRoute(R_V1_RESULTS_IOF));
	CHECK(resultDocRouteFormat(R_V1_RESULTS_IOF) == DOC_IOF);
	CHECK_FALSE(resultDocRouteMulti(R_V1_RESULTS_IOF));
	CHECK_FALSE(resultDocRouteLeg(R_V1_RESULTS_IOF));
	CHECK(matchRoute("POST", "/api/v1/results/iof.xml").status == MATCH_METHOD_NOT_ALLOWED);

	ResultDocQuery q;
	std::string code, msg;
	REQUIRE(parse("/api/v1/results/iof.xml", q, code, msg));
	CHECK(q.format == DOC_IOF);
	CHECK(q.classes.empty());
	CHECK(q.splits);                        // SplitTime by default
	CHECK(q.stage == 0);
	REQUIRE(parse("/api/v1/results/iof.xml?splits=false&stage=1&download=false&key=x", q, code, msg));
	CHECK_FALSE(q.splits);
	CHECK(q.stage == 1);
	CHECK_FALSE(q.download);
	CHECK_FALSE(parse("/api/v1/results/iof.xml?splits=all", q, code, msg));
	CHECK(code == "invalid_parameter");
	CHECK_FALSE(parse("/api/v1/results/iof.xml?stage=0", q, code, msg));
	// Class, leg and other list filters: 400 (V-TLS-40).
	const char *refused[] = { "classes=H21", "club=OK", "point=101", "from_rank=1", "lang=en", "legs=all",
		"only=dnf", "typed=true", "fragment=true" };
	for (size_t i = 0; i < sizeof(refused) / sizeof(refused[0]); i++) {
		CHECK_FALSE(parse(std::string("/api/v1/results/iof.xml?") + refused[i], q, code, msg));
		CHECK(code == "invalid_parameter");
		CHECK(msg.find("whole competition") != std::string::npos);
	}

	std::vector<std::string> none;
	CHECK(resultDocFilename(none, "", "", DOC_IOF) == "tulokset.xml");
	CHECK(std::string(resultDocContentType(DOC_IOF)) == "application/xml; charset=utf-8");

	// The splits and the classes without them are in the spec and the key.
	ResultDocSpec s;
	s.format = DOC_IOF;
	s.classes.push_back(0);
	s.classes.push_back(1);
	s.splits = true;
	s.noSplits.push_back(1);
	std::string e = s.encode();
	CHECK(e.find(";pb=0;sp=1;ns=1;cl=") != std::string::npos);
	ResultDocSpec d;
	REQUIRE(ResultDocSpec::decode(e, d));
	CHECK(d.encode() == e);
	CHECK(d.splits);
	REQUIRE(d.noSplits.size() == 1);
	CHECK(d.noSplits[0] == 1);
	ResultDocSpec o = s;
	o.splits = false;
	CHECK(resultDocKey(o) != resultDocKey(s));
	o = s;
	o.noSplits.clear();
	CHECK(resultDocKey(o) != resultDocKey(s));
}

TEST_CASE("RestService IOF XML list: its own document, application/xml")
{
	DocData d;
	RestService s(docConfig(), AppInfo(), ApiDescriptions(), &d);
	CHECK(s.handle(req("/api/v1/version"), "10.0.0.1", T0, 120).response.body.find("\"iof_xml\":false") !=
		std::string::npos);
	DocSettings ds;
	DocStore store(ds);
	s.setDocStore(&store);
	CHECK(s.handle(req("/api/v1/version"), "10.0.0.1", T0, 120).response.body.find("\"iof_xml\":true") !=
		std::string::npos);
	Html b;
	g_clock = T0;
	HttpRequest ri = req("/api/v1/results/iof.xml");
	ServiceResult w = s.handle(ri, "10.0.0.1", T0, 120);
	REQUIRE(w.docWait);
	CHECK(w.docFilename == "tulokset.xml");
	REQUIRE(store.runOnce(b, clockNow));
	DocOutcome o = store.poll(w.docKey, w.docTicket, w.docSinceMs, T0 + 5);
	REQUIRE(o.state == DOC_READY);
	RestService::finishDocument(w, ri, o);
	CHECK(w.response.status == 200);
	CHECK(*rh(w.response, "Content-Type") == "application/xml; charset=utf-8");
	CHECK(*rh(w.response, "Content-Disposition") == "attachment; filename=\"tulokset.xml\"");
	CHECK(rh(w.response, "Last-Modified") != 0);
	CHECK(s.handle(req("/api/v1/results/iof.xml?classes=H21"), "10.0.0.1", T0, 120).response.status == 400);
	s.setDocStore(0);
}

TEST_CASE("PDF routes and parameters (V-TLS-12, V-TLS-30)")
{
	RouteMatch m = matchRoute("GET", "/api/v1/results/classes/H21.pdf");
	REQUIRE(m.status == MATCH_OK);
	CHECK(m.route->id == R_V1_RESULTS_CLASS_PDF);
	CHECK(*m.param("class") == "H21");
	m = matchRoute("GET", "/api/v1/results/classes/H21/legs/2.pdf");
	REQUIRE(m.status == MATCH_OK);
	CHECK(m.route->id == R_V1_RESULTS_LEG_PDF);
	CHECK(matchRoute("GET", "/api/v1/results.pdf").route->id == R_V1_RESULTS_PDF);
	CHECK(isResultDocRoute(R_V1_RESULTS_CLASS_PDF));
	CHECK(resultDocRouteFormat(R_V1_RESULTS_PDF) == DOC_PDF);
	CHECK(resultDocRouteLeg(R_V1_RESULTS_LEG_PDF));
	CHECK(resultDocRouteMulti(R_V1_RESULTS_PDF));

	ResultDocQuery q;
	std::string code, msg;
	REQUIRE(parse("/api/v1/results/classes/H21.pdf", q, code, msg));
	CHECK(q.format == DOC_PDF);
	CHECK_FALSE(q.pageBreak);
	REQUIRE(parse("/api/v1/results.pdf?classes=H21,D21&page_break=class&club=OK", q, code, msg));
	CHECK(q.pageBreak);
	CHECK(q.classes.size() == 2);
	REQUIRE(parse("/api/v1/results.pdf?classes=H21&page_break=auto", q, code, msg));
	CHECK_FALSE(q.pageBreak);
	CHECK_FALSE(parse("/api/v1/results.pdf?classes=H21&page_break=never", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results.html?classes=H21&page_break=class", q, code, msg));
	CHECK(msg.find("PDF") != std::string::npos);
	CHECK_FALSE(parse("/api/v1/results/classes/H21.pdf?style=mobile", q, code, msg));
	CHECK_FALSE(parse("/api/v1/results/classes/H21.pdf?fragment=true", q, code, msg));

	std::vector<std::string> one(1, "H21");
	CHECK(resultDocFilename(one, "2", "", DOC_PDF) == "tulokset_H21_osuus2.pdf");
	CHECK(std::string(resultDocContentType(DOC_PDF)) == "application/pdf");

	ResultDocSpec s;
	s.format = DOC_PDF;
	s.classes.push_back(0);
	s.pageBreak = true;
	std::string e = s.encode();
	CHECK(e.find(";pb=1;") != std::string::npos);
	ResultDocSpec d;
	REQUIRE(ResultDocSpec::decode(e, d));
	CHECK(d.pageBreak);
	CHECK(d.encode() == e);
	ResultDocSpec o = s;
	o.pageBreak = false;
	CHECK(resultDocKey(o) != resultDocKey(s));
}

TEST_CASE("RestService PDF lists: 503 pdf_unavailable without the printer (V-TLS-32)")
{
	DocData d;
	RestService s(docConfig(), AppInfo(), ApiDescriptions(), &d);
	DocSettings ds;
	DocStore store(ds);
	s.setDocStore(&store);
	// The printer was not found at the start.
	CHECK(s.handle(req("/api/v1/version"), "10.0.0.1", T0, 120).response.body.find("\"pdf\":false") !=
		std::string::npos);
	ServiceResult u = s.handle(req("/api/v1/results/classes/H21.pdf"), "10.0.0.1", T0, 120);
	CHECK(u.response.status == 503);
	CHECK(u.response.body.find("pdf_unavailable") != std::string::npos);
	CHECK_FALSE(u.docWait);

	s.setPdfAvailable(true);
	CHECK(s.handle(req("/api/v1/version"), "10.0.0.1", T0, 120).response.body.find("\"pdf\":true") !=
		std::string::npos);
	Html b;
	g_clock = T0;
	HttpRequest rp = req("/api/v1/results/classes/H21.pdf?page_break=class");
	ServiceResult w = s.handle(rp, "10.0.0.1", T0, 120);
	REQUIRE(w.docWait);
	CHECK(w.docFilename == "tulokset_H21.pdf");
	REQUIRE(store.runOnce(b, clockNow));
	DocOutcome o = store.poll(w.docKey, w.docTicket, w.docSinceMs, T0 + 5);
	REQUIRE(o.state == DOC_READY);
	RestService::finishDocument(w, rp, o);
	CHECK(w.response.status == 200);
	CHECK(*rh(w.response, "Content-Type") == "application/pdf");
	CHECK(*rh(w.response, "Content-Disposition") == "attachment; filename=\"tulokset_H21.pdf\"");
	s.setDocStore(0);
}

TEST_CASE("RestService result lists: 503 documents_disabled after an unknown build error (PR #118)")
{
	DocData d;
	RestService s(docConfig(), AppInfo(), ApiDescriptions(), &d);
	DocSettings ds;
	DocStore store(ds);
	s.setDocStore(&store);
	store.disable("test", T0);
	ServiceResult u = s.handle(req("/api/v1/results/classes/H21.html"), "10.0.0.1", T0, 120);
	CHECK(u.response.status == 503);
	CHECK(u.response.body.find("documents_disabled") != std::string::npos);
	CHECK(rh(u.response, "Retry-After") == 0);
	CHECK_FALSE(u.docWait);
	s.setDocStore(0);
}
