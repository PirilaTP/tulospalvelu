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

// REST API: response cache (V-VM-7..V-VM-10). The key is the path, the
// normalised query (sorted, defaults filled in) and the role level; the
// ETag is the read model version and a hash of the key, plus the second
// for responses with clock-dependent fields (V-VM-8). If-None-Match is
// answered from the ETag alone, without building anything. The cache is
// bounded by bytes (cache.max_bytes) and drops the least recently used
// responses first (V-VM-9). Not thread safe: the adapter holds a short
// lock around get and put; bodies are copied out. Pure unit, C++03.
// Tested in Tests/rest/RestCacheTest.cpp.

#ifndef RESTCACHE_DEFINED
#define RESTCACHE_DEFINED

#include <list>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace rest {

// Fixed layout for all structures here: tputil.h sets 1-byte packing for
// bcc32 in the adapters that include this header (V-ARK-9).
#pragma pack(push, 8)

typedef std::vector<std::pair<std::string, std::string> > ParamList;

// Cache key: "path?a=1&b=2#role". Parameters are sorted by name (then by
// value for repeated names), defaults are added for missing names, and a
// parameter given with its default value is the same key as an absent
// one. Names and values are percent-encoded so that the separators
// cannot collide.
std::string cacheKey(const std::string &path, const ParamList &params, const ParamList &defaults,
	const std::string &role);

// Strong ETag: "\"v{version}-{16 hex of sha256(key)}\"", with "-{second}"
// appended when second >= 0 (clock-dependent responses, V-VM-8).
std::string makeEtag(long long version, const std::string &key, long long second);

// True if an If-None-Match header value matches the ETag: "*", or any
// entry of the comma separated list, weak (W/) or strong (RFC 9110
// 13.1.2, weak comparison).
bool etagMatches(const std::string &ifNoneMatch, const std::string &etag);

struct CachedResponse {
	std::string etag;
	std::string body;
	long long version;          // read model version the body was built from
	CachedResponse() : version(0) {}
};

struct CacheStats {
	unsigned long hits;
	unsigned long misses;
	unsigned long stores;
	unsigned long evictions;
	unsigned long rejected;     // larger than max bytes, not stored
	size_t entries;
	size_t bytes;
	CacheStats() : hits(0), misses(0), stores(0), evictions(0), rejected(0), entries(0), bytes(0) {}
};

class ResponseCache {
public:
	explicit ResponseCache(size_t maxBytes);

	// Copies the entry out and marks it recently used. Counts a hit or a
	// miss.
	bool get(const std::string &key, CachedResponse &out);
	// Stores or replaces the entry, then evicts least recently used
	// entries until the size is within the limit. An entry alone larger
	// than the limit is not stored.
	void put(const std::string &key, const CachedResponse &value);
	// Removes all entries (stage change, V-VM-16). Statistics are kept.
	void clear();
	void setMaxBytes(size_t maxBytes);

	size_t maxBytes() const { return maxBytes_; }
	CacheStats stats() const;

	// Bytes accounted for one entry: key, ETag, body and a fixed overhead
	// for the containers.
	static size_t entrySize(const std::string &key, const CachedResponse &value);

private:
	typedef std::list<std::string> LruList;   // front = most recently used
	struct Slot {
		CachedResponse value;
		LruList::iterator lru;
		size_t size;
	};
	typedef std::map<std::string, Slot> Map;

	void evict();
	void erase(Map::iterator it);

	Map map_;
	LruList lru_;
	size_t maxBytes_;
	size_t bytes_;
	CacheStats stats_;
};

#pragma pack(pop)

} // namespace rest

#endif
