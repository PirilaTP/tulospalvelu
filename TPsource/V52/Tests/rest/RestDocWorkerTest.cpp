// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// com/RestDocWorker: the document worker thread (V-TLS-4). Windows only
// (MSVC test project).

#include "doctest.h"
#include <windows.h>
#include "RestDocWorker.h"

using namespace rest;

namespace {

long long nowMs()
{
	FILETIME ft;
	GetSystemTimeAsFileTime(&ft);
	ULARGE_INTEGER u;
	u.LowPart = ft.dwLowDateTime;
	u.HighPart = ft.dwHighDateTime;
	return (long long)(u.QuadPart / 10000ULL) - 11644473600000LL;
}

struct Echo : DocBuilder {
	volatile LONG builds;
	volatile LONG thread;
	Echo() : builds(0), thread(0) {}
	DocBuildResult build(const DocJob &j)
	{
		InterlockedIncrement(&builds);
		InterlockedExchange(&thread, (LONG)GetCurrentThreadId());
		DocBuildResult r;
		r.body = "doc:" + j.key;
		r.contentType = "text/html";
		r.version = "v";
		return r;
	}
};

struct Blocking : DocBuilder {
	HANDLE release;
	volatile LONG entered;
	Blocking() : release(CreateEvent(NULL, TRUE, FALSE, NULL)), entered(0) {}
	DocBuildResult build(const DocJob &)
	{
		InterlockedExchange(&entered, 1);
		WaitForSingleObject(release, 10000);
		DocBuildResult r;
		r.body = "late";
		r.version = "v";
		return r;
	}
};

// Polls until the job is done; returns the outcome.
DocOutcome waitFor(DocStore &s, const std::string &key, const DocLookup &l, long long t0)
{
	for (;;) {
		DocOutcome o = s.poll(key, l.ticket, t0, nowMs());
		if (o.state != DOC_PENDING)
			return o;
		Sleep(1);
	}
}

} // namespace

TEST_CASE("DocWorker builds queued documents on its own thread")
{
	DocSettings cfg;
	cfg.timeoutMs = 5000;
	DocStore s(cfg);
	Echo e;
	DocWorker w(&s, &e);
	REQUIRE(w.start());
	long long t0 = nowMs();
	DocLookup l = s.lookup("a", DOC_HTML, "", "v", t0);
	REQUIRE(l.kind == DOC_WAIT);
	DocOutcome o = waitFor(s, "a", l, t0);
	long long took = nowMs() - t0;
	REQUIRE(o.state == DOC_READY);
	CHECK(o.doc.body == "doc:a");
	CHECK(took < 500);                  // woken by the store, not by the 1 s poll
	CHECK(e.thread != (LONG)GetCurrentThreadId());
	CHECK(s.lookup("a", DOC_HTML, "", "v", nowMs()).kind == DOC_FRESH);

	// Several keys queued at once.
	const char *keys[] = { "b", "c", "d" };
	DocLookup ls[3];
	long long t1 = nowMs();
	for (int i = 0; i < 3; i++)
		ls[i] = s.lookup(keys[i], DOC_JSON, "", "v", t1);
	for (int i = 0; i < 3; i++)
		CHECK(waitFor(s, keys[i], ls[i], t1).state == DOC_READY);
	CHECK(e.builds == 4);
	CHECK(w.stop(2000));
	CHECK_FALSE(w.running());
}

TEST_CASE("DocWorker: a job due later is built when due")
{
	DocSettings cfg;
	cfg.minIntervalMs[DOC_HTML] = 300;
	DocStore s(cfg);
	Echo e;
	DocWorker w(&s, &e);
	REQUIRE(w.start());
	long long t0 = nowMs();
	DocLookup l = s.lookup("k", DOC_HTML, "", "v1", t0);
	REQUIRE(waitFor(s, "k", l, t0).state == DOC_READY);
	// New version: stale answer, rebuild not before built + 300 ms.
	long long t1 = nowMs();
	CHECK(s.lookup("k", DOC_HTML, "", "v2", t1).kind == DOC_STALE);
	for (int i = 0; i < 300 && e.builds < 2; i++)
		Sleep(5);
	CHECK(e.builds == 2);
	CHECK(nowMs() - t0 >= 290);
	CHECK(w.stop(2000));
}

TEST_CASE("DocWorker: stop gives up on a stuck build and keeps the state")
{
	DocStore *s = new DocStore(DocSettings());
	Blocking *b = new Blocking;
	DocWorker *w = new DocWorker(s, b);
	REQUIRE(w->start());
	s->lookup("k", DOC_PDF, "", "v", nowMs());
	for (int i = 0; i < 200 && !b->entered; i++)
		Sleep(5);
	REQUIRE(b->entered);
	long long t0 = nowMs();
	CHECK_FALSE(w->stop(100));
	CHECK(nowMs() - t0 < 1000);
	CHECK(w->abandoned());
	CHECK_FALSE(w->stop(100));
	// Let the build finish; the thread then ends by itself. The store, the
	// builder and the worker are deliberately not deleted (as the program
	// does when stop fails).
	SetEvent(b->release);
	for (int i = 0; i < 200 && w->running(); i++)
		Sleep(5);
	CHECK_FALSE(w->running());
}
