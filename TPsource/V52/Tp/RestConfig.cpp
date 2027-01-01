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

#include "RestConfig.h"
#include "RestJson.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

namespace rest {

// ---------------------------------------------------------------------
// Defaults (V-KONF-2)

RestConfig::RestConfig()
{
	server.port = 8080;
	server.bindAddress = "127.0.0.1";   // K33: other machines only by choice
	server.maxConnections = 64;
	server.maxRequestBytes = 16384;
	docs.isPublic = true;
	docs.publicDetails = false;
	auth.enabled = true;
	auth.anonymousRoles = ROLE_PUBLIC;   // K33
	auth.allowAnonymousPrivileged = false;
	visibility.commentatorMinLevel = 1;
	visibility.allowBirthYear = false;
	eventsBufferSize = 5000;
	websocket.maxClients = 32;
	websocket.pingIntervalS = 30;
	websocket.maxQueue = 1000;
	safety.maxTimeMin = 240;
	safety.leaderFactor = 2.0;
	safety.startGraceMin = 10;
	safety.staleS = 60;
	estimateMinSamples = 3;
	entry.enabled = false;
	entry.allowForce = false;
	static const char *ops[] = { "dns", "start_time", "badge", "penalties", "runner", "penalty_laps" };
	for (int i = 0; i < 6; i++)
		entry.operations.push_back(ops[i]);
	entry.maxStaleS = 5;
	entry.primary = false;
	entry.auditFile = "restapi-audit.log";
	entry.auditMaxBytes = 10L * 1024 * 1024;
	rateLimitPerMinPerKey = 600;
	cache.maxBytes = 16L * 1024 * 1024;   // review of #113, finding 6: 32-bit process; the load test used at most 4.4 MB
	cache.rebuildMinIntervalMs = 250;
	cache.staleMaxMs = 1000;
	cache.snapshotIntervalMs = 1000;
	documents.pdfPrinter = "Microsoft Print to PDF";
	documents.tempDir = "restapi_tmp";
	documents.queueMax = 10;
	documents.timeoutS = 30;
	documents.minIntervalHtmlS = 10;
	documents.minIntervalPdfS = 30;
	documents.iofMinIntervalS = 30;
	documents.staleMaxS = 120;
	documents.formatCheckIntervalS = 30;
	documents.prewarmMinutes = 10;
	documents.prewarmMax = 50;
	documents.cacheMaxBytes = 32L * 1024 * 1024;   // 32-bit process (decision 101)
	documents.diskCache = false;
	log.file = "restapi.log";
	log.maxBytes = 10 * 1024 * 1024;
	log.maxTarget = 200;
	log.maxRejectLinesPerMin = 120;
}

AuthSettings RestConfig::authSettings() const
{
	AuthSettings s;
	s.enabled = auth.enabled;
	s.anonymousRoles = auth.anonymousRoles;
	s.keys = auth.keys;
	return s;
}

bool isLoopbackAddress(const std::string &a)
{
	return a.compare(0, 4, "127.") == 0 || a == "localhost" || a == "::1";
}

std::vector<std::string> settingsNeedingRestart(const RestConfig &a, const RestConfig &b)
{
	std::vector<std::string> out;
#define REST_CHANGED(field, name) if (!(a.field == b.field)) out.push_back(name)
	REST_CHANGED(server.port, "server.port");
	REST_CHANGED(server.bindAddress, "server.bind_address");
	REST_CHANGED(eventsBufferSize, "events.buffer_size");
	REST_CHANGED(cache.rebuildMinIntervalMs, "cache.rebuild_min_interval_ms");
	REST_CHANGED(cache.staleMaxMs, "cache.stale_max_ms");
	REST_CHANGED(cache.snapshotIntervalMs, "cache.snapshot_interval_ms");
	REST_CHANGED(documents.htmlFormatFile, "documents.html_format_file");
	REST_CHANGED(documents.pdfFormatFile, "documents.pdf_format_file");
	REST_CHANGED(documents.pdfPrinter, "documents.pdf_printer");
	REST_CHANGED(documents.tempDir, "documents.temp_dir");
	REST_CHANGED(documents.queueMax, "documents.queue_max");
	REST_CHANGED(documents.timeoutS, "documents.timeout_s");
	REST_CHANGED(documents.minIntervalHtmlS, "documents.min_interval_html_s");
	REST_CHANGED(documents.minIntervalPdfS, "documents.min_interval_pdf_s");
	REST_CHANGED(documents.iofMinIntervalS, "documents.iof_min_interval_s");
	REST_CHANGED(documents.staleMaxS, "documents.stale_max_s");
	REST_CHANGED(documents.formatCheckIntervalS, "documents.format_check_interval_s");
	REST_CHANGED(documents.prewarmMinutes, "documents.prewarm_minutes");
	REST_CHANGED(documents.prewarmMax, "documents.prewarm_max");
	REST_CHANGED(documents.cacheMaxBytes, "documents.cache_max_bytes");
	REST_CHANGED(documents.diskCache, "documents.disk_cache");
#undef REST_CHANGED
	return out;
}

std::string RestConfig::exposureWarning() const
{
	if (isLoopbackAddress(server.bindAddress))
		return std::string();
	if (auth.enabled && (auth.anonymousRoles & ~(RoleSet)ROLE_PUBLIC) == 0)
		return std::string();
	std::string w = "warning open_api listens on " + server.bindAddress + " and ";
	w += auth.enabled ? "requests without a key get the roles " + formatRoles(auth.anonymousRoles)
		: std::string("authentication is off (roles ") + formatRoles(auth.anonymousRoles) + ")";
	w += ": any machine that reaches this port can read competition data. "
		"Keep the API away from the timing network (V-SEC-6).";
	return w;
}

static std::string joinList(const std::vector<std::string> &v)
{
	std::string out;
	for (size_t i = 0; i < v.size(); i++) {
		if (i)
			out += ',';
		out += v[i];
	}
	return out;
}

static std::string num(long v)
{
	char b[32];
	sprintf(b, "%ld", v);
	return b;
}

static std::string yesNo(bool b)
{
	return b ? "yes" : "no";
}

std::vector<std::string> RestConfig::describe() const
{
	std::vector<std::string> o;
	char b[64];
	o.push_back("server.port = " + num(server.port));
	o.push_back("server.bind_address = " + server.bindAddress);
	o.push_back("server.max_connections = " + num(server.maxConnections));
	o.push_back("server.max_request_bytes = " + num(server.maxRequestBytes));
	o.push_back("server.cors_origins = " + joinList(server.corsOrigins));
	o.push_back("server.public_base_url = " + server.publicBaseUrl);
	o.push_back("server.trusted_proxies = " + joinList(server.trustedProxies));
	o.push_back("docs.public = " + yesNo(docs.isPublic));
	o.push_back("docs.public_details = " + yesNo(docs.publicDetails));
	o.push_back(std::string("auth.mode = ") + (auth.enabled ? "on" : "off"));
	o.push_back("auth.anonymous_roles = " + formatRoles(auth.anonymousRoles));
	o.push_back("auth.allow_anonymous_privileged = " + yesNo(auth.allowAnonymousPrivileged));
	for (size_t i = 0; i < auth.keys.size(); i++) {
		const ApiKey &k = auth.keys[i];
		std::string line = "auth.key = " + k.clientId + " roles=" + formatRoles(k.roles);
		if (!k.allowedIps.empty())
			line += " ip=" + joinList(k.allowedIps);
		if (k.expiresAt)
			line += " expires=" + num((long)k.expiresAt);
		if (!k.entryOps.empty())
			line += " entry_ops=" + joinList(k.entryOps);
		if (k.entryForce)
			line += " entry_force=yes";
		o.push_back(line);
	}
	o.push_back("visibility.commentator_min_level = " + num(visibility.commentatorMinLevel));
	o.push_back("visibility.allow_birth_year = " + yesNo(visibility.allowBirthYear));
	o.push_back("events.buffer_size = " + num(eventsBufferSize));
	o.push_back("websocket.max_clients = " + num(websocket.maxClients));
	o.push_back("websocket.ping_interval_s = " + num(websocket.pingIntervalS));
	o.push_back("websocket.max_queue = " + num(websocket.maxQueue));
	o.push_back("safety.max_time_min = " + num(safety.maxTimeMin));
	sprintf(b, "%.2f", safety.leaderFactor);
	o.push_back(std::string("safety.leader_factor = ") + b);
	o.push_back("safety.start_grace_min = " + num(safety.startGraceMin));
	o.push_back("safety.stale_s = " + num(safety.staleS));
	o.push_back("estimate.min_samples = " + num(estimateMinSamples));
	o.push_back("entry.enabled = " + yesNo(entry.enabled));
	o.push_back("entry.allow_force = " + yesNo(entry.allowForce));
	o.push_back("entry.operations = " + joinList(entry.operations));
	o.push_back("entry.max_stale_s = " + num(entry.maxStaleS));
	o.push_back(std::string("entry.source = ") + (entry.primary ? "primary" : "replica"));
	o.push_back("entry.audit_file = " + entry.auditFile);
	o.push_back("entry.audit_max_bytes = " + num(entry.auditMaxBytes));
	o.push_back("rate_limit.requests_per_min_per_key = " + num(rateLimitPerMinPerKey));
	o.push_back("cache.max_bytes = " + num(cache.maxBytes));
	o.push_back("cache.rebuild_min_interval_ms = " + num(cache.rebuildMinIntervalMs));
	o.push_back("cache.stale_max_ms = " + num(cache.staleMaxMs));
	o.push_back("cache.snapshot_interval_ms = " + num(cache.snapshotIntervalMs));
	o.push_back("documents.html_format_file = " + documents.htmlFormatFile);
	o.push_back("documents.pdf_format_file = " + documents.pdfFormatFile);
	o.push_back("documents.pdf_printer = " + documents.pdfPrinter);
	o.push_back("documents.temp_dir = " + documents.tempDir);
	o.push_back("documents.queue_max = " + num(documents.queueMax));
	o.push_back("documents.timeout_s = " + num(documents.timeoutS));
	o.push_back("documents.min_interval_html_s = " + num(documents.minIntervalHtmlS));
	o.push_back("documents.min_interval_pdf_s = " + num(documents.minIntervalPdfS));
	o.push_back("documents.iof_min_interval_s = " + num(documents.iofMinIntervalS));
	o.push_back("documents.stale_max_s = " + num(documents.staleMaxS));
	o.push_back("documents.format_check_interval_s = " + num(documents.formatCheckIntervalS));
	o.push_back("documents.prewarm_minutes = " + num(documents.prewarmMinutes));
	o.push_back("documents.prewarm_max = " + num(documents.prewarmMax));
	o.push_back("documents.cache_max_bytes = " + num(documents.cacheMaxBytes));
	o.push_back("documents.disk_cache = " + yesNo(documents.diskCache));
	o.push_back("log.file = " + log.file);
	o.push_back("log.max_bytes = " + num(log.maxBytes));
	o.push_back("log.max_target = " + num(log.maxTarget));
	o.push_back("log.max_reject_lines_per_min = " + num(log.maxRejectLinesPerMin));
	return o;
}

// ---------------------------------------------------------------------
// Minimal XML reader: elements, attributes, comments, the XML
// declaration and the five predefined entities plus numeric references.
// No DTD, no CDATA, no namespaces. Character data other than white space
// is an error, because the format keeps every value in attributes.
//
// Calls from this anonymous namespace to functions of namespace rest are
// qualified (rest::...): classic bcc32 does not find them otherwise
// (E2268 "Call to undefined function").

namespace {

struct XmlAttr {
	std::string name;
	std::string value;
	int line;
};

struct XmlNode {
	std::string name;
	int line;
	std::vector<XmlAttr> attrs;
	std::vector<XmlNode> children;
};

class XmlReader {
public:
	XmlReader(const std::string &t) : t_(t), p_(0), line_(1) {}

