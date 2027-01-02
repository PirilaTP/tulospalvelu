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

// REST API: request handling pipeline, independent of sockets and of the
// competition data (V-ARK-5: common routing and role layer). Order for
// every request: route (404/405) -> client address (V-SEC-5) ->
// authentication (401/403, V-AUT) -> rate limit (429, V-SEC-2) -> role
// check (403) -> handler. The service answers the open operations itself
// (/api, /api/version, /api/health, descriptions; chapter 5.12) and asks a
// DataProvider for the competition data. Every response carries
// X-Api-Version (V-VER-3) and errors use {"error","message"} (V-API-7).
// Not thread safe: the socket layer serialises calls or keeps one
// service per thread. Pure unit, C++03. Tested in
// Tests/rest/RestServiceTest.cpp.

#ifndef RESTSERVICE_DEFINED
#define RESTSERVICE_DEFINED

#include <string>
#include <vector>
#include "RestAudit.h"
#include "RestCache.h"
#include "RestDocs.h"
#include "RestEntry.h"
#include "RestResultDocs.h"
#include "RestConfig.h"
#include "RestHttp.h"
#include "RestJson.h"
#include "RestLog.h"
#include "RestRouter.h"
#include "RestSubscribe.h"

#define REST_SERVICE_NAME "tulospalvelu-rest"
#define REST_API_VERSION "1.0.0"
#define REST_API_MAJOR "v1"
#define REST_WS_PROTOCOL "tulospalvelu.v1"

