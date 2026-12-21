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

// Wide text in files (KILP.DAT) is UTF-16LE, 2 bytes a character as Windows'
// wchar_t.  On Linux and macOS wchar_t is 4 bytes, so the copy converts; on Windows
// these are a memcpy.

#ifndef WTEXT16_DEFINED
#define WTEXT16_DEFINED

#include <string.h>
#include <wchar.h>

// Writes count characters of src to dst as UTF-16LE (2*count bytes).
inline void wtext_pack(char *dst, const wchar_t *src, int count)
{
#if WCHAR_MAX > 0xFFFF
	for (int i = 0; i < count; i++) {
		unsigned int c = (unsigned int) src[i];
		if (c > 0xFFFF)
			c = 0xFFFD;		// the format holds the BMP only
		dst[2*i] = (char) (c & 0xFF);
		dst[2*i+1] = (char) (c >> 8);
		}
#else
	memcpy(dst, src, 2*count);
#endif
}

// Reads count UTF-16LE characters of src into dst.
inline void wtext_unpack(wchar_t *dst, const char *src, int count)
{
#if WCHAR_MAX > 0xFFFF
	for (int i = 0; i < count; i++)
		dst[i] = (wchar_t) ((unsigned char) src[2*i] | ((unsigned char) src[2*i+1] << 8));
#else
	memcpy(dst, src, 2*count);
#endif
}

#endif
