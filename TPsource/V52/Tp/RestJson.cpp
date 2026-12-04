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

#include "RestJson.h"
#include <stdio.h>

namespace rest {

static const unsigned long REPLACEMENT = 0xFFFD;

void appendUtf8(std::string &out, unsigned long cp)
{
	if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
		cp = REPLACEMENT;
	if (cp < 0x80) {
		out += (char)cp;
	}
	else if (cp < 0x800) {
		out += (char)(0xC0 | (cp >> 6));
		out += (char)(0x80 | (cp & 0x3F));
	}
	else if (cp < 0x10000) {
		out += (char)(0xE0 | (cp >> 12));
		out += (char)(0x80 | ((cp >> 6) & 0x3F));
		out += (char)(0x80 | (cp & 0x3F));
	}
	else {
		out += (char)(0xF0 | (cp >> 18));
		out += (char)(0x80 | ((cp >> 12) & 0x3F));
		out += (char)(0x80 | ((cp >> 6) & 0x3F));
		out += (char)(0x80 | (cp & 0x3F));
	}
}

// Generic over the element range so both pointer and wstring forms share it.
static std::string wideToUtf8(const wchar_t *s, size_t n)
{
	std::string out;
	for (size_t i = 0; i < n; i++) {
		// Cast through unsigned so a signed 32-bit wchar_t cannot go negative.
		unsigned long c = (unsigned long)(sizeof(wchar_t) == 2 ?
			(unsigned long)(unsigned short)s[i] : (unsigned long)(unsigned int)s[i]);
		if (c >= 0xD800 && c <= 0xDBFF) {
			if (i + 1 < n) {
				unsigned long c2 = (unsigned long)(sizeof(wchar_t) == 2 ?
					(unsigned long)(unsigned short)s[i + 1] : (unsigned long)(unsigned int)s[i + 1]);
				if (c2 >= 0xDC00 && c2 <= 0xDFFF) {
					appendUtf8(out, 0x10000 + ((c - 0xD800) << 10) + (c2 - 0xDC00));
					i++;
					continue;
				}
			}
			c = REPLACEMENT;
		}
		appendUtf8(out, c);
	}
	return out;
}

std::string utf8FromWide(const wchar_t *s)
{
	if (!s)
		return std::string();
	size_t n = 0;
	while (s[n])
		n++;
	return wideToUtf8(s, n);
}

std::string utf8FromWide(const std::wstring &s)
{
	return wideToUtf8(s.data(), s.size());
}

// cp1252 0x80..0x9F; 0 = undefined in cp1252.
static const unsigned short CP1252_HIGH[32] = {
	0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
	0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
	0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
	0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178
};

static std::string cp1252ToUtf8(const char *s, size_t n)
{
	std::string out;
	for (size_t i = 0; i < n; i++) {
		unsigned char c = (unsigned char)s[i];
		if (c >= 0x80 && c <= 0x9F) {
			unsigned short m = CP1252_HIGH[c - 0x80];
			appendUtf8(out, m ? m : REPLACEMENT);
		}
		else
			appendUtf8(out, c);
	}
	return out;
}

std::string utf8FromCp1252(const char *s)
{
	if (!s)
		return std::string();
	size_t n = 0;
	while (s[n])
		n++;
	return cp1252ToUtf8(s, n);
}

std::string utf8FromCp1252(const std::string &s)
{
	return cp1252ToUtf8(s.data(), s.size());
}

// Decodes one UTF-8 sequence at s[i]. Returns its length (>= 1) and the
// code point, or length 1 and REPLACEMENT for an invalid sequence.
static size_t decodeUtf8(const std::string &s, size_t i, unsigned long &cp)
{
	unsigned char c = (unsigned char)s[i];
	size_t len;
	unsigned long min;
	if (c < 0x80) { cp = c; return 1; }
	else if ((c & 0xE0) == 0xC0) { len = 2; cp = c & 0x1F; min = 0x80; }
	else if ((c & 0xF0) == 0xE0) { len = 3; cp = c & 0x0F; min = 0x800; }
	else if ((c & 0xF8) == 0xF0) { len = 4; cp = c & 0x07; min = 0x10000; }
	else { cp = REPLACEMENT; return 1; }
	if (i + len > s.size()) { cp = REPLACEMENT; return 1; }
	for (size_t k = 1; k < len; k++) {
		unsigned char cc = (unsigned char)s[i + k];
		if ((cc & 0xC0) != 0x80) { cp = REPLACEMENT; return 1; }
		cp = (cp << 6) | (cc & 0x3F);
	}
	if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
		cp = REPLACEMENT;
		return 1;
	}
	return len;
}

std::wstring wideFromUtf8(const std::string &s)
{
	std::wstring w;
	for (size_t i = 0; i < s.size();) {
		unsigned long cp;
		size_t len = decodeUtf8(s, i, cp);
		if (sizeof(wchar_t) == 2 && cp > 0xFFFF) {
			cp -= 0x10000;
			w += (wchar_t)(0xD800 + (cp >> 10));
			w += (wchar_t)(0xDC00 + (cp & 0x3FF));
		}
		else
			w += (wchar_t)cp;
		i += len;
	}
	return w;
}