	bool parse(XmlNode &root, std::string &err)
	{
		if (t_.compare(0, 3, "\xEF\xBB\xBF") == 0)
			p_ = 3;
		if (!rest::isValidUtf8(t_))
			return fail("file is not valid UTF-8", err);
		skipMisc();
		if (p_ >= t_.size() || t_[p_] != '<')
			return fail("root element missing", err);
		if (!element(root, err))
			return false;
		skipMisc();
		if (p_ < t_.size())
			return fail("content after the root element", err);
		return true;
	}

private:
	bool fail(const std::string &msg, std::string &err)
	{
		err = "line " + num(line_) + ": " + msg;
		return false;
	}

	void advance(size_t n)
	{
		for (size_t i = 0; i < n && p_ < t_.size(); i++, p_++)
			if (t_[p_] == '\n')
				line_++;
	}

	void skipSpace()
	{
		while (p_ < t_.size() && (t_[p_] == ' ' || t_[p_] == '\t' || t_[p_] == '\r' || t_[p_] == '\n'))
			advance(1);
	}

	// Skips white space, comments and processing instructions.
	void skipMisc()
	{
		for (;;) {
			skipSpace();
			if (t_.compare(p_, 4, "<!--") == 0) {
				size_t e = t_.find("-->", p_ + 4);
				advance(e == std::string::npos ? t_.size() - p_ : e + 3 - p_);
			}
			else if (t_.compare(p_, 2, "<?") == 0) {
				size_t e = t_.find("?>", p_ + 2);
				advance(e == std::string::npos ? t_.size() - p_ : e + 2 - p_);
			}
			else
				return;
		}
	}

