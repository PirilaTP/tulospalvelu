// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestHttp.h.

#include "doctest.h"
#include "RestHttp.h"
#include <string.h>

using namespace rest;

static HttpParseStatus parseAll(HttpRequestParser &p, const std::string &s)
{
	return p.feed(s.data(), s.size());
}

TEST_CASE("simple GET with query") {
	HttpRequestParser p((HttpLimits()));
	REQUIRE(parseAll(p, "GET /api/v1/classes/H%2021/splits?min_level=3&x=a+b HTTP/1.1\r\n"
		"Host: localhost\r\nX-Api-Key:  abc  \r\n\r\n") == HTTP_COMPLETE);
	const HttpRequest &r = p.request();
	CHECK(r.method == "GET");
	CHECK(r.path == "/api/v1/classes/H 21/splits");
	CHECK(r.rawPath == "/api/v1/classes/H%2021/splits");
	CHECK(r.rawQuery == "min_level=3&x=a+b");
	REQUIRE(r.param("min_level"));
	CHECK(*r.param("min_level") == "3");
	CHECK(*r.param("x") == "a b");
	REQUIRE(r.header("x-api-key"));
	CHECK(*r.header("x-api-key") == "abc");
	CHECK(r.keepAlive());
}

TEST_CASE("request arriving in pieces, then a pipelined second one") {
	HttpRequestParser p((HttpLimits()));
	std::string a = "GET /api/health HTTP/1.1\r\nHo";
	std::string b = "st: x\r\n\r\nGET /api HTTP/1.0\r\n\r\n";
	CHECK(parseAll(p, a) == HTTP_NEED_MORE);
	CHECK(parseAll(p, b) == HTTP_COMPLETE);
	CHECK(p.request().path == "/api/health");
	p.consume();
	CHECK(p.parse() == HTTP_COMPLETE);
	CHECK(p.request().path == "/api");
	CHECK(p.request().versionMinor == 0);
	CHECK_FALSE(p.request().keepAlive());
}

TEST_CASE("buffered bytes tell an idle connection from a started request") {
	HttpRequestParser p((HttpLimits()));
	CHECK(p.buffered() == 0);
	std::string full = "GET /api HTTP/1.1\r\nHost: x\r\n\r\n";
	REQUIRE(parseAll(p, full + "GET /a") == HTTP_COMPLETE);
	p.consume();
	CHECK(p.parse() == HTTP_NEED_MORE);
	CHECK(p.buffered() == 6);
	HttpRequestParser q((HttpLimits()));
	REQUIRE(parseAll(q, full) == HTTP_COMPLETE);
	q.consume();
	CHECK(q.parse() == HTTP_NEED_MORE);
	CHECK(q.buffered() == 0);
	CHECK(std::string(reasonPhrase(408)) == "Request Timeout");
}

TEST_CASE("body with Content-Length") {
	HttpRequestParser p((HttpLimits()));
	CHECK(parseAll(p, "POST /api/v1/x HTTP/1.1\r\nHost: h\r\nContent-Length: 5\r\n\r\nab") == HTTP_NEED_MORE);
	CHECK(parseAll(p, "cde") == HTTP_COMPLETE);
	CHECK(p.request().body == "abcde");
}

