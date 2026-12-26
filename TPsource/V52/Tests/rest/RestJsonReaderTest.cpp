// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestJsonReader.h.

// General JSON reader (V-ARK-4).

#include "doctest.h"
#include "RestJsonReader.h"
#include <string>

using namespace rest;

TEST_CASE("JsonReader: values and look-ups")
{
	JsonDocument d;
	REQUIRE(d.parse(" {\"op\":\"subscribe\",\"since\":12345,\"x\":-1.5e2,\"ok\":true,\"no\":false,"
		"\"n\":null,\"list\":[\"150\",151,[]],\"o\":{}} "));
	JsonRef r = d.root();
	CHECK(r.isObject());
	CHECK(r.size() == 8);
	CHECK(r.keyAt(0) == "op");
	CHECK(r.member("op").asString() == "subscribe");
	long long n = 0;
	CHECK(r.member("since").asInteger(n));
	CHECK(n == 12345);
	CHECK(r.member("x").asNumber() == doctest::Approx(-150.0));
	CHECK_FALSE(r.member("x").asInteger(n));
	CHECK(r.member("ok").asBool());
	CHECK(r.member("no").isBool());
	CHECK_FALSE(r.member("no").asBool());
	CHECK(r.member("n").isNull());
	CHECK(r.member("n").exists());
	CHECK_FALSE(r.member("missing").exists());
	CHECK(r.member("missing").member("deeper").at(3).asString().empty());
	JsonRef list = r.member("list");
	CHECK(list.size() == 3);
	CHECK(list.at(0).asString() == "150");
	CHECK(list.at(1).asInteger(n));
	CHECK(n == 151);
	CHECK(list.at(2).isArray());
	CHECK(list.at(2).size() == 0);
	CHECK_FALSE(list.at(3).exists());
	CHECK(r.member("o").isObject());
	CHECK(r.member("o").size() == 0);
}

TEST_CASE("JsonReader: strings, escapes and UTF-8")
{
	JsonDocument d;
	REQUIRE(d.parse("[\"a\\\"b\\\\c\\/d\\b\\f\\n\\r\\t\", \"\\u00e4\\u20AC\", \"\\ud83d\\ude00\", "
		"\"\xc3\xa4\xe2\x82\xac\"]"));
	JsonRef r = d.root();
	CHECK(r.at(0).asString() == "a\"b\\c/d\b\f\n\r\t");
	CHECK(r.at(1).asString() == "\xc3\xa4\xe2\x82\xac");
	CHECK(r.at(2).asString() == "\xf0\x9f\x98\x80");
	CHECK(r.at(3).asString() == "\xc3\xa4\xe2\x82\xac");
}

TEST_CASE("JsonReader: integers")
{
	JsonDocument d;
	long long n = 0;
	REQUIRE(d.parse("[0, -7, 999999999999999999, 1000000000000000000, 1.0, 1e3]"));
	JsonRef r = d.root();
	CHECK(r.at(0).asInteger(n));
	CHECK(n == 0);
	CHECK(r.at(1).asInteger(n));
	CHECK(n == -7);
	CHECK(r.at(2).asInteger(n));
	CHECK(n == 999999999999999999LL);
	CHECK_FALSE(r.at(3).asInteger(n));   // 19 digits are not accepted
	CHECK_FALSE(r.at(4).asInteger(n));
	CHECK_FALSE(r.at(5).asInteger(n));
}

TEST_CASE("JsonReader: invalid documents")
{
	const char *bad[] = {
		"", " ", "{", "[1,]", "[1 2]", "{\"a\" 1}", "{\"a\":1,}", "{a:1}", "'x'", "01", "1.", ".5",
		"-", "1e", "+1", "tru", "nul", "[true false]", "\"abc", "\"a\nb\"", "\"\\x\"", "\"\\u12\"",
		"\"\\ud800\"", "\"\\udc00\"", "\"\\ud800\\u0041\"", "{\"a\":1,\"a\":2}", "1 2", "[] x",
		"\"\xc3\"", "\"\xc0\xaf\"", "\"\xed\xa0\x80\"", "\"\xf5\x80\x80\x80\"", "NaN", "Infinity"
	};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
		JsonDocument d;
		INFO(bad[i]);
		CHECK_FALSE(d.parse(bad[i]));
		CHECK_FALSE(d.root().exists());
		CHECK_FALSE(d.error().empty());
	}
}

TEST_CASE("JsonReader: limits")
{
	JsonReaderLimits lim;
	lim.maxDepth = 3;
	JsonDocument d;
	CHECK(d.parse("[[[1]]]", lim));
	CHECK_FALSE(d.parse("[[[[1]]]]", lim));
	CHECK(d.error().find("nesting") != std::string::npos);
	lim = JsonReaderLimits();
	lim.maxBytes = 10;
	CHECK_FALSE(d.parse("[1,2,3,4,5,6]", lim));
	lim = JsonReaderLimits();
	lim.maxNodes = 3;
	CHECK(d.parse("[1,2]", lim));
	CHECK_FALSE(d.parse("[1,2,3]", lim));
	// a failed parse leaves no root behind
	CHECK(d.parse("1"));
	CHECK_FALSE(d.parse("[1"));
	CHECK_FALSE(d.root().exists());
}
