// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestCache.h.

#include "RestCache.h"
#include "RestHash.h"
#include <algorithm>

namespace rest {

namespace {

// Percent-encodes everything except unreserved characters (RFC 3986),
// so '&', '=', '?' and '#' in names and values cannot collide.
std::string encode(const std::string &s)
{
	static const char HEX[] = "0123456789ABCDEF";
	std::string out;
	out.reserve(s.size());
	for (size_t i = 0; i < s.size(); i++) {
		unsigned char c = (unsigned char)s[i];
		if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
			c == '-' || c == '.' || c == '_' || c == '~') {
			out += (char)c;
		}
		else {
			out += '%';
			out += HEX[c >> 4];
			out += HEX[c & 15];
		}
	}
	return out;
}

bool hasName(const ParamList &params, const std::string &name)
{
	for (size_t i = 0; i < params.size(); i++) {
		if (params[i].first == name)
			return true;
	}
	return false;
}

std::string trim(const std::string &s)
{
	size_t b = s.find_first_not_of(" \t");
	if (b == std::string::npos)
		return std::string();
	size_t e = s.find_last_not_of(" \t");
	return s.substr(b, e - b + 1);
}

// Built by hand like JsonWriter::value(long long): printf support for
// long long differs between bcc32, MSVC and g++.
std::string decimal(long long v)
{
	unsigned long long u = v < 0 ? (unsigned long long)(-(v + 1)) + 1 : (unsigned long long)v;
	char buf[24];
	int n = 0;
	do {
		buf[n++] = (char)('0' + (int)(u % 10));
		u /= 10;
	} while (u);
	std::string s;
	if (v < 0)
		s += '-';
	while (n)
		s += buf[--n];
	return s;
}

// Fixed overhead per entry: list node, map node, string headers.
const size_t ENTRY_OVERHEAD = 128;

} // namespace

std::string cacheKey(const std::string &path, const ParamList &params, const ParamList &defaults,
	const std::string &role)
{
	ParamList all(params);
	for (size_t i = 0; i < defaults.size(); i++) {
		if (!hasName(params, defaults[i].first))
			all.push_back(defaults[i]);
	}
	std::sort(all.begin(), all.end());
	std::string key = encode(path);
	for (size_t i = 0; i < all.size(); i++) {
		key += i ? '&' : '?';
		key += encode(all[i].first);
		key += '=';
		key += encode(all[i].second);
	}
	key += '#';
	key += encode(role);
	return key;
}

std::string makeEtag(long long version, const std::string &key, long long second)
{
	std::string tag = "\"v";
	tag += decimal(version);
	tag += '-';
	tag += toHex(sha256(key)).substr(0, 16);
	if (second >= 0) {
		tag += '-';
		tag += decimal(second);
	}
	tag += '"';
	return tag;
}

bool etagMatches(const std::string &ifNoneMatch, const std::string &etag)
{
	std::string want = etag;
	if (want.compare(0, 2, "W/") == 0)
		want.erase(0, 2);
	size_t pos = 0;
	while (pos <= ifNoneMatch.size()) {
		size_t comma = ifNoneMatch.find(',', pos);
		if (comma == std::string::npos)
			comma = ifNoneMatch.size();
		std::string item = trim(ifNoneMatch.substr(pos, comma - pos));
		if (item == "*")
			return true;
		if (item.compare(0, 2, "W/") == 0)
			item.erase(0, 2);
		if (!item.empty() && item == want)
			return true;
		pos = comma + 1;
	}
	return false;
}

ResponseCache::ResponseCache(size_t maxBytes) : maxBytes_(maxBytes), bytes_(0)
{
}

size_t ResponseCache::entrySize(const std::string &key, const CachedResponse &value)
{
	return key.size() + value.etag.size() + value.body.size() + ENTRY_OVERHEAD;
}

bool ResponseCache::get(const std::string &key, CachedResponse &out)
{
	Map::iterator it = map_.find(key);
	if (it == map_.end()) {
		stats_.misses++;
		return false;
	}
	lru_.splice(lru_.begin(), lru_, it->second.lru);
	out = it->second.value;
	stats_.hits++;
	return true;
}

void ResponseCache::erase(Map::iterator it)
{
	bytes_ -= it->second.size;
	lru_.erase(it->second.lru);
	map_.erase(it);
}

void ResponseCache::put(const std::string &key, const CachedResponse &value)
{
	Map::iterator old = map_.find(key);
	if (old != map_.end())
		erase(old);
	size_t size = entrySize(key, value);
	if (size > maxBytes_) {
		stats_.rejected++;
		return;
	}
	lru_.push_front(key);
	Slot &slot = map_[key];
	slot.value = value;
	slot.lru = lru_.begin();
	slot.size = size;
	bytes_ += size;
	stats_.stores++;
	evict();
}

void ResponseCache::evict()
{
	while (bytes_ > maxBytes_ && !lru_.empty()) {
		Map::iterator it = map_.find(lru_.back());
		erase(it);
		stats_.evictions++;
	}
}

void ResponseCache::clear()
{
	map_.clear();
	lru_.clear();
	bytes_ = 0;
}

void ResponseCache::setMaxBytes(size_t maxBytes)
{
	maxBytes_ = maxBytes;
	evict();
}

CacheStats ResponseCache::stats() const
{
	CacheStats s = stats_;
	s.entries = map_.size();
	s.bytes = bytes_;
	return s;
}

} // namespace rest
