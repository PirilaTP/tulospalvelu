// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// Tp/RestDocs: document cache and work queue (V-TLS-4, V-TVM-1..14).

#include "doctest.h"
#include "RestDocs.h"

#include <atomic>
#include <map>
#include <chrono>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace rest;

namespace {

DocSettings settings()
{
	DocSettings s;
	s.queueMax = 3;
	s.timeoutMs = 1000;
	s.staleMaxMs = 5000;
	s.minIntervalMs[DOC_HTML] = 100;
	s.minIntervalMs[DOC_JSON] = 100;
	s.minIntervalMs[DOC_PDF] = 300;
	s.minIntervalMs[DOC_IOF] = 300;
	s.cacheMaxBytes = 100000;
	return s;
}

DocBuildResult ok(const std::string &body, const std::string &version)
{
	DocBuildResult r;
	r.body = body;
	r.contentType = "text/html; charset=utf-8";
	r.version = version;
	r.captureMs = 3;
	r.lockMs = 2;
	return r;
}

// Builds the queued job of key with the given result.
void build(DocStore &s, const std::string &key, const DocBuildResult &r, long long now)
{
	DocJob j;
	REQUIRE(s.next(j, now));
	REQUIRE(j.key == key);
	s.complete(j, r, now, 7);
}

} // namespace

TEST_CASE("docVersion: class versions sorted, format and info versions")
{
	std::vector<std::pair<int, long long> > v;
	v.push_back(std::make_pair(3, 10LL));
	v.push_back(std::make_pair(1, 5LL));
	CHECK(docVersion(v, 2, 7) == "f2.i7.c1:5.c3:10");
	std::vector<std::pair<int, long long> > w;
	w.push_back(std::make_pair(1, 5LL));
	w.push_back(std::make_pair(3, 10LL));
	CHECK(docVersion(w, 2, 7) == docVersion(v, 2, 7));
	CHECK(docVersion(v, 3, 7) != docVersion(v, 2, 7));
	CHECK(docVersion(std::vector<std::pair<int, long long> >(), -1, 0) == "f-1.i0");
	CHECK(std::string(docFormatName(DOC_PDF)) == "pdf");
	CHECK(std::string(docFormatName(9)) == "");
}

TEST_CASE("DocStore: miss waits, the build answers the waiter, then hits")
{
	DocStore s(settings());
	DocLookup l = s.lookup("k1", DOC_HTML, "spec1", "v1", 1000);
	REQUIRE(l.kind == DOC_WAIT);
	CHECK(s.queued() == 1);
	CHECK(s.poll("k1", l.ticket, 1000, 1010).state == DOC_PENDING);
	DocJob j;
	REQUIRE(s.next(j, 1010));
	CHECK(j.key == "k1");
	CHECK(j.spec == "spec1");
	CHECK(j.waiter);
	CHECK(s.queued() == 0);
	CHECK_FALSE(s.next(j, 1010));
	s.complete(j, ok("<p>1</p>", "v1"), 1020, 10);
	DocOutcome o = s.poll("k1", l.ticket, 1000, 1030);
	REQUIRE(o.state == DOC_READY);
	CHECK(o.doc.body == "<p>1</p>");
	CHECK(o.doc.version == "v1");
	CHECK(o.doc.builtAtMs == 1020);
	CHECK(o.doc.etag == DocStore::makeDocEtag("k1", "v1"));
	CHECK(o.doc.etag[0] == '"');

	DocLookup h = s.lookup("k1", DOC_HTML, "spec1", "v1", 1040);
	REQUIRE(h.kind == DOC_FRESH);
	CHECK(h.doc.body == "<p>1</p>");
	CHECK(s.queued() == 0);
	DocFormatStats st = s.stats(DOC_HTML);
	CHECK(st.requests == 2);
	CHECK(st.hits == 1);
	CHECK(st.waits == 1);
	CHECK(st.builds == 1);
	CHECK(st.buildMsMax == 10);
	CHECK(st.captureMsMax == 3);
	CHECK(st.lockMsMax == 2);
	CHECK(s.cachedEntries() == 1);
	CHECK(s.cachedBytes() == DocStore::entrySize("k1", h.doc));
}

