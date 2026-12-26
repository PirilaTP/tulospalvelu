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

// SHA-1 follows RFC 3174 / FIPS 180-4, SHA-256 follows FIPS 180-4.
// All arithmetic is done on 32-bit unsigned values; the typedef below
// fails to compile if unsigned int is not 32 bits wide.

#include "RestHash.h"

namespace rest {

typedef unsigned int u32;
typedef char u32_is_32_bits[sizeof(u32) == 4 ? 1 : -1];

static u32 rotl(u32 x, int n) { return (x << n) | (x >> (32 - n)); }
static u32 rotr(u32 x, int n) { return (x >> n) | (x << (32 - n)); }

// Appends the Merkle-Damgard padding: 0x80, zeros, 64-bit big-endian bit
// length. Both hashes use the same 64-byte block padding.
static std::string padMessage(const std::string &data)
{
	std::string m(data);
	unsigned long long bits = (unsigned long long)data.size() * 8;
	m += (char)0x80;
	while (m.size() % 64 != 56)
		m += (char)0;
	for (int i = 7; i >= 0; i--)
		m += (char)((bits >> (8 * i)) & 0xff);
	return m;
}

static u32 be32(const std::string &m, size_t pos)
{
	return ((u32)(unsigned char)m[pos] << 24) | ((u32)(unsigned char)m[pos + 1] << 16) |
		((u32)(unsigned char)m[pos + 2] << 8) | (u32)(unsigned char)m[pos + 3];
}

static void putBe32(std::string &out, u32 v)
{
	out += (char)((v >> 24) & 0xff);
	out += (char)((v >> 16) & 0xff);
	out += (char)((v >> 8) & 0xff);
	out += (char)(v & 0xff);
}

std::string sha1(const std::string &data)
{
	u32 h[5] = { 0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u };
	std::string m = padMessage(data);
	u32 w[80];

	for (size_t blk = 0; blk < m.size(); blk += 64) {
		for (int t = 0; t < 16; t++)
			w[t] = be32(m, blk + 4 * t);
		for (int t = 16; t < 80; t++)
			w[t] = rotl(w[t - 3] ^ w[t - 8] ^ w[t - 14] ^ w[t - 16], 1);
		u32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
		for (int t = 0; t < 80; t++) {
			u32 f, k;
			if (t < 20) { f = (b & c) | (~b & d); k = 0x5A827999u; }
			else if (t < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1u; }
			else if (t < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; }
			else { f = b ^ c ^ d; k = 0xCA62C1D6u; }
			u32 tmp = rotl(a, 5) + f + e + k + w[t];
			e = d; d = c; c = rotl(b, 30); b = a; a = tmp;
		}
		h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
	}
	std::string out;
	for (int i = 0; i < 5; i++)
		putBe32(out, h[i]);
	return out;
}

static const u32 K256[64] = {
	0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
	0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
	0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
	0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
	0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
	0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
	0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
	0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

std::string sha256(const std::string &data)
{
	u32 h[8] = { 0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
		0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u };
	std::string m = padMessage(data);
	u32 w[64];

	for (size_t blk = 0; blk < m.size(); blk += 64) {
		for (int t = 0; t < 16; t++)
			w[t] = be32(m, blk + 4 * t);
		for (int t = 16; t < 64; t++) {
			u32 s0 = rotr(w[t - 15], 7) ^ rotr(w[t - 15], 18) ^ (w[t - 15] >> 3);
			u32 s1 = rotr(w[t - 2], 17) ^ rotr(w[t - 2], 19) ^ (w[t - 2] >> 10);
			w[t] = w[t - 16] + s0 + w[t - 7] + s1;
		}
		u32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
		for (int t = 0; t < 64; t++) {
			u32 S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
			u32 ch = (e & f) ^ (~e & g);
			u32 t1 = hh + S1 + ch + K256[t] + w[t];
			u32 S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
			u32 mj = (a & b) ^ (a & c) ^ (b & c);
			u32 t2 = S0 + mj;
			hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
		}
		h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
	}
	std::string out;
	for (int i = 0; i < 8; i++)
		putBe32(out, h[i]);
	return out;
}

std::string toHex(const std::string &raw)
{
	static const char digits[] = "0123456789abcdef";
	std::string out;
	for (size_t i = 0; i < raw.size(); i++) {
		unsigned char c = (unsigned char)raw[i];
		out += digits[c >> 4];
		out += digits[c & 0x0f];
	}
	return out;
}

static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string base64Encode(const std::string &raw)
{
	std::string out;
	size_t i = 0;
	for (; i + 2 < raw.size(); i += 3) {
		u32 v = ((u32)(unsigned char)raw[i] << 16) | ((u32)(unsigned char)raw[i + 1] << 8) |
			(u32)(unsigned char)raw[i + 2];
		out += B64[(v >> 18) & 63];
		out += B64[(v >> 12) & 63];
		out += B64[(v >> 6) & 63];
		out += B64[v & 63];
	}
	size_t rest = raw.size() - i;
	if (rest == 1) {
		u32 v = (u32)(unsigned char)raw[i] << 16;
		out += B64[(v >> 18) & 63];
		out += B64[(v >> 12) & 63];
		out += "==";
	}
	else if (rest == 2) {
		u32 v = ((u32)(unsigned char)raw[i] << 16) | ((u32)(unsigned char)raw[i + 1] << 8);
		out += B64[(v >> 18) & 63];
		out += B64[(v >> 12) & 63];
		out += B64[(v >> 6) & 63];
		out += '=';
	}
	return out;
}

static int b64Value(char c)
{
	if (c >= 'A' && c <= 'Z') return c - 'A';
	if (c >= 'a' && c <= 'z') return c - 'a' + 26;
	if (c >= '0' && c <= '9') return c - '0' + 52;
	if (c == '+') return 62;
	if (c == '/') return 63;
	return -1;
}

bool base64Decode(const std::string &text, std::string &out)
{
	out.clear();
	if (text.size() % 4 != 0)
		return false;
	for (size_t i = 0; i < text.size(); i += 4) {
		bool last = (i + 4 == text.size());
		int v[4];
		int pad = 0;
		for (int j = 0; j < 4; j++) {
			char c = text[i + j];
			if (c == '=' && last && j >= 2) {
				v[j] = 0;
				pad++;
				continue;
			}
			if (pad > 0)
				return false;
			v[j] = b64Value(c);
			if (v[j] < 0)
				return false;
		}
		u32 n = ((u32)v[0] << 18) | ((u32)v[1] << 12) | ((u32)v[2] << 6) | (u32)v[3];
		out += (char)((n >> 16) & 0xff);
		if (pad < 2)
			out += (char)((n >> 8) & 0xff);
		if (pad < 1)
			out += (char)(n & 0xff);
	}
	return true;
}

std::string websocketAccept(const std::string &key)
{
	return base64Encode(sha1(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"));
}

bool constantTimeEquals(const std::string &a, const std::string &b)
{
	if (a.size() != b.size())
		return false;
	unsigned char diff = 0;
	for (size_t i = 0; i < a.size(); i++)
		diff |= (unsigned char)(a[i] ^ b[i]);
	return diff == 0;
}

} // namespace rest
