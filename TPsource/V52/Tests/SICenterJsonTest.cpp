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

// Unit tests for parsing the SportIdent Center REST API's /punches
// response (Tp/SICenterJson.cpp) and for the control-code->piste lookup.

#include <string.h>
#include <stdio.h>
#include <wchar.h>
#include <tptype.h>
#include <TpDef.h>
#include "SICenterJson.h"
#include "doctest.h"

TEST_CASE("parseSIPunches: empty array returns 0")
{
	SIPunchTp out[10];
	CHECK(parseSIPunches("[]", out, 10) == 0);
}

TEST_CASE("parseSIPunches: one punch, all fields parsed correctly")
{
	SIPunchTp out[10];
	const char *json =
		"[{\"id\":123,\"card\":\"1009090\",\"time\":1684987808000,"
		"\"code\":31,\"type\":\"Control\",\"modem\":\"9000041\","
		"\"receptionTimeUtc\":1684987809000}]";

	REQUIRE(parseSIPunches(json, out, 10) == 1);
	CHECK(out[0].id == 123);
	CHECK(!strcmp(out[0].card, "1009090"));
	CHECK(out[0].time == 1684987808000LL);
	CHECK(out[0].code == 31);
	CHECK(!strcmp(out[0].type, "Control"));
	CHECK(!strcmp(out[0].modem, "9000041"));
	CHECK(out[0].receptionTimeUtc == 1684987809000LL);
}

TEST_CASE("parseSIPunches: multiple punches are parsed in order")
{
	SIPunchTp out[10];
	const char *json =
		"[{\"id\":1,\"card\":\"100\",\"time\":1,\"code\":31,\"type\":\"Start\","
		"\"modem\":\"9000041\",\"receptionTimeUtc\":1},"
		"{\"id\":2,\"card\":\"100\",\"time\":2,\"code\":0,\"type\":\"Finish\","
		"\"modem\":\"9000041\",\"receptionTimeUtc\":2}]";

	REQUIRE(parseSIPunches(json, out, 10) == 2);
	CHECK(out[0].id == 1);
	CHECK(!strcmp(out[0].type, "Start"));
	CHECK(out[1].id == 2);
	CHECK(!strcmp(out[1].type, "Finish"));
}

TEST_CASE("parseSIPunches: key order does not affect the result")
{
	SIPunchTp out[10];
	// same fields as above but in a different order
	const char *json =
		"[{\"type\":\"Control\",\"code\":31,\"id\":123,"
		"\"receptionTimeUtc\":1684987809000,\"card\":\"1009090\","
		"\"time\":1684987808000,\"modem\":\"9000041\"}]";

	REQUIRE(parseSIPunches(json, out, 10) == 1);
	CHECK(out[0].id == 123);
	CHECK(!strcmp(out[0].card, "1009090"));
	CHECK(out[0].code == 31);
}

TEST_CASE("parseSIPunches: unknown keys are ignored")
{
	SIPunchTp out[10];
	const char *json =
		"[{\"id\":1,\"card\":\"100\",\"time\":1,\"code\":0,\"type\":\"Unknown\","
		"\"modem\":\"9000041\",\"receptionTimeUtc\":1,"
		"\"someNewField\":\"jotain\",\"anotherNumber\":42}]";

	REQUIRE(parseSIPunches(json, out, 10) == 1);
	CHECK(out[0].id == 1);
	CHECK(!strcmp(out[0].type, "Unknown"));
}

TEST_CASE("parseSIPunches: a bare numeric card (not a quoted string) is accepted")
{
	SIPunchTp out[10];
	const char *json =
		"[{\"id\":5581592,\"card\":8647177,\"time\":1717300000000,"
		"\"code\":31,\"type\":\"Control\",\"modem\":\"9000041\","
		"\"receptionTimeUtc\":1717300001000}]";

	REQUIRE(parseSIPunches(json, out, 10) == 1);
	CHECK(!strcmp(out[0].card, "8647177"));
}

