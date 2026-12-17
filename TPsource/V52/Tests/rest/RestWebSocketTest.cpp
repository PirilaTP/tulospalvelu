// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestWebSocket.h.

// WebSocket handshake and frames (V-WS-1, V-VER-5; RFC 6455).

#include "doctest.h"
#include "RestWebSocket.h"
#include <string>

using namespace rest;

namespace {

HttpRequest upgrade(const std::string &extra, const char *method = "GET")
{
	HttpRequestParser p((HttpLimits()));
	std::string text = std::string(method) + " /api/v1/ws HTTP/1.1\r\nHost: tulos\r\n" + extra + "\r\n";
	REQUIRE(p.feed(text.data(), text.size()) == HTTP_COMPLETE);
	return p.request();
}

const char *STD = "Upgrade: websocket\r\nConnection: keep-alive, Upgrade\r\n"
	"Sec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n";

// A masked client frame.
std::string clientFrame(int opcode, const std::string &payload, bool fin = true,
	const char *mask = "\x37\xfa\x21\x3d")
{
	std::string f;
	f += (char)((fin ? 0x80 : 0) | opcode);
	size_t n = payload.size();
	if (n < 126) {
		f += (char)(0x80 | n);
	} else if (n <= 0xFFFF) {
		f += (char)(0x80 | 126);
		f += (char)(n >> 8);
		f += (char)(n & 0xFF);
	} else {
		f += (char)(0x80 | 127);
		for (int k = 7; k >= 0; k--)
			f += (char)((unsigned long long)n >> (8 * k));
	}
	f.append(mask, 4);
	for (size_t i = 0; i < n; i++)
		f += (char)(payload[i] ^ mask[i & 3]);
	return f;
}

} // namespace

