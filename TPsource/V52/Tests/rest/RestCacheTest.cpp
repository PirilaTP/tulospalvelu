// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestCache.h.

// Response cache V-VM-7..V-VM-9.

#include "doctest.h"
#include "RestCache.h"

using namespace rest;

static ParamList params(const char *a, const char *av, const char *b = 0, const char *bv = 0)
{
	ParamList p;
	if (a)
		p.push_back(std::make_pair(std::string(a), std::string(av)));
	if (b)
		p.push_back(std::make_pair(std::string(b), std::string(bv)));
	return p;
}

TEST_CASE("cacheKey sorts parameters and adds the role") {
	std::string k1 = cacheKey("/api/v1/classes/H21/standings", params("splits", "all", "point", "finish"),
		ParamList(), "commentator");
	std::string k2 = cacheKey("/api/v1/classes/H21/standings", params("point", "finish", "splits", "all"),
		ParamList(), "commentator");
	CHECK(k1 == k2);
	CHECK(k1 == "%2Fapi%2Fv1%2Fclasses%2FH21%2Fstandings?point=finish&splits=all#commentator");
	CHECK(k1 != cacheKey("/api/v1/classes/H21/standings", params("point", "finish", "splits", "all"),
		ParamList(), "public"));
}

TEST_CASE("cacheKey fills defaults: explicit default equals absent") {
	ParamList defaults = params("point", "finish", "split_mode", "cumulative");
	std::string absent = cacheKey("/s", ParamList(), defaults, "public");
	std::string explicitDefault = cacheKey("/s", params("point", "finish"), defaults, "public");
	std::string other = cacheKey("/s", params("point", "101"), defaults, "public");
	CHECK(absent == explicitDefault);
	CHECK(absent == "%2Fs?point=finish&split_mode=cumulative#public");
	CHECK(other == "%2Fs?point=101&split_mode=cumulative#public");
}

TEST_CASE("cacheKey encodes separators so keys cannot collide") {
	std::string one = cacheKey("/s", params("a", "1&b=2"), ParamList(), "r");
	std::string two = cacheKey("/s", params("a", "1", "b", "2"), ParamList(), "r");
	CHECK(one != two);
	std::string roleTrick = cacheKey("/s", params("a", "1#x"), ParamList(), "r");
	CHECK(roleTrick != cacheKey("/s", params("a", "1"), ParamList(), "x#r"));
	// UTF-8 class name
	CHECK(cacheKey("/classes/\xC3\x84", ParamList(), ParamList(), "") == "%2Fclasses%2F%C3%84#");
}

TEST_CASE("cacheKey keeps repeated names, sorted by value") {
	ParamList p = params("classes", "M21", "classes", "H21");
	CHECK(cacheKey("/s", p, ParamList(), "r") == "%2Fs?classes=H21&classes=M21#r");
}

TEST_CASE("makeEtag") {
	std::string e = makeEtag(12, "key", -1);
	CHECK(e.size() == 2 + 3 + 1 + 16);
	CHECK(e.compare(0, 5, "\"v12-") == 0);
	CHECK(e[e.size() - 1] == '"');
	CHECK(makeEtag(12, "key", -1) == e);
	CHECK(makeEtag(13, "key", -1) != e);
	CHECK(makeEtag(12, "key2", -1) != e);
	std::string s = makeEtag(12, "key", 1767225600);
	CHECK(s == e.substr(0, e.size() - 1) + "-1767225600\"");
	CHECK(makeEtag(0, "", 0).compare(0, 4, "\"v0-") == 0);
	CHECK(makeEtag(9000000000LL, "k", -1).compare(0, 13, "\"v9000000000-") == 0);
}

TEST_CASE("etagMatches") {
	const std::string tag = "\"v3-0123456789abcdef\"";
	CHECK(etagMatches(tag, tag));
	CHECK(etagMatches("W/" + tag, tag));
	CHECK(etagMatches("\"x\", " + tag, tag));
	CHECK(etagMatches("\"x\",W/" + tag + " ,\"y\"", tag));
	CHECK(etagMatches("*", tag));
	CHECK(etagMatches(tag, "W/" + tag));
	CHECK_FALSE(etagMatches("", tag));
	CHECK_FALSE(etagMatches("\"v3-0123456789abcdee\"", tag));
	CHECK_FALSE(etagMatches(" , ", tag));
	CHECK_FALSE(etagMatches("v3-0123456789abcdef", tag));
}

static CachedResponse resp(const std::string &body, long long version = 1)
{
	CachedResponse r;
	r.body = body;
	r.etag = makeEtag(version, body, -1);
	r.version = version;
	return r;
}

TEST_CASE("get and put, hits and misses") {
	ResponseCache c(1024 * 1024);
	CachedResponse out;
	CHECK_FALSE(c.get("a", out));
	c.put("a", resp("{\"x\":1}", 7));
	REQUIRE(c.get("a", out));
	CHECK(out.body == "{\"x\":1}");
	CHECK(out.version == 7);
	CacheStats s = c.stats();
	CHECK(s.hits == 1);
	CHECK(s.misses == 1);
	CHECK(s.stores == 1);
	CHECK(s.entries == 1);
	CHECK(s.bytes == ResponseCache::entrySize("a", resp("{\"x\":1}", 7)));
}

TEST_CASE("put replaces an entry and keeps the byte count right") {
	ResponseCache c(1024 * 1024);
	c.put("a", resp(std::string(100, 'x')));
	c.put("a", resp(std::string(10, 'y'), 2));
	CacheStats s = c.stats();
	CHECK(s.entries == 1);
	CHECK(s.bytes == ResponseCache::entrySize("a", resp(std::string(10, 'y'), 2)));
	CachedResponse out;
	REQUIRE(c.get("a", out));
	CHECK(out.body == std::string(10, 'y'));
}

TEST_CASE("least recently used is evicted first") {
	CachedResponse r = resp(std::string(500, 'x'));
	size_t one = ResponseCache::entrySize("a", r);
	ResponseCache c(2 * one + one / 2);   // room for two
	c.put("a", r);
	c.put("b", r);
	CachedResponse out;
	REQUIRE(c.get("a", out));             // a is now the most recent
	c.put("c", r);                        // evicts b
	CHECK(c.get("a", out));
	CHECK_FALSE(c.get("b", out));
	CHECK(c.get("c", out));
	CacheStats s = c.stats();
	CHECK(s.evictions == 1);
	CHECK(s.entries == 2);
	CHECK(s.bytes <= c.maxBytes());
}

TEST_CASE("an entry larger than the limit is not stored") {
	ResponseCache c(1000);
	c.put("small", resp("x"));
	c.put("big", resp(std::string(2000, 'x')));
	CachedResponse out;
	CHECK_FALSE(c.get("big", out));
	CHECK(c.get("small", out));
	CHECK(c.stats().rejected == 1);
}

TEST_CASE("setMaxBytes evicts and clear empties") {
	CachedResponse r = resp(std::string(200, 'x'));
	size_t one = ResponseCache::entrySize("k1", r);
	ResponseCache c(10 * one);
	c.put("k1", r);
	c.put("k2", r);
	c.put("k3", r);
	c.setMaxBytes(one);
	CacheStats s = c.stats();
	CHECK(s.entries == 1);
	CHECK(s.evictions == 2);
	CachedResponse out;
	CHECK(c.get("k3", out));
	c.clear();
	s = c.stats();
	CHECK(s.entries == 0);
	CHECK(s.bytes == 0);
	CHECK(s.hits == 1);   // statistics are kept
}