TEST_CASE("parseSIPunches: an unexpected float or nested value in an unknown field doesn't break parsing")
{
	SIPunchTp out[10];
	const char *json =
		"[{\"id\":1,\"card\":\"100\",\"time\":1,\"code\":31,\"type\":\"Control\","
		"\"modem\":\"9000041\",\"receptionTimeUtc\":1,"
		"\"signalQuality\":97.5,\"verified\":true,"
		"\"reader\":{\"serial\":9000041,\"tags\":[1,2,3]}}]";

	REQUIRE(parseSIPunches(json, out, 10) == 1);
	CHECK(out[0].id == 1);
	CHECK(!strcmp(out[0].card, "100"));
}

TEST_CASE("parseSIPunches: whitespace and newlines in various places don't matter")
{
	SIPunchTp out[10];
	const char *json =
		"[\n  {\n    \"id\" : 1 ,\n    \"card\":\"100\",\n"
		"    \"time\":1,\"code\":31,\"type\":\"Control\",\n"
		"    \"modem\":\"9000041\",\"receptionTimeUtc\":1\n  }\n]";

	REQUIRE(parseSIPunches(json, out, 10) == 1);
	CHECK(out[0].id == 1);
	CHECK(out[0].code == 31);
}

TEST_CASE("parseSIPunches: a leading UTF-8 BOM is skipped")
{
	SIPunchTp out[10];
	const char *json =
		"\xEF\xBB\xBF[{\"id\":1,\"card\":\"100\",\"time\":1,\"code\":31,\"type\":\"Control\","
		"\"modem\":\"9000041\",\"receptionTimeUtc\":1}]";

	REQUIRE(parseSIPunches(json, out, 10) == 1);
	CHECK(out[0].id == 1);
	CHECK(!strcmp(out[0].type, "Control"));
}

TEST_CASE("parseSIPunches: maxout caps the returned count, no overflow crash")
{
	SIPunchTp out[2];
	const char *json =
		"[{\"id\":1,\"card\":\"1\",\"time\":1,\"code\":1,\"type\":\"Start\","
		"\"modem\":\"m\",\"receptionTimeUtc\":1},"
		"{\"id\":2,\"card\":\"2\",\"time\":2,\"code\":2,\"type\":\"Control\","
		"\"modem\":\"m\",\"receptionTimeUtc\":2},"
		"{\"id\":3,\"card\":\"3\",\"time\":3,\"code\":3,\"type\":\"Finish\","
		"\"modem\":\"m\",\"receptionTimeUtc\":3}]";

	CHECK(parseSIPunches(json, out, 2) == 2);
	CHECK(out[0].id == 1);
	CHECK(out[1].id == 2);
}

TEST_CASE("parseSIPunches: missing opening '[' returns -1")
{
	SIPunchTp out[10];
	CHECK(parseSIPunches("{\"id\":1}", out, 10) == -1);
	CHECK(parseSIPunches("", out, 10) == -1);
	CHECK(parseSIPunches("not json at all", out, 10) == -1);
}

TEST_CASE("parseSIPunches: unterminated string returns -1")
{
	SIPunchTp out[10];
	CHECK(parseSIPunches("[{\"id\":1,\"card\":\"100]", out, 10) == -1);
}

TEST_CASE("parseSIPunches: missing comma between elements returns -1")
{
	SIPunchTp out[10];
	CHECK(parseSIPunches("[{\"id\":1}{\"id\":2}]", out, 10) == -1);
}

TEST_CASE("parseSIPunches: a null value in a field doesn't crash")
{
	SIPunchTp out[10];
	const char *json =
		"[{\"id\":1,\"card\":\"100\",\"time\":1,\"code\":null,\"type\":\"Unknown\","
		"\"modem\":\"9000041\",\"receptionTimeUtc\":1}]";

	REQUIRE(parseSIPunches(json, out, 10) == 1);
	CHECK(out[0].code == 0);
}

TEST_CASE("koodi2piste: found at the correct index")
{
	int rastikoodi[] = {31, 32, 33, 34};
	CHECK(koodi2piste(rastikoodi, 4, 33) == 2);
	CHECK(koodi2piste(rastikoodi, 4, 31) == 0);
	CHECK(koodi2piste(rastikoodi, 4, 34) == 3);
}

