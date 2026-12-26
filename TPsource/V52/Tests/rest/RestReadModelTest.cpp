// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestReadModel.h.

// Read models: ranks per point (V-VM-3), build on request with the
// rebuild interval, stale answers and waiting (V-VM-4), reference counted
// swap (V-VM-6), membership and the initial load (V-VM-15). The data come
// from fakes of the adapter interfaces; the clock is a global the tests
// move. The concurrency test uses C++11 threads (tests only).

#include "doctest.h"
#include "RestReadModel.h"
#include <atomic>
#include <map>
#include <thread>
#include <vector>

using namespace rest;

namespace {

long long g_now = 1000;
long long testClock() { return g_now; }

ModelPoint pt(long long key)
{
	ModelPoint p;
	p.rankKey = key;
	p.timeMs = key;
	return p;
}

ModelRow row(int bib, long long finishKey, long long splitKey = -1)
{
	ModelRow r;
	r.record = bib;
	r.bib = bib;
	r.points.push_back(pt(finishKey));
	r.points.push_back(pt(splitKey));
	return r;
}

// Records 1..n with a class and a finish time each.
struct FakeData : public ClassSource, public RecordProbe {
	std::map<int, int> cls;           // record -> class
	std::map<int, long long> finish;  // record -> finish key
	int copies;
	bool fail;
	bool isBusy;
	FakeData() : copies(0), fail(false), isBusy(false) {}

	bool copyClass(int classIdx, int leg, const std::vector<int> &records,
		ClassModel &m, long long &lockMs)
	{
		(void)leg;
		copies++;
		if (fail)
			return false;
		std::vector<ModelRow> &rows = m.rows;
		m.pointCount = 2;
		lockMs = 1;
		for (size_t i = 0; i < records.size(); i++) {
			int d = records[i];
			if (cls[d] != classIdx)
				continue;
			rows.push_back(row(d, finish[d]));
		}
		return true;
	}
	int recordCount() { return cls.empty() ? 1 : cls.rbegin()->first + 1; }
	int classOf(int d) { return cls.count(d) ? cls[d] : -1; }
	bool busy() { return isBusy; }
};

const ClassModel *model(const SnapshotRef &r) { return r.as<ClassModel>(); }

} // namespace

TEST_CASE("standings rank by key, ties share the rank, unranked rows are left out") {
	ClassModel m;
	m.pointCount = 2;
	m.rows.push_back(row(5, 3000, 1000));
	m.rows.push_back(row(3, 2000, -1));
	m.rows.push_back(row(9, 3000, 900));
	m.rows.push_back(row(1, -1, 1000));     // no finish (dnf, running)
	m.rows.push_back(row(2, 2500, 1000));
	computeStandings(m);

	// Finish: 3 (2000), 2 (2500), 5 and 9 (3000, tie ordered by bib).
	REQUIRE(m.order[0].size() == 4);
	CHECK(m.rows[m.order[0][0]].bib == 3);
	CHECK(m.rows[m.order[0][1]].bib == 2);
	CHECK(m.rows[m.order[0][2]].bib == 5);
	CHECK(m.rows[m.order[0][3]].bib == 9);
	CHECK(m.rows[1].rank[0] == 1);
	CHECK(m.rows[4].rank[0] == 2);
	CHECK(m.rows[0].rank[0] == 3);
	CHECK(m.rows[2].rank[0] == 3);
	CHECK(m.rows[3].rank[0] == 0);
	CHECK(m.rows[0].gapMs[0] == 1000);
	CHECK(m.rows[1].gapMs[0] == 0);
	CHECK(m.rows[3].gapMs[0] == -1);

	// Split: 9 (900), then 1, 2 and 5 tied (1000) by bib.
	REQUIRE(m.order[1].size() == 4);
	CHECK(m.rows[m.order[1][0]].bib == 9);
	CHECK(m.rows[m.order[1][1]].bib == 1);
	CHECK(m.rows[3].rank[1] == 2);
	CHECK(m.rows[4].rank[1] == 2);
	CHECK(m.rows[0].rank[1] == 2);
	CHECK(m.rows[1].rank[1] == 0);
	CHECK(m.rows[0].gapMs[1] == 100);
}