TEST_CASE("limits are enforced before data is used (V-SEC-2)") {
	HttpLimits lim;
	lim.maxBodyBytes = 10;
	lim.maxHeaderBytes = 200;
	lim.maxHeaderCount = 3;
	lim.maxTargetBytes = 40;
	{
		HttpRequestParser p(lim);
		// 413 as soon as the headers are in, without waiting for the body.
		CHECK(parseAll(p, "POST / HTTP/1.1\r\nHost: h\r\nContent-Length: 11\r\n\r\n") == HTTP_ERROR);
		CHECK(p.errorStatus() == 413);
	}
	{
		// 2^32 and 2^32 + 5 must not wrap to 0 or 5 with a 32-bit size_t
		// (MSVC Win32 build); the body would be read as a new request.
		const char *big[] = { "4294967296", "4294967301", "999999999999" };
		for (size_t i = 0; i < sizeof(big) / sizeof(big[0]); i++) {
			HttpRequestParser p(lim);
			INFO(big[i]);
			CHECK(parseAll(p, std::string("POST / HTTP/1.1\r\nHost: h\r\nContent-Length: ") + big[i] +
				"\r\n\r\nGET /x HTTP/1.1\r\nHost: h\r\n\r\n") == HTTP_ERROR);
			CHECK(p.errorStatus() == 413);
		}
	}
	{
		HttpRequestParser p(lim);
		CHECK(parseAll(p, "GET / HTTP/1.1\r\nHost: h\r\nX: " + std::string(300, 'a')) == HTTP_ERROR);
		CHECK(p.errorStatus() == 431);
	}
	{
		HttpRequestParser p(lim);
		CHECK(parseAll(p, "GET / HTTP/1.1\r\nHost: h\r\nA: 1\r\nB: 2\r\nC: 3\r\n\r\n") == HTTP_ERROR);
		CHECK(p.errorStatus() == 431);
	}
	{
		HttpRequestParser p(lim);
		CHECK(parseAll(p, "GET /" + std::string(50, 'a') + " HTTP/1.1\r\nHost: h\r\n\r\n") == HTTP_ERROR);
		CHECK(p.errorStatus() == 414);
	}
	{
		// The parser stays in the error state.
		HttpRequestParser p(lim);
		parseAll(p, "BAD\r\n\r\n");
		CHECK(parseAll(p, "GET / HTTP/1.1\r\nHost: h\r\n\r\n") == HTTP_ERROR);
	}
}

TEST_CASE("malformed requests") {
	struct Case { const char *text; int status; } cases[] = {
		{ "GET /x HTTP/1.1\r\n\r\n", 400 },                                       // no Host
		{ "GET x HTTP/1.1\r\nHost: h\r\n\r\n", 400 },                             // not origin-form
		{ "GET /x HTTP/2.0\r\nHost: h\r\n\r\n", 505 },
		{ "GET /x FTP/1.1\r\nHost: h\r\n\r\n", 400 },
		{ "GET  /x HTTP/1.1\r\nHost: h\r\n\r\n", 400 },                           // double space
		{ "GET /x HTTP/1.1\r\nHost: h\r\n folded\r\n\r\n", 400 },
		{ "GET /x HTTP/1.1\r\nHost h\r\n\r\n", 400 },
		{ "GET /x HTTP/1.1\r\nBad Name: v\r\nHost: h\r\n\r\n", 400 },
		{ "POST /x HTTP/1.1\r\nHost: h\r\nContent-Length: -1\r\n\r\n", 400 },
		{ "POST /x HTTP/1.1\r\nHost: h\r\nContent-Length: 1\r\nContent-Length: 2\r\n\r\n", 400 },
		{ "POST /x HTTP/1.1\r\nHost: h\r\nTransfer-Encoding: chunked\r\n\r\n", 501 },
		{ "GET /x%zz HTTP/1.1\r\nHost: h\r\n\r\n", 400 },
		{ "GET /x%00 HTTP/1.1\r\nHost: h\r\n\r\n", 400 },
		{ "GET /x?a=%4 HTTP/1.1\r\nHost: h\r\n\r\n", 400 },
		{ "GET /\x80 HTTP/1.1\r\nHost: h\r\n\r\n", 400 }
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		HttpRequestParser p((HttpLimits()));
		INFO(cases[i].text);
		CHECK(parseAll(p, cases[i].text) == HTTP_ERROR);
		CHECK(p.errorStatus() == cases[i].status);
	}
}

TEST_CASE("keep-alive rules") {
	HttpRequestParser p((HttpLimits()));
	parseAll(p, "GET / HTTP/1.1\r\nHost: h\r\nConnection: Keep-Alive, Close\r\n\r\n");
	CHECK_FALSE(p.request().keepAlive());
	HttpRequestParser q((HttpLimits()));
	parseAll(q, "GET / HTTP/1.0\r\nConnection: keep-alive\r\n\r\n");
	CHECK(q.request().keepAlive());
}

TEST_CASE("response serialisation") {
	HttpResponse r;
	r.status = 404;
	r.setHeader("Content-Type", "application/json");
	r.setHeader("content-type", "text/plain");  // replaces the value, keeps the first spelling
	r.body = "{}";
	CHECK(r.serialize(false) == "HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\n"
		"Content-Length: 2\r\n\r\n{}");
	CHECK(r.serialize(true) == "HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\n"
		"Content-Length: 2\r\n\r\n");
	HttpResponse nm;
	nm.status = 304;
	nm.body = "x";
	CHECK(nm.serialize(false) == "HTTP/1.1 304 Not Modified\r\n\r\n");
}