TEST_CASE("DocStore: one job per key; concurrent requests share the result (V-TVM-6)")
{
	DocStore s(settings());
	DocLookup a = s.lookup("k", DOC_JSON, "s1", "v1", 0);
	DocLookup b = s.lookup("k", DOC_JSON, "s2", "v1", 5);
	REQUIRE(a.kind == DOC_WAIT);
	REQUIRE(b.kind == DOC_WAIT);
	CHECK(s.queued() == 1);
	DocJob j;
	REQUIRE(s.next(j, 10));
	CHECK(j.spec == "s2");             // the newest spec
	// Requests while it runs wait for the same build.
	DocLookup c = s.lookup("k", DOC_JSON, "s2", "v1", 12);
	REQUIRE(c.kind == DOC_WAIT);
	CHECK(s.queued() == 0);             // no follow-up job for the running key
	s.complete(j, ok("{}", "v1"), 20, 1);
	CHECK(s.poll("k", a.ticket, 0, 21).state == DOC_READY);
	CHECK(s.poll("k", b.ticket, 5, 21).state == DOC_READY);
	CHECK(s.poll("k", c.ticket, 12, 21).state == DOC_READY);
	CHECK(s.stats(DOC_JSON).builds == 1);
}

TEST_CASE("DocStore: an old version is returned at once and rebuilt after the minimum interval")
{
	DocStore s(settings());
	DocLookup l = s.lookup("k", DOC_HTML, "s", "v1", 0);
	build(s, "k", ok("old", "v1"), 10);
	(void)l;

	DocLookup st = s.lookup("k", DOC_HTML, "s", "v2", 50);
	REQUIRE(st.kind == DOC_STALE);
	CHECK(st.doc.body == "old");
	CHECK(st.doc.version == "v1");
	CHECK(st.ageMs == 40);
	CHECK(s.queued() == 1);
	// Built at 10, minimum interval 100: not before 110 (V-TVM-5).
	DocJob j;
	CHECK_FALSE(s.next(j, 100));
	CHECK(s.msUntilDue(100) == 10);
	// More changes meanwhile: still one job.
	CHECK(s.lookup("k", DOC_HTML, "s", "v3", 105).kind == DOC_STALE);
	CHECK(s.queued() == 1);
	REQUIRE(s.next(j, 110));
	CHECK_FALSE(j.waiter);
	s.complete(j, ok("new", "v3"), 120, 5);
	CHECK(s.lookup("k", DOC_HTML, "s", "v3", 130).kind == DOC_FRESH);
	CHECK(s.stats(DOC_HTML).staleAnswers == 2);
	CHECK(s.msUntilDue(130) == -1);
}

TEST_CASE("DocStore: an old version is not returned after stale_max (V-TVM-4)")
{
	DocStore s(settings());
	s.lookup("k", DOC_HTML, "s", "v1", 0);
	build(s, "k", ok("old", "v1"), 0);
	CHECK(s.lookup("k", DOC_HTML, "s", "v2", 1000).kind == DOC_STALE);   // old since 1000
	CHECK(s.lookup("k", DOC_HTML, "s", "v2", 6000).kind == DOC_STALE);   // 5000 after
	DocLookup w = s.lookup("k", DOC_HTML, "s", "v2", 6001);
	REQUIRE(w.kind == DOC_WAIT);
	DocJob j;
	REQUIRE(s.next(j, 6001));
	CHECK(j.waiter);                    // upgraded to a waited job
	s.complete(j, ok("new", "v2"), 6010, 1);
	DocOutcome o = s.poll("k", w.ticket, 6001, 6011);
	REQUIRE(o.state == DOC_READY);
	CHECK(o.doc.body == "new");
}