TEST_CASE("gap uses the shown time, not a scaled key") {
	// Relay keys are jtulosjak * time (+ extras): order by key, gap by time.
	ClassModel m;
	m.pointCount = 1;
	ModelRow a, b, c;
	a.bib = 1;
	a.points.push_back(pt(0));
	a.points[0].rankKey = 16 * 5000;
	a.points[0].timeMs = 5000;
	b.bib = 2;
	b.points.push_back(pt(0));
	b.points[0].rankKey = 16 * 4000 + 3;
	b.points[0].timeMs = 4000;
	c.bib = 3;
	c.points.push_back(pt(0));
	c.points[0].rankKey = 16 * 6000;
	c.points[0].timeMs = -1;      // ranked but no time shown
	m.rows.push_back(a);
	m.rows.push_back(b);
	m.rows.push_back(c);
	computeStandings(m);
	CHECK(m.rows[1].rank[0] == 1);
	CHECK(m.rows[0].rank[0] == 2);
	CHECK(m.rows[0].gapMs[0] == 1000);
	CHECK(m.rows[1].gapMs[0] == 0);
	CHECK(m.rows[2].rank[0] == 3);
	CHECK(m.rows[2].gapMs[0] == -1);
}

TEST_CASE("standings pad short point lists") {
	ClassModel m;
	m.pointCount = 3;
	ModelRow r;
	r.points.push_back(pt(10));
	m.rows.push_back(r);
	computeStandings(m);
	CHECK(m.rows[0].points.size() == 3);
	CHECK(m.rows[0].rank[0] == 1);
	CHECK(m.rows[0].rank[2] == 0);
	CHECK(m.order.size() == 3);
}

TEST_CASE("membership follows class changes") {
	ChangeTracker t(3, 1, 10);
	ModelStore s(t, 3, 1, 10, StoreConfig(), testClock);
	s.setMember(4, 1);
	s.setMember(2, 1);
	s.setMember(7, 0);
	std::vector<int> v;
	s.members(1, v);
	REQUIRE(v.size() == 2);
	CHECK(v[0] == 2);
	CHECK(v[1] == 4);
	s.setMember(4, 2);
	s.members(1, v);
	CHECK(v.size() == 1);
	CHECK(s.memberClass(4) == 2);
	s.setMember(4, -1);
	CHECK(s.memberClass(4) == -1);
	s.setMember(20, 0);   // beyond the initial size: grows
	CHECK(s.memberClass(20) == 0);
	s.setMember(3, 9);    // unknown class: no class
	CHECK(s.memberClass(3) == -1);
	s.clearMembers();
	s.members(0, v);
	CHECK(v.empty());
}

TEST_CASE("initial load, then changed records only") {
	ChangeTracker t(2, 1, 10);
	ModelStore s(t, 2, 1, 10, StoreConfig(), testClock);
	ModelLoader l(s, t);
	FakeData f;
	f.cls[1] = 0;
	f.cls[2] = 1;
	f.cls[3] = 0;

	CHECK_FALSE(l.ready());
	l.runOnce(f);             // nothing asked for a full scan yet
	CHECK_FALSE(l.ready());

	t.markAllDirty();         // what the adapter does at start
	f.isBusy = true;
	l.runOnce(f);             // stage change running: wait
	CHECK_FALSE(l.ready());
	f.isBusy = false;
	l.runOnce(f);
	CHECK(l.ready());
	CHECK(l.fullScans() == 1);
	std::vector<int> v;
	s.members(0, v);
	CHECK(v.size() == 2);

	f.cls[3] = 1;             // record 3 moved to class 1
	t.recordChanged(3, 1, 0, g_now);
	l.runOnce(f);
	CHECK(s.memberClass(3) == 1);
	CHECK(l.fullScans() == 1);
}

TEST_CASE("model is built on request, reused, and rebuilt after a change") {
	g_now = 10000;
	ChangeTracker t(2, 1, 10);
	StoreConfig cfg;
	ModelStore s(t, 2, 1, 10, cfg, testClock);
	FakeData f;
	f.cls[1] = 0;
	f.finish[1] = 5000;
	f.cls[2] = 0;
	f.finish[2] = 4000;
	s.setMember(1, 0);
	s.setMember(2, 0);

	SnapshotRef a = s.get(0, 0, f);
	REQUIRE_FALSE(a.empty());
	CHECK(f.copies == 1);
	CHECK(model(a)->rows.size() == 2);
	CHECK(model(a)->rows[1].rank[0] == 1);
	CHECK(a.get()->version() == 0);

	SnapshotRef b = s.get(0, 0, f);   // up to date: same model
	CHECK(b.get() == a.get());
	CHECK(f.copies == 1);

	f.finish[1] = 3000;
	t.recordChanged(1, 0, 0, g_now);
	// Within the rebuild interval the previous model is used.
	g_now += cfg.minIntervalMs - 1;
	SnapshotRef c = s.get(0, 0, f);
	CHECK(c.get() == a.get());
	CHECK(f.copies == 1);
	g_now += 1;
	SnapshotRef d = s.get(0, 0, f);
	CHECK(d.get() != a.get());
	CHECK(f.copies == 2);
	CHECK(d.get()->version() == 1);
	CHECK(model(d)->rows[0].rank[0] == 1);
	// The old model stays valid for its readers (V-VM-6).
	CHECK(model(a)->rows[1].rank[0] == 1);
	CHECK(s.stats().builds == 2);
	CHECK(s.stats().staleAnswers == 1);

	// Another class is not affected.
	SnapshotRef e = s.get(1, 0, f);
	CHECK(model(e)->rows.empty());
	CHECK(s.get(2, 0, f).empty());     // out of range
	CHECK(s.get(0, 1, f).empty());
}

