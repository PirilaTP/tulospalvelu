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

// REST API: HTTP/1.1 request parsing and response formatting (V-ARK-3,
// V-SEC-2, V-SEC-5, V-PRX-12). The parser is incremental: the socket
// layer feeds received bytes and asks whether a whole request is there.
// Every limit is checked before the data is used, so a request that is
// too large is rejected as a whole and never handled truncated (compare
// SI-8). Pure unit, C++03. Tested in Tests/rest/RestHttpTest.cpp.

#ifndef RESTHTTP_DEFINED
#define RESTHTTP_DEFINED

#include <string>
#include <vector>

namespace rest {

#pragma pack(push, 8)

struct HttpLimits {
	size_t maxHeaderBytes;   // request line + headers; over -> 431
	size_t maxHeaderCount;   // over -> 431
	size_t maxBodyBytes;     // Content-Length over -> 413 (server.max_request_bytes)
	size_t maxTargetBytes;   // request target over -> 414
	HttpLimits();
};

struct HttpHeader {
	std::string name;   // as received
	std::string value;  // leading and trailing blanks removed
};

struct QueryParam {
	std::string name;   // percent-decoded
	std::string value;  // percent-decoded
};

struct HttpRequest {
	std::string method;        // e.g. "GET"
	std::string target;        // raw request target, e.g. "/api/v1/classes?x=1"
	std::string path;          // percent-decoded path without query
	std::string rawPath;       // the path as sent, not decoded: routes are matched on
	                           // it segment by segment, so %2F stays in a value
	std::string rawQuery;      // after '?', not decoded
	std::vector<QueryParam> query;
	int versionMinor;          // 0 = HTTP/1.0, 1 = HTTP/1.1
	std::vector<HttpHeader> headers;
	std::string body;

	// Case-insensitive header lookup. Returns NULL if absent. With
	// repeated headers the first one is returned.
	const std::string *header(const char *name) const;
	// First query parameter with the name, or NULL.
	const std::string *param(const char *name) const;
	// True if the connection should stay open after the response.
	bool keepAlive() const;
};

enum HttpParseStatus {
	HTTP_NEED_MORE = 0,  // incomplete; feed more bytes
	HTTP_COMPLETE = 1,   // a whole request is available
	HTTP_ERROR = 2       // malformed or over a limit; see errorStatus()
};

class HttpRequestParser {
public:
	explicit HttpRequestParser(const HttpLimits &limits);

	// Appends received bytes and tries to complete a request.
	HttpParseStatus feed(const char *data, size_t len);
	// Tries again with the bytes already buffered (pipelined requests).
	HttpParseStatus parse();

	// Valid after HTTP_COMPLETE.
	const HttpRequest &request() const { return req_; }
	// Removes the completed request; bytes after it stay buffered.
	void consume();

	// Valid after HTTP_ERROR: 400, 413, 414, 431, 501 or 505.
	int errorStatus() const { return errorStatus_; }
	const char *errorCode() const { return errorCode_; }
	// Bytes received but not yet consumed. After HTTP_NEED_MORE a non-zero
	// value means a request has started (the socket layer uses it to tell
	// an idle keep-alive connection from a slow request).
	size_t buffered() const { return buf_.size() - consumed_; }
	// The buffered bytes themselves, e.g. WebSocket frames that arrived
	// right after an upgrade request (call consume() first).
	std::string remaining() const { return buf_.substr(consumed_); }

private:
	HttpParseStatus fail(int status, const char *code);
	HttpLimits limits_;
	std::string buf_;
	HttpRequest req_;
	size_t consumed_;
	int errorStatus_;
	const char *errorCode_;
};

// Decodes %XX escapes. With plusIsSpace (query strings), '+' becomes a
// space. Returns false on a malformed escape or an encoded NUL.
bool percentDecode(const std::string &in, bool plusIsSpace, std::string &out);

// Splits "a=1&b=&c" into decoded name/value pairs. Returns false if any
// part has a malformed escape.
bool parseQuery(const std::string &raw, std::vector<QueryParam> &out);

// Case-insensitive ASCII comparison.
bool equalsIgnoreCase(const std::string &a, const char *b);

// Standard reason phrase ("OK", "Not Found", ...); "" if unknown.
const char *reasonPhrase(int status);

struct HttpResponse {
	int status;
	std::vector<HttpHeader> headers;
	std::string body;
	HttpResponse() : status(200) {}
	void setHeader(const char *name, const std::string &value);
	// Status line, headers, Content-Length and body. headOnly leaves the
	// body out (HEAD) but keeps its Content-Length.
	std::string serialize(bool headOnly) const;
};

// Request target with the values of credential parameters ("key") and
// replaced by "***", for access logs (V-PRX-12).
std::string redactTarget(const std::string &target);

// Client address for authorisation, rate limits and logs (V-SEC-5).
// X-Forwarded-For / Forwarded are used only when peer is listed in
// trustedProxies; then the right-most address not in the list is taken.
std::string clientAddress(const std::string &peer, const HttpRequest &req,
	const std::vector<std::string> &trustedProxies);

#pragma pack(pop)

} // namespace rest

#endif
