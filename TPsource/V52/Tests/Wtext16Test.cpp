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

// Unit tests of include/wtext16.h: wide text in KILP.DAT and in workstation
// messages is UTF-16LE, 2 bytes a character, whatever the size of wchar_t.

#include <string.h>
#include <wchar.h>
#include <wtext16.h>
#include "doctest.h"

TEST_CASE("wtext_pack writes UTF-16LE and wtext_unpack reads it back")
{
	const wchar_t name[] = L"Äijälä";	// Äijälä
	char buf[16];
	memset(buf, 0x55, sizeof(buf));
	wtext_pack(buf, name, 7);
	const unsigned char want[14] = { 0xC4, 0, 'i', 0, 'j', 0, 0xE4, 0, 'l', 0, 0xE4, 0, 0, 0 };
	CHECK(memcmp(buf, want, sizeof(want)) == 0);
	CHECK((unsigned char) buf[14] == 0x55);	// nothing written past 2*count bytes

	wchar_t back[7];
	wtext_unpack(back, buf, 7);
	CHECK(wcscmp(back, name) == 0);
}

TEST_CASE("message fields: 2 bytes a character, wcsncpy semantics")
{
	CHECK(sizeof(wchar16) == 2);

	wchar16 field[6];
	memset(field, 0x55, sizeof(field));
	w16ncpy(field, L"ÅS", 6);	// ÅS, then zero padding as wcsncpy
	const unsigned char want[12] = { 0xC5, 0, 'S', 0, 0, 0, 0, 0, 0, 0, 0, 0 };
	CHECK(memcmp(field, want, sizeof(want)) == 0);

	wchar16 exact[3];
	w16memcpy(exact, L"FIN", 3);	// wmemcpy: no terminator
	const unsigned char want3[6] = { 'F', 0, 'I', 0, 'N', 0 };
	CHECK(memcmp(exact, want3, sizeof(want3)) == 0);

	wchar_t back[6];
	w16towcs(back, field, 6);
	CHECK(wcscmp(back, L"ÅS") == 0);
	CHECK(back[5] == 0);
}
