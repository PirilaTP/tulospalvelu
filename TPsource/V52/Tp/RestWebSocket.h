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

// REST API: WebSocket protocol (RFC 6455) for GET /api/v1/ws (V-WS-1,
// V-VER-5), server side only:
// - the opening handshake: checks the upgrade request and chooses the
//   subprotocol; the 101 response;
// - frames from the client: masked, text (fragmented or not), ping, pong
//   and close; binary data, extensions (no compression is negotiated),
//   unmasked frames and invalid UTF-8 close the connection with the close
//   code that RFC 6455 7.4.1 gives;
// - frames to the client: unmasked, never fragmented.
// Sockets, threads and timers are in com/RestServer.cpp. Pure unit, C++03.
// Tested in Tests/rest/RestWebSocketTest.cpp.

#ifndef RESTWEBSOCKET_DEFINED
#define RESTWEBSOCKET_DEFINED

#include <stddef.h>
#include <string>
#include "RestHttp.h"

namespace rest {

// Fixed layout for all structures here: tputil.h sets 1-byte packing for
// bcc32 in the adapters that include this header (V-ARK-9).
#pragma pack(push, 8)

enum WsOpcode {
	WS_OP_CONTINUATION = 0x0,
	WS_OP_TEXT = 0x1,
	WS_OP_BINARY = 0x2,
	WS_OP_CLOSE = 0x8,
	WS_OP_PING = 0x9,
	WS_OP_PONG = 0xA
};

// Close codes (RFC 6455 7.4.1).
enum WsCloseCode {
	WS_CLOSE_NORMAL = 1000,
	WS_CLOSE_GOING_AWAY = 1001,      // server stops
	WS_CLOSE_PROTOCOL = 1002,
	WS_CLOSE_UNSUPPORTED = 1003,     // binary data
	WS_CLOSE_NO_STATUS = 1005,       // only reported, never sent
	WS_CLOSE_INVALID_DATA = 1007,    // invalid UTF-8
	WS_CLOSE_POLICY = 1008,          // e.g. a slow client (V-WS-7)
	WS_CLOSE_TOO_BIG = 1009,
	WS_CLOSE_INTERNAL = 1011
};

// Result of the opening handshake check.
struct WsHandshake {
	int status;              // 101 accepted; 400, 426 or 403 rejected
	std::string errorCode;   // V-API-7 error code when rejected
	std::string message;
	std::string accept;      // Sec-WebSocket-Accept
	std::string protocol;    // chosen subprotocol (REST_WS_PROTOCOL)
	bool protocolRequested;  // echo Sec-WebSocket-Protocol only then (RFC 6455 4.2.2)
	WsHandshake() : status(400), protocolRequested(false) {}
};

// Checks an upgrade request (RFC 6455 4.2.1): GET, HTTP/1.1, Upgrade:
// websocket, Connection containing "upgrade", Sec-WebSocket-Version 13
// (otherwise 426 with Sec-WebSocket-Version: 13 in the response) and a
// Sec-WebSocket-Key of 16 bytes in Base64. Subprotocol (V-VER-5): if the
// client offers protocols, one of them must be `supported` (403
// unsupported_protocol otherwise); if it offers none, `supported` is
// used without echoing it. Authentication is checked by the service.
bool wsCheckUpgrade(const HttpRequest &req, const std::string &supported, WsHandshake &out);

// Response head for an accepted handshake (status 101, no body).
std::string wsAcceptResponse(const WsHandshake &h);

// A whole message or a control frame from the client.
struct WsMessage {
	int opcode;              // WS_OP_TEXT, WS_OP_PING, WS_OP_PONG or WS_OP_CLOSE
	std::string payload;     // text (UTF-8) or the ping/pong data
	int closeCode;           // WS_OP_CLOSE: code, WS_CLOSE_NO_STATUS if none
	std::string closeReason; // WS_OP_CLOSE: reason text
	WsMessage() : opcode(0), closeCode(0) {}
};

enum WsParseStatus {
	WS_NEED_MORE = 0,   // no complete message yet
	WS_MESSAGE = 1,     // out is set; call next() again for the following one
	WS_ERROR = 2        // protocol error: send wsCloseFrame(errorCode()) and close
};

// Incremental parser of the frames from a client.
class WsFrameParser {
public:
	// maxMessageBytes: a text message (all fragments) larger than this is
	// an error WS_CLOSE_TOO_BIG.
	explicit WsFrameParser(size_t maxMessageBytes);
	void feed(const char *data, size_t len);
	WsParseStatus next(WsMessage &out);
	int errorCode() const { return errorCode_; }
	const std::string &errorReason() const { return errorReason_; }
	// Bytes received but not yet consumed (for limits).
	size_t buffered() const { return buf_.size() - pos_ + partial_.size(); }

private:
	WsParseStatus fail(int code, const char *reason);
	std::string buf_;
	size_t pos_;
	std::string partial_;    // text fragments so far
	bool inMessage_;         // a fragmented text message is open
	size_t maxMessage_;
	int errorCode_;
	std::string errorReason_;
};

// One unmasked frame with FIN set (server to client).
std::string wsFrame(int opcode, const std::string &payload);
// Close frame with a code and a reason (cut to fit a control frame).
std::string wsCloseFrame(int code, const std::string &reason);
// True if s is valid UTF-8 (RFC 3629).
bool wsValidUtf8(const std::string &s);

#pragma pack(pop)

} // namespace rest

#endif