namespace rest {

#pragma pack(push, 8)

// Fixed facts about the running program (V-VER-1).
struct AppInfo {
	std::string application;   // "HkKisaWin" / "ViestiWin"
	bool relay;                // domain "relay" if true, else "individual"
	std::string appVersion;    // VERSIOKDI, e.g. "5.21"
	std::string appBuild;      // BUILD, e.g. "5.22.002/2026-07-31"
	std::string gitCommit;     // empty -> null
	bool sportident;           // built with SPORTIDENT
	long long startedAtMs;     // ms since 1970 UTC
	AppInfo() : relay(false), sportident(false), startedAtMs(0) {}
};

// Embedded description documents (V-SPEC-1, V-SPEC-2). An empty body
// means the build did not embed it; the operation then answers 503.
#define DOCS_APP_MARK "<!--tp:application-->"

struct ApiDescriptions {
	std::string openapiYaml;
	std::string openapiJson;
	std::string asyncapiYaml;
	std::string asyncapiJson;
	// The page of GET /api/docs, generated from the descriptions at build
	// time (doc/api/gen/docs.html, V-SPEC-6). The program name and version
	// replace the mark DOCS_APP_MARK. Empty: a page from the route table.
	std::string docsHtml;
	std::string openapiVersion;   // info.version
	std::string asyncapiVersion;
};

// Freshness of the data (V-API-10, V-VKA-3).
struct SourceInfo {
	std::string mode;          // "network-client"
	long long lastUpdateMs;    // 0 = nothing received yet
	SourceInfo() : mode("network-client"), lastUpdateMs(0) {}
};

// Result of a data handler.
struct HandlerResult {
	int status;                // 200, or an error status
	std::string error;         // error code when status != 200
	std::string message;
	// Set by a handler that answers with another format than the JSON
	// envelope (CSV, V-TUR-7): the body is sent as it is.
	std::string body;
	std::string contentType;
	std::string filename;       // Content-Disposition attachment, or empty
	HandlerResult() : status(200) {}
	static HandlerResult fail(int st, const char *code, const std::string &msg)
	{
		HandlerResult r;
		r.status = st;
		r.error = code;
		r.message = msg;
		return r;
	}
};

// What a data operation will be built from, decided before the envelope
// is written (V-VM-4, V-VM-7, V-VM-8).
struct PrepareResult {
	HandlerResult result;       // status != 200: answered with this error
	long long dataVersion;      // version of the read model; -1 = the
	                            // competition counter (dataVersion())
	bool cacheable;             // ETag, If-None-Match and the response cache
	bool clockDependent;        // fields change with the clock: the second
	                            // is part of the ETag (V-VM-8)
	PrepareResult() : dataVersion(-1), cacheable(false), clockDependent(false) {}
};

// Competition data, implemented by the HK and relay adapters. Called with
// the data copied to the caller's thread or under the adapter's own
// locking; the service holds no locks (V-SUO-1).
class DataProvider {
public:
	virtual ~DataProvider() {}
	// False until the initial load is complete (V-VKA-2: 503 not_ready).
	virtual bool ready() = 0;
	// Active stage, 1-based.
	virtual int stage() = 0;
	// Change counter of the whole competition (V-VM-1).
	virtual long long dataVersion() = 0;
	virtual SourceInfo source() = 0;
	// Writes the payload fields of one operation into an object that the
	// service has already opened and filled with the envelope fields.
	virtual HandlerResult handle(RouteId id, const RouteMatch &m, const HttpRequest &req,
		RoleSet roles, JsonWriter &out) = 0;
	// Optional first step of a data operation: takes the read model the
	// answer will use, so that its version goes into the envelope and the
	// ETag. Calls are serialised (one request at a time, see RestServer),
	// so the adapter may keep the model until done().
	virtual PrepareResult prepare(RouteId id, const RouteMatch &m, const HttpRequest &req,
		RoleSet roles)
	{
		(void)id;
		(void)m;
		(void)req;
		(void)roles;
		return PrepareResult();
	}
	// Called after every prepare(), whatever the outcome.
	virtual void done() {}
	// Fields of GET /api/v1/status/api from the adapter: read models,
	// events (V-VM-10, V-STA-5). Written into an open object.
	virtual void writeApiStats(JsonWriter &out) { (void)out; }
	// WebSocket (V-WS-4): events of the event log. False if there is no
	// event log (the upgrade is then answered 503 not_ready).
	virtual bool queryEvents(const EventQuery &q, EventQueryResult &out)
	{
		(void)q;
		(void)out;
		return false;
	}
	// What writing the events needs: class names (index = classId - 1),
	// stage date, decimals and relay. showCard and utcOffsetMin are set by
	// the service.
	virtual void eventContext(PassingsContext &c) { (void)c; }
	// Result lists (phase 4, requirements 5.11): resolves the query into the
	// builder's spec (classes, leg, point, role restrictions), the current
	// version of the document's inputs (docVersion, V-TVM-2) and the class
	// names for the file name. Status != 200: answered with that error.
	virtual HandlerResult prepareDocument(RouteId id, const ResultDocQuery &q, RoleSet roles,
		ResultDocSpec &spec, std::string &version, std::vector<std::string> &classNames)
	{
		(void)id;
		(void)q;
		(void)roles;
		(void)spec;
		(void)version;
		(void)classNames;
		return HandlerResult::fail(503, "not_available", "Result lists are not available.");
	}
	// Data transfer links (phase 5: V-STA-4, V-VKA-1..4, V-SYO-7) and the
	// adapter's part of the context: ownStage (0 in a relay) and
	// ownRecords. The service sets primary and maxStaleMs. False if the
	// adapter cannot report its links.
	virtual bool links(std::vector<LinkSample> &out, LinkContext &ctx)
	{
		(void)out;
		(void)ctx;
		return false;
	}
	// Data entry on one record (phase 5, V-VKA-4): the adapter takes the
	// program's lock, reads the record, checks the state and If-Match,
	// changes the field and saves with tallenna. The service has already
	// checked the rights, the data and the link (entryGate).
	virtual EntryOutcome enter(const EntryRequest &r)
	{
		(void)r;
		EntryOutcome o;
		o.check = EntryCheck::fail(503, "not_available", "Data entry is not available in this program.");
		return o;
	}
	// Start times set through the API that another source has since
	// replaced (V-SYO-3b): appended to out and forgotten. The service
	// writes them to the audit log.
	virtual void startOverrides(std::vector<StartOverride> &out) { (void)out; }
	// GET /api/v1/penalties (batch 7, V-SYO-29): every competitor, or every
	// leg of a team, that has shootings in the active stage, in bib (and
	// leg) order, with the penalty laps skied; store: LapStore. The service
	// filters the rows. Status != 200: answered with that error.
	virtual HandlerResult penaltyList(std::vector<PenaltyRow> &rows, int &store)
	{
		(void)rows;
		(void)store;
		return HandlerResult::fail(503, "not_available", "Data entry is not available in this program.");
	}
};

// State of one WebSocket connection, kept by the socket layer and changed
// only through RestService::ws* (V-WS-1..7).
struct WsSession {
	WsSubscription sub;
	long long cursor;           // events up to this seq have been handled
	RoleSet roles;
	std::string clientId;       // key's client_id; empty for anonymous
	std::string client;         // client address (V-SEC-5)
	PassingsContext ctx;        // refreshed on open, subscribe and every 10 s
	long long ctxAtMs;
	long long messages;         // event messages sent
	int closeCode;              // != 0: close the connection with this code
	std::string closeReason;
	long long rateWindowMs;     // start of the current one-second window
	int rateCount;              // client messages in that window
	WsSession() : cursor(0), roles(0), ctxAtMs(0), messages(0), closeCode(0), rateWindowMs(0),
		rateCount(0) {}
};

// Reads and parses the configuration file again (V-KONF-3, V-AUT-4): the
// program's file access stays outside this pure unit. True with cfg
// filled; false with errors ("line 12: ...") if the file cannot be read
// or is invalid.
typedef bool (*ConfigLoader)(void *ctx, RestConfig &cfg, std::vector<std::string> &errors);

// Outcome of RestService::reload.
struct ReloadOutcome {
	bool ok;
	std::vector<std::string> errors;          // when !ok
	std::vector<std::string> restartRequired; // settingsNeedingRestart
	int keys;                                 // API keys in force after the reload
	ReloadOutcome() : ok(false), keys(0) {}
};

// One handled request.
struct ServiceResult {
	HttpResponse response;
	std::vector<std::string> log;   // access and security log lines (V-SEC-4, V-PRX-12)
	bool closeConnection;
	bool headOnly;                  // HEAD: send with response.serialize(true)
	// Accepted WebSocket upgrade (V-WS-1): send wsHead instead of the
	// response and continue with the session.
	bool webSocket;
	std::string wsHead;
	WsSession ws;
	// Result document still being built (DocStore DOC_WAIT): the socket
	// layer polls docStore outside the service lock and then calls
	// RestService::finishDocument. response already has the base headers.
	bool docWait;
	DocStore *docStore;
	std::string docKey;
	long long docTicket;
	long long docSinceMs;
	std::string docFilename;
	bool docDownload;
	std::string docLogLine;          // request line without the status
	ServiceResult() : closeConnection(false), headOnly(false), webSocket(false), docWait(false),
		docStore(0), docTicket(0), docSinceMs(0), docDownload(true) {}
};

class RestService {
public:
	RestService(const RestConfig &cfg, const AppInfo &app, const ApiDescriptions &docs,
		DataProvider *data);

