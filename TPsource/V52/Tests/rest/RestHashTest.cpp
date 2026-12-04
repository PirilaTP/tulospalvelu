// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestHash.h.

// Standard test vectors: SHA-1 RFC 3174 / FIPS 180-4, SHA-256 FIPS 180-4
// (NIST examples), Base64 RFC 4648 section 10, WebSocket RFC 6455 1.3.

#include "doctest.h"
#include "RestHash.h"

using namespace rest;

TEST_CASE("sha1 test vectors") {
	CHECK(toHex(sha1("abc")) == "a9993e364706816aba3e25717850c26c9cd0d89d");
	CHECK(toHex(sha1("")) == "da39a3ee5e6b4b0d3255bfef95601890afd80709");
	CHECK(toHex(sha1("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")) ==
		"84983e441c3bd26ebaae4aa1f95129e5e54670f1");
	CHECK(toHex(sha1(std::string(1000000, 'a'))) == "34aa973cd4c4daa4f61eeb2bdbad27316534016f");
}

TEST_CASE("sha256 test vectors") {
	CHECK(toHex(sha256("abc")) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
	CHECK(toHex(sha256("")) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
	CHECK(toHex(sha256("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")) ==
		"248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
	CHECK(toHex(sha256(std::string(1000000, 'a'))) ==
		"cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

TEST_CASE("sha256 padding boundaries 55, 56 and 64 bytes") {
	// Lengths around the 56-byte padding boundary take one or two blocks.
	CHECK(toHex(sha256(std::string(55, 'a'))) == "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318");
	CHECK(toHex(sha256(std::string(56, 'a'))) == "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a");
	CHECK(toHex(sha256(std::string(64, 'a'))) == "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb");
}

TEST_CASE("base64 RFC 4648 vectors") {
	const char *plain[] = { "", "f", "fo", "foo", "foob", "fooba", "foobar" };
	const char *coded[] = { "", "Zg==", "Zm8=", "Zm9v", "Zm9vYg==", "Zm9vYmE=", "Zm9vYmFy" };
	for (int i = 0; i < 7; i++) {
		CHECK(base64Encode(plain[i]) == coded[i]);
		std::string back;
		CHECK(base64Decode(coded[i], back));
		CHECK(back == plain[i]);
	}
}

TEST_CASE("base64 decode rejects malformed input") {
	std::string out;
	CHECK_FALSE(base64Decode("Zg=", out));     // length
	CHECK_FALSE(base64Decode("Z===", out));    // too much padding
	CHECK_FALSE(base64Decode("Zg==Zg==", out)); // padding before the end
	CHECK_FALSE(base64Decode("Zm9*", out));    // bad character
	CHECK(base64Decode(base64Encode(std::string("\0\xff\x80", 3)), out));
	CHECK(out == std::string("\0\xff\x80", 3));
}

TEST_CASE("websocket accept key RFC 6455") {
	CHECK(websocketAccept("dGhlIHNhbXBsZSBub25jZQ==") == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=");
}

TEST_CASE("constant time compare") {
	CHECK(constantTimeEquals("abc", "abc"));
	CHECK_FALSE(constantTimeEquals("abc", "abd"));
	CHECK_FALSE(constantTimeEquals("abc", "ab"));
	CHECK(constantTimeEquals("", ""));
}
