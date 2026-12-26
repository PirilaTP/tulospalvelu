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

// Unit tests of tputilv2/oem2ansi.cpp: single-byte ANSI to wide conversion.

#include <locale.h>
#include <string.h>
#include <wchar.h>
#include <tputil.h>
#include "doctest.h"

TEST_CASE("ansitowchar keeps converting after a byte it cannot convert")
{
	// The Linux build runs in a UTF-8 locale, where a lone byte 0x80-0xFF is
	// an incomplete sequence. It used to leave mbtowc's state pending, after
	// which even '+' came back as '?': a text field then took its terminator
	// keys (+, Esc, Return) as text. On Windows the code page converts it.
	char saved[64] = "";
	const char *current = setlocale(LC_CTYPE, NULL);
	if (current)
		strncpy(saved, current, sizeof(saved) - 1);
	bool utf8 = setlocale(LC_CTYPE, "C.UTF-8") != NULL || setlocale(LC_CTYPE, ".UTF8") != NULL;
	ansitowchar((char) 0xE4);
	CHECK(ansitowchar('+') == L'+');
	CHECK(ansitowchar('\x1b') == L'\x1b');
	if (utf8) {
		wchar_t w[8];
		char term[] = "+\x12\xCC\r";
		oemtowcs(w, term, 4, 0);
		CHECK(w[0] == L'+');
		CHECK(w[1] == L'\x12');
		CHECK(w[3] == L'\r');
	}
	setlocale(LC_CTYPE, saved);
}
