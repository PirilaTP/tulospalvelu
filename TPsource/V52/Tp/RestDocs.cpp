// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// Document cache and work queue (V-TLS-4, V-TVM-*); see RestDocs.h.

#include "RestDocs.h"

#include <algorithm>
#include <exception>
#include "RestHash.h"

namespace rest {

namespace {

// Fixed overhead per cached document: map node, list node, strings.
const size_t ENTRY_OVERHEAD = 256;
// Completed results kept for the waiters at most this many.
const size_t DONE_MAX = 1000;

// long long to text without printf ("%lld" differs between the compilers).
std::string numStr(long long n)
{
	bool neg = n < 0;
	unsigned long long v = neg ? (unsigned long long)0 - (unsigned long long)n : (unsigned long long)n;
	char buf[24];
	int i = 23;
	buf[i] = 0;
	do {
		buf[--i] = (char)('0' + v % 10);
		v /= 10;
	} while (v);
	if (neg)
		buf[--i] = '-';
	return std::string(buf + i);
}

} // namespace

const char *docFormatName(int format)
{
	switch (format) {
	case DOC_HTML: return "html";
	case DOC_JSON: return "json";
	case DOC_PDF: return "pdf";
	case DOC_IOF: return "iof";
	}
	return "";
}

DocSettings::DocSettings()
	: queueMax(10), timeoutMs(30000), staleMaxMs(120000), cacheMaxBytes(32L * 1024 * 1024)
{
	minIntervalMs[DOC_HTML] = 10000;
	minIntervalMs[DOC_JSON] = 10000;
	minIntervalMs[DOC_PDF] = 30000;
	minIntervalMs[DOC_IOF] = 30000;
}

DocSettings DocSettings::from(const DocumentsConfig &c)
{
	DocSettings s;
	s.queueMax = c.queueMax;
	s.timeoutMs = (long)c.timeoutS * 1000;
	s.staleMaxMs = (long)c.staleMaxS * 1000;
	s.minIntervalMs[DOC_HTML] = (long)c.minIntervalHtmlS * 1000;
	s.minIntervalMs[DOC_JSON] = (long)c.minIntervalHtmlS * 1000;
	s.minIntervalMs[DOC_PDF] = (long)c.minIntervalPdfS * 1000;
	s.minIntervalMs[DOC_IOF] = (long)c.iofMinIntervalS * 1000;
	s.cacheMaxBytes = c.cacheMaxBytes > 0 ? (size_t)c.cacheMaxBytes : 0;
	return s;
}

std::string docVersion(const std::vector<std::pair<int, long long> > &classVersions,
	long long formatVersion, long long infoVersion)
{
	std::vector<std::pair<int, long long> > v(classVersions);
	std::sort(v.begin(), v.end());
	std::string s = "f" + numStr(formatVersion) + ".i" + numStr(infoVersion);
	for (size_t i = 0; i < v.size(); i++)
		s += ".c" + numStr(v[i].first) + ":" + numStr(v[i].second);
	return s;
}

std::string DocStore::makeDocEtag(const std::string &key, const std::string &version)
{
	return "\"d-" + toHex(sha256(key + "\n" + version)).substr(0, 24) + "\"";
}

size_t DocStore::entrySize(const std::string &key, const Document &d)
{
	return key.size() + d.body.size() + d.contentType.size() + d.version.size() + d.etag.size()
		+ ENTRY_OVERHEAD;
}

DocStore::DocStore(const DocSettings &s)
	: s_(s), bytes_(0), seq_(0), evictions_(0), rejected_(0), wake_(0), wakeArg_(0), disabled_(false),
	disabledHook_(0)
{
}

void DocStore::setSettings(const DocSettings &s)
{
	SpinGuard g(lock_);
	s_ = s;
	evictLocked();
}

void DocStore::setWakeup(void (*fn)(void *), void *arg)
{
	SpinGuard g(lock_);
	wake_ = fn;
	wakeArg_ = arg;
}

long DocStore::minIntervalLocked(int format) const
{
	if (format < 0 || format >= DOC_FORMAT_COUNT)
		return 0;
	return s_.minIntervalMs[format];
}

// Lower is more urgent: format group, then waiting before background.
// Prewarming is after everything else (V-TVM-7).
int DocStore::rank(const DocJob &j)
{
	int group = (j.format == DOC_PDF) ? 1 : (j.format == DOC_IOF) ? 2 : 0;
	int r = group * 2 + (j.waiter ? 0 : 1);
	if (j.prewarm)
		r += 100;
	return r;
}

bool DocStore::before(const DocJob &a, const DocJob &b)
{
	int ra = rank(a), rb = rank(b);
	if (ra != rb)
		return ra < rb;
	return a.seq < b.seq;
}

// Queues a job, or updates the queued one of the same key (V-TVM-6).
// False if the queue is full and the key has no job.
bool DocStore::enqueueLocked(const std::string &key, int format, const std::string &spec, bool waiter,
	long long notBeforeMs, long long nowMs)
{
	std::map<std::string, DocJob>::iterator q = queue_.find(key);
	if (q != queue_.end()) {
		DocJob &j = q->second;
		j.spec = spec;
		if (waiter) {
			j.waiter = true;
			j.prewarm = false;
		}
		return true;
	}
	// Being built: the requests wait for that build (V-TVM-6). If the
	// inputs change during its capture, complete() queues the key again
	// (V-TVM-13); a later change is seen by the next request.
	if (running_.count(key))
		return true;
	if ((int)queue_.size() >= s_.queueMax)
		return false;
	DocJob j;
	j.key = key;
	j.format = format;
	j.spec = spec;
	j.waiter = waiter;
	j.notBeforeMs = notBeforeMs;
	j.queuedAtMs = nowMs;
	j.seq = ++seq_;
	queue_[key] = j;
	return true;
}

DocLookup DocStore::lookup(const std::string &key, int format, const std::string &spec,
	const std::string &version, long long nowMs)
{
	DocLookup out;
	bool queuedNew = false;
	{
		SpinGuard g(lock_);
		if (disabled_) {
			out.kind = DOC_DISABLED;
			return out;
		}
		int f = (format >= 0 && format < DOC_FORMAT_COUNT) ? format : DOC_HTML;
		DocFormatStats &st = st_[f];
		st.requests++;
		std::map<std::string, Entry>::iterator it = cache_.find(key);
		if (it != cache_.end()) {
			Entry &e = it->second;
			lru_.erase(e.lru);
			lru_.push_front(key);
			e.lru = lru_.begin();
			if (e.doc.version == version) {
				st.hits++;
				out.kind = DOC_FRESH;
				out.doc = e.doc;
				return out;
			}
			if (e.staleSinceMs == 0)
				e.staleSinceMs = nowMs;
			long long notBefore = e.doc.builtAtMs + minIntervalLocked(f);
			if (nowMs - e.staleSinceMs <= s_.staleMaxMs) {
				size_t before = queue_.size();
				enqueueLocked(key, f, spec, false, notBefore, nowMs);
				queuedNew = queue_.size() != before;
				st.staleAnswers++;
				out.kind = DOC_STALE;
				out.doc = e.doc;
				out.ageMs = nowMs - e.doc.builtAtMs;
				if (out.ageMs < 0)
					out.ageMs = 0;
			}
			else {
				// Too old to return: the request waits for the new version.
				size_t before = queue_.size();
				if (enqueueLocked(key, f, spec, true, notBefore, nowMs)) {
					queuedNew = queue_.size() != before;
					st.waits++;
					out.kind = DOC_WAIT;
					out.ticket = gen_[key];
				}
				else {
					st.busy++;
					out.kind = DOC_BUSY;
					out.retryAfterS = 5;
				}
			}
		}
		else {
			size_t before = queue_.size();
			if (enqueueLocked(key, f, spec, true, nowMs, nowMs)) {
				queuedNew = queue_.size() != before;
				st.waits++;
				out.kind = DOC_WAIT;
				out.ticket = gen_[key];
			}
			else {
				st.busy++;
				out.kind = DOC_BUSY;
				out.retryAfterS = 5;
			}
		}
	}
	if (queuedNew && wake_)
		wake_(wakeArg_);
	return out;
}

DocOutcome DocStore::poll(const std::string &key, long long ticket, long long sinceMs, long long nowMs)
{
	DocOutcome out;
	SpinGuard g(lock_);
	std::map<std::string, long long>::iterator gi = gen_.find(key);
	long long gen = gi == gen_.end() ? 0 : gi->second;
	if (gen > ticket) {
		std::map<std::string, Done>::iterator d = done_.find(key);
		if (d != done_.end() && d->second.status != 200) {
			out.state = DOC_FAILED;
			out.status = d->second.status;
			out.error = d->second.error;
			out.message = d->second.message;
			return out;
		}
		std::map<std::string, Entry>::iterator it = cache_.find(key);
		if (it != cache_.end() && it->second.gen > ticket) {
			out.state = DOC_READY;
			out.doc = it->second.doc;
			return out;
		}
		if (d != done_.end() && d->second.hasDoc) {
			out.state = DOC_READY;
			out.doc = d->second.doc;
			return out;
		}
		// Built but already evicted (cache far too small): ask again.
		out.state = DOC_FAILED;
		out.status = 503;
		out.error = "document_evicted";
		out.message = "The document was built but no longer cached; try again.";
		return out;
	}
	if (nowMs - sinceMs >= s_.timeoutMs) {
		std::map<std::string, DocJob>::iterator q = queue_.find(key);
		int f = q != queue_.end() ? q->second.format : DOC_HTML;
		st_[f].timeouts++;
		out.state = DOC_TIMEOUT;
		return out;
	}
	out.state = DOC_PENDING;
	return out;
}

bool DocStore::next(DocJob &job, long long nowMs)
{
	SpinGuard g(lock_);
	if (disabled_)
		return false;
	std::map<std::string, DocJob>::iterator best = queue_.end();
	for (std::map<std::string, DocJob>::iterator it = queue_.begin(); it != queue_.end(); ++it) {
		if (it->second.notBeforeMs > nowMs)
			continue;
		if (running_.count(it->first))
			continue;
		if (best == queue_.end() || before(it->second, best->second))
			best = it;
	}
	if (best == queue_.end())
		return false;
	job = best->second;
	running_.insert(best->first);
	queue_.erase(best);
	return true;
}

long long DocStore::msUntilDue(long long nowMs)
{
	SpinGuard g(lock_);
	long long due = -1;
	for (std::map<std::string, DocJob>::iterator it = queue_.begin(); it != queue_.end(); ++it) {
		if (running_.count(it->first))
			continue;
		long long d = it->second.notBeforeMs - nowMs;
		if (d < 0)
			d = 0;
		if (due < 0 || d < due)
			due = d;
	}
	return due;
}

void DocStore::eraseLocked(std::map<std::string, Entry>::iterator it)
{
	bytes_ -= it->second.size;
	lru_.erase(it->second.lru);
	cache_.erase(it);
}

void DocStore::evictLocked()
{
	while (bytes_ > s_.cacheMaxBytes && !lru_.empty()) {
		std::map<std::string, Entry>::iterator it = cache_.find(lru_.back());
		if (it == cache_.end()) {
			lru_.pop_back();
			continue;
		}
		eraseLocked(it);
		evictions_++;
	}
}

void DocStore::storeLocked(const std::string &key, const Document &d, long long gen)
{
	std::map<std::string, Entry>::iterator it = cache_.find(key);
	if (it != cache_.end())
		eraseLocked(it);
	Entry e;
	e.doc = d;
	e.gen = gen;
	e.staleSinceMs = 0;
	e.size = entrySize(key, d);
	lru_.push_front(key);
	e.lru = lru_.begin();
	cache_[key] = e;
	bytes_ += e.size;
	evictLocked();
}

void DocStore::pruneDoneLocked(long long nowMs)
{
	long long keep = 2 * (long long)s_.timeoutMs + 1000;
	for (std::map<std::string, Done>::iterator it = done_.begin(); it != done_.end();) {
		if (nowMs - it->second.atMs > keep || done_.size() > DONE_MAX)
			done_.erase(it++);
		else
			++it;
	}
}

void DocStore::complete(const DocJob &job, const DocBuildResult &r, long long nowMs, long buildMs)
{
	bool queuedNew = false;
	{
		SpinGuard g(lock_);
		int f = (job.format >= 0 && job.format < DOC_FORMAT_COUNT) ? job.format : DOC_HTML;
		DocFormatStats &st = st_[f];
		running_.erase(job.key);
		long long gen = ++gen_[job.key];
		Done d;
		d.gen = gen;
		d.atMs = nowMs;
		d.status = r.status;
		d.error = r.error;
		d.message = r.message;
		d.hasDoc = false;
		st.builds++;
		st.buildMsTotal += buildMs;
		if (buildMs > st.buildMsMax)
			st.buildMsMax = buildMs;
		st.captureMsTotal += r.captureMs;
		if (r.captureMs > st.captureMsMax)
			st.captureMsMax = r.captureMs;
		st.replayMsTotal += r.replayMs;
		if (r.replayMs > st.replayMsMax)
			st.replayMsMax = r.replayMs;
		if (r.lockMs > st.lockMsMax)
			st.lockMsMax = r.lockMs;
		if (r.status == 200) {
			Document doc;
			doc.body = r.body;
			doc.contentType = r.contentType;
			doc.version = r.version;
			doc.etag = makeDocEtag(job.key, r.version);
			doc.builtAtMs = nowMs;
			if (entrySize(job.key, doc) > s_.cacheMaxBytes) {
				// Too large to cache: kept for the waiters only.
				rejected_++;
				std::map<std::string, Entry>::iterator it = cache_.find(job.key);
				if (it != cache_.end())
					eraseLocked(it);
				d.hasDoc = true;
				d.doc = doc;
			}
			else
				storeLocked(job.key, doc, gen);
			if (r.changedDuringCapture) {
				size_t before = queue_.size();
				enqueueLocked(job.key, f, job.spec, false, nowMs + minIntervalLocked(f), nowMs);
				queuedNew = queue_.size() != before;
			}
		}
		else
			st.failures++;
		done_[job.key] = d;
		pruneDoneLocked(nowMs);
	}
	if (queuedNew && wake_)
		wake_(wakeArg_);
}

bool DocStore::runOnce(DocBuilder &b, long long (*clockMs)())
{
	DocJob job;
	if (!next(job, clockMs()))
		return false;
	long long t0 = clockMs();
	DocBuildResult r;
	bool unknown = false;
	try {
		r = b.build(job);
	}
	catch (std::exception &e) {
		r = DocBuildResult::fail(500, "internal_error", std::string("Document build failed: ") + e.what());
	}
	catch (...) {
		r = DocBuildResult::fail(500, "internal_error", "Document build failed.");
		unknown = true;
	}
	long long t1 = clockMs();
	complete(job, r, t1, (long)(t1 - t0));
	if (unknown)
		disable("unknown exception in the " + std::string(docFormatName(job.format)) + " build of " + job.key, t1);
	return true;
}

void DocStore::disable(const std::string &reason, long long nowMs)
{
	void (*hook)(const std::string &) = 0;
	{
		SpinGuard g(lock_);
		if (disabled_)
			return;
		disabled_ = true;
		hook = disabledHook_;
		// The requests waiting for a queued job get the answer now.
		for (std::map<std::string, DocJob>::iterator it = queue_.begin(); it != queue_.end(); ++it) {
			Done d;
			d.gen = ++gen_[it->first];
			d.atMs = nowMs;
			d.status = 503;
			d.error = "documents_disabled";
			d.message = "Result lists are switched off after an internal error; restart the program.";
			d.hasDoc = false;
			done_[it->first] = d;
		}
		queue_.clear();
		cache_.clear();
		lru_.clear();
		bytes_ = 0;
	}
	if (hook)
		hook(reason);
}

bool DocStore::disabled()
{
	SpinGuard g(lock_);
	return disabled_;
}

void DocStore::setDisabledHook(void (*fn)(const std::string &reason))
{
	SpinGuard g(lock_);
	disabledHook_ = fn;
}

void DocStore::clear()
{
	SpinGuard g(lock_);
	cache_.clear();
	lru_.clear();
	bytes_ = 0;
	done_.clear();
}

DocFormatStats DocStore::stats(int format)
{
	SpinGuard g(lock_);
	if (format < 0 || format >= DOC_FORMAT_COUNT)
		return DocFormatStats();
	return st_[format];
}

size_t DocStore::queued()
{
	SpinGuard g(lock_);
	return queue_.size();
}

size_t DocStore::cachedBytes()
{
	SpinGuard g(lock_);
	return bytes_;
}

size_t DocStore::cachedEntries()
{
	SpinGuard g(lock_);
	return cache_.size();
}

void DocStore::writeStats(JsonWriter &w)
{
	DocFormatStats st[DOC_FORMAT_COUNT];
	size_t entries, bytes, queued, running, maxBytes;
	unsigned long evictions, rejected;
	int queueMax;
	bool disabled;
	{
		SpinGuard g(lock_);
		disabled = disabled_;
		for (int i = 0; i < DOC_FORMAT_COUNT; i++)
			st[i] = st_[i];
		entries = cache_.size();
		bytes = bytes_;
		queued = queue_.size();
		running = running_.size();
		maxBytes = s_.cacheMaxBytes;
		evictions = evictions_;
		rejected = rejected_;
		queueMax = s_.queueMax;
	}
	w.key("documents").beginObject();
	w.field("disabled", disabled);
	w.key("cache").beginObject()
		.field("entries", (long long)entries)
		.field("bytes", (long long)bytes)
		.field("max_bytes", (long long)maxBytes)
		.field("evictions", (long long)evictions)
		.field("rejected", (long long)rejected)
		.endObject();
	w.key("queue").beginObject()
		.field("queued", (long long)queued)
		.field("running", (long long)running)
		.field("max", queueMax)
		.endObject();
	w.key("formats").beginObject();
	for (int i = 0; i < DOC_FORMAT_COUNT; i++) {
		const DocFormatStats &s = st[i];
		w.key(docFormatName(i)).beginObject()
			.field("requests", (long long)s.requests)
			.field("hits", (long long)s.hits)
			.field("hit_percent", s.requests ? (long long)(s.hits * 100ULL / s.requests) : 0LL)
			.field("stale_answers", (long long)s.staleAnswers)
			.field("waits", (long long)s.waits)
			.field("busy", (long long)s.busy)
			.field("timeouts", (long long)s.timeouts)
			.field("builds", (long long)s.builds)
			.field("failures", (long long)s.failures)
			.field("build_ms_avg", s.builds ? s.buildMsTotal / (long long)s.builds : 0LL)
			.field("build_ms_max", (long long)s.buildMsMax)
			.field("capture_ms_avg", s.builds ? s.captureMsTotal / (long long)s.builds : 0LL)
			.field("capture_ms_max", (long long)s.captureMsMax)
			.field("replay_ms_avg", s.builds ? s.replayMsTotal / (long long)s.builds : 0LL)
			.field("replay_ms_max", (long long)s.replayMsMax)
			.field("lock_ms_max", (long long)s.lockMsMax)
			.endObject();
	}
	w.endObject();
	w.endObject();
}

FormatVersion::FormatVersion(MtimeFn fn, long intervalMs)
	: fn_(fn), intervalMs_(intervalMs), version_(1), checkedAtMs_(0), checked_(false)
{
}

void FormatVersion::setFiles(const std::vector<std::string> &paths)
{
	SpinGuard g(lock_);
	if (paths == files_)
		return;
	files_ = paths;
	mtimes_.clear();
	checked_ = false;
	version_++;              // other files: other formatting
}

void FormatVersion::setInterval(long intervalMs)
{
	SpinGuard g(lock_);
	intervalMs_ = intervalMs;
}

void FormatVersion::bump()
{
	SpinGuard g(lock_);
	version_++;
}

long long FormatVersion::current(long long nowMs)
{
	std::vector<std::string> files;
	{
		SpinGuard g(lock_);
		if (!fn_ || files_.empty() || (checked_ && nowMs - checkedAtMs_ < intervalMs_))
			return version_;
		files = files_;
		checkedAtMs_ = nowMs;
	}
	// File system calls outside the lock.
	std::vector<long long> t(files.size());
	for (size_t i = 0; i < files.size(); i++)
		t[i] = fn_(files[i]);
	SpinGuard g(lock_);
	if (files != files_)
		return version_;     // changed meanwhile; checked next time
	if (checked_ && t != mtimes_)
		version_++;
	mtimes_ = t;
	checked_ = true;
	return version_;
}

} // namespace rest
