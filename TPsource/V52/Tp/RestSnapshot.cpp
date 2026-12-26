// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestSnapshot.h.

#include "RestSnapshot.h"

namespace rest {

SnapshotSlot::~SnapshotSlot()
{
	if (cur_)
		cur_->release();
}

SnapshotRef SnapshotSlot::acquire()
{
	Snapshot *p;
	{
		SpinGuard g(lock_);
		p = cur_;
		if (p)
			p->addRef();
	}
	return SnapshotRef(p);
}

void SnapshotSlot::publish(Snapshot *s)
{
	Snapshot *old;
	{
		SpinGuard g(lock_);
		old = cur_;
		cur_ = s;
	}
	// Outside the lock: release may delete the model.
	if (old)
		old->release();
}

BuildDecision decideBuild(const BuildState &s, long long nowMs, long long minIntervalMs,
	long long staleMaxMs)
{
	if (s.haveModel && s.modelVersion == s.dataVersion)
		return BUILD_USE_CURRENT;
	if (s.building) {
		if (s.haveModel && nowMs - s.changedAtMs <= staleMaxMs)
			return BUILD_USE_STALE;
		return BUILD_WAIT;
	}
	if (s.haveModel && s.lastBuildStartMs && nowMs - s.lastBuildStartMs < minIntervalMs)
		return BUILD_USE_STALE;
	return BUILD_NOW;
}

} // namespace rest