TEST_CASE("koodi2piste: -1 if the code is not found")
{
	int rastikoodi[] = {31, 32, 33};
	CHECK(koodi2piste(rastikoodi, 3, 99) == -1);
}

TEST_CASE("koodi2piste: rastiluku bounds the search beyond the array's actual content")
{
	// the array has room for 5, but only 2 are in use - code 33 must not
	// be found even though it's in the array's 3rd element (stale/garbage data).
	int rastikoodi[] = {31, 32, 33, 34, 35};
	CHECK(koodi2piste(rastikoodi, 2, 33) == -1);
}

// siResolvePunch tests use a course modeled on a real SportIdent Center
// feed observed in this repo's testing (course: Start=code 3, Controls=
// codes 33 and 99, Finish=code 4 - reported by the API as "Unknown" for
// the Start punch and "Control"/"Finish" for the rest, never "Start").

TEST_CASE("siResolvePunch: literal type \"Start\" wins regardless of code")
{
	int rastikoodi[] = {33, 99};
	CHECK(siResolvePunch("Start", 12345, 3, 0, rastikoodi, 2) == SI_PUNCH_START);
}

TEST_CASE("siResolvePunch: literal type \"Finish\" wins regardless of code")
{
	int rastikoodi[] = {33, 99};
	CHECK(siResolvePunch("Finish", 12345, 3, 0, rastikoodi, 2) == SI_PUNCH_FINISH);
}

TEST_CASE("siResolvePunch: \"Unknown\" + code matching SISTARTKOODI resolves to Start")
{
	int rastikoodi[] = {33, 99};
	CHECK(siResolvePunch("Unknown", 3, 3, 0, rastikoodi, 2) == SI_PUNCH_START);
}

TEST_CASE("siResolvePunch: \"Control\" + code matching SISTARTKOODI also resolves to Start")
{
	// defensive: the real API has been observed sending the Start punch as
	// type "Unknown", but nothing guarantees it won't be "Control" either.
	int rastikoodi[] = {33, 99};
	CHECK(siResolvePunch("Control", 3, 3, 0, rastikoodi, 2) == SI_PUNCH_START);
}

TEST_CASE("siResolvePunch: \"Unknown\" + isFinishCode resolves to Finish")
{
	int rastikoodi[] = {33, 99};
	CHECK(siResolvePunch("Unknown", 4, 3, 1, rastikoodi, 2) == SI_PUNCH_FINISH);
}

TEST_CASE("siResolvePunch: \"Unknown\" + a normal control code resolves to piste+1")
{
	int rastikoodi[] = {33, 99};
	CHECK(siResolvePunch("Unknown", 33, 3, 0, rastikoodi, 2) == 1);
	CHECK(siResolvePunch("Control", 99, 3, 0, rastikoodi, 2) == 2);
}

TEST_CASE("siResolvePunch: unresolvable code returns SI_PUNCH_NOTFOUND")
{
	int rastikoodi[] = {33, 99};
	CHECK(siResolvePunch("Unknown", 77, 3, 0, rastikoodi, 2) == SI_PUNCH_NOTFOUND);
	CHECK(siResolvePunch("Control", 77, 3, 0, rastikoodi, 2) == SI_PUNCH_NOTFOUND);
}

TEST_CASE("siResolvePunch: sistartkoodi==0 (not configured) never matches code 0")
{
	int rastikoodi[] = {33, 99};
	CHECK(siResolvePunch("Unknown", 0, 0, 0, rastikoodi, 2) == SI_PUNCH_NOTFOUND);
}

TEST_CASE("siResolvePunch: SISTARTKOODI takes precedence over isFinishCode")
{
	// a misconfiguration where the same code is (wrongly) both the
	// Start code and reported as the finish control - Start must win,
	// since SISTARTKOODI is checked first.
	int rastikoodi[] = {33, 99};
	CHECK(siResolvePunch("Unknown", 3, 3, 1, rastikoodi, 2) == SI_PUNCH_START);
}

TEST_CASE("siResolvePunch: isFinishCode takes precedence over a matching rastikoodi entry")
{
	// code 33 is both a course control and (per the caller's maalirasti()
	// result) the finish control for this competitor - Finish must win.
	int rastikoodi[] = {33, 99};
	CHECK(siResolvePunch("Unknown", 33, 3, 1, rastikoodi, 2) == SI_PUNCH_FINISH);
}