TEST_CASE("DocStore: priorities HTML/JSON, PDF, IOF; waited before background (V-TVM-7)")
{
	DocSettings cfg = settings();
	cfg.queueMax = 10;
	DocStore s(cfg);
	// Background HTML job: cached old version.
	s.lookup("hb", DOC_HTML, "", "v1", 0);
	build(s, "hb", ok("x", "v1"), 0);
	CHECK(s.lookup("iof", DOC_IOF, "", "v", 1000).kind == DOC_WAIT);
	CHECK(s.lookup("pdf", DOC_PDF, "", "v", 1001).kind == DOC_WAIT);
	CHECK(s.lookup("hb", DOC_HTML, "", "v2", 1002).kind == DOC_STALE);
	CHECK(s.lookup("json", DOC_JSON, "", "v", 1003).kind == DOC_WAIT);
	CHECK(s.lookup("html", DOC_HTML, "", "v", 1004).kind == DOC_WAIT);
	std::vector<std::string> order;
	DocJob j;
	while (s.next(j, 5000)) {
		order.push_back(j.key);
		s.complete(j, ok("b", "v"), 5000, 1);
	}
	REQUIRE(order.size() == 5);
	CHECK(order[0] == "json");          // waited, same group as html, queued first
	CHECK(order[1] == "html");
	CHECK(order[2] == "hb");            // background HTML before PDF
	CHECK(order[3] == "pdf");
	CHECK(order[4] == "iof");
}

TEST_CASE("DocStore: full queue answers busy unless an old version exists (V-TLS-4)")
{
	DocStore s(settings());   // queueMax 3
	s.lookup("old", DOC_HTML, "", "v1", 0);
	build(s, "old", ok("o", "v1"), 0);
	CHECK(s.lookup("a", DOC_HTML, "", "v", 10).kind == DOC_WAIT);
	CHECK(s.lookup("b", DOC_HTML, "", "v", 10).kind == DOC_WAIT);
	CHECK(s.lookup("c", DOC_HTML, "", "v", 10).kind == DOC_WAIT);
	DocLookup d = s.lookup("d", DOC_HTML, "", "v", 10);
	CHECK(d.kind == DOC_BUSY);
	CHECK(d.retryAfterS > 0);
	CHECK(s.lookup("a", DOC_HTML, "", "v", 11).kind == DOC_WAIT);   // already queued
	DocLookup o = s.lookup("old", DOC_HTML, "", "v2", 200);
	CHECK(o.kind == DOC_STALE);         // returned although nothing could be queued
	CHECK(s.queued() == 3);
	CHECK(s.stats(DOC_HTML).busy == 1);
}

TEST_CASE("DocStore: a failed build reaches the waiters and is not cached")
{
	DocStore s(settings());
	DocLookup l = s.lookup("k", DOC_HTML, "", "v", 0);
	build(s, "k", DocBuildResult::fail(404, "not_found", "No such class."), 5);
	DocOutcome o = s.poll("k", l.ticket, 0, 6);
	REQUIRE(o.state == DOC_FAILED);
	CHECK(o.status == 404);
	CHECK(o.error == "not_found");
	CHECK(s.cachedEntries() == 0);
	CHECK(s.stats(DOC_HTML).failures == 1);
	// The next request queues a new build.
	DocLookup again = s.lookup("k", DOC_HTML, "", "v", 10);
	REQUIRE(again.kind == DOC_WAIT);
	CHECK(again.ticket == 1);
	CHECK(s.poll("k", again.ticket, 10, 11).state == DOC_PENDING);
}

TEST_CASE("DocStore: a waiter gives up after timeout")
{
	DocStore s(settings());   // timeout 1000
	DocLookup l = s.lookup("k", DOC_PDF, "", "v", 0);
	CHECK(s.poll("k", l.ticket, 0, 999).state == DOC_PENDING);
	CHECK(s.poll("k", l.ticket, 0, 1000).state == DOC_TIMEOUT);
	CHECK(s.stats(DOC_PDF).timeouts == 1);
}