TEST_CASE("key is masked in logged targets (V-PRX-12)") {
	CHECK(redactTarget("/api/v1/ws?key=secret&since=5") == "/api/v1/ws?key=***&since=5");
	CHECK(redactTarget("/api/v1/ws?since=5&%6Bey=secret") == "/api/v1/ws?since=5&%6Bey=***");
	CHECK(redactTarget("/api/v1/ws?KEY=s") == "/api/v1/ws?KEY=***");
	CHECK(redactTarget("/api/v1/ws?keys=1") == "/api/v1/ws?keys=1");
	CHECK(redactTarget("/api") == "/api");
}

TEST_CASE("forwarded headers only from trusted proxies (V-SEC-5)") {
	std::vector<std::string> trusted;
	trusted.push_back("127.0.0.1");
	HttpRequestParser p((HttpLimits()));
	parseAll(p, "GET / HTTP/1.1\r\nHost: h\r\nX-Forwarded-For: 6.6.6.6, 10.0.0.5\r\n\r\n");
	const HttpRequest &r = p.request();
	CHECK(clientAddress("10.1.1.1", r, trusted) == "10.1.1.1");   // untrusted peer
	CHECK(clientAddress("127.0.0.1", r, trusted) == "10.0.0.5");  // right-most untrusted
	trusted.push_back("10.0.0.5");
	CHECK(clientAddress("127.0.0.1", r, trusted) == "6.6.6.6");

	HttpRequestParser q((HttpLimits()));
	parseAll(q, "GET / HTTP/1.1\r\nHost: h\r\nForwarded: for=\"[2001:db8::1]:4711\";proto=https\r\n"
		"X-Forwarded-For: 9.9.9.9\r\n\r\n");
	std::vector<std::string> t2(1, "127.0.0.1");
	CHECK(clientAddress("127.0.0.1", q.request(), t2) == "2001:db8::1");  // Forwarded wins
	HttpRequestParser s((HttpLimits()));
	parseAll(s, "GET / HTTP/1.1\r\nHost: h\r\nForwarded: for=192.0.2.43:80\r\n\r\n");
	CHECK(clientAddress("127.0.0.1", s.request(), t2) == "192.0.2.43");

	// Caddy appends its own hop to what the client sent (proxy/Caddyfile):
	// the faked entries on the left are never used.
	HttpRequestParser f((HttpLimits()));
	parseAll(f, "GET / HTTP/1.1\r\nHost: h\r\nForwarded: for=6.6.6.6, for=192.168.1.20\r\n\r\n");
	CHECK(clientAddress("127.0.0.1", f.request(), t2) == "192.168.1.20");
	HttpRequestParser g((HttpLimits()));
	parseAll(g, "GET / HTTP/1.1\r\nHost: h\r\nForwarded: for=6.6.6.6,for=5.5.5.5, for=\"[2001:db8::7]\"\r\n\r\n");
	CHECK(clientAddress("127.0.0.1", g.request(), t2) == "2001:db8::7");
	// Several field lines count as one list (RFC 9110 5.3).
	HttpRequestParser m((HttpLimits()));
	parseAll(m, "GET / HTTP/1.1\r\nHost: h\r\nForwarded: for=192.168.1.20\r\nForwarded: for=6.6.6.6\r\n\r\n");
	CHECK(clientAddress("127.0.0.1", m.request(), t2) == "6.6.6.6");
	HttpRequestParser x((HttpLimits()));
	parseAll(x, "GET / HTTP/1.1\r\nHost: h\r\nX-Forwarded-For: 6.6.6.6\r\nX-Forwarded-For: 192.168.1.20\r\n\r\n");
	CHECK(clientAddress("127.0.0.1", x.request(), t2) == "192.168.1.20");
}

TEST_CASE("query parsing") {
	std::vector<QueryParam> q;
	CHECK(parseQuery("a=1&&b=&c&d=%C3%A4", q));
	REQUIRE(q.size() == 4);
	CHECK(q[0].name == "a");
	CHECK(q[1].value == "");
	CHECK(q[2].name == "c");
	CHECK(q[3].value == "\xc3\xa4");
	CHECK_FALSE(parseQuery("a=%G0", q));
}
