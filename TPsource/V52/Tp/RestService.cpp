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
#include <stdio.h>

namespace rest {

// Failed key checks (401 invalid/expired key, 403 ip_not_allowed) allowed
// per client address and minute. When used up, every request from that
// address that carries a key gets 429 until the window ends, even with a
// valid key, so guessing cannot go on and the log does not grow.
static const unsigned int AUTH_FAILURES_PER_MIN = 10;

RestService::RestService(const RestConfig &cfg, const AppInfo &app, const ApiDescriptions &docs,
	DataProvider *data)
	: cfg_(cfg), auth_(cfg.authSettings()), app_(app), docs_(docs), data_(data),
	  limiter_((unsigned int)cfg.rateLimitPerMinPerKey), authFailures_(AUTH_FAILURES_PER_MIN),
	  lastPruneMs_(0), cache_((size_t)(cfg.cache.maxBytes > 0 ? cfg.cache.maxBytes : 0)),
	  rejectLog_((unsigned int)cfg.log.maxRejectLinesPerMin)
{
}

void RestService::setConfig(const RestConfig &cfg)
{
	cfg_ = cfg;
	auth_ = cfg.authSettings();
	limiter_.setLimit((unsigned int)cfg.rateLimitPerMinPerKey);
	// Visibility and roles may have changed: cached answers are stale.
	cache_.setMaxBytes((size_t)(cfg.cache.maxBytes > 0 ? cfg.cache.maxBytes : 0));
	cache_.clear();
	rejectLog_.setLimit((unsigned int)cfg.log.maxRejectLinesPerMin);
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
	// Features of this build and configuration (V-VER-4). Phase 1 has no
	// WebSocket, safety picture or documents yet.
	w.key("features").beginObject()
		.field("websocket", false)
		.field("entry", cfg_.entry.enabled)
		.key("documents").beginObject()
			.field("html", false).field("json", false).field("pdf", false).field("iof_xml", false)
		.endObject()
		.field("safety", false)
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

// Self-contained page without external scripts (V-SPEC-6, minimal form).
std::string RestService::docsPage() const
{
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

	RouteMatch m = matchRoute(req.method, req.path);

	// CORS preflight for an allowed origin (V-SEC-3).
	if (req.method == "OPTIONS" && m.status == MATCH_METHOD_NOT_ALLOWED && req.header("Origin")) {
		res.response.status = 204;
		baseHeaders(res.response, &req);
		if (originAllowed(*req.header("Origin"))) {
			res.response.setHeader("Access-Control-Allow-Methods", "GET, HEAD");
			res.response.setHeader("Access-Control-Allow-Headers", "Authorization, X-Api-Key, If-None-Match");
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
		AuthResult a = authenticate(auth_, req, false, client, nowMs / 1000);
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
					if (data_)
						data_->writeApiStats(w);
					w.endObject();
					sendJson(res, req, w.str());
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
					SourceInfo src = data_->source();
					JsonWriter w;
					w.beginObject()
						.field("generated", isoTime(nowMs, utcOffsetMin))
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
					HandlerResult hr = data_->handle(r.id, m, req, a.roles, w);
					data_->done();
					if (hr.status != 200) {
						sendError(res, &req, hr.status, hr.error, hr.message);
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
	char st[8];
	sprintf(st, "%d", res.response.status);
	logRequest(res, nowMs, res.response.status, client + " " + req.method + " " +
		shortenTarget(redactTarget(req.target), (size_t)cfg_.log.maxTarget) + " " + st);
	return res;
}

} // namespace rest