TEST_CASE("failed copy gives no model and is counted") {
	g_now = 50000;
	ChangeTracker t(1, 1, 10);
	ModelStore s(t, 1, 1, 10, StoreConfig(), testClock);
	FakeData f;
	f.fail = true;
	CHECK(s.get(0, 0, f).empty());
	CHECK(s.stats().failures == 1);
	f.fail = false;
	CHECK_FALSE(s.get(0, 0, f).empty());
}

TEST_CASE("dropAll forgets every model") {
	g_now = 60000;
	ChangeTracker t(1, 1, 10);
	ModelStore s(t, 1, 1, 10, StoreConfig(), testClock);
	FakeData f;
	SnapshotRef a = s.get(0, 0, f);
	s.dropAll();
	SnapshotRef b = s.get(0, 0, f);
	CHECK(b.get() != a.get());
	CHECK(f.copies == 2);
}

TEST_CASE("relay legs have their own models and versions") {
	g_now = 70000;
	ChangeTracker t(1, 3, 10);
	ModelStore s(t, 1, 3, 10, StoreConfig(), testClock);
	FakeData f;
	SnapshotRef l0 = s.get(0, 0, f);
	SnapshotRef l2 = s.get(0, 2, f);
	CHECK(f.copies == 2);
	t.recordChanged(1, 0, 2, g_now);
	g_now += 1000;
	CHECK(s.get(0, 0, f).get() == l0.get());   // leg 1 unchanged
	CHECK(s.get(0, 2, f).get() != l2.get());
	CHECK(f.copies == 3);
}

namespace {

// A source whose copy blocks until released, to test waiting and stale
// answers while a build runs.
struct SlowData : public ClassSource {
	std::atomic<int> copies;
	std::atomic<bool> inCopy;
	std::atomic<bool> release;
	SlowData() : copies(0), inCopy(false), release(false) {}
	bool copyClass(int, int, const std::vector<int> &, ClassModel &m, long long &lockMs)
	{
		std::vector<ModelRow> &rows = m.rows;
		int &pointCount = m.pointCount;
		copies++;
		inCopy = true;
		while (!release)
			std::this_thread::yield();
		inCopy = false;
		pointCount = 1;
		lockMs = 0;
		rows.push_back(row(1, 100));
		return true;
	}
};

} // namespace

TEST_CASE("only one thread builds; others wait or use the previous model") {
	g_now = 100000;
	ChangeTracker t(1, 1, 10);
	StoreConfig cfg;
	ModelStore s(t, 1, 1, 10, cfg, testClock);
	SlowData f;

	// No model yet: the second request waits for the first one's build.
	SnapshotRef r1, r2;
	std::thread a([&]() { r1 = s.get(0, 0, f); });
	while (!f.inCopy)
		std::this_thread::yield();
	std::thread b([&]() { r2 = s.get(0, 0, f); });
	while (s.stats().waits == 0)
		std::this_thread::yield();
	f.release = true;
	a.join();
	b.join();
	CHECK(f.copies == 1);
	REQUIRE_FALSE(r1.empty());
	CHECK(r1.get() == r2.get());

	// A change, then a build that is still running: a request within
	// stale_max_ms of the change gets the previous model at once.
	f.release = false;
	t.recordChanged(1, 0, 0, g_now);
	g_now += cfg.minIntervalMs;
	SnapshotRef r3;
	std::thread c([&]() { r3 = s.get(0, 0, f); });
	while (!f.inCopy)
		std::this_thread::yield();
	SnapshotRef r4 = s.get(0, 0, f);
	CHECK(r4.get() == r1.get());
	CHECK(s.stats().staleAnswers >= 1);
	f.release = true;
	c.join();
	CHECK(f.copies == 2);
	CHECK(r3.get() != r1.get());
}
