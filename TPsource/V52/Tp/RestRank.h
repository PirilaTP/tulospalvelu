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

// REST API: ranks, gaps and arrival estimates computed from plain arrays
// outside tall_CriticalSection (V-VM-3, V-SUO-1). The read models never
// call sijat2 (Hk/HkTulostus.cpp) or merk_sijat (Juk/vApu.cpp) and never
// write records; the rank rule is the same as theirs so that the API and
// the program agree (V-TST-3). Arrival estimate by median leg time or
// median pace (V-ARV-1, K10). Times are in any one unit (the adapters use
// milliseconds). Pure unit, C++03. Tested in Tests/rest/RestRankTest.cpp.

#ifndef RESTRANK_DEFINED
#define RESTRANK_DEFINED

#include <vector>

namespace rest {

// Fixed layout for all structures here: tputil.h sets 1-byte packing for
// bcc32 in the adapters that include this header (V-ARK-9).
#pragma pack(push, 8)

// Ranks of an already ordered list (the program's jalku/JarjSeur order),
// as sijat2 and merk_sijat assign them: position 1, 2, 3, ...; an entry
// whose key equals the previous entry's key gets the previous rank
// (competition ranking 1, 1, 3). keys are the compared values, e.g.
// kilptietue::tulos2(piste, 2) in HK. Only the entries that the program
// ranks are passed.
void rankOrdered(const std::vector<long long> &keys, std::vector<int> &ranks);

// Ranks of unordered values, smallest first, for orders the program does
// not keep (leg times, split_mode=leg, V-SRJ-4). Entries with valid[i]
// false get rank 0 and do not take a position. Equal values share a rank
// as in rankOrdered. Ties keep the input order in sortedIndex.
void rankValues(const std::vector<long long> &values, const std::vector<bool> &valid,
	std::vector<int> &ranks, std::vector<int> *sortedIndex);

// Gap of each valid value to the smallest valid value (the leader); -1
// for invalid entries. All -1 if nothing is valid.
void gapsToLeader(const std::vector<long long> &values, const std::vector<bool> &valid,
	std::vector<long long> &gaps);

// Median of non-negative values: the middle one, or the mean of the two
// middle ones rounded down. False for an empty list.
bool median(std::vector<long long> values, long long &result);

enum EstimateMethod {
	ESTIMATE_NONE,
	ESTIMATE_MEDIAN_LEG,
	ESTIMATE_MEDIAN_PACE
};

// "none", "median_leg", "median_pace" (estimate_method, V-ARV-1).
const char *estimateMethodName(EstimateMethod m);

struct Estimate {
	EstimateMethod method;
	int samples;            // estimate_samples
	long long duration;     // time from the observed point to the target; -1 if none
	Estimate() : method(ESTIMATE_NONE), samples(0), duration(-1) {}
};

// One competitor of the class (and leg) seen at both points of a leg
// sample, or a whole-course sample for the pace.
struct PaceSample {
	long long time;         // elapsed time over the distance
	long distanceM;
	PaceSample() : time(0), distanceM(0) {}
	PaceSample(long long t, long d) : time(t), distanceM(d) {}
};

// Estimated time from the last observed point to the target point
// (V-ARV-1). legTimes: the times between the two points of the
// competitors that have an accepted time at both. If there are at least
// minSamples of them, the median is used (median_leg). Otherwise the
// median pace (time per metre) of paceSamples times distanceM, if the
// distance between the points is known (> 0) and there are pace samples
// (median_pace). Otherwise none. Non-positive times and distances are
// ignored.
Estimate estimateLeg(const std::vector<long long> &legTimes, int minSamples,
	const std::vector<PaceSample> &paceSamples, long distanceM);

// Virtual rank: the rank that the given time would get among the sorted
// valid times (1 + the number of strictly smaller times). The times must
// be ascending.
int virtualRank(const std::vector<long long> &sortedTimes, long long time);

#pragma pack(pop)

} // namespace rest

#endif
