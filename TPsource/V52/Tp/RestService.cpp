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

#include "RestService.h"
#include "RestHash.h"
#include "RestWebSocket.h"
#include <stdio.h>

namespace rest {

// Failed key checks (401 invalid/expired key, 403 ip_not_allowed) allowed
// per client address and minute. When used up, every request from that
// address that carries a key gets 429 until the window ends, even with a
// valid key, so guessing cannot go on and the log does not grow.
static const unsigned int AUTH_FAILURES_PER_MIN = 10;

RestService::RestService(const RestConfig &cfg, const AppInfo &app, const ApiDescriptions &docs,
	DataProvider *data)
	: cfg_(cfg), auth_(cfg.authSettings()), app_(app), docs_(docs), data_(data), loader_(0), loaderCtx_(0), documents_(0), pdfAvailable_(false),
	  limiter_((unsigned int)cfg.rateLimitPerMinPerKey), authFailures_(AUTH_FAILURES_PER_MIN),
	  lastPruneMs_(0), cache_((size_t)(cfg.cache.maxBytes > 0 ? cfg.cache.maxBytes : 0)),
	  rejectLog_((unsigned int)cfg.log.maxRejectLinesPerMin),
	  audit_(1000), auditFileWanted_(false),
	  wsOpen_(0), wsOpened_(0), wsDropped_(0), wsMessages_(0)
{
}

// A decimal count in min..max (query parameters of GET /api/v1/audit).
static bool parseCount(const std::string &s, long long min, long long max, long long &out)
{
	if (s.empty() || s.size() > 19)
		return false;
	long long v = 0;
	for (size_t i = 0; i < s.size(); i++) {
		if (s[i] < '0' || s[i] > '9')
			return false;
		v = v * 10 + (s[i] - '0');
	}
	if (v < min || v > max)
		return false;
	out = v;
	return true;
}

bool RestService::openAuditFile()
{
	auditFileWanted_ = true;
	return audit_.open(cfg_.entry.auditFile, cfg_.entry.auditMaxBytes);
}

LinkVerdict RestService::upstream(std::vector<LinkSample> *out)
{
	std::vector<LinkSample> links;
	LinkContext c;
	bool have = data_ && data_->links(links, c);
	if (!have)
		links.clear();
	c.primary = cfg_.entry.primary;
	c.maxStaleMs = (long long)cfg_.entry.maxStaleS * 1000;
	LinkVerdict v;
	if (!have && !c.primary)
		v.check = EntryCheck::fail(503, "stale_replica", "The state of the data transfer links is not available.");
	else
		v = judgeLinks(links, c);
	if (out)
		out->swap(links);
	return v;
}

void RestService::setConfig(const RestConfig &cfg)
{
	bool reopenAudit = auditFileWanted_ && (cfg.entry.auditFile != cfg_.entry.auditFile ||
		cfg.entry.auditMaxBytes != cfg_.entry.auditMaxBytes);
	cfg_ = cfg;
	if (reopenAudit)
		openAuditFile();
	auth_ = cfg.authSettings();
	limiter_.setLimit((unsigned int)cfg.rateLimitPerMinPerKey);
	// Visibility and roles may have changed: cached answers are stale.
	cache_.setMaxBytes((size_t)(cfg.cache.maxBytes > 0 ? cfg.cache.maxBytes : 0));
	cache_.clear();
	rejectLog_.setLimit((unsigned int)cfg.log.maxRejectLinesPerMin);
}

static std::string itos(long long v);

ReloadOutcome RestService::reload(const std::string &who, std::vector<std::string> &log)
{
	ReloadOutcome o;
	if (!loader_) {
		o.errors.push_back("no configuration file");
		return o;
	}
	RestConfig cfg;
	if (!loader_(loaderCtx_, cfg, o.errors)) {
		if (o.errors.empty())
			o.errors.push_back("configuration not read");
		for (size_t i = 0; i < o.errors.size(); i++)
			log.push_back("config_error " + o.errors[i]);
		log.push_back("config_reload_rejected by " + who + ": the previous settings stay in force");
		return o;
	}
	o.ok = true;
	o.restartRequired = settingsNeedingRestart(cfg_, cfg);
	o.keys = (int)cfg.auth.keys.size();
	// The settings that need a restart keep their running values, so that
	// describe() and the service agree with what is in force.
	RestConfig next = cfg;
	next.server.port = cfg_.server.port;
	next.server.bindAddress = cfg_.server.bindAddress;
	next.eventsBufferSize = cfg_.eventsBufferSize;
	next.cache.rebuildMinIntervalMs = cfg_.cache.rebuildMinIntervalMs;
	next.cache.staleMaxMs = cfg_.cache.staleMaxMs;
	next.cache.snapshotIntervalMs = cfg_.cache.snapshotIntervalMs;
	next.documents = cfg_.documents;
	setConfig(next);
	log.push_back("config_reloaded by " + who + " keys=" + itos(o.keys));
	for (size_t i = 0; i < o.restartRequired.size(); i++)
		log.push_back("warning config " + o.restartRequired[i] + " changed: takes effect at the next start");
	std::string warning = next.exposureWarning();   // K33
	if (!warning.empty())
		log.push_back(warning);
	return o;
}

std::string RestService::isoTime(long long ms, int utcOffsetMin)
{
	long long t = ms / 1000 + (long long)utcOffsetMin * 60;
	long long days = t >= 0 ? t / 86400 : -((-t + 86399) / 86400);
	long long secs = t - days * 86400;
	// civil_from_days (H. Hinnant)
	long long z = days + 719468;
	long long era = (z >= 0 ? z : z - 146096) / 146097;
	long long doe = z - era * 146097;
	long long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	long long y = yoe + era * 400;
	long long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	long long mp = (5 * doy + 2) / 153;
	long long d = doy - (153 * mp + 2) / 5 + 1;
	long long m = mp + (mp < 10 ? 3 : -9);
	y += m <= 2;
	int off = utcOffsetMin < 0 ? -utcOffsetMin : utcOffsetMin;
	char buf[40];
	sprintf(buf, "%04d-%02d-%02dT%02d:%02d:%02d%c%02d:%02d", (int)y, (int)m, (int)d,
		(int)(secs / 3600), (int)(secs / 60 % 60), (int)(secs % 60),
		utcOffsetMin < 0 ? '-' : '+', off / 60, off % 60);
	return buf;
}

std::string RestService::errorBody(const std::string &code, const std::string &message)
{
	JsonWriter w;
	w.beginObject().field("error", code).field("message", message).endObject();
	return w.str();
}

void RestService::baseHeaders(HttpResponse &r, const HttpRequest *req) const
{
	r.setHeader("X-Api-Version", REST_API_VERSION);
	if (!req)
		return;
	// CORS for clients outside the proxy profile (V-SEC-3); none by default.
	const std::string *origin = req->header("Origin");
	if (origin && originAllowed(*origin)) {
		r.setHeader("Access-Control-Allow-Origin", *origin);
		r.setHeader("Vary", "Origin");
	}
}

bool RestService::originAllowed(const std::string &origin) const
{
	for (size_t i = 0; i < cfg_.server.corsOrigins.size(); i++)
		if (cfg_.server.corsOrigins[i] == origin)
			return true;
	return false;
}

void RestService::sendError(ServiceResult &res, const HttpRequest *req, int status,
	const std::string &code, const std::string &message) const
{
	res.response = HttpResponse();
	res.response.status = status;
	baseHeaders(res.response, req);
	res.response.setHeader("Content-Type", "application/json; charset=utf-8");
	res.response.setHeader("Cache-Control", "no-store");
	res.response.body = errorBody(code, message);
}

void RestService::sendJson(ServiceResult &res, const HttpRequest &req, const std::string &body) const
{
	res.response = HttpResponse();
	res.response.status = 200;
	baseHeaders(res.response, &req);
	res.response.setHeader("Content-Type", "application/json; charset=utf-8");
	res.response.setHeader("Cache-Control", "no-cache");
	res.response.body = body;
}

// Descriptions and the docs page: ETag from the content, conditional
// requests answered with 304 (V-SPEC-5).
void RestService::sendDocument(ServiceResult &res, const HttpRequest &req, const std::string &body,
	const char *contentType) const
{
	std::string etag = "\"" + toHex(sha256(body)).substr(0, 32) + "\"";
	res.response = HttpResponse();
	baseHeaders(res.response, &req);
	res.response.setHeader("ETag", etag);
	res.response.setHeader("Cache-Control", "no-cache");
	const std::string *inm = req.header("If-None-Match");
	// A proxy that compresses turns the tag weak (V-PRX-7 b); accept W/ too.
	if (inm && (*inm == etag || *inm == "W/" + etag || *inm == "*")) {
		res.response.status = 304;
		return;
	}
	res.response.status = 200;
	res.response.setHeader("Content-Type", contentType);
	res.response.body = body;
}

void RestService::writeLinks(JsonWriter &w) const
{
	w.key("links").beginObject()
		.field("version", "/api/version")
		.field("health", "/api/health")
		.field("openapi", "/api/v1/openapi.json")
		.field("asyncapi", "/api/v1/asyncapi.json")
		.field("docs", "/api/docs")
		.field("ws", "/api/v1/ws")
		.endObject();
}

void RestService::writeVersion(JsonWriter &w, RoleSet roles, long long nowMs, int utcOffsetMin) const
{
	bool details = cfg_.docs.publicDetails || (roles & ROLE_OPERATIONS);
	w.field("service", REST_SERVICE_NAME)
		.field("application", app_.application)
		.field("domain", app_.relay ? "relay" : "individual")
		.field("app_version", app_.appVersion)
		.field("app_build", app_.appBuild);
	if (details && !app_.gitCommit.empty())
		w.field("git_commit", app_.gitCommit);
	else
		w.fieldNull("git_commit");
	w.field("api_version", REST_API_VERSION);
	w.key("api_versions_supported").beginArray().value(REST_API_MAJOR).endArray();
	if (docs_.openapiVersion.empty())
		w.fieldNull("openapi_version");
	else
		w.field("openapi_version", docs_.openapiVersion);
	if (docs_.asyncapiVersion.empty())
		w.fieldNull("asyncapi_version");
	else
		w.field("asyncapi_version", docs_.asyncapiVersion);
	w.field("websocket_protocol", REST_WS_PROTOCOL);
	// Features of this build and configuration (V-VER-4). Result lists:
	// HTML when the document store is set (phase 4).
	w.key("features").beginObject()
		.field("websocket", cfg_.websocket.maxClients > 0)
		.field("entry", cfg_.entry.enabled)
		.key("documents").beginObject()
			.field("html", documents_ != 0).field("json", documents_ != 0).field("pdf", documents_ != 0 && pdfAvailable_)
			.field("iof_xml", documents_ != 0)
		.endObject()
		.field("safety", true)
		.field("sportident", app_.sportident)
		.field("auth", cfg_.auth.enabled ? "on" : "off")
		.endObject();
	if (details) {
		w.field("started_at", isoTime(app_.startedAtMs, utcOffsetMin));
		w.field("uptime_s", (long long)((nowMs - app_.startedAtMs) / 1000));
	}
	else {
		w.fieldNull("started_at");
		w.fieldNull("uptime_s");
	}
	writeLinks(w);
}

std::vector<std::string> RestService::healthReasons(long long nowMs) const
{
	std::vector<std::string> reasons;
	if (!data_) {
		reasons.push_back("no_data_provider");
		return reasons;
	}
	if (!data_->ready())
		reasons.push_back("not_ready");
	SourceInfo s = data_->source();
	if (s.lastUpdateMs == 0 || nowMs - s.lastUpdateMs > (long long)cfg_.safety.staleS * 1000)
		reasons.push_back("stale");
	return reasons;
}

static void appendHtmlEscaped(std::string &out, const char *s)
{
	for (; *s; s++) {
		switch (*s) {
			case '&': out += "&amp;"; break;
			case '<': out += "&lt;"; break;
			case '>': out += "&gt;"; break;
			case '"': out += "&quot;"; break;
			default: out += *s;
		}
	}
}

// Self-contained page without external scripts (V-SPEC-6): the page
// generated from the descriptions, or without it a minimal page from the
// route table.
std::string RestService::docsPage() const
{
	if (!docs_.docsHtml.empty()) {
		std::string app;
		appendHtmlEscaped(app, app_.application.c_str());
		app += " ";
		appendHtmlEscaped(app, app_.appVersion.c_str());
		std::string h = docs_.docsHtml;
		size_t p = h.find(DOCS_APP_MARK);
		if (p != std::string::npos)
			h.replace(p, sizeof(DOCS_APP_MARK) - 1, app);
		return h;
	}
	std::string h = "<!DOCTYPE html>\n<html lang=\"en\"><head><meta charset=\"utf-8\">"
		"<title>tulospalvelu REST API</title></head><body>\n<h1>tulospalvelu REST API</h1>\n<p>";
	appendHtmlEscaped(h, app_.application.c_str());
	h += " ";
	appendHtmlEscaped(h, app_.appVersion.c_str());
	h += ", API " REST_API_VERSION "</p>\n<ul>"
		"<li><a href=\"/api/v1/openapi.json\">OpenAPI (JSON)</a></li>"
		"<li><a href=\"/api/v1/openapi.yaml\">OpenAPI (YAML)</a></li>"
		"<li><a href=\"/api/v1/asyncapi.json\">AsyncAPI (JSON)</a></li>"
		"<li><a href=\"/api/v1/asyncapi.yaml\">AsyncAPI (YAML)</a></li></ul>\n"
		"<table><tr><th>Method</th><th>Path</th><th>Roles</th><th>Operation</th></tr>\n";
	size_t n;
	const RouteDef *rt = routeTable(n);
	for (size_t i = 0; i < n; i++) {
		h += "<tr><td>";
		appendHtmlEscaped(h, rt[i].method);
		h += "</td><td>";
		appendHtmlEscaped(h, rt[i].pattern);
		h += "</td><td>";
		std::string roles = rt[i].access == ACCESS_OPEN ? std::string("none") : formatRoles(rt[i].roles);
		appendHtmlEscaped(h, roles.c_str());
		h += "</td><td>";
		appendHtmlEscaped(h, rt[i].operationId);
		h += "</td></tr>\n";
	}
	h += "</table>\n</body></html>\n";
	return h;
}

void RestService::logRequest(ServiceResult &res, long long nowMs, int status, const std::string &line)
{
	std::string summary;
	bool write = status < 400 || rejectLog_.allow(nowMs, summary);
	if (!summary.empty())
		res.log.push_back(summary);
	if (write)
		res.log.push_back(line);
}

ServiceResult RestService::parseError(int status, const char *code, const std::string &peer,
	long long nowMs)
{
	ServiceResult res;
	sendError(res, 0, status, code, "The request could not be read.");
	res.closeConnection = true;
	logRequest(res, nowMs, status, "reject " + peer + " " + code);
	return res;
}

static std::string itos(long long v)
{
	char b[32];
	sprintf(b, "%ld", (long)v);
	return b;
}

ServiceResult RestService::handle(const HttpRequest &req, const std::string &peer, long long nowMs,
	int utcOffsetMin)
{
	ServiceResult res;
	res.closeConnection = !req.keepAlive();
	std::string client = clientAddress(peer, req, cfg_.server.trustedProxies);
	bool head = req.method == "HEAD";

	if (nowMs - lastPruneMs_ > 60000) {
		limiter_.prune(nowMs);
		authFailures_.prune(nowMs);
		lastPruneMs_ = nowMs;
	}
	// Start times set through the API and since replaced by the program
	// (V-SYO-3b) go to the audit log at the next request.
	auditStartOverrides(utcOffsetMin);

	// rawPath when the request came through the parser; a request built
	// in code may have only the decoded path.
	RouteMatch m = matchRoute(req.method, req.rawPath.empty() ? req.path : req.rawPath);

	// CORS preflight for an allowed origin (V-SEC-3).
	if (req.method == "OPTIONS" && m.status == MATCH_METHOD_NOT_ALLOWED && req.header("Origin")) {
		res.response.status = 204;
		baseHeaders(res.response, &req);
		if (originAllowed(*req.header("Origin"))) {
			res.response.setHeader("Access-Control-Allow-Methods", "GET, HEAD, POST, PUT, DELETE");
			res.response.setHeader("Access-Control-Allow-Headers",
				"Authorization, X-Api-Key, If-None-Match, If-Match, Content-Type");
			res.response.setHeader("Access-Control-Max-Age", "600");
		}
		logRequest(res, nowMs, 204, client + " OPTIONS " +
			shortenTarget(redactTarget(req.target), (size_t)cfg_.log.maxTarget) + " 204");
		return res;
	}

	// Requests that match no route are limited per client address as well
	// (finding 5): they used to cost the server and the log without limit.
	int unknownRetry = 0;
	bool unknownLimited = (m.status == MATCH_NOT_FOUND || m.status == MATCH_METHOD_NOT_ALLOWED)
		&& !limiter_.allow("unknown:" + client, nowMs, unknownRetry);

	if (unknownLimited) {
		sendError(res, &req, 429, "rate_limited", "Too many requests.");
		res.response.setHeader("Retry-After", itos(unknownRetry));
	}
	else if (m.status == MATCH_NOT_FOUND) {
		sendError(res, &req, 404, "not_found", "Unknown path.");
	}
	else if (m.status == MATCH_METHOD_NOT_ALLOWED) {
		sendError(res, &req, 405, "method_not_allowed", "Method not allowed for this path.");
		res.response.setHeader("Allow", m.allow);
	}
	else {
		const RouteDef &r = *m.route;
		// The browser WebSocket cannot set headers: ?key= only there (V-WS-2).
		AuthResult a = authenticate(auth_, req, r.id == R_V1_WS, client, nowMs / 1000);
		bool openDoc = r.access == ACCESS_OPEN && (cfg_.docs.isPublic || r.id == R_API_HEALTH);
		std::string limiterKey = a.clientId.empty() ? "ip:" + client : a.clientId;
		int retryAfter = 0;

		if (a.outcome != AUTH_ANONYMOUS && authFailures_.exhausted("ip:" + client, nowMs, retryAfter)) {
			// Not logged: one line was written when the limit was reached.
			sendError(res, &req, 429, "rate_limited", "Too many failed key attempts.");
			res.response.setHeader("Retry-After", itos(retryAfter));
		}
		else if (a.failed()) {
			authFailures_.allow("ip:" + client, nowMs, retryAfter);
			res.log.push_back("auth_failure " + client + " " + a.errorCode() +
				(a.clientId.empty() ? std::string() : " client=" + a.clientId));
			if (authFailures_.exhausted("ip:" + client, nowMs, retryAfter))
				res.log.push_back("auth_failure_limit " + client + " keyed requests refused for " +
					itos(retryAfter) + " s");
			retryAfter = 0;
			sendError(res, &req, a.status(), a.errorCode(),
				a.status() == 401 ? "Missing or invalid API key." : "Key not allowed from this address.");
			if (a.status() == 401)
				res.response.setHeader("WWW-Authenticate", "Bearer");
		}
		else if (r.id != R_API_HEALTH && !limiter_.allow(limiterKey, nowMs, retryAfter)) {
			sendError(res, &req, 429, "rate_limited", "Too many requests.");
			res.response.setHeader("Retry-After", itos(retryAfter));
		}
		else if (!openDoc && r.access == ACCESS_OPEN && a.outcome == AUTH_ANONYMOUS) {
			// docs.public = no: descriptions need some valid key (V-VER-6).
			sendError(res, &req, 401, "key_required", "An API key is required.");
			res.response.setHeader("WWW-Authenticate", "Bearer");
		}
		else if (r.access == ACCESS_KEY && a.outcome == AUTH_ANONYMOUS && auth_.enabled) {
			sendError(res, &req, 401, "key_required", "An API key is required.");
			res.response.setHeader("WWW-Authenticate", "Bearer");
		}
		else if (!routeAllows(r, a.roles)) {
			if (a.outcome == AUTH_ANONYMOUS) {
				sendError(res, &req, 401, "key_required", "An API key is required for this operation.");
				res.response.setHeader("WWW-Authenticate", "Bearer");
			}
			else
				sendError(res, &req, 403, "forbidden", "The key's roles do not allow this operation.");
		}
		else if (r.domain == DOMAIN_RELAY_ONLY && !app_.relay) {
			if (std::string(r.pattern).find("/legs/") != std::string::npos)
				sendError(res, &req, 400, "leg_not_applicable", "Legs exist only in relay competitions.");
			else if (r.id == R_V1_SAFETY_CHANGEOVER)
				sendError(res, &req, 400, "relay_only", "The changeover area exists only in relays.");
			else
				sendError(res, &req, 400, "relay_only", "Teams exist only in relay competitions.");
		}
		else if (r.domain == DOMAIN_INDIVIDUAL_ONLY && app_.relay) {
			sendError(res, &req, 400, "individual_only",
				"In a relay the competitors are teams: use /api/v1/teams/{bib}.");
		}
		else {
			switch (r.id) {
				case R_API_ROOT:
				case R_V1_ROOT: {
					JsonWriter w;
					w.beginObject().field("service", REST_SERVICE_NAME).field("api_version", REST_API_VERSION);
					writeLinks(w);
					w.endObject();
					sendJson(res, req, w.str());
					break;
				}
				case R_API_VERSION:
				case R_V1_VERSION: {
					JsonWriter w;
					w.beginObject();
					writeVersion(w, a.roles, nowMs, utcOffsetMin);
					w.endObject();
					sendJson(res, req, w.str());
					break;
				}
				case R_API_HEALTH: {
					std::vector<std::string> reasons = healthReasons(nowMs);
					JsonWriter w;
					w.beginObject().field("status", reasons.empty() ? "ok" : "degraded");
					if (!reasons.empty()) {
						w.key("reasons").beginArray();
						for (size_t i = 0; i < reasons.size(); i++)
							w.value(reasons[i]);
						w.endArray();
					}
					w.endObject();
					sendJson(res, req, w.str());
					res.response.setHeader("Cache-Control", "no-store");
					if (!reasons.empty())
						res.response.status = 503;
					break;
				}
				case R_API_DOCS:
					sendDocument(res, req, docsPage(), "text/html; charset=utf-8");
					break;
				case R_V1_OPENAPI_JSON:
				case R_V1_OPENAPI_YAML:
				case R_V1_ASYNCAPI_JSON:
				case R_V1_ASYNCAPI_YAML: {
					const std::string *body;
					const char *type;
					if (r.id == R_V1_OPENAPI_JSON) { body = &docs_.openapiJson; type = "application/json"; }
					else if (r.id == R_V1_OPENAPI_YAML) { body = &docs_.openapiYaml; type = "application/yaml; charset=utf-8"; }
					else if (r.id == R_V1_ASYNCAPI_JSON) { body = &docs_.asyncapiJson; type = "application/json"; }
					else { body = &docs_.asyncapiYaml; type = "application/yaml; charset=utf-8"; }
					if (body->empty())
						sendError(res, &req, 503, "not_available", "This build does not contain the description.");
					else
						sendDocument(res, req, *body, type);
					break;
				}
				case R_V1_STATUS_API: {
					// Diagnostics of the API itself (V-STA-5, V-VM-10); answered
					// also before the data are loaded.
					JsonWriter w;
					CacheStats cs = cache_.stats();
					w.beginObject()
						.field("generated", isoTime(nowMs, utcOffsetMin))
						.field("uptime_s", (long long)((nowMs - app_.startedAtMs) / 1000))
						.field("ready", data_ && data_->ready());
					w.key("response_cache").beginObject()
						.field("hits", (long long)cs.hits)
						.field("misses", (long long)cs.misses)
						.field("stores", (long long)cs.stores)
						.field("evictions", (long long)cs.evictions)
						.field("rejected", (long long)cs.rejected)
						.field("entries", (long long)cs.entries)
						.field("bytes", (long long)cs.bytes)
						.field("max_bytes", (long long)cache_.maxBytes())
						.endObject();
					w.key("websocket").beginObject()
						.field("clients", wsOpen_)
						.field("max_clients", cfg_.websocket.maxClients)
						.field("opened", wsOpened_)
						.field("dropped_slow", wsDropped_)
						.field("messages", wsMessages_)
						.endObject();
					if (documents_) {
						documents_->writeStats(w);
						w.key("pdf_printer").beginObject()
							.field("available", pdfAvailable_)
							.field("printer", cfg_.documents.pdfPrinter)
							.endObject();
					}
					if (data_)
						data_->writeApiStats(w);
					w.endObject();
					sendJson(res, req, w.str());
					break;
				}
				case R_V1_PING: {
					// The DNS start app's check (V-SYO-23, K29): a valid key, and
					// whether data entry could reach the main computer now.
					LinkVerdict v = upstream();
					JsonWriter w;
					w.beginObject().field("ok", true).field("connected", v.connected).endObject();
					sendJson(res, req, w.str());
					res.response.setHeader("Cache-Control", "no-store");
					break;
				}
				case R_V1_AUDIT: {
					// Audit log of data entry (V-SYO-8, decision 150).
					long long since = 0, limit = 100;
					const std::string *ps = req.param("since");
					const std::string *pl = req.param("limit");
					if ((ps && !parseCount(*ps, 0, 9000000000000000000LL, since)) ||
						(pl && !parseCount(*pl, 1, 1000, limit))) {
						sendError(res, &req, 400, "invalid_parameter",
							"since must be a sequence number and limit 1..1000.");
						break;
					}
					std::vector<AuditEntry> rows = audit_.query(since, (size_t)limit);
					JsonWriter w;
					w.beginObject()
						.field("generated", isoTime(nowMs, utcOffsetMin))
						.field("last_seq", audit_.lastSeq())
						.field("file", audit_.fileOpen());
					w.key("entries").beginArray();
					for (size_t i = 0; i < rows.size(); i++)
						AuditLog::writeEntry(w, rows[i], utcOffsetMin);
					w.endArray().endObject();
					sendJson(res, req, w.str());
					res.response.setHeader("Cache-Control", "no-store");
					break;
				}
				case R_V1_ADMIN_RELOAD: {
					// Reread restapi.xml (V-KONF-3): new and removed keys apply to
					// the next request (V-AUT-4).
					if (!loader_) {
						sendError(res, &req, 503, "not_available", "The configuration cannot be reloaded.");
						break;
					}
					ReloadOutcome o = reload(a.clientId.empty() ? std::string("anonymous") : "client=" + a.clientId, res.log);
					if (!o.ok) {
						std::string msg = "Invalid configuration; the previous settings stay in force.";
						for (size_t i = 0; i < o.errors.size() && i < 5; i++)
							msg += " " + o.errors[i];
						sendError(res, &req, 422, "invalid_config", msg);
						break;
					}
					JsonWriter w;
					w.beginObject()
						.field("generated", isoTime(nowMs, utcOffsetMin))
						.field("reloaded", true)
						.field("keys", o.keys);
					w.key("restart_required").beginArray();
					for (size_t i = 0; i < o.restartRequired.size(); i++)
						w.value(o.restartRequired[i]);
					w.endArray().endObject();
					sendJson(res, req, w.str());
					res.response.setHeader("Cache-Control", "no-store");
					break;
				}
				case R_V1_COMPETITOR_DNS:
				case R_V1_COMPETITOR_DNS_CLEAR:
				case R_V1_COMPETITOR_OPEN:
				case R_V1_TEAM_LEG_DNS:
				case R_V1_TEAM_LEG_DNS_CLEAR:
				case R_V1_TEAM_LEG_OPEN:
					handleDns(res, req, r, m, a, client, nowMs, utcOffsetMin);
					break;
				case R_V1_DNS_BATCH:
					handleDnsBatch(res, req, a, client, nowMs, utcOffsetMin);
					break;
				case R_V1_COMPETITOR_START:
				case R_V1_COMPETITOR_START_SET:
					handleStartTime(res, req, r, m, a, client, nowMs, utcOffsetMin);
					break;
				case R_V1_COMPETITOR_BADGE:
				case R_V1_TEAM_LEG_BADGE:
					handleBadge(res, req, r, m, a, client, nowMs, utcOffsetMin);
					break;
				case R_V1_COMPETITOR_PENALTIES:
				case R_V1_COMPETITOR_PENALTIES_SET:
				case R_V1_COMPETITOR_PENALTY:
				case R_V1_TEAM_LEG_PENALTIES:
				case R_V1_TEAM_LEG_PENALTIES_SET:
				case R_V1_TEAM_LEG_PENALTY:
					handlePenalties(res, req, r, m, a, client, nowMs, utcOffsetMin);
					break;
				case R_V1_TEAM_LEG_RUNNER:
					handleRunner(res, req, m, a, client, nowMs, utcOffsetMin);
					break;
				case R_V1_COMPETITOR_PENALTY_LAPS:
				case R_V1_COMPETITOR_PENALTY_LAPS_ADD:
				case R_V1_TEAM_LEG_PENALTY_LAPS:
				case R_V1_TEAM_LEG_PENALTY_LAPS_ADD:
					handlePenaltyLaps(res, req, r, m, a, client, nowMs, utcOffsetMin);
					break;
				case R_V1_PENALTIES_LIST:
					handlePenaltyList(res, req, a, nowMs, utcOffsetMin);
					break;
				case R_V1_STATUS_CONNECTIONS: {
					// Data transfer links (V-STA-4) and the link check of data
					// entry (decision 151).
					if (!data_ || !data_->ready()) {
						sendError(res, &req, 503, "not_ready", "Competition data is not loaded yet.");
						res.response.setHeader("Retry-After", "5");
						break;
					}
					std::vector<LinkSample> links;
					LinkVerdict v = upstream(&links);
					JsonWriter w;
					w.beginObject();
					writeEnvelope(w, data_->dataVersion(), nowMs, utcOffsetMin);
					writeConnections(w, links);
					w.key("upstream").beginObject()
						.field("source", cfg_.entry.primary ? "primary" : "replica")
						.field("connected", v.connected);
					if (v.check.ok())
						w.fieldNull("error").fieldNull("message");
					else
						w.field("error", v.check.error).field("message", v.check.message);
					w.endObject().endObject();
					sendJson(res, req, w.str());
					res.response.setHeader("Cache-Control", "no-store");
					break;
				}
				case R_V1_WS: {
					// Upgrade to a WebSocket connection (V-WS-1, V-WS-2, V-VER-5);
					// the socket layer continues with res.ws.
					if (!data_ || !data_->ready()) {
						sendError(res, &req, 503, "not_ready", "Competition data is not loaded yet.");
						res.response.setHeader("Retry-After", "5");
						break;
					}
					WsHandshake h;
					if (!wsCheckUpgrade(req, REST_WS_PROTOCOL, h)) {
						sendError(res, &req, h.status, h.errorCode, h.message);
						if (h.status == 426) {
							res.response.setHeader("Upgrade", "websocket");
							res.response.setHeader("Sec-WebSocket-Version", "13");
						}
						break;
					}
					if (cfg_.websocket.maxClients <= 0 || wsOpen_ >= cfg_.websocket.maxClients) {
						sendError(res, &req, 503, "too_many_clients",
							cfg_.websocket.maxClients <= 0 ? "WebSocket connections are switched off."
							: "WebSocket connection limit reached.");
						res.response.setHeader("Retry-After", "5");
						break;
					}
					wsOpen_++;
					wsOpened_++;
					res.webSocket = true;
					res.wsHead = wsAcceptResponse(h);
					res.response.status = 101;
					res.closeConnection = false;
					res.ws.roles = a.roles;
					res.ws.clientId = a.clientId;
					res.ws.client = client;
					break;
				}
				case R_V1_RESULTS_CLASS_HTML:
				case R_V1_RESULTS_LEG_HTML:
				case R_V1_RESULTS_HTML:
				case R_V1_RESULTS_CLASS_JSON:
				case R_V1_RESULTS_LEG_JSON:
				case R_V1_RESULTS_JSON:
				case R_V1_RESULTS_IOF:
				case R_V1_RESULTS_CLASS_PDF:
				case R_V1_RESULTS_LEG_PDF:
				case R_V1_RESULTS_PDF: {
					// Result lists (requirements 5.11): built by the document
					// worker; this call only looks the document up (V-TLS-4).
					if (!data_ || !data_->ready()) {
						sendError(res, &req, 503, "not_ready", "Competition data is not loaded yet.");
						res.response.setHeader("Retry-After", "5");
						break;
					}
					if (!documents_) {
						sendError(res, &req, 503, "not_available", "Result lists are not available.");
						break;
					}
					ResultDocQuery q;
					std::string code, msg;
					if (!parseResultDocQuery(r.id, m, req, q, code, msg)) {
						sendError(res, &req, 400, code, msg);
						break;
					}
					if (q.format == DOC_PDF && !pdfAvailable_) {
						sendError(res, &req, 503, "pdf_unavailable",
							"The PDF printer " + cfg_.documents.pdfPrinter + " is not available.");
						break;
					}
					ResultDocSpec spec;
					std::string version;
					std::vector<std::string> names;
					HandlerResult hr = data_->prepareDocument(r.id, q, a.roles, spec, version, names);
					if (hr.status != 200) {
						sendError(res, &req, hr.status, hr.error, hr.message);
						break;
					}
					std::string fname = resultDocFilename(names, q.leg, q.point, q.format);
					DocLookup l = documents_->lookup(resultDocKey(spec), spec.format, spec.encode(), version, nowMs);
					res.response = HttpResponse();
					baseHeaders(res.response, &req);
					if (l.kind == DOC_FRESH || l.kind == DOC_STALE) {
						writeDocResponse(res.response, req, l.doc, fname, q.download, l.kind == DOC_STALE, l.ageMs);
					}
					else if (l.kind == DOC_BUSY) {
						sendError(res, &req, 503, "busy", "The document queue is full; try again.");
						res.response.setHeader("Retry-After", itos(l.retryAfterS));
					}
					else if (l.kind == DOC_DISABLED) {
						// After an unknown exception in a build (review of PR
						// #118, finding 1): no Retry-After, a restart is needed.
						sendError(res, &req, 503, "documents_disabled",
							"Result lists are switched off after an internal error; restart the program.");
					}
					else {
						res.docWait = true;
						res.docStore = documents_;
						res.docKey = resultDocKey(spec);
						res.docTicket = l.ticket;
						res.docSinceMs = nowMs;
						res.docFilename = fname;
						res.docDownload = q.download;
					}
					break;
				}
				default: {
					if (!data_ || !data_->ready()) {
						sendError(res, &req, 503, "not_ready", "Competition data is not loaded yet.");
						res.response.setHeader("Retry-After", "5");
						break;
					}
					PrepareResult pr = data_->prepare(r.id, m, req, a.roles);
					if (pr.result.status != 200) {
						data_->done();
						sendError(res, &req, pr.result.status, pr.result.error, pr.result.message);
						break;
					}
					long long version = pr.dataVersion >= 0 ? pr.dataVersion : data_->dataVersion();
					// ETag and cache (V-VM-7, V-VM-8, V-PAIV-1): answered from the
					// key and the model version, without writing anything.
					std::string key, etag;
					if (pr.cacheable) {
						ParamList params;
						for (size_t i = 0; i < req.query.size(); i++)
							params.push_back(std::make_pair(req.query[i].name, req.query[i].value));
						key = cacheKey(req.path, params, ParamList(), formatRoles(a.roles));
						etag = makeEtag(version, key, pr.clockDependent ? nowMs / 1000 : -1);
						const std::string *inm = req.header("If-None-Match");
						if (inm && etagMatches(*inm, etag)) {
							data_->done();
							res.response = HttpResponse();
							res.response.status = 304;
							baseHeaders(res.response, &req);
							res.response.setHeader("ETag", etag);
							res.response.setHeader("Cache-Control", "no-cache");
							break;
						}
						CachedResponse cached;
						if (cache_.get(key, cached) && cached.etag == etag) {
							data_->done();
							sendJson(res, req, cached.body);
							res.response.setHeader("ETag", etag);
							break;
						}
					}
					// Envelope (V-API-10), then the handler's payload.
					JsonWriter w;
					w.beginObject();
					writeEnvelope(w, version, nowMs, utcOffsetMin);
					HandlerResult hr = data_->handle(r.id, m, req, a.roles, w);
					data_->done();
					if (hr.status != 200) {
						sendError(res, &req, hr.status, hr.error, hr.message);
						break;
					}
					if (!hr.contentType.empty()) {
						// Another format than JSON (CSV, V-TUR-7): no envelope, not cached.
						res.response = HttpResponse();
						res.response.status = 200;
						baseHeaders(res.response, &req);
						res.response.setHeader("Content-Type", hr.contentType);
						res.response.setHeader("Cache-Control", "no-cache");
						if (!hr.filename.empty())
							res.response.setHeader("Content-Disposition", "attachment; filename=\"" + hr.filename + "\"");
						res.response.body = hr.body;
						break;
					}
					w.endObject();
					if (!w.ok()) {
						sendError(res, &req, 500, "internal_error", "Response could not be formed.");
						res.log.push_back("error json_writer " + std::string(r.operationId));
						break;
					}
					sendJson(res, req, w.str());
					if (pr.cacheable) {
						res.response.setHeader("ETag", etag);
						CachedResponse c;
						c.etag = etag;
						c.body = w.str();
						c.version = version;
						cache_.put(key, c);
					}
				}
			}
		}
	}

	res.headOnly = head;
	if (res.docWait) {
		// Logged by finishDocument with the final status.
		res.docLogLine = client + " " + req.method + " " +
			shortenTarget(redactTarget(req.target), (size_t)cfg_.log.maxTarget);
		return res;
	}
	char st[8];
	sprintf(st, "%d", res.response.status);
	logRequest(res, nowMs, res.response.status, client + " " + req.method + " " +
		shortenTarget(redactTarget(req.target), (size_t)cfg_.log.maxTarget) + " " + st);
	return res;
}

void RestService::writeEnvelope(JsonWriter &w, long long version, long long nowMs, int utcOffsetMin) const
{
	SourceInfo src = data_->source();
	w.field("generated", isoTime(nowMs, utcOffsetMin))
		.field("stage", data_->stage())
		.field("data_version", version);
	w.key("source").beginObject().field("mode", src.mode);
	if (src.lastUpdateMs) {
		w.field("last_update", isoTime(src.lastUpdateMs, utcOffsetMin));
		w.field("last_update_age_s", (long long)((nowMs - src.lastUpdateMs) / 1000));
	}
	else {
		w.fieldNull("last_update");
		w.fieldNull("last_update_age_s");
	}
	w.endObject();
}

// ---------------------------------------------------------------------
// Data entry (phase 5, batch 2).

// Most entries in one POST /api/v1/dns (V-SYO-11).
static const size_t DNS_BATCH_MAX = 500;

// A path number: digits only, 1..max.
static int pathNumber(const std::string *s, size_t maxDigits)
{
	if (!s || s->empty() || s->size() > maxDigits)
		return 0;
	int v = 0;
	for (size_t i = 0; i < s->size(); i++) {
		if ((*s)[i] < '0' || (*s)[i] > '9')
			return 0;
		v = v * 10 + ((*s)[i] - '0');
	}
	return v;
}

void RestService::auditFail(AuditEntry &e, const std::string &error, int status, int utcOffsetMin)
{
	e.status = status;
	e.result = error;
	e.changed = false;
	audit_.add(e, utcOffsetMin);
}

bool RestService::entryGate(ServiceResult &res, const HttpRequest &req, const AuthResult &a,
	EntryOp op, bool force, AuditEntry &audit, int utcOffsetMin)
{
	EntryRights rights;
	rights.roles = a.roles;
	rights.ops = a.entryOps;
	rights.force = a.entryForce;
	EntryCheck c = checkEntryRights(cfg_.entry, rights, op, force);
	if (c.ok() && (!data_ || !data_->ready()))
		c = EntryCheck::fail(503, "not_ready", "Competition data is not loaded yet.");
	if (c.ok())
		c = upstream().check;
	if (c.ok())
		return true;
	sendError(res, &req, c.status, c.error, c.message);
	if (c.status == 503)
		res.response.setHeader("Retry-After", "5");
	auditFail(audit, c.error, c.status, utcOffsetMin);
	return false;
}

void RestService::handleDns(ServiceResult &res, const HttpRequest &req, const RouteDef &r,
	const RouteMatch &m, const AuthResult &a, const std::string &client, long long nowMs,
	int utcOffsetMin)
{
	bool relay = r.id == R_V1_TEAM_LEG_DNS || r.id == R_V1_TEAM_LEG_DNS_CLEAR ||
		r.id == R_V1_TEAM_LEG_OPEN;
	EntryRequest e;
	e.op = ENTRY_DNS;
	e.action = (r.id == R_V1_COMPETITOR_DNS || r.id == R_V1_TEAM_LEG_DNS) ? ENTRY_SET : ENTRY_CLEAR;
	e.bib = pathNumber(m.param("bib"), 5);
	e.leg = relay ? pathNumber(m.param("leg"), 3) : 0;

	AuditEntry audit;
	audit.timeMs = nowMs;
	audit.clientId = a.clientId;
	audit.client = client;
	audit.operation = e.action == ENTRY_SET ? "dns" : "open";
	audit.method = req.method;
	audit.path = req.path;
	audit.bib = e.bib;
	audit.leg = e.leg;

	EntryBody body;
	EntryCheck c = parseEntryBody(req.body, 0, body);
	audit.reason = body.reason;
	const std::string *qf = req.param("force");
	if (c.ok() && qf) {
		if (*qf == "true")
			body.force = true;
		else if (*qf != "false")
			c = EntryCheck::fail(400, "invalid_parameter", "force must be true or false.");
	}
	audit.force = body.force;
	if (!c.ok()) {
		sendError(res, &req, c.status, c.error, c.message);
		auditFail(audit, c.error, c.status, utcOffsetMin);
		return;
	}
	if (!entryGate(res, req, a, ENTRY_DNS, body.force, audit, utcOffsetMin))
		return;
	if (e.bib == 0 || (relay && e.leg == 0)) {
		const char *code = e.bib == 0 ? (relay ? "team_not_found" : "competitor_not_found") : "leg_not_found";
		sendError(res, &req, 404, code, e.bib == 0 ? "Unknown bib." : "Unknown leg.");
		auditFail(audit, code, 404, utcOffsetMin);
		return;
	}
	e.force = body.force;
	const std::string *im = req.header("If-Match");
	if (im) {
		e.hasIfMatch = true;
		e.ifMatch = *im;
	}

	EntryOutcome o = data_->enter(e);
	audit.oldValue = o.oldValue;
	audit.newValue = o.newValue;
	audit.changed = o.changed;
	audit.status = o.check.status;
	audit.result = o.check.ok() ? std::string("ok") : o.check.error;
	audit_.add(audit, utcOffsetMin);

	if (!o.found || (!o.check.ok() && o.check.status != 409)) {
		sendError(res, &req, o.check.status, o.check.error, o.check.message);
		if (o.check.status == 503)
			res.response.setHeader("Retry-After", "5");
	}
	else {
		// The DNS contract's body (V-SYO-22); a 409 adds the error code
		// (decision 149).
		JsonWriter w;
		w.beginObject().field("kilpno", e.bib).field("bib", e.bib);
		if (relay)
			w.field("leg", e.leg);
		w.field("name", o.name).field("status", o.status).field("changed", o.changed)
			.field("message", o.message);
		if (!o.check.ok())
			w.field("error", o.check.error);
		w.endObject();
		sendJson(res, req, w.str());
		res.response.status = o.check.status;
	}
	res.response.setHeader("Cache-Control", "no-store");
	if (!o.etag.empty())
		res.response.setHeader("ETag", o.etag);
	if (o.changed)
		res.log.push_back("entry " + client + " " + audit.operation + " bib=" + itos(e.bib) +
			(relay ? " leg=" + itos(e.leg) : std::string()) +
			(a.clientId.empty() ? std::string() : " client=" + a.clientId) + " " + o.oldValue +
			" -> " + o.newValue);
}

// "start": "13:42:30" or null.
static void clockField(JsonWriter &w, const char *name, long long msOfDay)
{
	if (msOfDay >= 0)
		w.field(name, formatClockTime(msOfDay));
	else
		w.fieldNull(name);
}

// Body of GET and PUT .../start-time (batch 3).
static std::string startBody(int bib, const EntryOutcome &o, bool put)
{
	JsonWriter w;
	w.beginObject().field("bib", bib).field("name", o.name).field("status", o.status)
		.field("interval_start", o.start.interval).field("start_gate", o.start.gate);
	clockField(w, "start", o.start.drawnMs);
	clockField(w, "actual_start", o.start.actualMs);
	w.field("source", o.start.api ? "api" : "program");
	if (put) {
		w.field("changed", o.changed);
		clockField(w, "previous_start", o.start.previousMs);
	}
	w.endObject();
	return w.str();
}

void RestService::handleStartTime(ServiceResult &res, const HttpRequest &req, const RouteDef &r,
	const RouteMatch &m, const AuthResult &a, const std::string &client, long long nowMs,
	int utcOffsetMin)
{
	bool put = r.id == R_V1_COMPETITOR_START_SET;
	EntryRequest e;
	e.op = ENTRY_START_TIME;
	e.action = put ? ENTRY_SET : ENTRY_READ;
	e.bib = pathNumber(m.param("bib"), 5);

	if (!put) {
		// A read for the ETag of the record: the rights of the operation and
		// loaded data, no link check and no audit entry.
		EntryRights rights;
		rights.roles = a.roles;
		rights.ops = a.entryOps;
		rights.force = a.entryForce;
		EntryCheck c = checkEntryRights(cfg_.entry, rights, ENTRY_START_TIME, false);
		if (c.ok() && (!data_ || !data_->ready()))
			c = EntryCheck::fail(503, "not_ready", "Competition data is not loaded yet.");
		if (c.ok() && e.bib == 0)
			c = EntryCheck::fail(404, "competitor_not_found", "Unknown bib.");
		EntryOutcome o;
		if (c.ok()) {
			o = data_->enter(e);
			c = o.check;
		}
		if (c.ok())
			sendJson(res, req, startBody(e.bib, o, false));
		else {
			sendError(res, &req, c.status, c.error, c.message);
			if (c.status == 503)
				res.response.setHeader("Retry-After", "5");
		}
		res.response.setHeader("Cache-Control", "no-store");
		if (!o.etag.empty())
			res.response.setHeader("ETag", o.etag);
		return;
	}

	AuditEntry audit;
	audit.timeMs = nowMs;
	audit.clientId = a.clientId;
	audit.client = client;
	audit.operation = "start_time";
	audit.method = req.method;
	audit.path = req.path;
	audit.bib = e.bib;

	EntryBody body;
	long long startMs = -1;
	EntryCheck c = parseStartBody(req.body, body, startMs);
	audit.reason = body.reason;
	if (c.ok())
		audit.newValue = formatClockTime(startMs);
	const std::string *qf = req.param("force");
	if (c.ok() && qf) {
		if (*qf == "true")
			body.force = true;
		else if (*qf != "false")
			c = EntryCheck::fail(400, "invalid_parameter", "force must be true or false.");
	}
	audit.force = body.force;
	if (!c.ok()) {
		sendError(res, &req, c.status, c.error, c.message);
		auditFail(audit, c.error, c.status, utcOffsetMin);
		return;
	}
	if (!entryGate(res, req, a, ENTRY_START_TIME, body.force, audit, utcOffsetMin))
		return;
	if (e.bib == 0) {
		sendError(res, &req, 404, "competitor_not_found", "Unknown bib.");
		auditFail(audit, "competitor_not_found", 404, utcOffsetMin);
		return;
	}
	// V-SYO-5: a new start time needs the record's ETag (GET .../start-time).
	const std::string *im = req.header("If-Match");
	if (!im) {
		c = checkIfMatch(0, std::string(), true);
		sendError(res, &req, c.status, c.error, c.message);
		auditFail(audit, c.error, c.status, utcOffsetMin);
		return;
	}
	e.force = body.force;
	e.hasIfMatch = true;
	e.ifMatch = *im;
	e.startMs = startMs;

	EntryOutcome o = data_->enter(e);
	if (!o.oldValue.empty())
		audit.oldValue = o.oldValue;
	if (!o.newValue.empty())
		audit.newValue = o.newValue;
	audit.changed = o.changed;
	audit.status = o.check.status;
	audit.result = o.check.ok() ? std::string("ok") : o.check.error;
	audit_.add(audit, utcOffsetMin);

	if (o.check.ok())
		sendJson(res, req, startBody(e.bib, o, true));
	else {
		sendError(res, &req, o.check.status, o.check.error, o.check.message);
		if (o.check.status == 503)
			res.response.setHeader("Retry-After", "5");
	}
	res.response.setHeader("Cache-Control", "no-store");
	if (!o.etag.empty())
		res.response.setHeader("ETag", o.etag);
	if (o.changed)
		res.log.push_back("entry " + client + " start_time bib=" + itos(e.bib) +
			(a.clientId.empty() ? std::string() : " client=" + a.clientId) + " " +
			(o.oldValue.empty() ? std::string("-") : o.oldValue) + " -> " + o.newValue);
}

// "2045678", "2045678 L" (rental) or "" (no card): old and new value of
// the audit log.
static std::string cardValue(long long card, bool rental)
{
	if (!card)
		return std::string();
	return itos((long)card) + (rental ? " L" : "");
}

void RestService::handleBadge(ServiceResult &res, const HttpRequest &req, const RouteDef &r,
	const RouteMatch &m, const AuthResult &a, const std::string &client, long long nowMs,
	int utcOffsetMin)
{
	bool relay = r.id == R_V1_TEAM_LEG_BADGE;
	EntryRequest e;
	e.op = ENTRY_BADGE;
	e.action = ENTRY_SET;
	e.bib = pathNumber(m.param("bib"), 5);
	e.leg = relay ? pathNumber(m.param("leg"), 3) : 0;

	AuditEntry audit;
	audit.timeMs = nowMs;
	audit.clientId = a.clientId;
	audit.client = client;
	audit.operation = "badge";
	audit.method = req.method;
	audit.path = req.path;
	audit.bib = e.bib;
	audit.leg = e.leg;

	EntryBody body;
	EntryCheck c = parseBadgeBody(req.body, body, e.card, e.slot, e.rental);
	audit.reason = body.reason;
	if (c.ok())
		audit.newValue = cardValue(e.card, e.rental == 1);
	const std::string *qf = req.param("force");
	if (c.ok() && qf) {
		if (*qf == "true")
			body.force = true;
		else if (*qf != "false")
			c = EntryCheck::fail(400, "invalid_parameter", "force must be true or false.");
	}
	audit.force = body.force;
	if (!c.ok()) {
		sendError(res, &req, c.status, c.error, c.message);
		auditFail(audit, c.error, c.status, utcOffsetMin);
		return;
	}
	if (!entryGate(res, req, a, ENTRY_BADGE, body.force, audit, utcOffsetMin))
		return;
	if (e.bib == 0 || (relay && e.leg == 0)) {
		const char *code = e.bib == 0 ? (relay ? "team_not_found" : "competitor_not_found") : "leg_not_found";
		sendError(res, &req, 404, code, e.bib == 0 ? "Unknown bib." : "Unknown leg.");
		auditFail(audit, code, 404, utcOffsetMin);
		return;
	}
	e.force = body.force;
	// If-Match is optional (decision 164): the card is set, not changed
	// relative to its value, and there is no GET of the card.
	const std::string *im = req.header("If-Match");
	if (im) {
		e.hasIfMatch = true;
		e.ifMatch = *im;
	}

	EntryOutcome o = data_->enter(e);
	if (o.found) {
		audit.oldValue = o.oldValue;
		audit.newValue = o.newValue;
	}
	audit.changed = o.changed;
	audit.status = o.check.status;
	audit.result = o.check.ok() ? std::string("ok") : o.check.error;
	audit_.add(audit, utcOffsetMin);

	if (o.check.ok()) {
		JsonWriter w;
		w.beginObject().field("bib", e.bib);
		if (relay)
			w.field("leg", e.leg);
		w.field("name", o.name).field("slot", e.slot);
		if (o.badge.card)
			w.field("card", o.badge.card);
		else
			w.fieldNull("card");
		w.field("rental", o.badge.rental);
		if (o.badge.previousCard)
			w.field("previous_card", o.badge.previousCard);
		else
			w.fieldNull("previous_card");
		w.field("changed", o.changed).field("readout_kept", o.badge.readoutKept);
		if (!relay) {
			w.key("stages").beginArray();
			for (size_t i = 0; i < o.badge.stages.size(); i++)
				w.value(o.badge.stages[i]);
			w.endArray();
		}
		w.endObject();
		sendJson(res, req, w.str());
	}
	else if (o.check.error == "card_in_use") {
		// V-SYO-14: the answer names the holder of the card.
		JsonWriter w;
		w.beginObject().field("error", o.check.error).field("message", o.check.message)
			.field("holder", o.badge.holder);
		if (o.badge.holderLeg)
			w.field("holder_leg", o.badge.holderLeg);
		w.endObject();
		sendJson(res, req, w.str());
		res.response.status = 409;
	}
	else {
		sendError(res, &req, o.check.status, o.check.error, o.check.message);
		if (o.check.status == 503)
			res.response.setHeader("Retry-After", "5");
	}
	res.response.setHeader("Cache-Control", "no-store");
	if (!o.etag.empty())
		res.response.setHeader("ETag", o.etag);
	if (o.changed)
		res.log.push_back("entry " + client + " badge bib=" + itos(e.bib) +
			(relay ? " leg=" + itos(e.leg) : std::string()) +
			(a.clientId.empty() ? std::string() : " client=" + a.clientId) + " " +
			(o.oldValue.empty() ? std::string("-") : o.oldValue) + " -> " + o.newValue);
}

// Body of GET and PUT .../penalties (batch 5).
static std::string penaltiesBody(const EntryRequest &e, bool relay, const EntryOutcome &o, bool put)
{
	JsonWriter w;
	w.beginObject().field("bib", e.bib);
	if (relay)
		w.field("leg", e.leg);
	w.field("name", o.name).field("status", o.status);
	w.key("shootings");
	writePenaltyArray(w, o.penalties.shootings);
	w.field("total", penaltyTotal(o.penalties.shootings))
		.field("max_misses", o.penalties.maxMisses);
	if (put) {
		w.field("changed", o.changed);
		w.key("previous_shootings");
		writePenaltyArray(w, o.penalties.previous);
	}
	w.endObject();
	return w.str();
}

void RestService::handlePenalties(ServiceResult &res, const HttpRequest &req, const RouteDef &r,
	const RouteMatch &m, const AuthResult &a, const std::string &client, long long nowMs,
	int utcOffsetMin)
{
	bool relay = r.id == R_V1_TEAM_LEG_PENALTIES || r.id == R_V1_TEAM_LEG_PENALTIES_SET ||
		r.id == R_V1_TEAM_LEG_PENALTY;
	bool get = r.id == R_V1_COMPETITOR_PENALTIES || r.id == R_V1_TEAM_LEG_PENALTIES;
	bool one = r.id == R_V1_COMPETITOR_PENALTY || r.id == R_V1_TEAM_LEG_PENALTY;
	EntryRequest e;
	e.op = ENTRY_PENALTIES;
	e.action = get ? ENTRY_READ : ENTRY_SET;
	e.bib = pathNumber(m.param("bib"), 5);
	e.leg = relay ? pathNumber(m.param("leg"), 3) : 0;
	const char *notFound = relay ? "team_not_found" : "competitor_not_found";

	if (get) {
		// A read for the ETag of the record, as GET .../start-time.
		EntryRights rights;
		rights.roles = a.roles;
		rights.ops = a.entryOps;
		rights.force = a.entryForce;
		EntryCheck c = checkEntryRights(cfg_.entry, rights, ENTRY_PENALTIES, false);
		if (c.ok() && (!data_ || !data_->ready()))
			c = EntryCheck::fail(503, "not_ready", "Competition data is not loaded yet.");
		if (c.ok() && e.bib == 0)
			c = EntryCheck::fail(404, notFound, "Unknown bib.");
		if (c.ok() && relay && e.leg == 0)
			c = EntryCheck::fail(404, "leg_not_found", "Unknown leg.");
		EntryOutcome o;
		if (c.ok()) {
			o = data_->enter(e);
			c = o.check;
		}
		if (c.ok())
			sendJson(res, req, penaltiesBody(e, relay, o, false));
		else {
			sendError(res, &req, c.status, c.error, c.message);
			if (c.status == 503)
				res.response.setHeader("Retry-After", "5");
		}
		res.response.setHeader("Cache-Control", "no-store");
		if (!o.etag.empty())
			res.response.setHeader("ETag", o.etag);
		return;
	}

	AuditEntry audit;
	audit.timeMs = nowMs;
	audit.clientId = a.clientId;
	audit.client = client;
	audit.operation = "penalties";
	audit.method = req.method;
	audit.path = req.path;
	audit.bib = e.bib;
	audit.leg = e.leg;

	EntryBody body;
	EntryCheck c = one ? parseMissesBody(req.body, body, e.shootings) :
		parsePenaltiesBody(req.body, body, e.shootings);
	audit.reason = body.reason;
	const std::string *qf = req.param("force");
	if (c.ok() && qf) {
		if (*qf == "true")
			body.force = true;
		else if (*qf != "false")
			c = EntryCheck::fail(400, "invalid_parameter", "force must be true or false.");
	}
	audit.force = body.force;
	if (!c.ok()) {
		sendError(res, &req, c.status, c.error, c.message);
		auditFail(audit, c.error, c.status, utcOffsetMin);
		return;
	}
	if (!entryGate(res, req, a, ENTRY_PENALTIES, body.force, audit, utcOffsetMin))
		return;
	if (e.bib == 0 || (relay && e.leg == 0)) {
		const char *code = e.bib == 0 ? notFound : "leg_not_found";
		sendError(res, &req, 404, code, e.bib == 0 ? "Unknown bib." : "Unknown leg.");
		auditFail(audit, code, 404, utcOffsetMin);
		return;
	}
	if (one) {
		e.shooting = pathNumber(m.param("n"), 2);
		if (e.shooting == 0) {
			c = EntryCheck::fail(422, "invalid_penalty", "The shooting number must be 1 or more.");
			sendError(res, &req, c.status, c.error, c.message);
			auditFail(audit, c.error, c.status, utcOffsetMin);
			return;
		}
	}
	// V-SYO-18: the whole table needs the record's ETag (GET .../penalties);
	// one shooting does not.
	const std::string *im = req.header("If-Match");
	if (!im && !one) {
		c = checkIfMatch(0, std::string(), true);
		sendError(res, &req, c.status, c.error, c.message);
		auditFail(audit, c.error, c.status, utcOffsetMin);
		return;
	}
	e.force = body.force;
	if (im) {
		e.hasIfMatch = true;
		e.ifMatch = *im;
	}

	EntryOutcome o = data_->enter(e);
	if (o.found) {
		audit.oldValue = o.penalties.previous;
		audit.newValue = o.penalties.shootings;
	}
	audit.changed = o.changed;
	audit.status = o.check.status;
	audit.result = o.check.ok() ? std::string("ok") : o.check.error;
	audit_.add(audit, utcOffsetMin);

	if (o.check.ok())
		sendJson(res, req, penaltiesBody(e, relay, o, true));
	else {
		sendError(res, &req, o.check.status, o.check.error, o.check.message);
		if (o.check.status == 503)
			res.response.setHeader("Retry-After", "5");
	}
	res.response.setHeader("Cache-Control", "no-store");
	if (!o.etag.empty())
		res.response.setHeader("ETag", o.etag);
	if (o.changed)
		res.log.push_back("entry " + client + " penalties bib=" + itos(e.bib) +
			(relay ? " leg=" + itos(e.leg) : std::string()) +
			(a.clientId.empty() ? std::string() : " client=" + a.clientId) + " " +
			o.penalties.previous + " -> " + o.penalties.shootings);
}

// Body of GET and POST .../penalty-laps (batch 7).
static std::string penaltyLapsBody(const EntryRequest &e, bool relay, const EntryOutcome &o, bool post)
{
	int total = penaltyTotal(o.penalties.shootings);
	JsonWriter w;
	w.beginObject().field("bib", e.bib);
	if (relay)
		w.field("leg", e.leg);
	w.field("name", o.name).field("status", o.status);
	w.key("shootings");
	writePenaltyArray(w, o.penalties.shootings);
	w.field("total", total)
		.field("laps_skied", o.laps.skied)
		.field("laps_open", total - o.laps.skied)
		.field("lap_store", lapStoreName(o.laps.store));
	if (post)
		w.field("changed", o.changed)
			.field("added", o.laps.skied - o.laps.previous)
			.field("previous_laps_skied", o.laps.previous);
	w.endObject();
	return w.str();
}

void RestService::handlePenaltyLaps(ServiceResult &res, const HttpRequest &req, const RouteDef &r,
	const RouteMatch &m, const AuthResult &a, const std::string &client, long long nowMs,
	int utcOffsetMin)
{
	bool relay = r.id == R_V1_TEAM_LEG_PENALTY_LAPS || r.id == R_V1_TEAM_LEG_PENALTY_LAPS_ADD;
	bool get = r.id == R_V1_COMPETITOR_PENALTY_LAPS || r.id == R_V1_TEAM_LEG_PENALTY_LAPS;
	EntryRequest e;
	e.op = ENTRY_PENALTY_LAPS;
	e.action = get ? ENTRY_READ : ENTRY_SET;
	e.bib = pathNumber(m.param("bib"), 5);
	e.leg = relay ? pathNumber(m.param("leg"), 3) : 0;
	const char *notFound = relay ? "team_not_found" : "competitor_not_found";

	if (get) {
		// A read, as GET .../penalties: no link check and no audit entry.
		EntryRights rights;
		rights.roles = a.roles;
		rights.ops = a.entryOps;
		rights.force = a.entryForce;
		EntryCheck c = checkEntryRights(cfg_.entry, rights, ENTRY_PENALTY_LAPS, false);
		if (c.ok() && (!data_ || !data_->ready()))
			c = EntryCheck::fail(503, "not_ready", "Competition data is not loaded yet.");
		if (c.ok() && e.bib == 0)
			c = EntryCheck::fail(404, notFound, "Unknown bib.");
		if (c.ok() && relay && e.leg == 0)
			c = EntryCheck::fail(404, "leg_not_found", "Unknown leg.");
		EntryOutcome o;
		if (c.ok()) {
			o = data_->enter(e);
			c = o.check;
		}
		if (c.ok())
			sendJson(res, req, penaltyLapsBody(e, relay, o, false));
		else {
			sendError(res, &req, c.status, c.error, c.message);
			if (c.status == 503)
				res.response.setHeader("Retry-After", "5");
		}
		res.response.setHeader("Cache-Control", "no-store");
		if (!o.etag.empty())
			res.response.setHeader("ETag", o.etag);
		return;
	}

	AuditEntry audit;
	audit.timeMs = nowMs;
	audit.clientId = a.clientId;
	audit.client = client;
	audit.operation = "penalty_laps";
	audit.method = req.method;
	audit.path = req.path;
	audit.bib = e.bib;
	audit.leg = e.leg;

	EntryBody body;
	EntryCheck c = parsePenaltyLapsBody(req.body, body, e.laps);
	audit.reason = body.reason;
	audit.force = body.force;
	if (!c.ok()) {
		sendError(res, &req, c.status, c.error, c.message);
		auditFail(audit, c.error, c.status, utcOffsetMin);
		return;
	}
	if (!entryGate(res, req, a, ENTRY_PENALTY_LAPS, body.force, audit, utcOffsetMin))
		return;
	if (e.bib == 0 || (relay && e.leg == 0)) {
		const char *code = e.bib == 0 ? notFound : "leg_not_found";
		sendError(res, &req, 404, code, e.bib == 0 ? "Unknown bib." : "Unknown leg.");
		auditFail(audit, code, 404, utcOffsetMin);
		return;
	}
	// If-Match is optional: the laps are added to the count under the lock,
	// as one shooting is set (V-SYO-18). A given tag is checked.
	const std::string *im = req.header("If-Match");
	e.force = body.force;
	if (im) {
		e.hasIfMatch = true;
		e.ifMatch = *im;
	}

	EntryOutcome o = data_->enter(e);
	if (o.found) {
		audit.oldValue = itos(o.laps.previous);
		audit.newValue = itos(o.laps.skied);
	}
	audit.changed = o.changed;
	audit.status = o.check.status;
	audit.result = o.check.ok() ? std::string("ok") : o.check.error;
	audit_.add(audit, utcOffsetMin);

	if (o.check.ok())
		sendJson(res, req, penaltyLapsBody(e, relay, o, true));
	else {
		sendError(res, &req, o.check.status, o.check.error, o.check.message);
		if (o.check.status == 503)
			res.response.setHeader("Retry-After", "5");
	}
	res.response.setHeader("Cache-Control", "no-store");
	if (!o.etag.empty())
		res.response.setHeader("ETag", o.etag);
	if (o.changed)
		res.log.push_back("entry " + client + " penalty_laps bib=" + itos(e.bib) +
			(relay ? " leg=" + itos(e.leg) : std::string()) +
			(a.clientId.empty() ? std::string() : " client=" + a.clientId) + " " +
			itos(o.laps.previous) + " -> " + itos(o.laps.skied));
}

// GET /api/v1/penalties (batch 7, V-SYO-29): shooting penalties and laps
// skied by competitor or leg. Needs the penalties or the penalty_laps
// operation; a read without the link check and the audit log.
void RestService::handlePenaltyList(ServiceResult &res, const HttpRequest &req, const AuthResult &a,
	long long nowMs, int utcOffsetMin)
{
	EntryRights rights;
	rights.roles = a.roles;
	rights.ops = a.entryOps;
	rights.force = a.entryForce;
	EntryCheck c = checkEntryRights(cfg_.entry, rights, ENTRY_PENALTY_LAPS, false);
	if (!c.ok() && c.error == "operation_not_allowed") {
		EntryCheck c2 = checkEntryRights(cfg_.entry, rights, ENTRY_PENALTIES, false);
		if (c2.ok())
			c = c2;
	}
	int filter = PENALTY_LIST_RECORDED;
	const std::string *pf = req.param("filter");
	if (c.ok() && pf && !parsePenaltyListFilter(*pf, filter))
		c = EntryCheck::fail(400, "invalid_parameter", "filter must be recorded, open or all.");
	if (c.ok() && (!data_ || !data_->ready()))
		c = EntryCheck::fail(503, "not_ready", "Competition data is not loaded yet.");
	std::vector<PenaltyRow> rows;
	int store = LAPS_LOCAL_LOG;
	if (c.ok()) {
		HandlerResult h = data_->penaltyList(rows, store);
		if (h.status != 200)
			c = EntryCheck::fail(h.status, h.error.c_str(), h.message);
	}
	if (!c.ok()) {
		sendError(res, &req, c.status, c.error, c.message);
		if (c.status == 503)
			res.response.setHeader("Retry-After", "5");
		res.response.setHeader("Cache-Control", "no-store");
		return;
	}
	static const char *const FILTERS[] = { "recorded", "open", "all" };
	JsonWriter w;
	w.beginObject()
		.field("generated", isoTime(nowMs, utcOffsetMin))
		.field("filter", FILTERS[filter])
		.field("lap_store", lapStoreName(store));
	w.key("rows").beginArray();
	int n = 0;
	for (size_t i = 0; i < rows.size(); i++)
		if (penaltyRowListed(rows[i], filter)) {
			writePenaltyRow(w, rows[i], app_.relay);
			n++;
		}
	w.endArray().field("count", n).endObject();
	sendJson(res, req, w.str());
	res.response.setHeader("Cache-Control", "no-store");
}

// "Last|First;club;license": audit value of a runner (batch 6).
static std::string runnerValue(const RunnerInfo &r)
{
	return r.lastName + "|" + r.firstName + ";" + r.club + ";" + (r.license ? itos(r.license) : std::string());
}

static void runnerFields(JsonWriter &w, const RunnerInfo &r)
{
	w.field("first_name", r.firstName).field("last_name", r.lastName);
	if (r.club.empty())
		w.fieldNull("club");
	else
		w.field("club", r.club);
	if (r.license)
		w.field("license", r.license);
	else
		w.fieldNull("license");
}

void RestService::handleRunner(ServiceResult &res, const HttpRequest &req, const RouteMatch &m,
	const AuthResult &a, const std::string &client, long long nowMs, int utcOffsetMin)
{
	EntryRequest e;
	e.op = ENTRY_RUNNER;
	e.action = ENTRY_SET;
	e.bib = pathNumber(m.param("bib"), 5);
	e.leg = pathNumber(m.param("leg"), 3);

	AuditEntry audit;
	audit.timeMs = nowMs;
	audit.clientId = a.clientId;
	audit.client = client;
	audit.operation = "runner";
	audit.method = req.method;
	audit.path = req.path;
	audit.bib = e.bib;
	audit.leg = e.leg;

	EntryBody body;
	EntryCheck c = parseRunnerBody(req.body, body, e);
	audit.reason = body.reason;
	const std::string *qf = req.param("force");
	if (c.ok() && qf) {
		if (*qf == "true")
			body.force = true;
		else if (*qf != "false")
			c = EntryCheck::fail(400, "invalid_parameter", "force must be true or false.");
	}
	audit.force = body.force;
	if (!c.ok()) {
		sendError(res, &req, c.status, c.error, c.message);
		auditFail(audit, c.error, c.status, utcOffsetMin);
		return;
	}
	if (!entryGate(res, req, a, ENTRY_RUNNER, body.force, audit, utcOffsetMin))
		return;
	if (e.bib == 0 || e.leg == 0) {
		const char *code = e.bib == 0 ? "team_not_found" : "leg_not_found";
		sendError(res, &req, 404, code, e.bib == 0 ? "Unknown bib." : "Unknown leg.");
		auditFail(audit, code, 404, utcOffsetMin);
		return;
	}
	// The club is checked here; the name needs the record and the
	// program's encoding (adapter).
	if (e.hasClub) {
		c = runnerClub(e.club, 30);
		if (!c.ok()) {
			sendError(res, &req, c.status, c.error, c.message);
			auditFail(audit, c.error, c.status, utcOffsetMin);
			return;
		}
	}
	e.force = body.force;
	// If-Match is optional (decision 177).
	const std::string *im = req.header("If-Match");
	if (im) {
		e.hasIfMatch = true;
		e.ifMatch = *im;
	}

	EntryOutcome o = data_->enter(e);
	if (o.found) {
		audit.oldValue = runnerValue(o.runner.before);
		audit.newValue = runnerValue(o.check.ok() ? o.runner.after : o.runner.before);
	}
	audit.changed = o.changed;
	audit.status = o.check.status;
	audit.result = o.check.ok() ? std::string("ok") : o.check.error;
	audit_.add(audit, utcOffsetMin);

	if (o.check.ok()) {
		JsonWriter w;
		w.beginObject().field("bib", e.bib).field("leg", e.leg).field("name", o.name)
			.field("status", o.status);
		runnerFields(w, o.runner.after);
		w.field("changed", o.changed);
		w.key("previous").beginObject();
		runnerFields(w, o.runner.before);
		w.endObject();
		w.endObject();
		sendJson(res, req, w.str());
	}
	else {
		sendError(res, &req, o.check.status, o.check.error, o.check.message);
		if (o.check.status == 503)
			res.response.setHeader("Retry-After", "5");
	}
	res.response.setHeader("Cache-Control", "no-store");
	if (!o.etag.empty())
		res.response.setHeader("ETag", o.etag);
	if (o.changed)
		res.log.push_back("entry " + client + " runner bib=" + itos(e.bib) + " leg=" + itos(e.leg) +
			(a.clientId.empty() ? std::string() : " client=" + a.clientId) + " " +
			runnerValue(o.runner.before) + " -> " + runnerValue(o.runner.after));
}

void RestService::auditStartOverrides(int utcOffsetMin)
{
	if (!data_)
		return;
	std::vector<StartOverride> list;
	data_->startOverrides(list);
	for (size_t i = 0; i < list.size(); i++) {
		AuditEntry e;
		e.timeMs = list[i].atMs;
		e.client = "program";
		e.operation = "start_time";
		e.bib = list[i].bib;
		e.oldValue = formatClockTime(list[i].apiMs);
		e.newValue = formatClockTime(list[i].newMs);
		e.reason = "A start time set through the API was replaced by the program (V-SYO-3b).";
		e.changed = true;
		e.result = "overridden";
		audit_.add(e, utcOffsetMin);
	}
}

void RestService::handleDnsBatch(ServiceResult &res, const HttpRequest &req, const AuthResult &a,
	const std::string &client, long long nowMs, int utcOffsetMin)
{
	AuditEntry audit;
	audit.timeMs = nowMs;
	audit.clientId = a.clientId;
	audit.client = client;
	audit.operation = "dns";
	audit.method = req.method;
	audit.path = req.path;

	std::vector<DnsBatchItem> items;
	EntryBody body;
	EntryCheck c = parseDnsBatch(req.body, app_.relay, DNS_BATCH_MAX, items, body);
	audit.reason = body.reason;
	audit.force = body.force;
	if (!c.ok()) {
		sendError(res, &req, c.status, c.error, c.message);
		auditFail(audit, c.error, c.status, utcOffsetMin);
		return;
	}
	if (!entryGate(res, req, a, ENTRY_DNS, body.force, audit, utcOffsetMin))
		return;

	JsonWriter w;
	w.beginObject().field("generated", isoTime(nowMs, utcOffsetMin))
		.field("total", (long long)items.size());
	int changed = 0, failed = 0;
	w.key("results").beginArray();
	for (size_t i = 0; i < items.size(); i++) {
		EntryRequest e;
		e.op = ENTRY_DNS;
		e.action = ENTRY_SET;
		e.bib = items[i].bib;
		e.leg = items[i].leg;
		e.force = body.force;
		EntryOutcome o = data_->enter(e);
		AuditEntry ai = audit;
		ai.bib = e.bib;
		ai.leg = e.leg;
		ai.oldValue = o.oldValue;
		ai.newValue = o.newValue;
		ai.changed = o.changed;
		ai.status = o.check.status;
		ai.result = o.check.ok() ? std::string("ok") : o.check.error;
		audit_.add(ai, utcOffsetMin);
		if (o.changed)
			changed++;
		if (!o.check.ok())
			failed++;

		w.beginObject().field("bib", e.bib);
		if (app_.relay)
			w.field("leg", e.leg);
		w.field("http_status", o.check.status).field("changed", o.changed);
		if (o.found)
			w.field("name", o.name).field("status", o.status);
		else
			w.fieldNull("name").fieldNull("status");
		if (o.check.ok())
			w.fieldNull("error");
		else
			w.field("error", o.check.error);
		w.field("message", o.found ? o.message : o.check.message);
		w.endObject();
	}
	w.endArray().field("changed", changed).field("failed", failed).endObject();
	sendJson(res, req, w.str());
	res.response.setHeader("Cache-Control", "no-store");
	res.log.push_back("entry " + client + " dns batch=" + itos((long long)items.size()) +
		" changed=" + itos(changed) + (a.clientId.empty() ? std::string() : " client=" + a.clientId));
}

void RestService::finishDocument(ServiceResult &res, const HttpRequest &req, const DocOutcome &o)
{
	HttpResponse &r = res.response;
	res.docWait = false;
	if (o.state == DOC_READY) {
		writeDocResponse(r, req, o.doc, res.docFilename, res.docDownload, false, 0);
	}
	else {
		int st = 503;
		std::string code = "timeout", msg = "The document was not ready in time; try again.";
		if (o.state == DOC_FAILED) {
			st = o.status;
			code = o.error;
			msg = o.message;
		}
		r.status = st;
		r.setHeader("Content-Type", "application/json; charset=utf-8");
		r.setHeader("Cache-Control", "no-store");
		if (st == 503)
			r.setHeader("Retry-After", "5");
		r.body = errorBody(code, msg);
	}
	char s[8];
	sprintf(s, "%d", r.status);
	res.log.push_back(res.docLogLine + " " + s);
}

// ------------------------------------------------------------ WebSocket

static const size_t WS_POLL_LIMIT = 200;        // event messages per poll
static const long long WS_CONTEXT_MS = 10000;   // class names etc. refreshed
// Decision 144 (review of #116, R5): controls and classes in one
// connection's subscription, and client messages per second.
static const size_t WS_MAX_SUBSCRIPTION_ITEMS = 200;
static const int WS_MAX_MESSAGES_PER_S = 20;

void RestService::wsRefreshContext(WsSession &s, long long nowMs, int utcOffsetMin)
{
	s.ctx = PassingsContext();
	if (data_)
		data_->eventContext(s.ctx);
	s.ctx.utcOffsetMin = utcOffsetMin;
	s.ctx.showCard = (s.roles & ROLE_SAFETY) != 0;   // V-WS-6, V-MAL-5
	s.ctxAtMs = nowMs;
}

std::vector<std::string> RestService::wsOpen(WsSession &s, long long nowMs, int utcOffsetMin)
{
	std::vector<std::string> out;
	wsRefreshContext(s, nowMs, utcOffsetMin);
	EventQuery q;
	q.limit = 1;
	EventQueryResult r;
	if (data_)
		data_->queryEvents(q, r);
	s.cursor = r.lastSeq;
	out.push_back(wsHelloMessage(app_, data_ ? data_->stage() : 0, r.lastSeq, nowMs, utcOffsetMin));
	return out;
}

// Buffered events after since (V-WS-4); a gap when they are no longer
// held or when there are more than websocket.max_queue of them.
void RestService::wsResume(WsSession &s, long long since, std::vector<std::string> &out)
{
	size_t maxQueue = cfg_.websocket.maxQueue > 0 ? (size_t)cfg_.websocket.maxQueue : 1000;
	EventQueryResult r;
	if (!data_ || !data_->queryEvents(wsResumeQuery(s.sub, since, maxQueue), r))
		return;
	if (r.gap || r.more || r.lastSeq - since > (long long)maxQueue) {
		EventQuery all;
		all.since = since;
		all.limit = 1;
		all.newestFirst = false;
		EventQueryResult o;
		data_->queryEvents(all, o);
		long long oldest = o.events.empty() ? r.lastSeq : o.events[0].seq;
		out.push_back(wsGapMessage(since, oldest, r.lastSeq));
		s.cursor = r.lastSeq;
		return;
	}
	for (size_t i = 0; i < r.events.size(); i++) {
		size_t before = out.size();
		wsMessagesFor(s.sub, r.events[i], s.ctx, out);   // with derived events (V-PST-6)
		s.messages += (long long)(out.size() - before);
		wsMessages_ += (long long)(out.size() - before);
	}
	s.cursor = r.lastSeq;
}

std::vector<std::string> RestService::wsText(WsSession &s, const std::string &text, long long nowMs,
	int utcOffsetMin)
{
	std::vector<std::string> out;
	// Checked first: a subscribe takes the program's lock.
	if (nowMs - s.rateWindowMs >= 1000 || nowMs < s.rateWindowMs) {
		s.rateWindowMs = nowMs;
		s.rateCount = 0;
	}
	if (++s.rateCount > WS_MAX_MESSAGES_PER_S) {
		s.closeCode = WS_CLOSE_POLICY;
		s.closeReason = "too many messages";
		return out;
	}
	if (nowMs - s.ctxAtMs > WS_CONTEXT_MS)
		wsRefreshContext(s, nowMs, utcOffsetMin);
	WsClientMessage m;
	std::string code, message;
	if (!parseWsClientMessage(text, s.ctx.classNames, m, code, message)) {
		// The connection stays open (decision 77).
		out.push_back(wsErrorMessage(code, message, m.id));
		return out;
	}
	if (m.op == WS_CLIENT_PING) {
		out.push_back(wsPongMessage(m.id, nowMs, utcOffsetMin));
		return out;
	}
	if (m.op == WS_CLIENT_SUBSCRIBE) {
		WsSubscription next = s.sub;
		applyWsMessage(next, m);
		if (next.points.size() + next.classIds.size() > WS_MAX_SUBSCRIPTION_ITEMS) {
			// The subscription stays as it was (decision 144).
			out.push_back(wsErrorMessage("invalid_parameter",
				"A subscription holds at most 200 controls and classes.", m.id));
			return out;
		}
		wsRefreshContext(s, nowMs, utcOffsetMin);
	}
	applyWsMessage(s.sub, m);
	EventQuery q;
	q.limit = 1;
	EventQueryResult r;
	if (data_)
		data_->queryEvents(q, r);
	out.push_back(wsSubscribedMessage(s.sub, m, s.ctx.classNames, r.lastSeq));
	// A since ahead of the cursor is resumed too: either events the session
	// has not polled yet, or numbers from before a restart (a gap, R3).
	if (m.op == WS_CLIENT_SUBSCRIBE && m.hasSince && m.since != s.cursor)
		wsResume(s, m.since, out);
	return out;
}

std::vector<std::string> RestService::wsPoll(WsSession &s, long long nowMs, int utcOffsetMin)
{
	std::vector<std::string> out;
	if (!data_)
		return out;
	if (!s.sub.active) {
		// Nothing is sent before the first subscribe (decision 75).
		EventQuery q;
		q.limit = 1;
		EventQueryResult r;
		if (data_->queryEvents(q, r))
			s.cursor = r.lastSeq;
		return out;
	}
	EventQueryResult r;
	if (!data_->queryEvents(wsResumeQuery(s.sub, s.cursor, WS_POLL_LIMIT), r))
		return out;
	if (r.lastSeq <= s.cursor && r.events.empty())
		return out;
	if (r.gap) {
		out.push_back(wsGapMessage(s.cursor, r.events.empty() ? r.lastSeq : r.events[0].seq,
			r.lastSeq));
		s.cursor = r.lastSeq;
		return out;
	}
	long long maxQueue = cfg_.websocket.maxQueue > 0 ? cfg_.websocket.maxQueue : 1000;
	if (r.more && r.lastSeq - s.cursor > maxQueue) {
		// The client reads slower than events arrive (V-WS-7).
		s.closeCode = WS_CLOSE_POLICY;
		s.closeReason = "client too slow";
		wsDropped_++;
		return out;
	}
	if (nowMs - s.ctxAtMs > WS_CONTEXT_MS)
		wsRefreshContext(s, nowMs, utcOffsetMin);
	for (size_t i = 0; i < r.events.size(); i++) {
		size_t before = out.size();
		wsMessagesFor(s.sub, r.events[i], s.ctx, out);   // with derived events (V-PST-6)
		s.messages += (long long)(out.size() - before);
		wsMessages_ += (long long)(out.size() - before);
	}
	s.cursor = r.more && !r.events.empty() ? r.events.back().seq : r.lastSeq;
	return out;
}

void RestService::wsClosed(const WsSession &s, const std::string &reason)
{
	(void)s;
	(void)reason;
	if (wsOpen_ > 0)
		wsOpen_--;
}

} // namespace rest
