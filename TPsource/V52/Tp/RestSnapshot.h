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

// REST API: immutable read models shared between threads (V-VM-6) and the
// decision when to rebuild one (V-VM-4). A builder makes a new Snapshot
// and publishes it into a SnapshotSlot in one step; readers take a
// reference and use the model without any lock. A published model is
// never changed, and the old one is deleted when its last reader releases
// it. Reference counts use RestAtomic (C++03, no std::shared_ptr). The
// slot's spin lock covers only the pointer swap and the count increment,
// so a reader cannot take a model that is being deleted. Pure unit apart
// from RestAtomic. Tested in Tests/rest/RestSnapshotTest.cpp.

#ifndef RESTSNAPSHOT_DEFINED
#define RESTSNAPSHOT_DEFINED

#include "RestAtomic.h"

namespace rest {

// tputil.h sets 1-byte packing for bcc32; the reference count must stay
// 4-byte aligned for the Interlocked functions (V-ARK-9).
#pragma pack(push, 8)

// Base of a read model. Derived classes hold the copied data.
class Snapshot {
public:
	Snapshot() : refs_(1), version_(0), builtAtMs_(0) {}
	virtual ~Snapshot() {}

	void addRef() { atomicIncrement(&refs_); }
	// Deletes the object when the count reaches zero.
	void release()
	{
		if (atomicDecrement(&refs_) == 0)
			delete this;
	}
	long refCount() { return atomicLoad(&refs_); }

	// Change counter value the model was built from (data_version).
	long long version() const { return version_; }
	long long builtAtMs() const { return builtAtMs_; }
	// Set by the builder before publishing; never after.
	void setBuilt(long long version, long long atMs)
	{
		version_ = version;
		builtAtMs_ = atMs;
	}

private:
	Snapshot(const Snapshot &);
	Snapshot &operator=(const Snapshot &);
	volatile long refs_;    // separate aligned counter (V-ARK-9)
	long long version_;
	long long builtAtMs_;
};

// Reference held by a reader; releases on destruction. Copying shares the
// reference.
class SnapshotRef {
public:
	SnapshotRef() : p_(0) {}
	// Adopts a reference that the caller already owns.
	explicit SnapshotRef(Snapshot *adopt) : p_(adopt) {}
	SnapshotRef(const SnapshotRef &o) : p_(o.p_)
	{
		if (p_)
			p_->addRef();
	}
	SnapshotRef &operator=(const SnapshotRef &o)
	{
		if (o.p_)
			o.p_->addRef();
		if (p_)
			p_->release();
		p_ = o.p_;
		return *this;
	}
	~SnapshotRef()
	{
		if (p_)
			p_->release();
	}
	Snapshot *get() const { return p_; }
	bool empty() const { return p_ == 0; }
	// The derived model; the caller knows its type.
	template <class T> const T *as() const { return static_cast<const T *>(p_); }

private:
	Snapshot *p_;
};

// The current model of one class (or class and leg), or of the whole
// competition. At most one current version (V-VM-9).
class SnapshotSlot {
public:
	SnapshotSlot() : cur_(0) {}
	~SnapshotSlot();

	// The current model, or an empty reference.
	SnapshotRef acquire();
	// Makes s the current model. Takes over the caller's reference (the
	// one a new Snapshot starts with). The previous model is released and
	// deleted when its readers are done. s may be 0 to empty the slot.
	void publish(Snapshot *s);

private:
	SnapshotSlot(const SnapshotSlot &);
	SnapshotSlot &operator=(const SnapshotSlot &);
	SpinLock lock_;
	Snapshot *cur_;
};

// What a request does with a read model (V-VM-4).
enum BuildDecision {
	BUILD_USE_CURRENT,  // the model is up to date
	BUILD_NOW,          // this request builds the model
	BUILD_USE_STALE,    // answer from the previous model (data_version tells which)
	BUILD_WAIT          // wait for the build in progress, then use its result
};

struct BuildState {
	bool haveModel;
	long long modelVersion;     // version of the current model
	long long dataVersion;      // change counter now (V-VM-1)
	long long changedAtMs;      // when the data first moved past modelVersion
	bool building;              // another thread is building
	long long lastBuildStartMs; // 0 = never built
	BuildState() : haveModel(false), modelVersion(0), dataVersion(0), changedAtMs(0),
		building(false), lastBuildStartMs(0) {}
};

// Rules: an up-to-date model is used as is. If a build is running, the
// previous model is used if the data it lacks is at most staleMaxMs old
// (cache.stale_max_ms), otherwise the request waits. A model is built at
// most once per minIntervalMs (cache.rebuild_min_interval_ms); within that
// interval the previous model is used. Without any model the request
// builds or waits.
BuildDecision decideBuild(const BuildState &s, long long nowMs, long long minIntervalMs,
	long long staleMaxMs);

#pragma pack(pop)

} // namespace rest

#endif