TEST_CASE("DocStore: memory limit, least recently used first (V-TVM-11)")
{
	DocSettings cfg = settings();
	cfg.queueMax = 10;
	std::string body(1000, 'x');
	Document like;                      // as stored by complete()
	like.body = body;
	like.contentType = "text/html; charset=utf-8";
	like.version = "v";
	like.etag = DocStore::makeDocEtag("k0", "v");
	cfg.cacheMaxBytes = 3 * DocStore::entrySize("k0", like) + 10;
	DocStore s(cfg);
	for (int i = 0; i < 3; i++) {
		std::string k = "k" + std::to_string(i);
		s.lookup(k, DOC_HTML, "", "v", 0);
		build(s, k, ok(body, "v"), 0);
	}
	CHECK(s.cachedEntries() == 3);
	CHECK(s.lookup("k0", DOC_HTML, "", "v", 1).kind == DOC_FRESH);   // k1 is now the oldest
	s.lookup("k3", DOC_HTML, "", "v", 2);
	build(s, "k3", ok(body, "v"), 2);
	CHECK(s.cachedEntries() == 3);
	CHECK(s.cachedBytes() <= cfg.cacheMaxBytes);
	CHECK(s.lookup("k0", DOC_HTML, "", "v", 3).kind == DOC_FRESH);
	CHECK(s.lookup("k2", DOC_HTML, "", "v", 3).kind == DOC_FRESH);
	CHECK(s.lookup("k1", DOC_HTML, "", "v", 3).kind == DOC_WAIT);   // evicted

	// A document larger than the whole cache reaches its waiter only.
	DocLookup big = s.lookup("big", DOC_PDF, "", "v", 4);
	REQUIRE(big.kind == DOC_WAIT);
	DocJob j;
	while (s.next(j, 5)) {
		if (j.key == "big")
			s.complete(j, ok(std::string(cfg.cacheMaxBytes + 1, 'y'), "v"), 6, 1);
		else
			s.complete(j, ok(body, "v"), 6, 1);
	}
	DocOutcome o = s.poll("big", big.ticket, 4, 7);
	REQUIRE(o.state == DOC_READY);
	CHECK(o.doc.body.size() == cfg.cacheMaxBytes + 1);
	CHECK(s.cachedBytes() <= cfg.cacheMaxBytes);
}

TEST_CASE("DocStore: inputs changed during the capture keep the old version (V-TVM-13)")
{
	DocStore s(settings());
	DocLookup l = s.lookup("k", DOC_HTML, "s", "v2", 0);
	DocJob j;
	REQUIRE(s.next(j, 0));
	DocBuildResult r = ok("body", "v1");   // read before the capture
	r.changedDuringCapture = true;
	s.complete(j, r, 10, 3);
	DocOutcome o = s.poll("k", l.ticket, 0, 11);
	REQUIRE(o.state == DOC_READY);
	CHECK(o.doc.version == "v1");
	CHECK(s.queued() == 1);             // built again after the interval
	CHECK_FALSE(s.next(j, 50));
	REQUIRE(s.next(j, 110));
	CHECK(j.key == "k");
}

namespace {
struct Thrower : DocBuilder {
	DocBuildResult build(const DocJob &) { throw std::runtime_error("boom"); }
};
struct Echo : DocBuilder {
	std::atomic<int> builds;
	Echo() : builds(0) {}
	DocBuildResult build(const DocJob &j)
	{
		builds++;
		return ok("doc:" + j.key, "v");
	}
};
long long g_now = 0;
long long fakeClock() { return g_now; }
long long fakeClockReal()
{
	return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count();
}
int g_wakes = 0;
void onWake(void *p) { (*(int *)p)++; }
} // namespace

TEST_CASE("DocStore: runOnce turns a builder exception into 500; wake-up on queueing")
{
	DocStore s(settings());
	s.setWakeup(onWake, &g_wakes);
	g_wakes = 0;
	g_now = 100;
	Thrower t;
	CHECK_FALSE(s.runOnce(t, fakeClock));
	DocLookup l = s.lookup("k", DOC_HTML, "", "v", 100);
	CHECK(g_wakes == 1);
	s.lookup("k", DOC_HTML, "", "v", 100);
	CHECK(g_wakes == 1);                // nothing new queued
	CHECK(s.runOnce(t, fakeClock));
	DocOutcome o = s.poll("k", l.ticket, 100, 101);
	REQUIRE(o.state == DOC_FAILED);
	CHECK(o.status == 500);
	CHECK(o.message.find("boom") != std::string::npos);
	// A std::exception (e.g. bad_alloc) fails one document only.
	CHECK_FALSE(s.disabled());
	CHECK(s.lookup("k", DOC_HTML, "", "v", 102).kind == DOC_WAIT);
}

