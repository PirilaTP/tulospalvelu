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

// REST API: SHA-1, SHA-256, Base64 and helpers (requirement V-YHT-2).
// SHA-1 is only used for the WebSocket handshake (RFC 6455), SHA-256 for
// API key hashes (V-AUT-1). Pure unit: no globals, no windows.h, no VCL,
// C++03. Tested in Tests/rest/RestHashTest.cpp.

#ifndef RESTHASH_DEFINED
#define RESTHASH_DEFINED

#include <string>

namespace rest {

// Raw 20-byte SHA-1 digest of data.
std::string sha1(const std::string &data);

// Raw 32-byte SHA-256 digest of data.
std::string sha256(const std::string &data);

// Lower-case hexadecimal form of raw bytes.
std::string toHex(const std::string &raw);

// Standard Base64 (RFC 4648 section 4) with padding.
std::string base64Encode(const std::string &raw);

// Decodes standard Base64. Returns false on an invalid character or
// length; out is then unspecified.
bool base64Decode(const std::string &text, std::string &out);

// Sec-WebSocket-Accept value for a Sec-WebSocket-Key (RFC 6455 4.2.2).
std::string websocketAccept(const std::string &key);

// Compares two strings in time that depends only on their lengths, so a
// key comparison does not reveal how many leading bytes matched.
bool constantTimeEquals(const std::string &a, const std::string &b);

} // namespace rest

#endif