	static bool nameChar(char c)
	{
		return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
			c == '_' || c == '-' || c == '.';
	}

	bool readName(std::string &name)
	{
		size_t b = p_;
		while (p_ < t_.size() && nameChar(t_[p_]))
			p_++;
		name = t_.substr(b, p_ - b);
		return !name.empty();
	}

	bool decodeEntities(const std::string &in, std::string &out, std::string &err)
	{
		out.clear();
		for (size_t i = 0; i < in.size(); i++) {
			if (in[i] != '&') {
				if (in[i] == '<')
					return fail("'<' in attribute value", err);
				out += in[i];
				continue;
			}
			size_t semi = in.find(';', i);
			if (semi == std::string::npos)
				return fail("unterminated entity", err);
			std::string ent = in.substr(i + 1, semi - i - 1);
			if (ent == "amp") out += '&';
			else if (ent == "lt") out += '<';
			else if (ent == "gt") out += '>';
			else if (ent == "quot") out += '"';
			else if (ent == "apos") out += '\'';
			else if (ent.size() > 1 && ent[0] == '#') {
				char *end = 0;
				unsigned long cp = ent[1] == 'x' ? strtoul(ent.c_str() + 2, &end, 16)
					: strtoul(ent.c_str() + 1, &end, 10);
				if (!end || *end || cp == 0)
					return fail("bad character reference", err);
				rest::appendUtf8(out, cp);
			}
			else
				return fail("unknown entity &" + ent + ";", err);
			i = semi;
		}
		return true;
	}

