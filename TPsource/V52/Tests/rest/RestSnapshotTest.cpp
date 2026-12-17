// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestSnapshot.h.

// Atomic helpers, reference counted read models V-VM-6 and the build
// decision V-VM-4. The stress test uses C++11 threads (tests only).

#include "doctest.h"
#include "RestAtomic.h"
#include "RestSnapshot.h"
#include <atomic>
#include <thread>
#include <vector>

using namespace rest;

TEST_CASE("atomic operations") {
	volatile long v = 5;
	CHECK(atomicIncrement(&v) == 6);
	CHECK(atomicDecrement(&v) == 5);
	CHECK(atomicAdd(&v, 10) == 15);
	CHECK(atomicAdd(&v, -3) == 12);
	CHECK(atomicExchange(&v, 40) == 12);
	CHECK(atomicLoad(&v) == 40);
	CHECK(atomicCompareExchange(&v, 41, 39) == 40);   // no swap
	CHECK(atomicLoad(&v) == 40);
	CHECK(atomicCompareExchange(&v, 41, 40) == 40);   // swap
	CHECK(atomicLoad(&v) == 41);
}

TEST_CASE("spin lock serialises increments") {
	SpinLock lock;
	long counter = 0;
	std::vector<std::thread> threads;
	for (int t = 0; t < 4; t++) {
		threads.push_back(std::thread([&]() {
			for (int i = 0; i < 20000; i++) {
				SpinGuard g(lock);
				counter++;
			}
		}));
	}
	for (size_t t = 0; t < threads.size(); t++)
		threads[t].join();
	CHECK(counter == 80000);
}

namespace {

std::atomic<int> g_live(0);

struct TestModel : public Snapshot {
	int value;
	explicit TestModel(int v) : value(v) { g_live++; }
	~TestModel() { g_live--; }
};

} // namespace

TEST_CASE("snapshot starts with one reference and release deletes it") {
	g_live = 0;
	TestModel *m = new TestModel(1);
	CHECK(g_live == 1);
	CHECK(m->refCount() == 1);
	m->addRef();
	CHECK(m->refCount() == 2);
	m->release();
	CHECK(g_live == 1);
	m->release();
	CHECK(g_live == 0);
}

TEST_CASE("slot publish and acquire") {
	g_live = 0;
	{
		SnapshotSlot slot;
		CHECK(slot.acquire().empty());

		TestModel *a = new TestModel(1);
		a->setBuilt(10, 1000);
		slot.publish(a);
		SnapshotRef r1 = slot.acquire();
		REQUIRE_FALSE(r1.empty());
		CHECK(r1.as<TestModel>()->value == 1);
		CHECK(r1.get()->version() == 10);
		CHECK(r1.get()->builtAtMs() == 1000);

		slot.publish(new TestModel(2));
		CHECK(g_live == 2);       // a is still held by r1
		CHECK(r1.as<TestModel>()->value == 1);
		SnapshotRef r2 = slot.acquire();
		CHECK(r2.as<TestModel>()->value == 2);

		r1 = SnapshotRef();       // releases a
		CHECK(g_live == 1);

		SnapshotRef r3(r2);       // copy shares
		CHECK(r2.get()->refCount() == 3);
		r3 = r3;                  // self assignment keeps the count
		CHECK(r2.get()->refCount() == 3);

		slot.publish(0);
		CHECK(slot.acquire().empty());
		CHECK(g_live == 1);       // r2 and r3 still hold model 2
	}
	CHECK(g_live == 0);
}

TEST_CASE("slot destructor releases the current model") {
	g_live = 0;
	{
		SnapshotSlot slot;
		slot.publish(new TestModel(1));
	}
	CHECK(g_live == 0);
}

TEST_CASE("readers never see a deleted model under concurrent publish") {
	g_live = 0;
	{
		SnapshotSlot slot;
		slot.publish(new TestModel(0));
		std::atomic<bool> stop(false);
		std::atomic<long> bad(0);
		std::vector<std::thread> readers;
		for (int t = 0; t < 4; t++) {
			readers.push_back(std::thread([&]() {
				while (!stop) {
					SnapshotRef r = slot.acquire();
					const TestModel *m = r.as<TestModel>();
					// A deleted model would have been overwritten or would
					// fail here under the sanitizer build of run.sh.
					if (!m || m->value < 0 || r.get()->refCount() < 1)
						bad++;
				}
			}));
		}
		for (int i = 1; i <= 20000; i++)
			slot.publish(new TestModel(i));
		stop = true;
		for (size_t t = 0; t < readers.size(); t++)
			readers[t].join();
		CHECK(bad == 0);
		CHECK(g_live == 1);
	}
	CHECK(g_live == 0);
}

TEST_CASE("decideBuild") {
	BuildState s;
	// No model yet: build.
	CHECK(decideBuild(s, 1000, 250, 1000) == BUILD_NOW);
	// No model and another thread is building: wait.
	s.building = true;
	CHECK(decideBuild(s, 1000, 250, 1000) == BUILD_WAIT);

	s = BuildState();
	s.haveModel = true;
	s.modelVersion = 5;
	s.dataVersion = 5;
	s.lastBuildStartMs = 900;
	CHECK(decideBuild(s, 1000, 250, 1000) == BUILD_USE_CURRENT);

	// Data changed, last build 100 ms ago: rate limited, use the previous.
	s.dataVersion = 6;
	s.changedAtMs = 950;
	CHECK(decideBuild(s, 1000, 250, 1000) == BUILD_USE_STALE);
	// 250 ms after the last build: build.
	CHECK(decideBuild(s, 1150, 250, 1000) == BUILD_NOW);

	// Building: stale is fine while the missing data is young ...
	s.building = true;
	CHECK(decideBuild(s, 1950, 250, 1000) == BUILD_USE_STALE);
	// ... and too old means wait.
	CHECK(decideBuild(s, 1951, 250, 1000) == BUILD_WAIT);

	// Up to date even while a build runs (it builds a newer one).
	s.dataVersion = 5;
	CHECK(decideBuild(s, 5000, 250, 1000) == BUILD_USE_CURRENT);
}