namespace {
struct ThrowsUnknown : DocBuilder {
	DocBuildResult build(const DocJob &) { throw 42; }
};
std::vector<std::string> g_disabled;
void onDisabled(const std::string &reason) { g_disabled.push_back(reason); }
} // namespace

TEST_CASE("DocStore: an unknown exception switches the documents off (review of PR #118, finding 1)")
{
	DocStore s(settings());
	g_disabled.clear();
	s.setDisabledHook(onDisabled);
	g_now = 100;
	Echo e;
	s.lookup("old", DOC_HTML, "", "v", 100);
	REQUIRE(s.runOnce(e, fakeClock));
	CHECK(s.cachedEntries() == 1);
	DocLookup a = s.lookup("a", DOC_HTML, "", "v", 100);
	DocLookup b = s.lookup("b", DOC_PDF, "", "v", 100);
	REQUIRE(a.kind == DOC_WAIT);
	REQUIRE(b.kind == DOC_WAIT);
	ThrowsUnknown t;
	REQUIRE(s.runOnce(t, fakeClock));          // HTML "a" first (V-TVM-7)
	DocOutcome oa = s.poll("a", a.ticket, 100, 101);
	REQUIRE(oa.state == DOC_FAILED);
	CHECK(oa.status == 500);
	CHECK(s.disabled());
	REQUIRE(g_disabled.size() == 1);
	CHECK(g_disabled[0].find("html") != std::string::npos);
	// The queued job fails at once; nothing is cached or built any more.
	DocOutcome ob = s.poll("b", b.ticket, 100, 101);
	REQUIRE(ob.state == DOC_FAILED);
	CHECK(ob.status == 503);
	CHECK(ob.error == "documents_disabled");
	CHECK(s.queued() == 0);
	CHECK(s.cachedEntries() == 0);
	CHECK(s.lookup("old", DOC_HTML, "", "v", 102).kind == DOC_DISABLED);
	CHECK(s.lookup("c", DOC_JSON, "", "v", 102).kind == DOC_DISABLED);
	CHECK_FALSE(s.runOnce(e, fakeClock));
	s.disable("again", 103);                     // the hook is called once
	CHECK(g_disabled.size() == 1);
	JsonWriter w;
	w.beginObject();
	s.writeStats(w);
	w.endObject();
	CHECK(w.str().find("\"disabled\":true") != std::string::npos);
}

TEST_CASE("DocStore: clear drops the cache; stats JSON")
{
	DocStore s(settings());
	s.lookup("k", DOC_IOF, "", "v", 0);
	build(s, "k", ok("<xml/>", "v"), 0);
	CHECK(s.cachedEntries() == 1);
	JsonWriter w;
	w.beginObject();
	s.writeStats(w);
	w.endObject();
	std::string j = w.str();
	CHECK(j.find("\"documents\":{\"disabled\":false,\"cache\":{\"entries\":1") != std::string::npos);
	CHECK(j.find("\"iof\":{\"requests\":1,\"hits\":0,\"hit_percent\":0") != std::string::npos);
	CHECK(j.find("\"queue\":{\"queued\":0,\"running\":0,\"max\":3}") != std::string::npos);
	CHECK(j.find("\"capture_ms_max\":3") != std::string::npos);
	s.clear();
	CHECK(s.cachedEntries() == 0);
	CHECK(s.cachedBytes() == 0);
	CHECK(s.lookup("k", DOC_IOF, "", "v", 1).kind == DOC_WAIT);
}

TEST_CASE("DocStore: settings from DocumentsConfig")
{
	DocumentsConfig c = RestConfig().documents;
	DocSettings s = DocSettings::from(c);
	CHECK(s.queueMax == c.queueMax);
	CHECK(s.timeoutMs == c.timeoutS * 1000L);
	CHECK(s.staleMaxMs == c.staleMaxS * 1000L);
	CHECK(s.minIntervalMs[DOC_HTML] == c.minIntervalHtmlS * 1000L);
	CHECK(s.minIntervalMs[DOC_JSON] == c.minIntervalHtmlS * 1000L);
	CHECK(s.minIntervalMs[DOC_PDF] == c.minIntervalPdfS * 1000L);
	CHECK(s.minIntervalMs[DOC_IOF] == c.iofMinIntervalS * 1000L);
	CHECK(s.cacheMaxBytes == (size_t)c.cacheMaxBytes);
}

