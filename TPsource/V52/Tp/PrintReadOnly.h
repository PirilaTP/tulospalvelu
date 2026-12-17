// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// Read-only mode of the result list pipeline (V-TLS-2, V-TVM-1a; phase 4,
// batch 1). The pipeline (tulostasarja) recalculates ranks before it
// prints them and stores them in the records: HK sijat2() writes the
// record to KILP.DAT (PUTREC(d, 1)) or saves and sends it (tallenna), and
// the relay ossijat() changes the record in memory, from where the next
// save writes it to disk. A document built for the REST API must not
// change anything.
//
// In read-only mode the rank calculation puts the ranks in this table
// instead of the records, and the record read of the same thread (GETREC)
// copies them into the caller's copy of the record, so the rest of the
// pipeline prints the same ranks as before. Other threads never see the
// table: they keep reading the stored records.
//
// One thread at a time is in read-only mode (the document worker, under
// print_CriticalSection, decision 12.4/3). begin() and end() are called by
// that thread only; begin() fails if another thread holds the mode. The
// scope can be nested in the owning thread. Other threads only read
// owner_ (one aligned word) to see that the mode is not theirs.
// C++03 (V-YHT-3).

#ifndef PRINTREADONLY_H
#define PRINTREADONLY_H

#include <stddef.h>
#include <vector>

namespace tp {

#pragma pack(push, 8)

class PrintReadOnly {
public:
	PrintReadOnly() : owner_(0), depth_(0), count_(0) {}

	// Enter the mode in thread 'thread' (non-zero). False if another
	// thread is in the mode; nothing changes then.
	bool begin(unsigned long thread)
	{
		if (thread == 0)
			return false;
		if (depth_ > 0 && owner_ != thread)
			return false;
		if (depth_ == 0)
			owner_ = thread;
		++depth_;
		return true;
	}

	// Leave one level. The table is cleared when the outermost level ends.
	void end(unsigned long thread)
	{
		if (depth_ <= 0 || owner_ != thread)
			return;
		if (--depth_ == 0) {
			owner_ = 0;
			std::vector<std::vector<int> >().swap(vals_);
			count_ = 0;
		}
	}

	// True when thread 'thread' is in the mode. Safe to call from any
	// thread.
	bool active(unsigned long thread) const
	{
		return thread != 0 && owner_ == thread;
	}

	bool engaged() const { return owner_ != 0; }

	// Rank 'value' (>= 0) of record d at index idx (HK: control point,
	// relay: leg). Negative d or idx is ignored.
	void set(int d, int idx, int value)
	{
		if (d < 0 || idx < 0 || value < 0)
			return;
		if ((size_t)idx >= vals_.size())
			vals_.resize(idx + 1);
		std::vector<int> &v = vals_[idx];
		if ((size_t)d >= v.size())
			v.resize(d + 1, NONE);
		if (v[d] == NONE)
			++count_;
		v[d] = value;
	}

	// The rank of record d at idx, or false if the table has none.
	bool get(int d, int idx, int *value) const
	{
		if (d < 0 || idx < 0 || (size_t)idx >= vals_.size())
			return false;
		const std::vector<int> &v = vals_[idx];
		if ((size_t)d >= v.size() || v[d] == NONE)
			return false;
		if (value)
			*value = v[d];
		return true;
	}

	// Number of indexes the table can hold values for (loop bound for
	// copying the ranks of one record).
	int indexes() const { return (int)vals_.size(); }

	// Number of stored (record, index) pairs.
	int entries() const { return count_; }

private:
	enum { NONE = -1 };
	PrintReadOnly(const PrintReadOnly &);
	PrintReadOnly &operator=(const PrintReadOnly &);

	volatile unsigned long owner_;
	int depth_;
	int count_;
	std::vector<std::vector<int> > vals_;
};

// Scope of the mode. ok() is false when another thread holds the mode;
// the caller must not run the pipeline then.
class PrintReadOnlyScope {
public:
	PrintReadOnlyScope(PrintReadOnly &p, unsigned long thread)
		: p_(p), thread_(thread), ok_(p.begin(thread)) {}
	~PrintReadOnlyScope() { if (ok_) p_.end(thread_); }
	bool ok() const { return ok_; }
private:
	PrintReadOnlyScope(const PrintReadOnlyScope &);
	PrintReadOnlyScope &operator=(const PrintReadOnlyScope &);
	PrintReadOnly &p_;
	unsigned long thread_;
	bool ok_;
};

#pragma pack(pop)

} // namespace tp

#endif