	// Replaces the configuration (POST /api/v1/admin/reload, V-KONF-3).
	// Rate limit windows are kept.
	void setConfig(const RestConfig &cfg);
	// The reader of POST /api/v1/admin/reload and of reload(); not set ->
	// 503 not_available.
	void setConfigLoader(ConfigLoader fn, void *ctx) { loader_ = fn; loaderCtx_ = ctx; }
	// Reads the file with the loader and, if it is valid, puts it in force
	// with setConfig; an invalid file leaves the running settings as they
	// are (V-KONF-3). Keys added or removed take effect for the next
	// request (V-AUT-4); settings of settingsNeedingRestart keep their
	// running values until the next start. who goes into the log line.
	ReloadOutcome reload(const std::string &who, std::vector<std::string> &log);
	// Result document store (phase 4, V-TLS-5); not owned, may be NULL.
	// Its statistics go into GET /api/v1/status/api (V-TVM-14).
	void setDocStore(DocStore *store) { documents_ = store; }
	// Opens the audit log file of entry.audit_file (V-SYO-8); called by the
	// program at start and after a reload. False if it could not be opened:
	// the entries are then kept in memory only.
	bool openAuditFile();
	const AuditLog &audit() const { return audit_; }
	// The link check of data entry with the current settings (decision 151).
	LinkVerdict upstream(std::vector<LinkSample> *links = 0);
	// Whether the PDF printer (documents.pdf_printer) could be opened at the
	// start: features.documents.pdf and status/api (V-TLS-32).
	void setPdfAvailable(bool available) { pdfAvailable_ = available; }
	const RestConfig &config() const { return cfg_; }

