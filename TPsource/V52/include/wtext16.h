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


// A character of wide text in workstation messages: 2 bytes, UTF-16LE, as Windows
// sends it.  On Windows it is wchar_t and these helpers are the functions the code
// used before, so the messages stay byte for byte what they were; where wchar_t is
// 4 bytes they convert.
#if WCHAR_MAX > 0xFFFF
typedef unsigned short wchar16;

// wcsncpy into a message field.
inline wchar16 *w16ncpy(wchar16 *dst, const wchar_t *src, int n)
{
	int i = 0;
	for (; i < n && src[i]; i++)
		dst[i] = (wchar16) ((unsigned int) src[i] > 0xFFFF ? 0xFFFD : src[i]);
	for (; i < n; i++)
		dst[i] = 0;
	return(dst);
}

// wmemcpy into a message field.
inline wchar16 *w16memcpy(wchar16 *dst, const wchar_t *src, int n)
{
	for (int i = 0; i < n; i++)
		dst[i] = (wchar16) ((unsigned int) src[i] > 0xFFFF ? 0xFFFD : src[i]);
	return(dst);
}

// wcsncpy out of a message field.
inline wchar_t *w16towcs(wchar_t *dst, const wchar16 *src, int n)
{
	int i = 0;
	for (; i < n && src[i]; i++)
		dst[i] = (wchar_t) src[i];
	for (; i < n; i++)
		dst[i] = 0;
	return(dst);
}
#else
typedef wchar_t wchar16;
#define w16ncpy wcsncpy
#define w16memcpy wmemcpy
#define w16towcs wcsncpy
#endif

#endif
