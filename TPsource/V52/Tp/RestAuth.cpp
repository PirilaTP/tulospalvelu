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

#include "RestAuth.h"
#include "RestHash.h"

namespace rest {

RoleSet expandRoles(RoleSet r)
{
	if (r & ROLE_SAFETY)
		r |= ROLE_COMMENTATOR;
	if (r & ROLE_COMMENTATOR)
		r |= ROLE_PUBLIC;
	return r;
}

static const struct { RoleSet bit; const char *name; } ROLE_NAMES[] = {
	{ ROLE_PUBLIC, "public" },
	{ ROLE_COMMENTATOR, "commentator" },
	{ ROLE_SAFETY, "safety" },
	{ ROLE_OPERATIONS, "operations" },
	{ ROLE_ENTRY, "entry" }
};
static const int ROLE_NAME_COUNT = 5;

bool parseRoles(const std::string &text, RoleSet &out)
{
	out = 0;
	size_t pos = 0;
	while (pos <= text.size()) {
		size_t comma = text.find(',', pos);
		if (comma == std::string::npos)
			comma = text.size();
		std::string name = text.substr(pos, comma - pos);
		size_t b = name.find_first_not_of(" \t");
		size_t e = name.find_last_not_of(" \t");
		name = b == std::string::npos ? std::string() : name.substr(b, e - b + 1);
		if (!name.empty()) {
			bool found = false;
			for (int i = 0; i < ROLE_NAME_COUNT; i++)
				if (name == ROLE_NAMES[i].name) {
					out |= ROLE_NAMES[i].bit;
					found = true;
				}
			if (!found)
				return false;
		}
		pos = comma + 1;
	}
	return true;
}

std::string formatRoles(RoleSet r)
{
	std::string out;
	for (int i = 0; i < ROLE_NAME_COUNT; i++)
		if (r & ROLE_NAMES[i].bit) {
			if (!out.empty())
				out += ',';
			out += ROLE_NAMES[i].name;
		}
	return out;
}

int AuthResult::status() const
{
	switch (outcome) {
		case AUTH_INVALID_KEY:
		case AUTH_EXPIRED_KEY:
			return 401;
		case AUTH_IP_NOT_ALLOWED:
			return 403;
		default:
			return 200;
	}
}

const char *AuthResult::errorCode() const
{
	switch (outcome) {
		case AUTH_INVALID_KEY: return "invalid_key";
		case AUTH_EXPIRED_KEY: return "expired_key";
		case AUTH_IP_NOT_ALLOWED: return "ip_not_allowed";
		default: return "";
	}
}

bool extractKey(const HttpRequest &req, bool allowQueryKey, std::string &key)
{
	const std::string *auth = req.header("Authorization");
	if (auth && auth->size() > 7 && equalsIgnoreCase(auth->substr(0, 7), "Bearer ")) {
		key = auth->substr(7);
		size_t b = key.find_first_not_of(' ');
		key = b == std::string::npos ? std::string() : key.substr(b);
		return true;
	}
	const std::string *x = req.header("X-Api-Key");
	if (x) {
		key = *x;
		return true;
	}
	if (allowQueryKey) {
		const std::string *q = req.param("key");
		if (q) {
			key = *q;
			return true;
		}
	}
	return false;
}

AuthResult authenticate(const AuthSettings &s, const HttpRequest &req, bool allowQueryKey,
	const std::string &clientAddr, long long now)
{
	AuthResult res;
	std::string key;
	if (!extractKey(req, allowQueryKey, key)) {
		res.outcome = AUTH_ANONYMOUS;
		res.roles = expandRoles(s.anonymousRoles);
		return res;
	}

	std::string hash = toHex(sha256(key));
	int match = -1;
	for (size_t i = 0; i < s.keys.size(); i++)
		if (constantTimeEquals(hash, s.keys[i].sha256Hex) && match < 0)
			match = (int)i;

	if (match < 0 || key.empty()) {
		res.outcome = AUTH_INVALID_KEY;
		return res;
	}
	const ApiKey &k = s.keys[match];
	if (k.expiresAt != 0 && now >= k.expiresAt) {
		res.outcome = AUTH_EXPIRED_KEY;
		res.clientId = k.clientId;
		return res;
	}
	if (!k.allowedIps.empty()) {
		bool ok = false;
		for (size_t i = 0; i < k.allowedIps.size(); i++)
			if (k.allowedIps[i] == clientAddr)
				ok = true;
		if (!ok) {
			res.outcome = AUTH_IP_NOT_ALLOWED;
			res.clientId = k.clientId;
			return res;
		}
	}
	res.outcome = AUTH_OK;
	res.clientId = k.clientId;
	res.entryOps = k.entryOps;
	res.entryForce = k.entryForce;
	// With auth off every request already has the anonymous roles; a
	// valid key adds its own.
	res.roles = expandRoles(k.roles | (s.enabled ? 0 : s.anonymousRoles));
	return res;
}

RateLimiter::RateLimiter(unsigned int perMinute)
	: limit_(perMinute)
{
}

bool RateLimiter::allow(const std::string &client, long long nowMs, int &retryAfterS)
{
	retryAfterS = 0;
	if (limit_ == 0)
		return true;
	Window &w = windows_[client];
	if (w.count == 0 || nowMs - w.start >= 60000 || nowMs < w.start) {
		w.start = nowMs;
		w.count = 0;
	}
	if (w.count >= limit_) {
		long long left = 60000 - (nowMs - w.start);
		retryAfterS = (int)((left + 999) / 1000);
		if (retryAfterS < 1)
			retryAfterS = 1;
		return false;
	}
	w.count++;
	return true;
}

bool RateLimiter::exhausted(const std::string &client, long long nowMs, int &retryAfterS) const
{
	retryAfterS = 0;
	if (limit_ == 0)
		return false;
	std::map<std::string, Window>::const_iterator it = windows_.find(client);
	if (it == windows_.end())
		return false;
	const Window &w = it->second;
	if (w.count < limit_ || nowMs - w.start >= 60000 || nowMs < w.start)
		return false;
	long long left = 60000 - (nowMs - w.start);
	retryAfterS = (int)((left + 999) / 1000);
	if (retryAfterS < 1)
		retryAfterS = 1;
	return true;
}

void RateLimiter::prune(long long nowMs)
{
	std::map<std::string, Window>::iterator it = windows_.begin();
	while (it != windows_.end()) {
		if (nowMs - it->second.start >= 120000) {
			std::map<std::string, Window>::iterator dead = it++;
			windows_.erase(dead);
		}
		else
			++it;
	}
}

} // namespace rest