	// Handles one parsed request. peer is the socket's remote address,
	// nowMs the current time (ms since 1970 UTC) and utcOffsetMin the
	// local time zone offset for the ISO 8601 times (V-API-5).
	ServiceResult handle(const HttpRequest &req, const std::string &peer, long long nowMs,
		int utcOffsetMin);

	// Response cache statistics (V-VM-10).
	CacheStats cacheStats() const { return cache_.stats(); }
	// Drops every cached response (stage change, V-VM-16).
	void clearCache() { cache_.clear(); }

	// Response for a request the parser rejected (400, 413, 431, ...).
	// nowMs is used only for the log budget of reject lines (finding 5).
	ServiceResult parseError(int status, const char *code, const std::string &peer, long long nowMs = 0);

	// WebSocket connection after an accepted upgrade (V-WS-1..7). Each call
	// returns the text messages to send, in order; after a call the socket
	// layer closes the connection if s.closeCode is set.
	// wsOpen: the hello message (V-VER-5). Counts the connection.
	std::vector<std::string> wsOpen(WsSession &s, long long nowMs, int utcOffsetMin);
	// wsText: a text message from the client (V-WS-3): subscribed, pong or
	// error; with "since" also the buffered events or a gap (V-WS-4).
	std::vector<std::string> wsText(WsSession &s, const std::string &text, long long nowMs,
		int utcOffsetMin);
	// wsPoll: events after the cursor that match the subscription, at most
	// a few hundred per call. A client more than websocket.max_queue events
	// behind is closed with 1008 (V-WS-7).
	std::vector<std::string> wsPoll(WsSession &s, long long nowMs, int utcOffsetMin);
	// wsClosed: the connection ended; reason is a short log word.
	void wsClosed(const WsSession &s, const std::string &reason);
	// Open WebSocket connections (for websocket.max_clients).
	int wsClients() const { return wsOpen_; }

	// "2026-06-14T14:32:05+03:00" for ms since 1970 UTC.
	static std::string isoTime(long long ms, int utcOffsetMin);
	// {"error": code, "message": message}
	static std::string errorBody(const std::string &code, const std::string &message);
	// Completes a result document request that waited (docWait) with the
	// outcome of DocStore::poll and appends its access log line.
	static void finishDocument(ServiceResult &res, const HttpRequest &req, const DocOutcome &o);

private:
	void baseHeaders(HttpResponse &r, const HttpRequest *req) const;
	bool originAllowed(const std::string &origin) const;
	void sendError(ServiceResult &res, const HttpRequest *req, int status, const std::string &code,
		const std::string &message) const;
	void sendJson(ServiceResult &res, const HttpRequest &req, const std::string &body) const;
	void sendDocument(ServiceResult &res, const HttpRequest &req, const std::string &body,
		const char *contentType) const;