// ---------------------------------------------------------------------------
// siAikaSaaTallentaa - may a Center punch replace a stored finish/split time

TEST_CASE("siAikaSaaTallentaa: an empty slot always accepts the time")
{
	CHECK(siAikaSaaTallentaa(TMAALI0, 10L * TUNTI, 0));
	CHECK(siAikaSaaTallentaa(TMAALI0, 10L * TUNTI, 5 * SEK));
}

TEST_CASE("siAikaSaaTallentaa: an existing time is kept when uusinaika is 0")
{
	CHECK_FALSE(siAikaSaaTallentaa(10L * TUNTI, 10L * TUNTI + 1, 0));
	CHECK_FALSE(siAikaSaaTallentaa(10L * TUNTI, 11L * TUNTI, 0));
}

TEST_CASE("siAikaSaaTallentaa: replaced only within uusinaika of the stored time")
{
	long ed = 10L * TUNTI;
	int raja = 5 * SEK;
	CHECK(siAikaSaaTallentaa(ed, ed + raja - 1, raja));
	CHECK(siAikaSaaTallentaa(ed, ed - raja + 1, raja));      // earlier, too
	CHECK_FALSE(siAikaSaaTallentaa(ed, ed + raja, raja));
	CHECK_FALSE(siAikaSaaTallentaa(ed, ed + TUNTI, raja));   // delayed GPRS punch
}

TEST_CASE("siAikaSaaTallentaa: the uusinaika comparison works across midnight")
{
	int raja = 5 * SEK;
	CHECK(siAikaSaaTallentaa(12L * TUNTI - SEK, -12L * TUNTI + SEK, raja));
	CHECK(siAikaSaaTallentaa(10L * TUNTI, 10L * TUNTI + 24L * TUNTI + SEK, raja));
}

TEST_CASE("parseSIPunches: nesting a few levels deep in an unknown field is skipped")
{
	SIPunchTp out[10];
	const char *json = "[{\"id\":1,\"card\":\"5\",\"x\":[[[[[{\"a\":[1,2]}]]]]],\"code\":31}]";
	CHECK(parseSIPunches(json, out, 10) == 1);
	CHECK(out[0].id == 1);
	CHECK(out[0].code == 31);
}

TEST_CASE("parseSIPunches: extremely deep nesting is rejected instead of overflowing the stack")
{
	static char json[200000];
	int i, n = 0;

	n += sprintf(json + n, "[{\"id\":1,\"x\":");
	for (i = 0; i < 50000; i++)
		json[n++] = '[';
	for (i = 0; i < 50000; i++)
		json[n++] = ']';
	n += sprintf(json + n, "}]");
	SIPunchTp out[10];
	CHECK(parseSIPunches(json, out, 10) == -1);
}

TEST_CASE("parseSIPunches: a number with far too many digits does not overflow")
{
	SIPunchTp out[10];
	const char *json = "[{\"id\":123456789012345678901234567890,\"card\":\"5\",\"code\":7}]";
	CHECK(parseSIPunches(json, out, 10) == 1);
	CHECK(out[0].code == 7);
}

TEST_CASE("siLisaaModeemit: several lines add up and each modem is taken once")
{
	wchar_t l[100] = L"";

	CHECK(siLisaaModeemit(l, 100, L"9000041,9000042", false));
	CHECK(siLisaaModeemit(l, 100, L"9000043,9000041,,900004 comment", false));
	CHECK(wcscmp(l, L"9000041,9000042,9000043,900004") == 0);
}

TEST_CASE("siLisaaModeemit: a modem that does not fit is left out whole and reported")
{
	wchar_t l[16] = L"";

	CHECK(siLisaaModeemit(l, 16, L"9000041,9000042", false));	// 15 characters
	CHECK(wcscmp(l, L"9000041,9000042") == 0);
	CHECK_FALSE(siLisaaModeemit(l, 16, L"9", false));
	CHECK(wcscmp(l, L"9000041,9000042") == 0);
	l[0] = 0;
	CHECK_FALSE(siLisaaModeemit(l, 15, L"9000041,9000042", false));
	CHECK(wcscmp(l, L"9000041") == 0);
}

