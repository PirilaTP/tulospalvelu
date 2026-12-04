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

#include "RestWebSocket.h"

#include <ctype.h>
#include "RestHash.h"

namespace rest {

namespace {

std::string trim(const std::string &s)
{
	size_t a = 0, b = s.size();
	while (a < b && (s[a] == ' ' || s[a] == '\t'))
		a++;
	while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t'))
		b--;
	return s.substr(a, b - a);
}

std::string lower(const std::string &s)
{
	std::string out(s);
	for (size_t i = 0; i < out.size(); i++)
		out[i] = (char)tolower((unsigned char)out[i]);
	return out;
}

// Comma-separated tokens of all headers with the name (RFC 7230 7).
std::vector<std::string> tokens(const HttpRequest &req, const char *name)
{
	std::vector<std::string> out;
	for (size_t h = 0; h < req.headers.size(); h++) {
		if (!rest::equalsIgnoreCase(req.headers[h].name, name))
			continue;
		const std::string &v = req.headers[h].value;
		size_t pos = 0;
		while (pos <= v.size()) {
			size_t c = v.find(',', pos);
			if (c == std::string::npos)
				c = v.size();
			std::string t = trim(v.substr(pos, c - pos));
			if (!t.empty())
				out.push_back(t);
			pos = c + 1;
		}
	}
	return out;
}

bool reject(WsHandshake &out, int status, const char *code, const char *message)
{
	out.status = status;
	out.errorCode = code;
	out.message = message;
	return false;
}

} // namespace

bool wsCheckUpgrade(const HttpRequest &req, const std::string &supported, WsHandshake &out)
{
	out = WsHandshake();
	if (req.method != "GET" || req.versionMinor < 1)
		return reject(out, 400, "invalid_request", "A WebSocket upgrade must be GET over HTTP/1.1.");
	bool upgrade = false;
	std::vector<std::string> t = tokens(req, "Upgrade");
	for (size_t i = 0; i < t.size(); i++)
		if (lower(t[i]) == "websocket")
			upgrade = true;
	bool connection = false;
	t = tokens(req, "Connection");
	for (size_t i = 0; i < t.size(); i++)
		if (lower(t[i]) == "upgrade")
			connection = true;
	if (!upgrade || !connection)
		return reject(out, 426, "upgrade_required",
			"This path accepts only WebSocket connections (Upgrade: websocket).");
	const std::string *version = req.header("Sec-WebSocket-Version");
	if (!version || trim(*version) != "13")
		return reject(out, 426, "unsupported_version", "Only WebSocket version 13 is supported.");
	const std::string *key = req.header("Sec-WebSocket-Key");
	std::string raw;
	if (!key || !base64Decode(trim(*key), raw) || raw.size() != 16)
		return reject(out, 400, "invalid_request", "Sec-WebSocket-Key must be 16 bytes in Base64.");
	t = tokens(req, "Sec-WebSocket-Protocol");
	if (!t.empty()) {
		bool found = false;
		for (size_t i = 0; i < t.size(); i++)
			if (t[i] == supported)
				found = true;
		if (!found)
			return reject(out, 403, "unsupported_protocol",
				"Unsupported subprotocol; this server speaks the one in the hello message.");
		out.protocolRequested = true;
	}
	out.protocol = supported;
	out.accept = websocketAccept(trim(*key));
	out.status = 101;
	return true;
}

std::string wsAcceptResponse(const WsHandshake &h)
{
	std::string r = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
		"Sec-WebSocket-Accept: " + h.accept + "\r\n";
	if (h.protocolRequested)
		r += "Sec-WebSocket-Protocol: " + h.protocol + "\r\n";
	r += "\r\n";
	return r;
}

// ------------------------------------------------------------- frames

bool wsValidUtf8(const std::string &s)
{
	size_t i = 0;
	while (i < s.size()) {
		unsigned char c = (unsigned char)s[i];
		size_t n;
		unsigned long cp;
		if (c < 0x80) {
			i++;
			continue;
		}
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
			return false;
		}
		if (i + n > s.size())
			return false;
		for (size_t k = 1; k < n; k++) {
			unsigned char d = (unsigned char)s[i + k];
			if ((d & 0xC0) != 0x80)
				return false;
			cp = (cp << 6) | (d & 0x3F);
		}
		if ((n == 3 && cp < 0x800) || (n == 4 && cp < 0x10000) || cp > 0x10FFFF ||
			(cp >= 0xD800 && cp <= 0xDFFF))
			return false;
		i += n;
	}
	return true;
}

std::string wsFrame(int opcode, const std::string &payload)
{
	std::string f;
	f += (char)(0x80 | (opcode & 0x0F));
	size_t n = payload.size();
	if (n < 126) {
		f += (char)n;
	} else if (n <= 0xFFFF) {
		f += (char)126;
		f += (char)((n >> 8) & 0xFF);
		f += (char)(n & 0xFF);
	} else {
		f += (char)127;
		unsigned long long v = n;
		for (int k = 7; k >= 0; k--)
			f += (char)((v >> (8 * k)) & 0xFF);
	}
	f += payload;
	return f;
}