	bool element(XmlNode &node, std::string &err)
	{
		node.line = line_;
		advance(1);  // '<'
		if (!readName(node.name))
			return fail("element name expected", err);
		for (;;) {
			skipSpace();
			if (p_ >= t_.size())
				return fail("unexpected end of file", err);
			if (t_.compare(p_, 2, "/>") == 0) {
				advance(2);
				return true;
			}
			if (t_[p_] == '>') {
				advance(1);
				break;
			}
			XmlAttr a;
			a.line = line_;
			if (!readName(a.name))
				return fail("attribute name expected in <" + node.name + ">", err);
			skipSpace();
			if (p_ >= t_.size() || t_[p_] != '=')
				return fail("'=' expected after " + a.name, err);
			advance(1);
			skipSpace();
			if (p_ >= t_.size() || (t_[p_] != '"' && t_[p_] != '\''))
				return fail("quoted value expected for " + a.name, err);
			char q = t_[p_];
			size_t e = t_.find(q, p_ + 1);
			if (e == std::string::npos)
				return fail("unterminated value of " + a.name, err);
			std::string rawv = t_.substr(p_ + 1, e - p_ - 1);
			advance(e + 1 - p_);
			if (!decodeEntities(rawv, a.value, err))
				return false;
			for (size_t i = 0; i < node.attrs.size(); i++)
				if (node.attrs[i].name == a.name)
					return fail("attribute " + a.name + " repeated", err);
			node.attrs.push_back(a);
		}
		// Content: child elements, comments and white space only.
		for (;;) {
			skipMisc();
			if (p_ >= t_.size())
				return fail("</" + node.name + "> missing", err);
			if (t_.compare(p_, 2, "</") == 0) {
				advance(2);
				std::string end;
				if (!readName(end) || end != node.name)
					return fail("</" + node.name + "> expected", err);
				skipSpace();
				if (p_ >= t_.size() || t_[p_] != '>')
					return fail("'>' expected", err);
				advance(1);
				return true;
			}
			if (t_[p_] != '<')
				return fail("text content is not used; put values in attributes", err);
			XmlNode child;
			if (!element(child, err))
				return false;
			node.children.push_back(child);
		}
	}

	const std::string &t_;
	size_t p_;
	int line_;
};

// Reads the attributes of one section element and reports unknown ones.
class Section {
public:
	Section(const XmlNode &n, std::vector<std::string> &errors)
		: n_(n), errors_(errors), used_(n.attrs.size(), false) {}

	~Section()
	{
		for (size_t i = 0; i < n_.attrs.size(); i++)
			if (!used_[i])
				error(n_.attrs[i].line, "unknown setting " + n_.name + "." + n_.attrs[i].name);
	}

