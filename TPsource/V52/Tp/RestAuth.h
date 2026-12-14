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

// REST API: roles, API keys and rate limiting (requirements section 4.1,
// V-AUT-1..3, V-SEC-2, V-SEC-4). Pure unit, C++03. Time is passed in by
// the caller, so the logic is testable without a clock.
// Tested in Tests/rest/RestAuthTest.cpp.

#ifndef RESTAUTH_DEFINED
#define RESTAUTH_DEFINED

#include <string>
#include <vector>
#include <map>
#include "RestHttp.h"

namespace rest {

// Role bits. A role set is a bitwise OR of these.
enum Role {
	ROLE_PUBLIC = 1,
	ROLE_COMMENTATOR = 2,
	ROLE_SAFETY = 4,
	ROLE_OPERATIONS = 8,
	ROLE_ENTRY = 16
};
typedef unsigned int RoleSet;
const RoleSet ROLES_ALL = ROLE_PUBLIC | ROLE_COMMENTATOR | ROLE_SAFETY | ROLE_OPERATIONS | ROLE_ENTRY;
// Roles that always need a key unless explicitly allowed (V-AUT-3).
const RoleSet ROLES_PRIVILEGED = ROLE_SAFETY | ROLE_OPERATIONS | ROLE_ENTRY;

// Adds the roles a role includes (section 4.1): safety includes
// commentator, commentator includes public. operations and entry include
// nothing else; entry has no read rights of its own.
RoleSet expandRoles(RoleSet r);

// "public, commentator" -> bits. Returns false on an unknown name.
bool parseRoles(const std::string &text, RoleSet &out);
// Bits -> "public,commentator" in a fixed order.
std::string formatRoles(RoleSet r);

#pragma pack(push, 8)

struct ApiKey {
	std::string clientId;
	std::string description;
	std::string sha256Hex;          // lower-case hex of SHA-256(key)
	RoleSet roles;
	std::vector<std::string> allowedIps;  // empty = any address
	long long expiresAt;            // seconds since 1970 UTC; 0 = never
	// Data entry (V-SYO-12, decision 152): the operations this key may use,
	// empty = every operation of entry.operations, and the force right
	// (entry:force in the requirements).
	std::vector<std::string> entryOps;
	bool entryForce;
	ApiKey() : roles(0), expiresAt(0), entryForce(false) {}
};

struct AuthSettings {
	bool enabled;                   // auth.mode = on
	RoleSet anonymousRoles;         // auth.anonymous_roles
	std::vector<ApiKey> keys;
	AuthSettings() : enabled(true), anonymousRoles(ROLE_PUBLIC | ROLE_COMMENTATOR) {}
};

enum AuthOutcome {
	AUTH_OK = 0,
	AUTH_ANONYMOUS = 1,       // no key given; anonymous roles apply
	AUTH_INVALID_KEY = 2,     // 401 invalid_key
	AUTH_EXPIRED_KEY = 3,     // 401 expired_key
	AUTH_IP_NOT_ALLOWED = 4   // 403 ip_not_allowed
};

struct AuthResult {
	AuthOutcome outcome;
	RoleSet roles;            // expanded effective roles
	std::string clientId;     // empty for anonymous
	std::vector<std::string> entryOps;   // the key's entry_ops (empty = no limit)
	bool entryForce;                     // the key's entry_force
	AuthResult() : outcome(AUTH_ANONYMOUS), roles(0), entryForce(false) {}
	bool failed() const { return outcome >= AUTH_INVALID_KEY; }
	// HTTP status and error code for a failed result.
	int status() const;
	const char *errorCode() const;
};

// Extracts the key from "Authorization: Bearer <key>" or "X-Api-Key"
// (V-AUT-2); with allowQueryKey also from "?key=" (WebSocket only).
// Returns false if no key was given.
bool extractKey(const HttpRequest &req, bool allowQueryKey, std::string &key);

// Authenticates one request. clientAddr is the address from
// clientAddress() (V-SEC-5), now is seconds since 1970 UTC.
// A key that is given but wrong is always a failure, also when auth is
// off, so that a misconfigured client notices it. All configured keys
// are compared, so the time does not reveal which one matched.
AuthResult authenticate(const AuthSettings &s, const HttpRequest &req, bool allowQueryKey,
	const std::string &clientAddr, long long now);

// Fixed-window request counter per client (V-SEC-2). The client is the
// key's client id, or "ip:" + address for anonymous requests.
class RateLimiter {
public:
	explicit RateLimiter(unsigned int perMinute);
	void setLimit(unsigned int perMinute) { limit_ = perMinute; }
	// Counts one request at nowMs. Returns true if it is allowed; else
	// retryAfterS is set to the seconds until the window resets.
	bool allow(const std::string &client, long long nowMs, int &retryAfterS);
	// True if the client has used up its window at nowMs (nothing counted);
	// retryAfterS is then set as in allow().
	bool exhausted(const std::string &client, long long nowMs, int &retryAfterS) const;
	// Removes clients idle for more than one window.
	void prune(long long nowMs);
	size_t size() const { return windows_.size(); }
private:
	struct Window {
		long long start;
		unsigned int count;
	};
	unsigned int limit_;
	std::map<std::string, Window> windows_;
};

#pragma pack(pop)

} // namespace rest

#endif