std::string wsCloseFrame(int code, const std::string &reason)
{
	std::string p;
	p += (char)((code >> 8) & 0xFF);
	p += (char)(code & 0xFF);
	// A control frame carries at most 125 bytes; cut at a character boundary.
	std::string r = reason.substr(0, 123);
	while (!r.empty() && !wsValidUtf8(r))
		r.erase(r.size() - 1);
	return wsFrame(WS_OP_CLOSE, p + r);
}

WsFrameParser::WsFrameParser(size_t maxMessageBytes) :
	pos_(0), inMessage_(false), maxMessage_(maxMessageBytes), errorCode_(0) {}

void WsFrameParser::feed(const char *data, size_t len)
{
	if (pos_ > 4096 && pos_ * 2 > buf_.size()) {
		buf_.erase(0, pos_);
		pos_ = 0;
	}
	buf_.append(data, len);
}

WsParseStatus WsFrameParser::fail(int code, const char *reason)
{
	errorCode_ = code;
	errorReason_ = reason;
	return WS_ERROR;
}

WsParseStatus WsFrameParser::next(WsMessage &out)
{
	if (errorCode_)
		return WS_ERROR;
	while (true) {
		size_t avail = buf_.size() - pos_;
		if (avail < 2)
			return WS_NEED_MORE;
		const unsigned char *p = (const unsigned char *)buf_.data() + pos_;
		bool fin = (p[0] & 0x80) != 0;
		int rsv = p[0] & 0x70;
		int opcode = p[0] & 0x0F;
		bool masked = (p[1] & 0x80) != 0;
		unsigned long long len = p[1] & 0x7F;
		size_t head = 2;
		if (rsv)
			return fail(WS_CLOSE_PROTOCOL, "reserved bits set (no extensions)");
		if (!masked)
			return fail(WS_CLOSE_PROTOCOL, "client frames must be masked");
		bool control = (opcode & 0x08) != 0;
		if (control && (!fin || len > 125))
			return fail(WS_CLOSE_PROTOCOL, "invalid control frame");
		if (len == 126) {
			if (avail < 4)
				return WS_NEED_MORE;
			len = ((unsigned long long)p[2] << 8) | p[3];
			head = 4;
			if (len < 126)
				return fail(WS_CLOSE_PROTOCOL, "length not in its shortest form");
		} else if (len == 127) {
			if (avail < 10)
				return WS_NEED_MORE;
			if (p[2] & 0x80)
				return fail(WS_CLOSE_PROTOCOL, "invalid length");
			len = 0;
			for (int k = 0; k < 8; k++)
				len = (len << 8) | p[2 + k];
			head = 10;
			if (len <= 0xFFFF)
				return fail(WS_CLOSE_PROTOCOL, "length not in its shortest form");
		}
		if (!control && len + partial_.size() > maxMessage_)
			return fail(WS_CLOSE_TOO_BIG, "message too big");
		if (avail < head + 4 + len)
			return WS_NEED_MORE;
		const unsigned char *mask = p + head;
		std::string data((size_t)len, '\0');
		for (size_t i = 0; i < (size_t)len; i++)
			data[i] = (char)(p[head + 4 + i] ^ mask[i & 3]);
		pos_ += head + 4 + (size_t)len;

		switch (opcode) {
		case WS_OP_TEXT:
		case WS_OP_CONTINUATION:
			if (opcode == WS_OP_TEXT && inMessage_)
				return fail(WS_CLOSE_PROTOCOL, "new message inside a fragmented one");
			if (opcode == WS_OP_CONTINUATION && !inMessage_)
				return fail(WS_CLOSE_PROTOCOL, "continuation without a message");
			partial_ += data;
			if (!fin) {
				inMessage_ = true;
				continue;
			}
			inMessage_ = false;
			if (!wsValidUtf8(partial_)) {
				partial_.clear();
				return fail(WS_CLOSE_INVALID_DATA, "text is not valid UTF-8");
			}
			out = WsMessage();
			out.opcode = WS_OP_TEXT;
			out.payload.swap(partial_);
			return WS_MESSAGE;
		case WS_OP_BINARY:
			return fail(WS_CLOSE_UNSUPPORTED, "only text messages are supported");
		case WS_OP_PING:
		case WS_OP_PONG:
			out = WsMessage();
			out.opcode = opcode;
			out.payload = data;
			return WS_MESSAGE;
		case WS_OP_CLOSE:
			out = WsMessage();
			out.opcode = WS_OP_CLOSE;
			if (data.size() == 1)
				return fail(WS_CLOSE_PROTOCOL, "invalid close payload");
			if (data.empty()) {
				out.closeCode = WS_CLOSE_NO_STATUS;
			} else {
				out.closeCode = ((unsigned char)data[0] << 8) | (unsigned char)data[1];
				int c = out.closeCode;
				// RFC 6455 7.4: codes that must not appear in a close frame
				if (c < 1000 || (c >= 1004 && c <= 1006) || (c >= 1015 && c < 3000) || c > 4999)
					return fail(WS_CLOSE_PROTOCOL, "invalid close code");
				out.closeReason = data.substr(2);
				if (!wsValidUtf8(out.closeReason))
					return fail(WS_CLOSE_INVALID_DATA, "close reason is not valid UTF-8");
			}
			return WS_MESSAGE;
		default:
			return fail(WS_CLOSE_PROTOCOL, "unknown opcode");
		}
	}
}

} // namespace rest
