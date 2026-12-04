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

// REST API: JSON writer and character conversion (V-ARK-4, V-YHT-1).
// All JSON output is UTF-8. Application strings are wchar_t (UTF-16 under
// Windows compilers, UTF-32 under g++) or cp1252 char; both are converted
// here, independent of the size of wchar_t and the signedness of char
// (V-TST-5). Pure unit, C++03. Tested in Tests/rest/RestJsonTest.cpp.

#ifndef RESTJSON_DEFINED
#define RESTJSON_DEFINED

#include <string>
#include <vector>

namespace rest {

// wchar_t string to UTF-8. With a 16-bit wchar_t, surrogate pairs are
// combined; an unpaired surrogate or a code point above U+10FFFF becomes
// U+FFFD.
std::string utf8FromWide(const wchar_t *s);
std::string utf8FromWide(const std::wstring &s);

// cp1252 (Windows-1252) bytes to UTF-8. The five bytes undefined in
// cp1252 (0x81, 0x8D, 0x8F, 0x90, 0x9D) become U+FFFD.
std::string utf8FromCp1252(const char *s);
std::string utf8FromCp1252(const std::string &s);

// UTF-8 to wchar_t (surrogate pairs with a 16-bit wchar_t); invalid bytes
// become U+FFFD.
std::wstring wideFromUtf8(const std::string &s);

// One Unicode code point to UTF-8.
void appendUtf8(std::string &out, unsigned long cp);

// Returns true if s is well-formed UTF-8 (no overlongs, no surrogates).
bool isValidUtf8(const std::string &s);

// Writes a JSON string literal (with quotes) of UTF-8 text. Control
// characters, quote and backslash are escaped; "</" becomes "<\/" so the
// output can be embedded in HTML. Invalid UTF-8 bytes become U+FFFD.
void appendJsonString(std::string &out, const std::string &utf8);

// Streaming JSON writer. Commas are inserted automatically. Misuse (a
// value without a key inside an object, unbalanced end calls) is a
// programming error: ok() then returns false and the output must not be
// sent.
#pragma pack(push, 8)

class JsonWriter {
public:
	JsonWriter();

	JsonWriter &beginObject();
	JsonWriter &endObject();
	JsonWriter &beginArray();
	JsonWriter &endArray();

	// Key inside an object; must be followed by exactly one value.
	JsonWriter &key(const char *k);

	JsonWriter &value(const std::string &utf8);
	JsonWriter &value(const char *utf8);
	JsonWriter &valueWide(const wchar_t *s);
	JsonWriter &valueCp1252(const char *s);
	JsonWriter &value(int v);
	JsonWriter &value(long v);
	JsonWriter &value(long long v);
	JsonWriter &value(bool v);
	JsonWriter &null();
	// Inserts an already serialised JSON value as is.
	JsonWriter &raw(const std::string &json);

	// Shorthands for key + value.
	JsonWriter &field(const char *k, const std::string &utf8) { return key(k).value(utf8); }
	JsonWriter &field(const char *k, const char *utf8) { return key(k).value(utf8); }
	JsonWriter &field(const char *k, int v) { return key(k).value(v); }
	JsonWriter &field(const char *k, long v) { return key(k).value(v); }
	JsonWriter &field(const char *k, long long v) { return key(k).value(v); }
	JsonWriter &field(const char *k, bool v) { return key(k).value(v); }
	JsonWriter &fieldNull(const char *k) { return key(k).null(); }

	// True when the document is complete and well formed.
	bool ok() const;
	const std::string &str() const { return out_; }

private:
	enum Ctx { CTX_OBJECT, CTX_ARRAY };
	void beforeValue();
	std::string out_;
	std::vector<char> stack_;  // Ctx values
	bool needComma_;
	bool haveKey_;
	bool error_;
	bool rootDone_;
};

#pragma pack(pop)

} // namespace rest

#endif
