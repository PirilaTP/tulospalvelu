// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestJson.h.

// The wchar_t cases work with both a 16-bit (MSVC, bcc32) and a 32-bit
// (g++) wchar_t (V-TST-5).

#include "doctest.h"
#include "RestJson.h"

using namespace rest;

TEST_CASE("utf8 from wide: ASCII, Latin-1 and BMP") {
	CHECK(utf8FromWide(L"abc") == "abc");
	CHECK(utf8FromWide(L"\x00e4\x00f6\x00c5") == "\xc3\xa4\xc3\xb6\xc3\x85");  // a-umlaut o-umlaut A-ring
	CHECK(utf8FromWide(L"\x20ac") == "\xe2\x82\xac");  // euro sign
	CHECK(utf8FromWide((const wchar_t *)0) == "");
}

TEST_CASE("utf8 from wide: supplementary plane in either wchar_t size") {
	// U+1F3C3 (runner) as UTF-16 surrogates; a 32-bit wchar_t holds the
	// same pair as two code units and must combine them too.
	wchar_t pair[] = { (wchar_t)0xD83C, (wchar_t)0xDFC3, 0 };
	CHECK(utf8FromWide(pair) == "\xf0\x9f\x8f\x83");
	if (sizeof(wchar_t) == 4) {
		wchar_t direct[] = { (wchar_t)0x1F3C3, 0 };
		CHECK(utf8FromWide(direct) == "\xf0\x9f\x8f\x83");
	}
}

TEST_CASE("utf8 from wide: unpaired surrogates become U+FFFD") {
	wchar_t lone[] = { (wchar_t)0xD800, (wchar_t)'x', 0 };
	CHECK(utf8FromWide(lone) == "\xef\xbf\xbdx");
	wchar_t low[] = { (wchar_t)0xDC00, 0 };
	CHECK(utf8FromWide(low) == "\xef\xbf\xbd");
	std::wstring ws(lone, 2);  // explicit length: glibc wcslen assumes 32-bit wchar_t
	CHECK(utf8FromWide(ws) == "\xef\xbf\xbdx");
}

TEST_CASE("utf8 from cp1252 does not depend on char signedness") {
	CHECK(utf8FromCp1252("M\xe4kinen") == "M\xc3\xa4kinen");
	CHECK(utf8FromCp1252("\x80") == "\xe2\x82\xac");        // euro
	CHECK(utf8FromCp1252("\x8a\x9a") == "\xc5\xa0\xc5\xa1");  // S-caron s-caron
	CHECK(utf8FromCp1252("\x81") == "\xef\xbf\xbd");         // undefined
	CHECK(utf8FromCp1252(std::string("\xff", 1)) == "\xc3\xbf");
}

TEST_CASE("utf8 validation") {
	CHECK(isValidUtf8("abc \xc3\xa4"));
	CHECK_FALSE(isValidUtf8("\xc3"));          // truncated
	CHECK_FALSE(isValidUtf8("\xc0\xaf"));      // overlong '/'
	CHECK_FALSE(isValidUtf8("\xed\xa0\x80"));  // surrogate
	CHECK_FALSE(isValidUtf8("\xff"));
}

TEST_CASE("json string escaping") {
	std::string s;
	appendJsonString(s, "a\"b\\c\n\t\x01</script>");
	CHECK(s == "\"a\\\"b\\\\c\\n\\t\\u0001<\\/script>\"");
	s.clear();
	appendJsonString(s, "\xc3\xa4\xff");
	CHECK(s == "\"\xc3\xa4\xef\xbf\xbd\"");
}

TEST_CASE("json writer builds nested documents with commas") {
	JsonWriter w;
	w.beginObject()
		.field("name", "H21")
		.field("count", 3)
		.field("ok", true)
		.fieldNull("missing")
		.key("list").beginArray().value(1).value(-2).value((long long)-9223372036854775807LL - 1).endArray()
		.key("obj").beginObject().endObject()
		.endObject();
	CHECK(w.ok());
	CHECK(w.str() == "{\"name\":\"H21\",\"count\":3,\"ok\":true,\"missing\":null,"
		"\"list\":[1,-2,-9223372036854775808],\"obj\":{}}");
}

TEST_CASE("json writer converts application strings") {
	JsonWriter w;
	w.beginArray().valueWide(L"\x00e4").valueCp1252("\xe4").valueWide(0).endArray();
	CHECK(w.ok());
	CHECK(w.str() == "[\"\xc3\xa4\",\"\xc3\xa4\",null]");
}

TEST_CASE("json writer detects misuse") {
	JsonWriter a;
	a.beginObject().value(1).endObject();  // value without key
	CHECK_FALSE(a.ok());
	JsonWriter b;
	b.beginObject().key("x");               // unbalanced
	CHECK_FALSE(b.ok());
	JsonWriter c;
	c.beginArray().endObject();
	CHECK_FALSE(c.ok());
	JsonWriter d;
	d.value(1).value(2);                    // two roots
	CHECK_FALSE(d.ok());
	JsonWriter e;
	e.beginObject().key("a").key("b");
	CHECK_FALSE(e.ok());
}

TEST_CASE("wideFromUtf8: back from UTF-8")
{
	std::wstring w = wideFromUtf8("OK \xC3\x84\xC3\xA4ni \xE2\x82\xAC");
	REQUIRE(w.size() == 9);
	CHECK(w[3] == (wchar_t)0xC4);
	CHECK(w[8] == (wchar_t)0x20AC);
	CHECK(w[0] == L'O');   // element checks only: -fshort-wchar breaks the library's wstring
	std::wstring e = wideFromUtf8("\xF0\x9F\x98\x80");
	CHECK((sizeof(wchar_t) == 2 ? (e[0] == (wchar_t)0xD83D && e[1] == (wchar_t)0xDE00) : e[0] == (wchar_t)0x1F600));
	CHECK(e.size() == (sizeof(wchar_t) == 2 ? 2u : 1u));
	CHECK(wideFromUtf8("a\xFF").size() == 2);
	CHECK(wideFromUtf8("a\xFF")[1] == (wchar_t)0xFFFD);
	CHECK(wideFromUtf8("").empty());
}