	const XmlAttr *find(const char *name)
	{
		for (size_t i = 0; i < n_.attrs.size(); i++)
			if (n_.attrs[i].name == name) {
				used_[i] = true;
				return &n_.attrs[i];
			}
		return 0;
	}

	void str(const char *name, std::string &out)
	{
		const XmlAttr *a = find(name);
		if (a)
			out = a->value;
	}

	void integer(const char *name, int &out, long min, long max)
	{
		long v;
		if (longValue(name, v, min, max))
			out = (int)v;
	}

	void longInt(const char *name, long &out, long min, long max)
	{
		long v;
		if (longValue(name, v, min, max))
			out = v;
	}

	void real(const char *name, double &out, double min, double max)
	{
		const XmlAttr *a = find(name);
		if (!a)
			return;
		std::string s = a->value;
		for (size_t i = 0; i < s.size(); i++)
			if (s[i] == ',')
				s[i] = '.';  // accept the Finnish decimal comma
		char *end = 0;
		double v = strtod(s.c_str(), &end);
		if (s.empty() || *end || v < min || v > max)
			error(a->line, n_.name + "." + name + ": number expected");
		else
			out = v;
	}

	void boolean(const char *name, bool &out)
	{
		const XmlAttr *a = find(name);
		if (!a)
			return;
		const std::string &v = a->value;
		if (v == "yes" || v == "true" || v == "on" || v == "1")
			out = true;
		else if (v == "no" || v == "false" || v == "off" || v == "0")
			out = false;
		else
			error(a->line, n_.name + "." + name + ": yes or no expected");
	}

	void list(const char *name, std::vector<std::string> &out)
	{
		const XmlAttr *a = find(name);
		if (!a)
			return;
		out.clear();
		size_t pos = 0;
		while (pos <= a->value.size()) {
			size_t comma = a->value.find(',', pos);
			if (comma == std::string::npos)
				comma = a->value.size();
			std::string item = a->value.substr(pos, comma - pos);
			size_t b = item.find_first_not_of(" \t");
			size_t e = item.find_last_not_of(" \t");
			if (b != std::string::npos)
				out.push_back(item.substr(b, e - b + 1));
			pos = comma + 1;
		}
	}

	void error(int line, const std::string &msg)
	{
		errors_.push_back("line " + num(line) + ": " + msg);
	}

	const XmlNode &node() const { return n_; }

private:
	bool longValue(const char *name, long &v, long min, long max)
	{
		const XmlAttr *a = find(name);
		if (!a)
			return false;
		char *end = 0;
		v = strtol(a->value.c_str(), &end, 10);
		if (a->value.empty() || *end || v < min || v > max) {
			error(a->line, n_.name + "." + name + ": integer " + num(min) + ".." + num(max) + " expected");
			return false;
		}
		return true;
	}

