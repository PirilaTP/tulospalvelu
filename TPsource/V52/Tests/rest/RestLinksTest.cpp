// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// Background links (V-KLP-4): the list of the program's "Tietoa" button.

#include "doctest.h"
#include "RestLinks.h"

#include <string>

using namespace rest;

TEST_CASE("Background links: key of the Tietoa button (V-KLP-4)")
{
	CHECK(backgroundKey(1234, 0, "FIN") == "00001234");
	CHECK(backgroundKey(1234, 500, "FIN") == "00001234");     // the national id first
	CHECK(backgroundKey(0, 500, "fin") == "FIN00000500");
	CHECK(backgroundKey(0, 500, "") == "00000500");
	CHECK(backgroundKey(0, 0, "FIN").empty());
}

TEST_CASE("Background links: the list file (V-KLP-4)")
{
	BackgroundLinks l;
	l.parse("\xEF\xBB\xBF"
		"tiedosto https://example.org/people\r\n"
		"1234 https://example.org/a\r\n"
		"00001234 https://example.org/duplicate\r\n"   // the first one is used, as in the program
		"fin00000500;  https://example.org/b  \r\n"   // compared as written, in upper case
		"77\t#x77\r\n"
		"88 C:\\kuvat\\88.html\r\n"
		"99 file:///C:/x.html\r\n"
		"x\r\n"                                         // too short: ignored
		"5 \r\n");
	CHECK(l.size() == 5);
	CHECK(l.find(1234, 0, "FIN") == "https://example.org/a");
	CHECK(l.find(0, 500, "FIN") == "https://example.org/b");
	CHECK(l.find(77, 0, "") == "https://example.org/people#x77");   // base + #link
	CHECK(l.find(88, 0, "").empty());                    // a file on the timing computer
	CHECK(l.find(99, 0, "").empty());
	CHECK(l.find(5, 0, "").empty());
	CHECK(l.find(0, 0, "FIN").empty());

	// Windows-1252 text is read as Latin-1; the links stay as they are.
	BackgroundLinks w;
	w.parse("12 http://example.org/\xE4\n");
	CHECK(w.find(12, 0, "") == "http://example.org/\xC3\xA4");

	// A '#' link without a base gives nothing; parse replaces the content.
	BackgroundLinks n;
	n.parse("12 #x\n13 https://e.org/13\n");
	CHECK(n.find(12, 0, "").empty());
	CHECK(n.find(13, 0, "") == "https://e.org/13");
	n.parse("");
	CHECK(n.size() == 0);
	CHECK(n.find(13, 0, "").empty());
}