TEST_CASE("WebSocket: handshake (RFC 6455 4.2.2 example)")
{
	WsHandshake h;
	REQUIRE(wsCheckUpgrade(upgrade(STD), "tulospalvelu.v1", h));
	CHECK(h.status == 101);
	CHECK(h.accept == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=");
	CHECK(h.protocol == "tulospalvelu.v1");
	CHECK_FALSE(h.protocolRequested);
	std::string r = wsAcceptResponse(h);
	CHECK(r.find("HTTP/1.1 101 Switching Protocols\r\n") == 0);
	CHECK(r.find("Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=\r\n") != std::string::npos);
	CHECK(r.find("Sec-WebSocket-Protocol") == std::string::npos);
	CHECK(r.find("Content-Length") == std::string::npos);
	CHECK(r.substr(r.size() - 4) == "\r\n\r\n");
}

TEST_CASE("WebSocket: subprotocol (V-VER-5)")
{
	WsHandshake h;
	REQUIRE(wsCheckUpgrade(upgrade(std::string(STD) +
		"Sec-WebSocket-Protocol: chat, tulospalvelu.v1\r\n"), "tulospalvelu.v1", h));
	CHECK(h.protocolRequested);
	CHECK(wsAcceptResponse(h).find("Sec-WebSocket-Protocol: tulospalvelu.v1\r\n") != std::string::npos);
	CHECK_FALSE(wsCheckUpgrade(upgrade(std::string(STD) + "Sec-WebSocket-Protocol: tulospalvelu.v2\r\n"),
		"tulospalvelu.v1", h));
	CHECK(h.status == 403);
	CHECK(h.errorCode == "unsupported_protocol");
}

TEST_CASE("WebSocket: rejected upgrades")
{
	WsHandshake h;
	CHECK_FALSE(wsCheckUpgrade(upgrade(""), "p", h));
	CHECK(h.status == 426);
	CHECK_FALSE(wsCheckUpgrade(upgrade(STD, "POST"), "p", h));
	CHECK(h.status == 400);
	CHECK_FALSE(wsCheckUpgrade(upgrade("Upgrade: websocket\r\nConnection: Upgrade\r\n"
		"Sec-WebSocket-Version: 8\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"), "p", h));
	CHECK(h.status == 426);
	CHECK(h.errorCode == "unsupported_version");
	CHECK_FALSE(wsCheckUpgrade(upgrade("Upgrade: websocket\r\nConnection: Upgrade\r\n"
		"Sec-WebSocket-Version: 13\r\nSec-WebSocket-Key: c2hvcnQ=\r\n"), "p", h));
	CHECK(h.status == 400);
	CHECK_FALSE(wsCheckUpgrade(upgrade("Upgrade: websocket\r\nConnection: Upgrade\r\n"
		"Sec-WebSocket-Version: 13\r\n"), "p", h));
	CHECK(h.status == 400);
	CHECK_FALSE(wsCheckUpgrade(upgrade("Upgrade: h2c\r\nConnection: Upgrade\r\n"
		"Sec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"), "p", h));
	CHECK(h.status == 426);
}

TEST_CASE("WebSocket: server frames")
{
	CHECK(wsFrame(WS_OP_TEXT, "Hello") == std::string("\x81\x05Hello"));
	std::string f = wsFrame(WS_OP_TEXT, std::string(200, 'a'));
	CHECK((unsigned char)f[1] == 126);
	CHECK((unsigned char)f[2] == 0);
	CHECK((unsigned char)f[3] == 200);
	CHECK(f.size() == 204);
	f = wsFrame(WS_OP_TEXT, std::string(70000, 'a'));
	CHECK((unsigned char)f[1] == 127);
	CHECK(f.size() == 70010);
	CHECK((unsigned char)f[7] == 0x01);
	CHECK((unsigned char)f[8] == 0x11);
	CHECK((unsigned char)f[9] == 0x70);
	f = wsCloseFrame(WS_CLOSE_POLICY, "slow client");
	CHECK((unsigned char)f[0] == 0x88);
	CHECK(f[1] == 13);
	CHECK((unsigned char)f[2] == 0x03);
	CHECK((unsigned char)f[3] == 0xF0);
	// the reason is cut to fit a control frame, at a character boundary
	std::string longReason;
	for (int i = 0; i < 70; i++)
		longReason += "\xc3\xa4";
	f = wsCloseFrame(WS_CLOSE_NORMAL, longReason);
	CHECK((unsigned char)f[1] <= 125);
	CHECK(wsValidUtf8(f.substr(4)));
}

TEST_CASE("WebSocket: client frames (RFC 6455 5.7 examples)")
{
	WsFrameParser p(1024);
	WsMessage m;
	CHECK(p.next(m) == WS_NEED_MORE);
	// masked "Hello", fed one byte at a time
	std::string f("\x81\x85\x37\xfa\x21\x3d\x7f\x9f\x4d\x51\x58", 11);
	for (size_t i = 0; i + 1 < f.size(); i++) {
		p.feed(&f[i], 1);
		CHECK(p.next(m) == WS_NEED_MORE);
	}
	p.feed(&f[f.size() - 1], 1);
	REQUIRE(p.next(m) == WS_MESSAGE);
	CHECK(m.opcode == WS_OP_TEXT);
	CHECK(m.payload == "Hello");
	// fragmented "Hel" + "lo" with a ping between the fragments
	std::string two = clientFrame(WS_OP_TEXT, "Hel", false) + clientFrame(WS_OP_PING, "x") +
		clientFrame(WS_OP_CONTINUATION, "lo");
	p.feed(two.data(), two.size());
	REQUIRE(p.next(m) == WS_MESSAGE);
	CHECK(m.opcode == WS_OP_PING);
	CHECK(m.payload == "x");
	REQUIRE(p.next(m) == WS_MESSAGE);
	CHECK(m.opcode == WS_OP_TEXT);
	CHECK(m.payload == "Hello");
	CHECK(p.next(m) == WS_NEED_MORE);
	// 16-bit and 64-bit lengths
	WsFrameParser big(100000);
	std::string t(300, 'b'), u(70000, 'c');
	std::string both = clientFrame(WS_OP_TEXT, t) + clientFrame(WS_OP_TEXT, u);
	big.feed(both.data(), both.size());
	REQUIRE(big.next(m) == WS_MESSAGE);
	CHECK(m.payload == t);
	REQUIRE(big.next(m) == WS_MESSAGE);
	CHECK(m.payload == u);
	// close with a code and a reason, and without a payload
	std::string c = clientFrame(WS_OP_CLOSE, std::string("\x03\xe8" "bye", 5)) + clientFrame(WS_OP_CLOSE, "");
	p.feed(c.data(), c.size());
	REQUIRE(p.next(m) == WS_MESSAGE);
	CHECK(m.opcode == WS_OP_CLOSE);
	CHECK(m.closeCode == 1000);
	CHECK(m.closeReason == "bye");
	REQUIRE(p.next(m) == WS_MESSAGE);
	CHECK(m.closeCode == WS_CLOSE_NO_STATUS);
}

TEST_CASE("WebSocket: protocol errors")
{
	struct Case {
		std::string bytes;
		int code;
	};
	std::string unmasked("\x81\x02hi", 4);
	std::string rsv = clientFrame(WS_OP_TEXT, "hi");
	rsv[0] = (char)(rsv[0] | 0x40);
	std::string longPing = clientFrame(WS_OP_PING, std::string(126, 'p'));
	std::string fragPing = clientFrame(WS_OP_PING, "p", false);
	std::string badCont = clientFrame(WS_OP_CONTINUATION, "x");
	std::string twoStarts = clientFrame(WS_OP_TEXT, "a", false) + clientFrame(WS_OP_TEXT, "b");
	std::string binary = clientFrame(WS_OP_BINARY, "b");
	std::string badUtf8 = clientFrame(WS_OP_TEXT, "\xc3\x28");
	std::string splitUtf8 = clientFrame(WS_OP_TEXT, "\xc3", false) + clientFrame(WS_OP_CONTINUATION, "\xa4");
	std::string tooBig = clientFrame(WS_OP_TEXT, std::string(65, 'x'));
	std::string tooBigFrag = clientFrame(WS_OP_TEXT, std::string(40, 'x'), false) +
		clientFrame(WS_OP_CONTINUATION, std::string(40, 'x'));
	std::string close1 = clientFrame(WS_OP_CLOSE, "x");
	std::string close1005 = clientFrame(WS_OP_CLOSE, std::string("\x03\xed", 2));
	std::string opcode3 = clientFrame(3, "x");
	std::string notShortest = clientFrame(WS_OP_TEXT, "hi");
	notShortest = std::string("\x81\xfe\x00\x02", 4) + notShortest.substr(2);
	Case cases[] = {
		{ unmasked, WS_CLOSE_PROTOCOL }, { rsv, WS_CLOSE_PROTOCOL }, { longPing, WS_CLOSE_PROTOCOL },
		{ fragPing, WS_CLOSE_PROTOCOL }, { badCont, WS_CLOSE_PROTOCOL }, { twoStarts, WS_CLOSE_PROTOCOL },
		{ binary, WS_CLOSE_UNSUPPORTED }, { badUtf8, WS_CLOSE_INVALID_DATA },
		{ tooBig, WS_CLOSE_TOO_BIG }, { tooBigFrag, WS_CLOSE_TOO_BIG }, { close1, WS_CLOSE_PROTOCOL },
		{ close1005, WS_CLOSE_PROTOCOL }, { opcode3, WS_CLOSE_PROTOCOL },
		{ notShortest, WS_CLOSE_PROTOCOL }
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		INFO("case " << i);
		WsFrameParser p(64);
		WsMessage m;
		p.feed(cases[i].bytes.data(), cases[i].bytes.size());
		WsParseStatus st;
		do
			st = p.next(m);
		while (st == WS_MESSAGE);
		CHECK(st == WS_ERROR);
		CHECK(p.errorCode() == cases[i].code);
		CHECK(p.next(m) == WS_ERROR);   // stays failed
	}
	// a character split over two fragments is valid
	WsFrameParser ok(64);
	WsMessage m;
	ok.feed(splitUtf8.data(), splitUtf8.size());
	REQUIRE(ok.next(m) == WS_MESSAGE);
	CHECK(m.payload == "\xc3\xa4");
}
