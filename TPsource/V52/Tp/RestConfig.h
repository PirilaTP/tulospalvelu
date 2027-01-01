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

// REST API: own configuration file restapi.xml (V-KONF-1..4). The file is
// UTF-8 XML; every section is one element whose settings are attributes,
// and API keys are <key> child elements of <auth>. Missing values take the
// defaults of V-KONF-2. Unknown elements or attributes and invalid values
// reject the whole file, so the previous values stay in force (V-KONF-3).
// Example: doc/api/deploy/restapi.xml. The application's own XML reader
// (tputilv2/xmlparser.cpp) is not used: it is not a pure unit and has an
// open finding (H-057). Pure unit, C++03. Tested in
// Tests/rest/RestConfigTest.cpp.

#ifndef RESTCONFIG_DEFINED
#define RESTCONFIG_DEFINED

#include <string>
#include <vector>
#include "RestAuth.h"

namespace rest {

#pragma pack(push, 8)

struct ServerConfig {
	int port;
	std::string bindAddress;
	int maxConnections;
	int maxRequestBytes;
	std::vector<std::string> corsOrigins;
	std::string publicBaseUrl;
	std::vector<std::string> trustedProxies;
};

struct DocsConfig {
	bool isPublic;
	bool publicDetails;
};

struct AuthConfig {
	bool enabled;                    // mode on/off
	RoleSet anonymousRoles;
	// Lets anonymous_roles contain safety, operations or entry
	// ("ellei niita ole erikseen sallittu", V-AUT-3).
	bool allowAnonymousPrivileged;
	std::vector<ApiKey> keys;
};

struct VisibilityConfig {
	int commentatorMinLevel;
	bool allowBirthYear;
};

struct WebSocketConfig {
	int maxClients;
	int pingIntervalS;
	int maxQueue;
};

struct SafetyConfig {
	int maxTimeMin;
	double leaderFactor;
	int startGraceMin;
	int staleS;
};

struct EntryConfig {
	bool enabled;
	bool allowForce;
	std::vector<std::string> operations;  // dns, start_time, badge, penalties, runner, penalty_laps
	int maxStaleS;
	// entry.source (decision 147): replica = the API computer holds a copy
	// of the main computer's data and checks the link (V-VKA-1..4);
	// primary = the API runs on the main computer itself.
	bool primary;
	std::string auditFile;      // V-SYO-8, decision 150; "" = memory only
	long auditMaxBytes;         // size limit; the old file is kept as <file>.1
	// entry.retries and entry.ack_timeout_s are accepted and ignored: the
	// answer does not wait for the main computer (K31).
};

struct CacheConfig {
	long maxBytes;
	int rebuildMinIntervalMs;
	int staleMaxMs;
	int snapshotIntervalMs;
};

struct DocumentsConfig {
	std::string htmlFormatFile;   // empty = application settings
	std::string pdfFormatFile;
	std::string pdfPrinter;
	std::string tempDir;
	int queueMax;
	int timeoutS;
	int minIntervalHtmlS;
	int minIntervalPdfS;
	int iofMinIntervalS;
	int staleMaxS;
	int formatCheckIntervalS;
	int prewarmMinutes;
	int prewarmMax;
	long cacheMaxBytes;
	bool diskCache;
};

// Request log (review of #113, finding 5). file empty = no log file.
struct LogConfig {
	std::string file;           // path; ASCII only
	int maxBytes;               // size limit; the old file is kept as <file>.1
	int maxTarget;              // longest request target written to the log
	int maxRejectLinesPerMin;   // 4xx request lines per minute; the rest are counted
};

struct RestConfig {
	ServerConfig server;
	DocsConfig docs;
	AuthConfig auth;
	VisibilityConfig visibility;
	int eventsBufferSize;
	WebSocketConfig websocket;
	SafetyConfig safety;
	int estimateMinSamples;
	EntryConfig entry;
	int rateLimitPerMinPerKey;
	CacheConfig cache;
	DocumentsConfig documents;
	LogConfig log;

	RestConfig();  // all defaults of V-KONF-2

	// Settings for authenticate().
	AuthSettings authSettings() const;
	// Effective values as "section.name = value" lines for the start-up
	// log and GET /api/v1/admin/config (V-KONF-2, V-KONF-4). Key hashes
	// are never included.
	std::vector<std::string> describe() const;
	// Text for a start-up warning when the API is open to other machines
	// (K33): it listens on an address other than loopback and requests
	// without a key get more than the role public, or authentication is
	// off. Empty when the settings are safe.
	std::string exposureWarning() const;
};

// True for 127.x.x.x, "localhost" and "::1".
bool isLoopbackAddress(const std::string &address);

// Settings that a reload of the file cannot change in a running program
// (V-KONF-3, V-AUT-4): the listening address and port, and the sizes and
// intervals that the event log, the read models and the document worker
// take at the start. Returns "section.name" of each one whose value differs
// between running and loaded; the new value takes effect at the next start.
// Keys, roles, visibility, rate limits, CORS, entry, safety, WebSocket and
// log settings take effect at once.
std::vector<std::string> settingsNeedingRestart(const RestConfig &running, const RestConfig &loaded);

#pragma pack(pop)

// Parses restapi.xml text into cfg (starting from defaults). On failure
// returns false and errors lists every problem found ("line 12: ...");
// cfg is then unspecified and must not be used.
bool parseRestConfig(const std::string &xml, RestConfig &cfg, std::vector<std::string> &errors);

// Seconds since 1970 UTC for "2026-12-31", "2026-12-31T23:59:59Z" or
// "2026-12-31T23:59:59+02:00". A date alone means the end of that day
// (23:59:59) in the local time of the API machine, daylight saving time
// included. Returns false on a malformed value.
bool parseIsoTime(const std::string &text, long long &out);

} // namespace rest

#endif
