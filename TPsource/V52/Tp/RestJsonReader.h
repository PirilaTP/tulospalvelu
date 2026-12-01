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

// REST API: small general JSON reader (V-ARK-4) for WebSocket
// subscription messages (V-WS-3) and, in phase 5, the entry endpoints.
// RFC 8259 with limits: the whole text must be one value, strings must be
// valid UTF-8 and escapes are decoded to UTF-8 (a lone surrogate is an
// error), duplicate keys in an object are an error, nesting is limited.
// Numbers are kept as text and as a double; asInteger() accepts only an
// integer that fits in long long.
//
// The document stores its nodes in one vector (no recursive containers,
// C++03); JsonRef is a small handle into it and is valid as long as the
// document is not parsed again or destroyed. Pure unit, C++03. Tested in
// Tests/rest/RestJsonReaderTest.cpp.

#ifndef RESTJSONREADER_DEFINED
#define RESTJSONREADER_DEFINED

#include <stddef.h>
#include <string>
#include <vector>

namespace rest {

// Fixed layout for all structures here: tputil.h sets 1-byte packing for
// bcc32 in the adapters that include this header (V-ARK-9).
#pragma pack(push, 8)

enum JsonType {
	JSON_NULL = 0,
	JSON_BOOL,
	JSON_NUMBER,
	JSON_STRING,
	JSON_ARRAY,
	JSON_OBJECT
};

struct JsonReaderLimits {
	size_t maxBytes;    // whole text
	int maxDepth;       // nested arrays and objects
	size_t maxNodes;    // values in the document
	JsonReaderLimits() : maxBytes(65536), maxDepth(16), maxNodes(4096) {}
};

class JsonDocument;

// Handle of one value. A default or missing value is JSON_NULL with
// exists() false, so look-ups can be chained without checks.
class JsonRef {
public:
	JsonRef() : doc_(0), idx_(-1) {}
	bool exists() const { return idx_ >= 0; }
	JsonType type() const;
	bool isNull() const { return type() == JSON_NULL; }
	bool isBool() const { return type() == JSON_BOOL; }
	bool isNumber() const { return type() == JSON_NUMBER; }
	bool isString() const { return type() == JSON_STRING; }
	bool isArray() const { return type() == JSON_ARRAY; }
	bool isObject() const { return type() == JSON_OBJECT; }

	bool asBool() const;                 // false unless JSON_BOOL true
	const std::string &asString() const; // UTF-8; empty unless JSON_STRING
	double asNumber() const;             // 0 unless JSON_NUMBER
	// True and the value if this is a number written as an integer
	// (no fraction or exponent) that fits in long long.
	bool asInteger(long long &out) const;

	// Arrays and objects: number of elements or members.
	size_t size() const;
	// Array element or object member value by position; missing if out of range.
	JsonRef at(size_t i) const;
	// Object member key by position; empty if not an object.
	const std::string &keyAt(size_t i) const;
	// Object member by key; missing if absent or not an object.
	JsonRef member(const char *key) const;

private:
	friend class JsonDocument;
	JsonRef(const JsonDocument *d, int i) : doc_(d), idx_(i) {}
	const JsonDocument *doc_;
	int idx_;
};

class JsonDocument {
public:
	JsonDocument();
	// Parses text; on failure returns false, root() is missing and error()
	// says what and at which byte offset.
	bool parse(const std::string &text, const JsonReaderLimits &limits = JsonReaderLimits());
	JsonRef root() const;
	const std::string &error() const { return error_; }

private:
	friend class JsonRef;
	struct Node {
		int type;
		int firstChild;     // -1 = none
		int nextSibling;    // -1 = none
		int count;          // children
		double number;
		std::string text;   // string value or the number as written
		std::string key;    // member key when the parent is an object
	};
	// Parser state, used only during parse().
	int parseValue(int depth);
	bool parseString(std::string &out);
	bool parseNumber(Node &n);
	bool parseLiteral(const char *word);
	void space();
	bool fail(const char *what);
	int add(int type);

	std::vector<Node> nodes_;
	std::string error_;
	bool ok_;
	const std::string *src_;
	size_t pos_;
	JsonReaderLimits lim_;
};

#pragma pack(pop)

} // namespace rest

#endif
