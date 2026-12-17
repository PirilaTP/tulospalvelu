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

#include "RestHttp.h"
#include <stdio.h>

namespace rest {

HttpLimits::HttpLimits()
	: maxHeaderBytes(8192), maxHeaderCount(64), maxBodyBytes(16384), maxTargetBytes(2048)
{
}

static char lowerAscii(char c)
{
	return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

bool equalsIgnoreCase(const std::string &a, const char *b)
{
	size_t i = 0;
	for (; i < a.size() && b[i]; i++)
		if (lowerAscii(a[i]) != lowerAscii(b[i]))
			return false;
	return i == a.size() && b[i] == 0;
}

static std::string trimBlanks(const std::string &s)
{
	size_t b = 0, e = s.size();
	while (b < e && (s[b] == ' ' || s[b] == '\t'))
		b++;
	while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t'))
		e--;
	return s.substr(b, e - b);
}

// RFC 9110 token characters.
static bool isTokenChar(char c)
{
	if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
		return true;
	switch (c) {
		case '!': case '#': case '$': case '%': case '&': case '\'': case '*':
		case '+': case '-': case '.': case '^': case '_': case '`': case '|': case '~':
			return true;
	}
	return false;
}

static int hexValue(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

bool percentDecode(const std::string &in, bool plusIsSpace, std::string &out)
{
	out.clear();
	for (size_t i = 0; i < in.size(); i++) {
		char c = in[i];
		if (c == '%') {
			if (i + 2 >= in.size())
				return false;
			int h = hexValue(in[i + 1]), l = hexValue(in[i + 2]);
			if (h < 0 || l < 0)
				return false;
			char d = (char)(h * 16 + l);
			if (d == 0)
				return false;
			out += d;
			i += 2;
		}
		else if (c == '+' && plusIsSpace)
			out += ' ';
		else
			out += c;
	}
	return true;
}

bool parseQuery(const std::string &raw, std::vector<QueryParam> &out)
{
	out.clear();
	size_t pos = 0;
	while (pos <= raw.size()) {
		size_t amp = raw.find('&', pos);
		if (amp == std::string::npos)
			amp = raw.size();
		std::string part = raw.substr(pos, amp - pos);
		if (!part.empty()) {
			size_t eq = part.find('=');
			QueryParam p;
			std::string n = eq == std::string::npos ? part : part.substr(0, eq);
			std::string v = eq == std::string::npos ? std::string() : part.substr(eq + 1);
			if (!percentDecode(n, true, p.name) || !percentDecode(v, true, p.value))
				return false;
			out.push_back(p);
		}
		pos = amp + 1;
	}
	return true;
}

const std::string *HttpRequest::header(const char *name) const
{
	for (size_t i = 0; i < headers.size(); i++)
		if (equalsIgnoreCase(headers[i].name, name))
			return &headers[i].value;
	return 0;
}

const std::string *HttpRequest::param(const char *name) const
{
	for (size_t i = 0; i < query.size(); i++)
		if (query[i].name == name)
			return &query[i].value;
	return 0;
}

// True if the comma-separated header value contains the token.
static bool headerHasToken(const std::string *value, const char *token)
{
	if (!value)
		return false;
	size_t pos = 0;
	while (pos <= value->size()) {
		size_t comma = value->find(',', pos);
		if (comma == std::string::npos)
			comma = value->size();
		if (equalsIgnoreCase(trimBlanks(value->substr(pos, comma - pos)), token))
			return true;
		pos = comma + 1;
	}
	return false;
}

bool HttpRequest::keepAlive() const
{
	const std::string *c = header("Connection");
	if (versionMinor >= 1)
		return !headerHasToken(c, "close");
	return headerHasToken(c, "keep-alive");
}

HttpRequestParser::HttpRequestParser(const HttpLimits &limits)
	: limits_(limits), consumed_(0), errorStatus_(0), errorCode_("")
{
}

HttpParseStatus HttpRequestParser::fail(int status, const char *code)
{
	errorStatus_ = status;
	errorCode_ = code;
	return HTTP_ERROR;
}

HttpParseStatus HttpRequestParser::feed(const char *data, size_t len)
{
	buf_.append(data, len);
	return parse();
}

void HttpRequestParser::consume()
{
	buf_.erase(0, consumed_);
	consumed_ = 0;
	req_ = HttpRequest();
}

static bool parseContentLength(const std::string &v, size_t &out)
{
	if (v.empty() || v.size() > 12)
		return false;
	// Saturates instead of wrapping: with a 32-bit size_t, 4294967296 must
	// not become 0. A saturated value is always over maxBodyBytes (413).
	const size_t maxN = (size_t)-1;
	size_t n = 0;
	for (size_t i = 0; i < v.size(); i++) {
		if (v[i] < '0' || v[i] > '9')
			return false;
		size_t digit = (size_t)(v[i] - '0');
		if (n > (maxN - digit) / 10)
			n = maxN;
		else
			n = n * 10 + digit;
	}
	out = n;
	return true;
}

HttpParseStatus HttpRequestParser::parse()
{
	if (errorStatus_)
		return HTTP_ERROR;
	if (consumed_)
		consume();

	// Ignore empty lines before a request (RFC 9112 2.2).
	while (buf_.size() >= 2 && buf_[0] == '\r' && buf_[1] == '\n')
		buf_.erase(0, 2);

	size_t end = buf_.find("\r\n\r\n");
	if (end == std::string::npos) {
		if (buf_.size() > limits_.maxHeaderBytes)
			return fail(431, "headers_too_large");
		return HTTP_NEED_MORE;
	}
	if (end + 4 > limits_.maxHeaderBytes)
		return fail(431, "headers_too_large");

	HttpRequest r;
	size_t lineEnd = buf_.find("\r\n");
	std::string line = buf_.substr(0, lineEnd);

	size_t sp1 = line.find(' ');
	size_t sp2 = sp1 == std::string::npos ? sp1 : line.find(' ', sp1 + 1);
	if (sp1 == std::string::npos || sp2 == std::string::npos || line.find(' ', sp2 + 1) != std::string::npos)
		return fail(400, "bad_request_line");
	r.method = line.substr(0, sp1);
	r.target = line.substr(sp1 + 1, sp2 - sp1 - 1);
	std::string version = line.substr(sp2 + 1);
	if (r.method.empty())
		return fail(400, "bad_request_line");
	for (size_t i = 0; i < r.method.size(); i++)
		if (!isTokenChar(r.method[i]))
			return fail(400, "bad_request_line");
	if (r.target.size() > limits_.maxTargetBytes)
		return fail(414, "uri_too_long");
	if (r.target.empty() || r.target[0] != '/')
		return fail(400, "bad_request_target");
	for (size_t i = 0; i < r.target.size(); i++) {
		unsigned char c = (unsigned char)r.target[i];
		if (c <= 0x20 || c >= 0x7f)
			return fail(400, "bad_request_target");
	}
	if (version == "HTTP/1.1")
		r.versionMinor = 1;
	else if (version == "HTTP/1.0")
		r.versionMinor = 0;
	else if (version.compare(0, 5, "HTTP/") == 0)
		return fail(505, "http_version_not_supported");
	else
		return fail(400, "bad_request_line");

	// Headers.
	size_t pos = lineEnd + 2;
	while (pos < end + 2) {
		size_t e = buf_.find("\r\n", pos);
		std::string h = buf_.substr(pos, e - pos);
		pos = e + 2;
		if (h.empty())
			break;
		if (h[0] == ' ' || h[0] == '\t')
			return fail(400, "obsolete_line_folding");
		size_t colon = h.find(':');
		if (colon == std::string::npos || colon == 0)
			return fail(400, "bad_header");
		HttpHeader hh;
		hh.name = h.substr(0, colon);
		for (size_t i = 0; i < hh.name.size(); i++)
			if (!isTokenChar(hh.name[i]))
				return fail(400, "bad_header");
		hh.value = trimBlanks(h.substr(colon + 1));
		for (size_t i = 0; i < hh.value.size(); i++) {
			unsigned char c = (unsigned char)hh.value[i];
			if ((c < 0x20 && c != '\t') || c == 0x7f)
				return fail(400, "bad_header");
		}
		if (r.headers.size() >= limits_.maxHeaderCount)
			return fail(431, "too_many_headers");
		r.headers.push_back(hh);
	}

	if (r.versionMinor >= 1 && !r.header("Host"))
		return fail(400, "missing_host");
	if (r.header("Transfer-Encoding"))
		return fail(501, "transfer_encoding_not_supported");

	size_t bodyLen = 0;
	bool haveLength = false;
	for (size_t i = 0; i < r.headers.size(); i++) {
		if (!equalsIgnoreCase(r.headers[i].name, "Content-Length"))
			continue;
		size_t n;
		if (!parseContentLength(r.headers[i].value, n))
			return fail(400, "bad_content_length");
		if (haveLength && n != bodyLen)
			return fail(400, "bad_content_length");
		bodyLen = n;
		haveLength = true;
	}
	// Checked before any body byte is waited for or kept.
	if (bodyLen > limits_.maxBodyBytes)
		return fail(413, "payload_too_large");

	size_t bodyStart = end + 4;
	if (buf_.size() < bodyStart + bodyLen)
		return HTTP_NEED_MORE;
	r.body = buf_.substr(bodyStart, bodyLen);

	size_t q = r.target.find('?');
	std::string rawPath = q == std::string::npos ? r.target : r.target.substr(0, q);
	r.rawQuery = q == std::string::npos ? std::string() : r.target.substr(q + 1);
	if (!percentDecode(rawPath, false, r.path))
		return fail(400, "bad_request_target");
	r.rawPath = rawPath;
	if (!parseQuery(r.rawQuery, r.query))
		return fail(400, "bad_query");

	req_ = r;
	consumed_ = bodyStart + bodyLen;
	return HTTP_COMPLETE;
}

const char *reasonPhrase(int status)
{
	switch (status) {
		case 101: return "Switching Protocols";
		case 200: return "OK";
		case 202: return "Accepted";
		case 204: return "No Content";
		case 304: return "Not Modified";
		case 400: return "Bad Request";
		case 401: return "Unauthorized";
		case 403: return "Forbidden";
		case 404: return "Not Found";
		case 405: return "Method Not Allowed";
		case 408: return "Request Timeout";
		case 409: return "Conflict";
		case 412: return "Precondition Failed";
		case 413: return "Content Too Large";
		case 414: return "URI Too Long";
		case 422: return "Unprocessable Content";
		case 429: return "Too Many Requests";
		case 431: return "Request Header Fields Too Large";
		case 500: return "Internal Server Error";
		case 501: return "Not Implemented";
		case 502: return "Bad Gateway";
		case 503: return "Service Unavailable";
		case 504: return "Gateway Timeout";
		case 505: return "HTTP Version Not Supported";
	}
	return "";
}

void HttpResponse::setHeader(const char *name, const std::string &value)
{
	for (size_t i = 0; i < headers.size(); i++)
		if (equalsIgnoreCase(headers[i].name, name)) {
			headers[i].value = value;
			return;
		}
	HttpHeader h;
	h.name = name;
	h.value = value;
	headers.push_back(h);
}

std::string HttpResponse::serialize(bool headOnly) const
{
	char buf[64];
	sprintf(buf, "HTTP/1.1 %d ", status);
	std::string out(buf);
	out += reasonPhrase(status);
	out += "\r\n";
	bool noBody = status == 101 || status == 204 || status == 304;
	for (size_t i = 0; i < headers.size(); i++) {
		if (equalsIgnoreCase(headers[i].name, "Content-Length"))
			continue;
		out += headers[i].name;
		out += ": ";
		out += headers[i].value;
		out += "\r\n";
	}
	if (!noBody) {
		sprintf(buf, "Content-Length: %lu\r\n", (unsigned long)body.size());
		out += buf;
	}
	out += "\r\n";
	if (!headOnly && !noBody)
		out += body;
	return out;
}

std::string redactTarget(const std::string &target)
{
	size_t q = target.find('?');
	if (q == std::string::npos)
		return target;
	std::string out = target.substr(0, q + 1);
	size_t pos = q + 1;
	while (pos <= target.size()) {
		size_t amp = target.find('&', pos);
		if (amp == std::string::npos)
			amp = target.size();
		std::string part = target.substr(pos, amp - pos);
		size_t eq = part.find('=');
		std::string name = eq == std::string::npos ? part : part.substr(0, eq);
		std::string decoded;
		if (!percentDecode(name, true, decoded))
			decoded = name;
		if (eq != std::string::npos && equalsIgnoreCase(decoded, "key"))
			out += name + "=***";
		else
			out += part;
		if (amp < target.size())
			out += '&';
		pos = amp + 1;
	}
	return out;
}

static bool listed(const std::vector<std::string> &list, const std::string &addr)
{
	for (size_t i = 0; i < list.size(); i++)
		if (list[i] == addr)
			return true;
	return false;
}

// Normalises one address from X-Forwarded-For or Forwarded "for=":
// removes quotes, IPv6 brackets and an IPv4 or bracketed port.
static std::string normaliseAddress(const std::string &in)
{
	std::string a = trimBlanks(in);
	if (a.size() >= 2 && a[0] == '"' && a[a.size() - 1] == '"')
		a = a.substr(1, a.size() - 2);
	if (!a.empty() && a[0] == '[') {
		size_t close = a.find(']');
		return close == std::string::npos ? std::string() : a.substr(1, close - 1);
	}
	size_t colon = a.find(':');
	if (colon != std::string::npos && a.find(':', colon + 1) == std::string::npos)
		a = a.substr(0, colon);  // IPv4 with port
	return a;
}

static void splitList(const std::string &v, std::vector<std::string> &out)
{
	size_t pos = 0;
	while (pos <= v.size()) {
		size_t comma = v.find(',', pos);
		if (comma == std::string::npos)
			comma = v.size();
		out.push_back(v.substr(pos, comma - pos));
		pos = comma + 1;
	}
}

// All field lines of a list header joined with commas (RFC 9110 5.3), so
// a second line from the client cannot hide the proxy's own entry.
static bool joinedHeader(const HttpRequest &req, const char *name, std::string &out)
{
	bool found = false;
	out.clear();
	for (size_t i = 0; i < req.headers.size(); i++) {
		if (!equalsIgnoreCase(req.headers[i].name, name))
			continue;
		if (found)
			out += ',';
		out += req.headers[i].value;
		found = true;
	}
	return found;
}

// Caddy appends its own hop to Forwarded and replaces X-Forwarded-For
// (proxy/Caddyfile); in both the right-most untrusted address is the client.
std::string clientAddress(const std::string &peer, const HttpRequest &req,
	const std::vector<std::string> &trustedProxies)
{
	if (!listed(trustedProxies, peer))
		return peer;
	std::vector<std::string> chain;
	std::string fwd, xff;
	if (joinedHeader(req, "Forwarded", fwd)) {
		std::vector<std::string> elems;
		splitList(fwd, elems);
		for (size_t i = 0; i < elems.size(); i++) {
			std::string e = elems[i];
			size_t semi = 0;
			while (semi <= e.size()) {
				size_t next = e.find(';', semi);
				if (next == std::string::npos)
					next = e.size();
				std::string pair = trimBlanks(e.substr(semi, next - semi));
				if (pair.size() > 4 && equalsIgnoreCase(pair.substr(0, 4), "for="))
					chain.push_back(normaliseAddress(pair.substr(4)));
				semi = next + 1;
			}
		}
	}
	else {
		if (joinedHeader(req, "X-Forwarded-For", xff)) {
			std::vector<std::string> parts;
			splitList(xff, parts);
			for (size_t i = 0; i < parts.size(); i++)
				chain.push_back(normaliseAddress(parts[i]));
		}
	}
	for (size_t i = chain.size(); i > 0; i--) {
		const std::string &a = chain[i - 1];
		if (!a.empty() && !listed(trustedProxies, a))
			return a;
	}
	return peer;
}

} // namespace rest
