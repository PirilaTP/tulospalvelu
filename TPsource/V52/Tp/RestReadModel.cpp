// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestApp.h.

#include "RestReadModel.h"

#include <algorithm>
#include "RestRank.h"

namespace rest {

namespace {

struct KeyLess {
	const ClassModel *m;
	int point;
	bool operator()(int a, int b) const
	{
		long long ka = m->rows[a].points[point].rankKey;
		long long kb = m->rows[b].points[point].rankKey;
		if (ka != kb)
			return ka < kb;
		return m->rows[a].bib < m->rows[b].bib;
	}
};

} // namespace

void computeStandings(ClassModel &m)
{
	int np = m.pointCount > 0 ? m.pointCount : 0;
	m.order.assign(np, std::vector<int>());
	for (size_t r = 0; r < m.rows.size(); r++) {
		ModelRow &row = m.rows[r];
		if ((int)row.points.size() < np)
			row.points.resize(np);
		row.rank.assign(np, 0);
		row.gapMs.assign(np, -1);
	}
	for (int p = 0; p < np; p++) {
		std::vector<int> &ord = m.order[p];
		for (size_t r = 0; r < m.rows.size(); r++)
			if (m.rows[r].points[p].rankKey >= 0)
				ord.push_back((int)r);
		KeyLess less;
		less.m = &m;
		less.point = p;
		std::sort(ord.begin(), ord.end(), less);
		std::vector<long long> keys(ord.size());
		for (size_t i = 0; i < ord.size(); i++)
			keys[i] = m.rows[ord[i]].points[p].rankKey;
		std::vector<int> ranks;
		rankOrdered(keys, ranks);
		long long lead = ord.empty() ? -1 : m.rows[ord[0]].points[p].timeMs;
		for (size_t i = 0; i < ord.size(); i++) {
			ModelRow &row = m.rows[ord[i]];
			row.rank[p] = ranks[i];
			long long t = row.points[p].timeMs;
			row.gapMs[p] = (lead >= 0 && t >= 0) ? t - lead : -1;
		}
	}

	// Total and relay leg ranks (V-SRJ-9): smallest time first, rows that
	// are not counted or not accepted take no rank.
	size_t n = m.rows.size();
	std::vector<long long> total(n, -1), leg(n, -1);
	std::vector<bool> totalOk(n, false), legOk(n, false);
	for (size_t r = 0; r < n; r++) {
		const ModelRow &row = m.rows[r];
		total[r] = row.extra.totalMs;
		totalOk[r] = row.counted && row.extra.totalRanked && row.extra.totalMs >= 0;
		leg[r] = row.extra.legTimeMs;
		legOk[r] = row.counted && row.extra.legRanked && row.extra.legTimeMs >= 0;
	}
	std::vector<int> totalRanks, legRanks;
	std::vector<long long> totalGaps, legGaps;
	rankValues(total, totalOk, totalRanks, 0);
	gapsToLeader(total, totalOk, totalGaps);
	rankValues(leg, legOk, legRanks, 0);
	gapsToLeader(leg, legOk, legGaps);
	for (size_t r = 0; r < n; r++) {
		ModelRow &row = m.rows[r];
		row.totalRank = totalRanks[r];
		row.totalGapMs = totalGaps[r];
		row.legRank = legRanks[r];
		row.legGapMs = legGaps[r];
	}
}

// ---------------------------------------------------------------------

ModelStore::ModelStore(ChangeTracker &changes, int classes, int legs, int records,
	const StoreConfig &cfg, StoreClock clock)
	: changes_(changes), classes_(classes > 0 ? classes : 0), legs_(legs > 0 ? legs : 1),
	cfg_(cfg), clock_(clock), memberOf_(records > 0 ? records : 0, -1),
	classMembers_(classes > 0 ? classes : 0)
{
	slots_ = new Slot[classes_ * legs_ > 0 ? classes_ * legs_ : 1];
}

ModelStore::~ModelStore()
{
	delete[] slots_;
}

void ModelStore::setMember(int record, int classIdx)
{
	if (classIdx >= classes_)
		classIdx = -1;
	SpinGuard g(lock_);
	if (record < 0)
		return;
	if (record >= (int)memberOf_.size())
		memberOf_.resize(record + 1, -1);
	int old = memberOf_[record];
	if (old == classIdx)
		return;
	if (old >= 0)
		classMembers_[old].erase(record);
	if (classIdx >= 0)
		classMembers_[classIdx].insert(record);
	memberOf_[record] = classIdx;
}

void ModelStore::clearMembers()
{
	SpinGuard g(lock_);
	std::fill(memberOf_.begin(), memberOf_.end(), -1);
	for (size_t i = 0; i < classMembers_.size(); i++)
		classMembers_[i].clear();
}

int ModelStore::memberClass(int record) const
{
	SpinGuard g(lock_);
	if (record < 0 || record >= (int)memberOf_.size())
		return -1;
	return memberOf_[record];
}

void ModelStore::members(int classIdx, std::vector<int> &out) const
{
	out.clear();
	if (classIdx < 0 || classIdx >= classes_)
		return;
	SpinGuard g(lock_);
	out.assign(classMembers_[classIdx].begin(), classMembers_[classIdx].end());
}

SnapshotRef ModelStore::get(int classIdx, int leg, ClassSource &src)
{
	if (classIdx < 0 || classIdx >= classes_ || leg < 0 || leg >= legs_)
		return SnapshotRef();
	Slot &s = slots_[classIdx * legs_ + leg];
	long long waitStart = -1;
	for (;;) {
		long long now = clock_();
		BuildDecision d;
		{
			SpinGuard g(lock_);
			BuildState st;
			st.haveModel = s.have;
			st.modelVersion = s.modelVersion;
			st.dataVersion = changes_.legVersion(classIdx, leg);
			st.changedAtMs = s.building ? s.buildChangedAtMs
				: changes_.pendingSinceMs(classIdx, leg);
			st.building = s.building;
			st.lastBuildStartMs = s.lastBuildStartMs;
			d = decideBuild(st, now, cfg_.minIntervalMs, cfg_.staleMaxMs);
			if (d == BUILD_NOW) {
				s.building = true;
				s.buildChangedAtMs = st.changedAtMs;
				s.lastBuildStartMs = now > 0 ? now : 1;
			}
			if (d == BUILD_USE_STALE)
				stats_.staleAnswers++;
		}
		if (d == BUILD_USE_CURRENT || d == BUILD_USE_STALE)
			return s.model.acquire();
		if (d == BUILD_NOW)
			return build(s, classIdx, leg, src, now);
		// BUILD_WAIT: another thread builds; poll until it is done.
		if (waitStart < 0) {
			waitStart = now;
			SpinGuard g(lock_);
			stats_.waits++;
		} else if (now - waitStart > cfg_.waitMaxMs) {
			SpinGuard g(lock_);
			stats_.failures++;
			return s.model.acquire();
		}
		sleepMs(1);
	}
}

SnapshotRef ModelStore::build(Slot &s, int classIdx, int leg, ClassSource &src, long long now)
{
	ClassModel *m = 0;
	try {
		// Order matters: a change after clearPending marks the class again
		// and moves the version past the one read here, so it is never lost.
		changes_.clearPending(classIdx, leg);
		long long version = changes_.legVersion(classIdx, leg);
		std::vector<int> recs;
		members(classIdx, recs);
		m = new ClassModel;
		m->classIdx = classIdx;
		m->leg = leg;
		long long lockMs = 0;
		long long t0 = clock_();
		bool ok = src.copyClass(classIdx, leg, recs, *m, lockMs);
		long long t1 = clock_();
		if (!ok) {
			m->release();
			SpinGuard g(lock_);
			s.building = false;
			stats_.failures++;
			return SnapshotRef();
		}
		m->copyMs = t1 - t0;
		m->lockMs = lockMs;
		computeStandings(*m);
		long long t2 = clock_();
		m->setBuilt(version, t2);
		s.model.publish(m);   // the slot owns m's first reference now
		m = 0;
		SpinGuard g(lock_);
		s.have = true;
		s.modelVersion = version;
		s.building = false;
		stats_.builds++;
		long long ms = t2 - now;
		stats_.totalBuildMs += ms;
		if (ms > stats_.maxBuildMs)
			stats_.maxBuildMs = ms;
		stats_.totalLockMs += lockMs;
		if (lockMs > stats_.maxLockMs)
			stats_.maxLockMs = lockMs;
	} catch (...) {
		if (m)
			m->release();
		SpinGuard g(lock_);
		s.building = false;
		stats_.failures++;
		throw;
	}
	return s.model.acquire();
}

void ModelStore::dropAll()
{
	for (int i = 0; i < classes_ * legs_; i++) {
		{
			SpinGuard g(lock_);
			slots_[i].have = false;
			slots_[i].modelVersion = 0;
			slots_[i].lastBuildStartMs = 0;
		}
		slots_[i].model.publish(0);
	}
}

StoreStats ModelStore::stats() const
{
	SpinGuard g(lock_);
	return stats_;
}

// ---------------------------------------------------------------------

ModelLoader::ModelLoader(ModelStore &store, ChangeTracker &changes)
	: store_(store), changes_(changes), ready_(0), fullScans_(0)
{
}

void ModelLoader::runOnce(RecordProbe &probe)
{
	if (probe.busy())
		return;
	bool full = changes_.takeDirty(dirty_);
	if (full) {
		atomicExchange(&ready_, 0);
		store_.dropAll();
		store_.clearMembers();
		int n = probe.recordCount();
		for (int d = 1; d < n; d++) {
			if (probe.busy()) {
				// Stage change began: start over when it has ended.
				changes_.markAllDirty();
				return;
			}
			store_.setMember(d, probe.classOf(d));
		}
		fullScans_++;
		atomicExchange(&ready_, 1);
		return;
	}
	for (size_t i = 0; i < dirty_.size(); i++)
		store_.setMember(dirty_[i], probe.classOf(dirty_[i]));
}

} // namespace rest