	const XmlNode &n_;
	std::vector<std::string> &errors_;
	std::vector<bool> used_;
};

// Names of entry.operations and a key's entry_ops (V-SYO-12).
bool knownEntryOp(const std::string &op)
{
	static const char *const known[] = { "dns", "start_time", "badge", "penalties", "runner",
		"penalty_laps" };
	for (int i = 0; i < 6; i++)
		if (op == known[i])
			return true;
	return false;
}

bool asciiPath(const std::string &p)
{
	for (size_t i = 0; i < p.size(); i++)
		if ((unsigned char)p[i] > 126 || (unsigned char)p[i] < 32)
			return false;
	return true;
}

bool isHex64(const std::string &s)
{
	if (s.size() != 64)
		return false;
	for (size_t i = 0; i < s.size(); i++) {
		char c = s[i];
		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
			return false;
	}
	return true;
}

std::string lower(const std::string &s)
{
	std::string o(s);
	for (size_t i = 0; i < o.size(); i++)
		if (o[i] >= 'A' && o[i] <= 'Z')
			o[i] = (char)(o[i] - 'A' + 'a');
	return o;
}

void readKey(const XmlNode &n, RestConfig &cfg, std::vector<std::string> &errors)
{
	Section s(n, errors);
	if (!n.children.empty())
		s.error(n.line, "<key> has no child elements");
	ApiKey k;
	s.str("client_id", k.clientId);
	s.str("description", k.description);
	std::string hash, roles, expires;
	s.str("sha256", hash);
	s.str("roles", roles);
	s.str("expires", expires);
	s.list("ip", k.allowedIps);
	s.list("entry_ops", k.entryOps);
	s.boolean("entry_force", k.entryForce);
	if (k.clientId.empty())
		s.error(n.line, "auth.key: client_id missing");
	hash = lower(hash);
	if (!isHex64(hash))
		s.error(n.line, "auth.key " + k.clientId + ": sha256 must be 64 hex digits");
	k.sha256Hex = hash;
	if (!rest::parseRoles(roles, k.roles) || k.roles == 0)
		s.error(n.line, "auth.key " + k.clientId + ": roles missing or unknown");
	if (!expires.empty() && !rest::parseIsoTime(expires, k.expiresAt))
		s.error(n.line, "auth.key " + k.clientId + ": expires is not an ISO 8601 date or time");
	for (size_t i = 0; i < k.entryOps.size(); i++)
		if (!knownEntryOp(k.entryOps[i]))
			s.error(n.line, "auth.key " + k.clientId + ": entry_ops: unknown operation " + k.entryOps[i]);
	if ((!k.entryOps.empty() || k.entryForce) && !(k.roles & ROLE_ENTRY))
		s.error(n.line, "auth.key " + k.clientId + ": entry_ops and entry_force need the role entry");
	for (size_t i = 0; i < cfg.auth.keys.size(); i++) {
		if (cfg.auth.keys[i].clientId == k.clientId)
			s.error(n.line, "auth.key " + k.clientId + ": client_id repeated");
		if (cfg.auth.keys[i].sha256Hex == k.sha256Hex)
			s.error(n.line, "auth.key " + k.clientId + ": same key as " + cfg.auth.keys[i].clientId);
	}
	cfg.auth.keys.push_back(k);
}

void readSection(const XmlNode &n, RestConfig &cfg, std::vector<std::string> &errors)
{
	Section s(n, errors);
	const std::string &name = n.name;
	if (name != "auth" && !n.children.empty())
		s.error(n.line, "<" + name + "> has no child elements");

	if (name == "server") {
		s.integer("port", cfg.server.port, 1, 65535);
		s.str("bind_address", cfg.server.bindAddress);
		s.integer("max_connections", cfg.server.maxConnections, 1, 4096);
		s.integer("max_request_bytes", cfg.server.maxRequestBytes, 1024, 16 * 1024 * 1024);
		s.list("cors_origins", cfg.server.corsOrigins);
		s.str("public_base_url", cfg.server.publicBaseUrl);
		s.list("trusted_proxies", cfg.server.trustedProxies);
		if (cfg.server.bindAddress.empty())
			s.error(n.line, "server.bind_address is empty");
	}
	else if (name == "docs") {
		s.boolean("public", cfg.docs.isPublic);
		s.boolean("public_details", cfg.docs.publicDetails);
	}
	else if (name == "auth") {
		const XmlAttr *mode = s.find("mode");
		if (mode) {
			if (mode->value == "on")
				cfg.auth.enabled = true;
			else if (mode->value == "off")
				cfg.auth.enabled = false;
			else
				s.error(mode->line, "auth.mode: on or off expected");
		}
		const XmlAttr *anon = s.find("anonymous_roles");
		if (anon && !rest::parseRoles(anon->value, cfg.auth.anonymousRoles))
			s.error(anon->line, "auth.anonymous_roles: unknown role");
		s.boolean("allow_anonymous_privileged", cfg.auth.allowAnonymousPrivileged);
		for (size_t i = 0; i < n.children.size(); i++) {
			if (n.children[i].name == "key")
				readKey(n.children[i], cfg, errors);
			else
				s.error(n.children[i].line, "unknown element <" + n.children[i].name + "> in <auth>");
		}
	}
	else if (name == "visibility") {
		s.integer("commentator_min_level", cfg.visibility.commentatorMinLevel, 0, 10);
		s.boolean("allow_birth_year", cfg.visibility.allowBirthYear);
	}
	else if (name == "events") {
		s.integer("buffer_size", cfg.eventsBufferSize, 100, 1000000);
	}
	else if (name == "websocket") {
		s.integer("max_clients", cfg.websocket.maxClients, 0, 4096);
		s.integer("ping_interval_s", cfg.websocket.pingIntervalS, 5, 3600);
		s.integer("max_queue", cfg.websocket.maxQueue, 10, 1000000);
	}
	else if (name == "safety") {
		s.integer("max_time_min", cfg.safety.maxTimeMin, 1, 7 * 24 * 60);
		s.real("leader_factor", cfg.safety.leaderFactor, 1.0, 100.0);
		s.integer("start_grace_min", cfg.safety.startGraceMin, 0, 24 * 60);
		s.integer("stale_s", cfg.safety.staleS, 1, 24 * 3600);
	}
	else if (name == "estimate") {
		s.integer("min_samples", cfg.estimateMinSamples, 1, 10000);
	}
	else if (name == "entry") {
		s.boolean("enabled", cfg.entry.enabled);
		s.boolean("allow_force", cfg.entry.allowForce);
		s.list("operations", cfg.entry.operations);
		s.integer("max_stale_s", cfg.entry.maxStaleS, 1, 3600);
		// Accepted and ignored since K31 (the answer does not wait for the
		// main computer), so that older files still load.
		int ignored = 0;
		s.integer("retries", ignored, 0, 100);
		s.integer("ack_timeout_s", ignored, 1, 600);
		std::string source = cfg.entry.primary ? "primary" : "replica";
		s.str("source", source);
		if (source == "primary")
			cfg.entry.primary = true;
		else if (source == "replica")
			cfg.entry.primary = false;
		else
			s.error(n.line, "entry.source must be replica or primary");
		s.str("audit_file", cfg.entry.auditFile);
		s.longInt("audit_max_bytes", cfg.entry.auditMaxBytes, 64 * 1024, 1000L * 1024 * 1024);
		if (!asciiPath(cfg.entry.auditFile))
			s.error(n.line, "entry.audit_file: the path must be ASCII");
		for (size_t i = 0; i < cfg.entry.operations.size(); i++)
			if (!knownEntryOp(cfg.entry.operations[i]))
				s.error(n.line, "entry.operations: unknown operation " + cfg.entry.operations[i]);
	}
	else if (name == "rate_limit") {
		s.integer("requests_per_min_per_key", cfg.rateLimitPerMinPerKey, 0, 1000000);
	}
	else if (name == "cache") {
		s.longInt("max_bytes", cfg.cache.maxBytes, 1024 * 1024, 2047L * 1024 * 1024);
		s.integer("rebuild_min_interval_ms", cfg.cache.rebuildMinIntervalMs, 0, 600000);
		s.integer("stale_max_ms", cfg.cache.staleMaxMs, 0, 600000);
		s.integer("snapshot_interval_ms", cfg.cache.snapshotIntervalMs, 0, 600000);
	}
	else if (name == "log") {
		s.str("file", cfg.log.file);
		s.integer("max_bytes", cfg.log.maxBytes, 64 * 1024, 1000 * 1024 * 1024);
		s.integer("max_target", cfg.log.maxTarget, 20, 2048);
		s.integer("max_reject_lines_per_min", cfg.log.maxRejectLinesPerMin, 0, 1000000);
		for (size_t i = 0; i < cfg.log.file.size(); i++)
			if ((unsigned char)cfg.log.file[i] > 126 || (unsigned char)cfg.log.file[i] < 32) {
				s.error(n.line, "log.file: the path must be ASCII");
				break;
			}
	}
	else if (name == "documents") {
		s.str("html_format_file", cfg.documents.htmlFormatFile);
		s.str("pdf_format_file", cfg.documents.pdfFormatFile);
		s.str("pdf_printer", cfg.documents.pdfPrinter);
		s.str("temp_dir", cfg.documents.tempDir);
		s.integer("queue_max", cfg.documents.queueMax, 1, 1000);
		s.integer("timeout_s", cfg.documents.timeoutS, 1, 3600);
		s.integer("min_interval_html_s", cfg.documents.minIntervalHtmlS, 0, 3600);
		s.integer("min_interval_pdf_s", cfg.documents.minIntervalPdfS, 0, 3600);
		s.integer("iof_min_interval_s", cfg.documents.iofMinIntervalS, 0, 3600);
		s.integer("stale_max_s", cfg.documents.staleMaxS, 0, 3600);
		s.integer("format_check_interval_s", cfg.documents.formatCheckIntervalS, 1, 3600);
		s.integer("prewarm_minutes", cfg.documents.prewarmMinutes, 0, 1440);
		s.integer("prewarm_max", cfg.documents.prewarmMax, 0, 10000);
		s.longInt("cache_max_bytes", cfg.documents.cacheMaxBytes, 1024 * 1024, 2047L * 1024 * 1024);
		s.boolean("disk_cache", cfg.documents.diskCache);
	}
	else {
		// Leave the attributes "used" so only one error is reported.
		for (size_t i = 0; i < n.attrs.size(); i++)
			s.find(n.attrs[i].name.c_str());
		s.error(n.line, "unknown section <" + name + ">");
	}
}

} // anonymous namespace

bool parseRestConfig(const std::string &xml, RestConfig &cfg, std::vector<std::string> &errors)
{
	errors.clear();
	cfg = RestConfig();
	XmlNode root;
	std::string err;
	XmlReader reader(xml);
	if (!reader.parse(root, err)) {
		errors.push_back(err);
		return false;
	}
	if (root.name != "restapi") {
		errors.push_back("line " + num(root.line) + ": root element must be <restapi>");
		return false;
	}
	{
		Section top(root, errors);
		const XmlAttr *v = top.find("version");
		if (v && v->value != "1")
			top.error(v->line, "restapi version " + v->value + " is not supported (expected 1)");
	}
	std::vector<std::string> seen;
	for (size_t i = 0; i < root.children.size(); i++) {
		const XmlNode &c = root.children[i];
		bool dup = false;
		for (size_t j = 0; j < seen.size(); j++)
			if (seen[j] == c.name)
				dup = true;
		if (dup) {
			errors.push_back("line " + num(c.line) + ": section <" + c.name + "> repeated");
			continue;
		}
		seen.push_back(c.name);
		readSection(c, cfg, errors);
	}

	if ((cfg.auth.anonymousRoles & ROLES_PRIVILEGED) && !cfg.auth.allowAnonymousPrivileged)
		errors.push_back("auth.anonymous_roles: safety, operations and entry need a key "
			"unless allow_anonymous_privileged=\"yes\" (V-AUT-3)");
	return errors.empty();
}

// Days since 1970-01-01 for a proleptic Gregorian date (H. Hinnant's
// days_from_civil).
static long long daysFromCivil(int y, int m, int d)
{
	y -= m <= 2;
	long long era = (y >= 0 ? y : y - 399) / 400;
	long long yoe = y - era * 400;
	long long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	long long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + doe - 719468;
}

static bool digits(const std::string &s, size_t pos, size_t n, int &out)
{
	if (pos + n > s.size())
		return false;
	out = 0;
	for (size_t i = 0; i < n; i++) {
		char c = s[pos + i];
		if (c < '0' || c > '9')
			return false;
		out = out * 10 + (c - '0');
	}
	return true;
}

bool parseIsoTime(const std::string &t, long long &out)
{
	int y, mo, d, h = 23, mi = 59, se = 59;
	if (!digits(t, 0, 4, y) || t.size() < 10 || t[4] != '-' || !digits(t, 5, 2, mo) ||
		t[7] != '-' || !digits(t, 8, 2, d))
		return false;
	static const int mdays[12] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	if (mo < 1 || mo > 12 || d < 1 || d > mdays[mo - 1])
		return false;
	bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
	if (mo == 2 && d == 29 && !leap)
		return false;
	long long offset = 0;
	if (t.size() > 10) {
		if (t[10] != 'T' || !digits(t, 11, 2, h) || t.size() < 19 || t[13] != ':' ||
			!digits(t, 14, 2, mi) || t[16] != ':' || !digits(t, 17, 2, se))
			return false;
		if (h > 23 || mi > 59 || se > 59)
			return false;
		std::string zone = t.substr(19);
		if (zone == "Z")
			offset = 0;
		else if (zone.size() == 6 && (zone[0] == '+' || zone[0] == '-') && zone[3] == ':') {
			int oh, om;
			if (!digits(zone, 1, 2, oh) || !digits(zone, 4, 2, om) || oh > 14 || om > 59)
				return false;
			offset = (long long)(oh * 3600 + om * 60) * (zone[0] == '+' ? 1 : -1);
		}
		else
			return false;
	}
	if (t.size() == 10) {
		// Date alone: end of the day in local time. If mktime cannot
		// represent it (e.g. a 32-bit time_t after 2038), UTC is used.
		struct tm lt;
		memset(&lt, 0, sizeof(lt));
		lt.tm_year = y - 1900;
		lt.tm_mon = mo - 1;
		lt.tm_mday = d;
		lt.tm_hour = h;
		lt.tm_min = mi;
		lt.tm_sec = se;
		lt.tm_isdst = -1;
		time_t local = mktime(&lt);
		if (local != (time_t)-1) {
			out = (long long)local;
			return true;
		}
	}
	out = daysFromCivil(y, mo, d) * 86400 + h * 3600 + mi * 60 + se - offset;
	return true;
}

} // namespace rest