	void writeVersion(JsonWriter &w, RoleSet roles, long long nowMs, int utcOffsetMin) const;
	// Fields of every data response (V-API-10).
	void writeEnvelope(JsonWriter &w, long long version, long long nowMs, int utcOffsetMin) const;
	void writeLinks(JsonWriter &w) const;
	std::string docsPage() const;
	std::vector<std::string> healthReasons(long long nowMs) const;

	RestConfig cfg_;
	AuthSettings auth_;
	AppInfo app_;
	ApiDescriptions docs_;
	DataProvider *data_;
	ConfigLoader loader_;
	void *loaderCtx_;
	DocStore *documents_;
	bool pdfAvailable_;
	RateLimiter limiter_;
	RateLimiter authFailures_;  // per client address, AUTH_FAILURES_PER_MIN
	long long lastPruneMs_;
	ResponseCache cache_;       // cache.max_bytes (V-VM-7, V-VM-9)
	LineBudget rejectLog_;      // 4xx request lines per minute (log.max_reject_lines_per_min)
	AuditLog audit_;            // data entry (V-SYO-8)
	bool auditFileWanted_;      // openAuditFile() was called

	// Adds a request line to the log; 4xx lines go through rejectLog_.
	void logRequest(ServiceResult &res, long long nowMs, int status, const std::string &line);

	// Data entry (phase 5). entryGate: the checks before any record is
	// read - rights (V-SYO-10, V-SYO-12), data loaded (V-VKA-2) and the link
	// to the main computer (V-SYO-7, decision 151). False: res holds the
	// error and the audit entry has been written.
	bool entryGate(ServiceResult &res, const HttpRequest &req, const AuthResult &a, EntryOp op,
		bool force, AuditEntry &audit, int utcOffsetMin);
	void handleDns(ServiceResult &res, const HttpRequest &req, const RouteDef &r,
		const RouteMatch &m, const AuthResult &a, const std::string &client, long long nowMs,
		int utcOffsetMin);
	void handleDnsBatch(ServiceResult &res, const HttpRequest &req, const AuthResult &a,
		const std::string &client, long long nowMs, int utcOffsetMin);
	void handleStartTime(ServiceResult &res, const HttpRequest &req, const RouteDef &r,
		const RouteMatch &m, const AuthResult &a, const std::string &client, long long nowMs,
		int utcOffsetMin);
	void handleBadge(ServiceResult &res, const HttpRequest &req, const RouteDef &r,
		const RouteMatch &m, const AuthResult &a, const std::string &client, long long nowMs,
		int utcOffsetMin);
	void handlePenalties(ServiceResult &res, const HttpRequest &req, const RouteDef &r,
		const RouteMatch &m, const AuthResult &a, const std::string &client, long long nowMs,
		int utcOffsetMin);
	void handleRunner(ServiceResult &res, const HttpRequest &req, const RouteMatch &m,
		const AuthResult &a, const std::string &client, long long nowMs, int utcOffsetMin);
	void handlePenaltyLaps(ServiceResult &res, const HttpRequest &req, const RouteDef &r,
		const RouteMatch &m, const AuthResult &a, const std::string &client, long long nowMs,
		int utcOffsetMin);
	void handlePenaltyList(ServiceResult &res, const HttpRequest &req, const AuthResult &a,
		long long nowMs, int utcOffsetMin);
	// Writes the start time overrides of the adapter to the audit log.
	void auditStartOverrides(int utcOffsetMin);
	void auditFail(AuditEntry &e, const std::string &error, int status, int utcOffsetMin);

	void wsRefreshContext(WsSession &s, long long nowMs, int utcOffsetMin);
	void wsResume(WsSession &s, long long since, std::vector<std::string> &out);
	int wsOpen_;                // open connections
	long long wsOpened_;        // since start
	long long wsDropped_;       // closed as too slow (V-WS-7)
	long long wsMessages_;      // event messages sent
};

// Every structure here is shared between the service and the adapters,
// which bcc32 compiles with 1-byte packing (V-ARK-9).
#pragma pack(pop)

} // namespace rest

#endif
