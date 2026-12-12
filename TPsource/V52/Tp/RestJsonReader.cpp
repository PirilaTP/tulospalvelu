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

#include "RestJsonReader.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace rest {

namespace {

const std::string EMPTY;

void appendUtf8(std::string &out, unsigned long cp)
{
	if (cp < 0x80) {
		out += (char)cp;
	} else if (cp < 0x800) {
		out += (char)(0xC0 | (cp >> 6));
		out += (char)(0x80 | (cp & 0x3F));
	} else if (cp < 0x10000) {
		out += (char)(0xE0 | (cp >> 12));
		out += (char)(0x80 | ((cp >> 6) & 0x3F));
		out += (char)(0x80 | (cp & 0x3F));
	} else {
		out += (char)(0xF0 | (cp >> 18));
		out += (char)(0x80 | ((cp >> 12) & 0x3F));
		out += (char)(0x80 | ((cp >> 6) & 0x3F));
		out += (char)(0x80 | (cp & 0x3F));
	}
}

int hexValue(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

// Length of a valid UTF-8 sequence starting at s[i] (RFC 3629: no
// overlong forms, no surrogates, at most U+10FFFF); 0 if invalid.
size_t utf8Length(const std::string &s, size_t i)
{
	unsigned char c = (unsigned char)s[i];
	size_t n;
	unsigned long cp;
	if (c < 0x80)
		return 1;
	if (c >= 0xC2 && c <= 0xDF) {
		n = 2;
		cp = c & 0x1F;
	} else if (c >= 0xE0 && c <= 0xEF) {
		n = 3;
		cp = c & 0x0F;
	} else if (c >= 0xF0 && c <= 0xF4) {
		n = 4;
		cp = c & 0x07;
	} else {
		return 0;
	}
	if (i + n > s.size())
		return 0;
	for (size_t k = 1; k < n; k++) {
		unsigned char d = (unsigned char)s[i + k];
		if ((d & 0xC0) != 0x80)
			return 0;
		cp = (cp << 6) | (d & 0x3F);
	}
	if ((n == 3 && cp < 0x800) || (n == 4 && cp < 0x10000) || cp > 0x10FFFF ||
		(cp >= 0xD800 && cp <= 0xDFFF))
		return 0;
	return n;
}

} // namespace

// ------------------------------------------------------------- JsonRef

JsonType JsonRef::type() const
{
	return idx_ < 0 ? JSON_NULL : (JsonType)doc_->nodes_[idx_].type;
}

bool JsonRef::asBool() const
{
	return idx_ >= 0 && doc_->nodes_[idx_].type == JSON_BOOL && doc_->nodes_[idx_].number != 0;
}

const std::string &JsonRef::asString() const
{
	if (idx_ < 0 || doc_->nodes_[idx_].type != JSON_STRING)
		return EMPTY;
	return doc_->nodes_[idx_].text;
}

double JsonRef::asNumber() const
{
	if (idx_ < 0 || doc_->nodes_[idx_].type != JSON_NUMBER)
		return 0;
	return doc_->nodes_[idx_].number;
}

bool JsonRef::asInteger(long long &out) const
{
	if (idx_ < 0 || doc_->nodes_[idx_].type != JSON_NUMBER)
		return false;
	const std::string &t = doc_->nodes_[idx_].text;
	size_t i = 0;
	bool neg = false;
	if (i < t.size() && t[i] == '-') {
		neg = true;
		i++;
	}
	if (i == t.size() || t.size() - i > 18)   // 18 digits always fit
		return false;
	long long v = 0;
	for (; i < t.size(); i++) {
		if (t[i] < '0' || t[i] > '9')
			return false;   // fraction or exponent
		v = v * 10 + (t[i] - '0');
	}
	out = neg ? -v : v;
	return true;
}

size_t JsonRef::size() const
{
	if (idx_ < 0)
		return 0;
	int t = doc_->nodes_[idx_].type;
	return t == JSON_ARRAY || t == JSON_OBJECT ? (size_t)doc_->nodes_[idx_].count : 0;
}

JsonRef JsonRef::at(size_t i) const
{
	if (i >= size())
		return JsonRef();
	int c = doc_->nodes_[idx_].firstChild;
	while (i-- > 0)
		c = doc_->nodes_[c].nextSibling;
	return JsonRef(doc_, c);
}

const std::string &JsonRef::keyAt(size_t i) const
{
	if (type() != JSON_OBJECT || i >= size())
		return EMPTY;
	return doc_->nodes_[at(i).idx_].key;
}

JsonRef JsonRef::member(const char *key) const
{
	if (type() != JSON_OBJECT)
		return JsonRef();
	for (int c = doc_->nodes_[idx_].firstChild; c >= 0; c = doc_->nodes_[c].nextSibling)
		if (doc_->nodes_[c].key == key)
			return JsonRef(doc_, c);
	return JsonRef();
}

// -------------------------------------------------------- JsonDocument

JsonDocument::JsonDocument() : ok_(false), src_(0), pos_(0) {}

JsonRef JsonDocument::root() const
{
	return ok_ && !nodes_.empty() ? JsonRef(this, 0) : JsonRef();
}

bool JsonDocument::parse(const std::string &text, const JsonReaderLimits &limits)
{
	nodes_.clear();
	error_.clear();
	ok_ = false;
	src_ = &text;
	pos_ = 0;
	lim_ = limits;
	if (text.size() > lim_.maxBytes) {
		error_ = "document too large";
		return false;
	}
	space();
	if (parseValue(0) < 0)
		return false;
	space();
	if (pos_ != text.size())
		return fail("text after the value");
	ok_ = true;
	src_ = 0;
	return true;
}

bool JsonDocument::fail(const char *what)
{
	if (error_.empty()) {
		char buf[96];
		sprintf(buf, "%s at byte %lu", what, (unsigned long)pos_);
		error_ = buf;
	}
	nodes_.clear();
	return false;
}

int JsonDocument::add(int type)
{
	if (nodes_.size() >= lim_.maxNodes) {
		fail("too many values");
		return -1;
	}
	Node n;
	n.type = type;
	n.firstChild = -1;
	n.nextSibling = -1;
	n.count = 0;
	n.number = 0;
	nodes_.push_back(n);
	return (int)nodes_.size() - 1;
}

void JsonDocument::space()
{
	const std::string &s = *src_;
	while (pos_ < s.size() && (s[pos_] == ' ' || s[pos_] == '\t' || s[pos_] == '\n' || s[pos_] == '\r'))
		pos_++;
}

bool JsonDocument::parseLiteral(const char *word)
{
	size_t n = strlen(word);
	if (src_->compare(pos_, n, word) != 0)
		return fail("invalid literal");
	pos_ += n;
	return true;
}

// Returns the index of the new node, or -1 after fail().
int JsonDocument::parseValue(int depth)
{
	const std::string &s = *src_;
	if (pos_ >= s.size()) {
		fail("unexpected end");
		return -1;
	}
	char c = s[pos_];
	if (c == '{' || c == '[') {
		if (depth >= lim_.maxDepth) {
			fail("nesting too deep");
			return -1;
		}
		bool object = c == '{';
		int me = add(object ? JSON_OBJECT : JSON_ARRAY);
		if (me < 0)
			return -1;
		pos_++;
		space();
		char close = object ? '}' : ']';
		if (pos_ < s.size() && s[pos_] == close) {
			pos_++;
			return me;
		}
		int last = -1;
		while (true) {
			std::string key;
			if (object) {
				if (pos_ >= s.size() || s[pos_] != '"') {
					fail("expected a key");
					return -1;
				}
				if (!parseString(key))
					return -1;
				for (int k = nodes_[me].firstChild; k >= 0; k = nodes_[k].nextSibling)
					if (nodes_[k].key == key) {
						fail("duplicate key");
						return -1;
					}
				space();
				if (pos_ >= s.size() || s[pos_] != ':') {
					fail("expected ':'");
					return -1;
				}
				pos_++;
				space();
			}
			int child = parseValue(depth + 1);
			if (child < 0)
				return -1;
			if (object)
				nodes_[child].key = key;
			if (last < 0)
				nodes_[me].firstChild = child;
			else
				nodes_[last].nextSibling = child;
			last = child;
			nodes_[me].count++;
			space();
			if (pos_ < s.size() && s[pos_] == ',') {
				pos_++;
				space();
				continue;
			}
			if (pos_ < s.size() && s[pos_] == close) {
				pos_++;
				return me;
			}
			fail(object ? "expected ',' or '}'" : "expected ',' or ']'");
			return -1;
		}
	}
	if (c == '"') {
		int me = add(JSON_STRING);
		if (me < 0)
			return -1;
		std::string v;
		if (!parseString(v))
			return -1;
		nodes_[me].text = v;
		return me;
	}
	if (c == 't' || c == 'f') {
		int me = add(JSON_BOOL);
		if (me < 0 || !parseLiteral(c == 't' ? "true" : "false"))
			return -1;
		nodes_[me].number = c == 't' ? 1 : 0;
		return me;
	}
	if (c == 'n') {
		int me = add(JSON_NULL);
		if (me < 0 || !parseLiteral("null"))
			return -1;
		return me;
	}
	if (c == '-' || (c >= '0' && c <= '9')) {
		int me = add(JSON_NUMBER);
		if (me < 0 || !parseNumber(nodes_[me]))
			return -1;
		return me;
	}
	fail("unexpected character");
	return -1;
}

// RFC 8259 6: -? (0 | [1-9][0-9]*) (. [0-9]+)? ([eE] [+-]? [0-9]+)?
bool JsonDocument::parseNumber(Node &n)
{
	const std::string &s = *src_;
	size_t start = pos_;
	if (s[pos_] == '-')
		pos_++;
	if (pos_ < s.size() && s[pos_] == '0') {
		pos_++;
	} else if (pos_ < s.size() && s[pos_] >= '1' && s[pos_] <= '9') {
		while (pos_ < s.size() && s[pos_] >= '0' && s[pos_] <= '9')
			pos_++;
	} else {
		return fail("invalid number");
	}
	if (pos_ < s.size() && s[pos_] == '.') {
		pos_++;
		size_t d = pos_;
		while (pos_ < s.size() && s[pos_] >= '0' && s[pos_] <= '9')
			pos_++;
		if (pos_ == d)
			return fail("invalid number");
	}
	if (pos_ < s.size() && (s[pos_] == 'e' || s[pos_] == 'E')) {
		pos_++;
		if (pos_ < s.size() && (s[pos_] == '+' || s[pos_] == '-'))
			pos_++;
		size_t d = pos_;
		while (pos_ < s.size() && s[pos_] >= '0' && s[pos_] <= '9')
			pos_++;
		if (pos_ == d)
			return fail("invalid number");
	}
	n.text = s.substr(start, pos_ - start);
	n.number = strtod(n.text.c_str(), 0);
	return true;
}

// At the opening quote; decodes escapes and checks UTF-8.
bool JsonDocument::parseString(std::string &out)
{
	const std::string &s = *src_;
	pos_++;
	out.clear();
	while (true) {
		if (pos_ >= s.size())
			return fail("unterminated string");
		unsigned char c = (unsigned char)s[pos_];
		if (c == '"') {
			pos_++;
			return true;
		}
		if (c < 0x20)
			return fail("control character in string");
		if (c == '\\') {
			if (pos_ + 1 >= s.size())
				return fail("unterminated string");
			char e = s[pos_ + 1];
			pos_ += 2;
			switch (e) {
			case '"': out += '"'; break;
			case '\\': out += '\\'; break;
			case '/': out += '/'; break;
			case 'b': out += '\b'; break;
			case 'f': out += '\f'; break;
			case 'n': out += '\n'; break;
			case 'r': out += '\r'; break;
			case 't': out += '\t'; break;
			case 'u': {
				unsigned long cp = 0;
				for (int k = 0; k < 4; k++) {
					int h = pos_ < s.size() ? hexValue(s[pos_]) : -1;
					if (h < 0)
						return fail("invalid \\u escape");
					cp = cp * 16 + (unsigned long)h;
					pos_++;
				}
				if (cp >= 0xDC00 && cp <= 0xDFFF)
					return fail("lone low surrogate");
				if (cp >= 0xD800 && cp <= 0xDBFF) {
					if (pos_ + 6 > s.size() || s[pos_] != '\\' || s[pos_ + 1] != 'u')
						return fail("lone high surrogate");
					unsigned long lo = 0;
					for (int k = 2; k < 6; k++) {
						int h = hexValue(s[pos_ + k]);
						if (h < 0)
							return fail("invalid \\u escape");
						lo = lo * 16 + (unsigned long)h;
					}
					if (lo < 0xDC00 || lo > 0xDFFF)
						return fail("lone high surrogate");
					pos_ += 6;
					cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
				}
				appendUtf8(out, cp);
				break;
			}
			default:
				pos_ -= 2;
				return fail("invalid escape");
			}
			continue;
		}
		size_t n = utf8Length(s, pos_);
		if (n == 0)
			return fail("invalid UTF-8");
		out.append(s, pos_, n);
		pos_ += n;
	}
}

} // namespace rest