TEST_CASE("siLisaaModeemit: the last number of a cut line is not used")
{
	wchar_t l[100] = L"";

	CHECK_FALSE(siLisaaModeemit(l, 100, L"9000041,90000", true));
	CHECK(wcscmp(l, L"9000041") == 0);
}

TEST_CASE("siPunchPolku: modem only, time cursor first, id cursor later")
{
	wchar_t p[200];

	CHECK(siPunchPolku(p, 200, L"9000041", L"", 0, 1738364400000LL));
	CHECK(wcscmp(p, L"/api/rest/v1/punches?modem=9000041&after=1738364400000") == 0);
	CHECK(siPunchPolku(p, 200, L"9000041,9000042", NULL, 5985523L, 1738364400000LL));
	CHECK(wcscmp(p, L"/api/rest/v1/punches?modem=9000041,9000042&afterId=5985523") == 0);
}

TEST_CASE("siPunchPolku: user alone and together with modem")
{
	wchar_t p[200];

	CHECK(siPunchPolku(p, 200, L"", L"burkhard", 0, 5));
	CHECK(wcscmp(p, L"/api/rest/v1/punches?user=burkhard&after=5") == 0);
	CHECK(siPunchPolku(p, 200, L"9000041", L"Burkhard", 7, 5));
	CHECK(wcscmp(p, L"/api/rest/v1/punches?modem=9000041&user=Burkhard&afterId=7") == 0);
}

TEST_CASE("siPunchPolku: user is percent-encoded so it cannot add parameters")
{
	wchar_t p[200];
	const wchar_t user[] = { L'a', L'&', L'b', L'=', L' ', 0xE4, 0 };

	CHECK(siPunchPolku(p, 200, L"", user, 0, 1));
	CHECK(wcscmp(p, L"/api/rest/v1/punches?user=a%26b%3D%20%C3%A4&after=1") == 0);
}

TEST_CASE("siPunchPolku: too small buffer is reported, not overrun")
{
	wchar_t p[40];

	CHECK_FALSE(siPunchPolku(p, 40, L"", L"a-very-long-user-name", 0, 1));
	CHECK(wcslen(p) < 40);
}

TEST_CASE("siTila: the cursor is read back for the same day and settings only")
{
	wchar_t r[200];

	CHECK(siTilaMuodosta(r, 200, 20261212L, 6100722L, L"host;9000041;;0"));
	CHECK(siTilaLue(r, 20261212L, L"host;9000041;;0") == 6100722L);
	CHECK(siTilaLue(r, 20261213L, L"host;9000041;;0") == 0);
	CHECK(siTilaLue(r, 20261212L, L"host;9000042;;0") == 0);
	CHECK(siTilaLue(r, 20261212L, L"host;9000041;;") == 0);
	CHECK(siTilaLue(r, 20261212L, L"host;9000041;;01") == 0);
}

TEST_CASE("siTilaLue: a damaged or foreign line gives 0")
{
	CHECK(siTilaLue(L"", 1, L"k") == 0);
	CHECK(siTilaLue(L"SICENTER1;x;5;k", 1, L"k") == 0);
	CHECK(siTilaLue(L"SICENTER1;1;99999999999999999999;k", 1, L"k") == 0);
	CHECK(siTilaLue(L"SICENTER2;1;5;k", 1, L"k") == 0);
	CHECK(siTilaLue(L"SICENTER1;1;5;k\r\n", 1, L"k") == 5);
}

TEST_CASE("siVirheIlmoitus: one message when an outage starts and one when it ends")
{
	bool ilm = false;

	CHECK(siVirheIlmoitus(false, &ilm) == 0);
	CHECK(siVirheIlmoitus(true, &ilm) == 1);
	CHECK(siVirheIlmoitus(true, &ilm) == 0);
	CHECK(siVirheIlmoitus(true, &ilm) == 0);
	CHECK(siVirheIlmoitus(false, &ilm) == 2);
	CHECK(siVirheIlmoitus(false, &ilm) == 0);
}