TEST_CASE("DocStore: one worker and many requesting threads")
{
	DocSettings cfg = settings();
	cfg.queueMax = 50;
	cfg.timeoutMs = 20000;
	for (int i = 0; i < DOC_FORMAT_COUNT; i++)
		cfg.minIntervalMs[i] = 0;
	DocStore s(cfg);
	Echo e;
	std::atomic<bool> stop(false);
	std::thread worker([&]() {
		while (!stop) {
			if (!s.runOnce(e, fakeClockReal))
				std::this_thread::yield();
		}
	});
	std::atomic<int> ready(0), failed(0);
	std::vector<std::thread> clients;
	for (int c = 0; c < 8; c++) {
		clients.push_back(std::thread([&, c]() {
			for (int i = 0; i < 50; i++) {
				std::string key = "k" + std::to_string((c + i) % 10);
				long long t0 = fakeClockReal();
				DocLookup l = s.lookup(key, i % 2 ? DOC_JSON : DOC_HTML, "", "v", t0);
				if (l.kind == DOC_FRESH || l.kind == DOC_STALE) {
					if (l.doc.body == "doc:" + key)
						ready++;
					else
						failed++;
					continue;
				}
				if (l.kind == DOC_BUSY) {
					failed++;
					continue;
				}
				for (;;) {
					DocOutcome o = s.poll(key, l.ticket, t0, fakeClockReal());
					if (o.state == DOC_PENDING) {
						std::this_thread::yield();
						continue;
					}
					if (o.state == DOC_READY && o.doc.body == "doc:" + key)
						ready++;
					else
						failed++;
					break;
				}
			}
		}));
	}
	for (size_t i = 0; i < clients.size(); i++)
		clients[i].join();
	stop = true;
	worker.join();
	CHECK(failed == 0);
	CHECK(ready == 400);
	CHECK(e.builds == 10);              // one build per key: same version throughout
	CHECK(s.queued() == 0);
}

namespace {
std::map<std::string, long long> g_mtimes;
int g_statCalls = 0;
long long fakeMtime(const std::string &p)
{
	g_statCalls++;
	std::map<std::string, long long>::iterator it = g_mtimes.find(p);
	return it == g_mtimes.end() ? -1 : it->second;
}
} // namespace

TEST_CASE("FormatVersion: settings saves and file changes, checked at most once per interval (V-TVM-3)")
{
	g_mtimes.clear();
	g_statCalls = 0;
	g_mtimes["tulosmuot.xsl"] = 100;
	FormatVersion fv(fakeMtime, 1000);
	long long v0 = fv.current(0);
	CHECK(g_statCalls == 0);            // no files yet
	fv.bump();
	long long v1 = fv.current(0);
	CHECK(v1 == v0 + 1);
	std::vector<std::string> files;
	files.push_back("tulosmuot.xsl");
	files.push_back("alkuteksti.txt");  // missing: -1
	fv.setFiles(files);
	long long v2 = fv.current(10);      // first check records the times
	CHECK(v2 == v1 + 1);                // other files
	CHECK(g_statCalls == 2);
	CHECK(fv.current(500) == v2);
	CHECK(g_statCalls == 2);            // within the interval: not checked
	g_mtimes["tulosmuot.xsl"] = 200;
	CHECK(fv.current(900) == v2);       // edited, but not checked yet
	long long v3 = fv.current(1010);
	CHECK(v3 == v2 + 1);
	CHECK(fv.current(2020) == v3);      // unchanged
	g_mtimes["alkuteksti.txt"] = 5;     // created
	CHECK(fv.current(3030) == v3 + 1);
	fv.setFiles(files);                 // same list: no change
	CHECK(fv.current(3031) == v3 + 1);
}