bool isValidUtf8(const std::string &s)
{
	for (size_t i = 0; i < s.size();) {
		unsigned long cp;
		size_t len = decodeUtf8(s, i, cp);
		if (cp == REPLACEMENT && len == 1 && (unsigned char)s[i] >= 0x80)
			return false;
		i += len;
	}
	return true;
}

void appendJsonString(std::string &out, const std::string &utf8)
{
	out += '"';
	for (size_t i = 0; i < utf8.size();) {
		unsigned long cp;
		size_t len = decodeUtf8(utf8, i, cp);
		switch (cp) {
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\b': out += "\\b"; break;
			case '\f': out += "\\f"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			case '/':
				if (i > 0 && utf8[i - 1] == '<')
					out += "\\/";
				else
					out += '/';
				break;
			default:
				if (cp < 0x20) {
					char buf[8];
					sprintf(buf, "\\u%04x", (unsigned int)cp);
					out += buf;
				}
				else if (len == 1 && cp != REPLACEMENT)
					out += (char)cp;
				else if (cp == REPLACEMENT && len == 1)
					appendUtf8(out, REPLACEMENT);
				else
					out.append(utf8, i, len);
		}
		i += len;
	}
	out += '"';
}

JsonWriter::JsonWriter()
	: needComma_(false), haveKey_(false), error_(false), rootDone_(false)
{
}

void JsonWriter::beforeValue()
{
	if (rootDone_) {
		error_ = true;
		return;
	}
	if (stack_.empty())
		return;
	if (stack_.back() == CTX_OBJECT) {
		if (!haveKey_)
			error_ = true;
		haveKey_ = false;
	}
	else {
		if (needComma_)
			out_ += ',';
	}
	needComma_ = true;
}

JsonWriter &JsonWriter::beginObject()
{
	beforeValue();
	out_ += '{';
	stack_.push_back((char)CTX_OBJECT);
	needComma_ = false;
	return *this;
}

JsonWriter &JsonWriter::endObject()
{
	if (stack_.empty() || stack_.back() != CTX_OBJECT || haveKey_) {
		error_ = true;
		return *this;
	}
	out_ += '}';
	stack_.pop_back();
	needComma_ = true;
	if (stack_.empty())
		rootDone_ = true;
	return *this;
}

JsonWriter &JsonWriter::beginArray()
{
	beforeValue();
	out_ += '[';
	stack_.push_back((char)CTX_ARRAY);
	needComma_ = false;
	return *this;
}

JsonWriter &JsonWriter::endArray()
{
	if (stack_.empty() || stack_.back() != CTX_ARRAY) {
		error_ = true;
		return *this;
	}
	out_ += ']';
	stack_.pop_back();
	needComma_ = true;
	if (stack_.empty())
		rootDone_ = true;
	return *this;
}

JsonWriter &JsonWriter::key(const char *k)
{
	if (stack_.empty() || stack_.back() != CTX_OBJECT || haveKey_) {
		error_ = true;
		return *this;
	}
	if (needComma_)
		out_ += ',';
	appendJsonString(out_, k ? k : "");
	out_ += ':';
	haveKey_ = true;
	needComma_ = false;
	return *this;
}

static void markRootDone(const std::vector<char> &stack, bool &rootDone)
{
	if (stack.empty())
		rootDone = true;
}

JsonWriter &JsonWriter::value(const std::string &utf8)
{
	beforeValue();
	appendJsonString(out_, utf8);
	markRootDone(stack_, rootDone_);
	return *this;
}

JsonWriter &JsonWriter::value(const char *utf8)
{
	if (!utf8)
		return null();
	return value(std::string(utf8));
}

JsonWriter &JsonWriter::valueWide(const wchar_t *s)
{
	if (!s)
		return null();
	return value(utf8FromWide(s));
}

JsonWriter &JsonWriter::valueCp1252(const char *s)
{
	if (!s)
		return null();
	return value(utf8FromCp1252(s));
}

JsonWriter &JsonWriter::value(int v)
{
	return value((long long)v);
}

JsonWriter &JsonWriter::value(long v)
{
	return value((long long)v);
}

JsonWriter &JsonWriter::value(long long v)
{
	char buf[32];
	// Built by hand: printf support for long long differs between the
	// classic bcc32 runtime and others.
	unsigned long long u = v < 0 ? (unsigned long long)(-(v + 1)) + 1 : (unsigned long long)v;
	int p = (int)sizeof(buf) - 1;
	buf[p] = 0;
	do {
		buf[--p] = (char)('0' + (int)(u % 10));
		u /= 10;
	} while (u);
	if (v < 0)
		buf[--p] = '-';
	beforeValue();
	out_ += buf + p;
	markRootDone(stack_, rootDone_);
	return *this;
}

JsonWriter &JsonWriter::value(bool v)
{
	beforeValue();
	out_ += v ? "true" : "false";
	markRootDone(stack_, rootDone_);
	return *this;
}

JsonWriter &JsonWriter::null()
{
	beforeValue();
	out_ += "null";
	markRootDone(stack_, rootDone_);
	return *this;
}

JsonWriter &JsonWriter::raw(const std::string &json)
{
	beforeValue();
	out_ += json;
	markRootDone(stack_, rootDone_);
	return *this;
}

bool JsonWriter::ok() const
{
	return !error_ && stack_.empty() && rootDone_;
}

} // namespace rest
