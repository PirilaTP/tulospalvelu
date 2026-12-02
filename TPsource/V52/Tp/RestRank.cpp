// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestRank.h.

#include "RestRank.h"
#include <algorithm>

namespace rest {

void rankOrdered(const std::vector<long long> &keys, std::vector<int> &ranks)
{
	ranks.resize(keys.size());
	int rank = 0;
	for (size_t i = 0; i < keys.size(); i++) {
		if (i == 0 || keys[i] != keys[i - 1])
			rank = (int)i + 1;
		ranks[i] = rank;
	}
}

namespace {

struct ValueLess {
	const std::vector<long long> *v;
	explicit ValueLess(const std::vector<long long> *values) : v(values) {}
	bool operator()(int a, int b) const { return (*v)[a] < (*v)[b]; }
};

} // namespace

void rankValues(const std::vector<long long> &values, const std::vector<bool> &valid,
	std::vector<int> &ranks, std::vector<int> *sortedIndex)
{
	ranks.assign(values.size(), 0);
	std::vector<int> idx;
	for (size_t i = 0; i < values.size(); i++) {
		if (i < valid.size() && valid[i])
			idx.push_back((int)i);
	}
	std::stable_sort(idx.begin(), idx.end(), ValueLess(&values));
	int rank = 0;
	for (size_t k = 0; k < idx.size(); k++) {
		if (k == 0 || values[idx[k]] != values[idx[k - 1]])
			rank = (int)k + 1;
		ranks[idx[k]] = rank;
	}
	if (sortedIndex)
		sortedIndex->swap(idx);
}

void gapsToLeader(const std::vector<long long> &values, const std::vector<bool> &valid,
	std::vector<long long> &gaps)
{
	gaps.assign(values.size(), -1);
	bool found = false;
	long long best = 0;
	for (size_t i = 0; i < values.size(); i++) {
		if (i < valid.size() && valid[i] && (!found || values[i] < best)) {
			best = values[i];
			found = true;
		}
	}
	if (!found)
		return;
	for (size_t i = 0; i < values.size(); i++) {
		if (i < valid.size() && valid[i])
			gaps[i] = values[i] - best;
	}
}

bool median(std::vector<long long> values, long long &result)
{
	if (values.empty())
		return false;
	size_t mid = values.size() / 2;
	std::nth_element(values.begin(), values.begin() + mid, values.end());
	long long upper = values[mid];
	if (values.size() % 2) {
		result = upper;
		return true;
	}
	long long lower = *std::max_element(values.begin(), values.begin() + mid);
	// Times are non-negative, so the division rounds down.
	result = (lower + upper) / 2;
	return true;
}

const char *estimateMethodName(EstimateMethod m)
{
	switch (m) {
	case ESTIMATE_MEDIAN_LEG: return "median_leg";
	case ESTIMATE_MEDIAN_PACE: return "median_pace";
	default: return "none";
	}
}

Estimate estimateLeg(const std::vector<long long> &legTimes, int minSamples,
	const std::vector<PaceSample> &paceSamples, long distanceM)
{
	Estimate e;
	std::vector<long long> legs;
	for (size_t i = 0; i < legTimes.size(); i++) {
		if (legTimes[i] > 0)
			legs.push_back(legTimes[i]);
	}
	if (minSamples < 1)
		minSamples = 1;
	if ((int)legs.size() >= minSamples) {
		median(legs, e.duration);
		e.method = ESTIMATE_MEDIAN_LEG;
		e.samples = (int)legs.size();
		return e;
	}
	if (distanceM <= 0)
		return e;
	// Pace as time per kilometre keeps the integer precision of
	// millisecond times without floating point.
	std::vector<long long> pacePerKm;
	for (size_t i = 0; i < paceSamples.size(); i++) {
		if (paceSamples[i].time > 0 && paceSamples[i].distanceM > 0)
			pacePerKm.push_back(paceSamples[i].time * 1000 / paceSamples[i].distanceM);
	}
	long long pace;
	if (!median(pacePerKm, pace))
		return e;
	e.method = ESTIMATE_MEDIAN_PACE;
	e.samples = (int)pacePerKm.size();
	e.duration = pace * distanceM / 1000;
	return e;
}

int virtualRank(const std::vector<long long> &sortedTimes, long long time)
{
	return (int)(std::lower_bound(sortedTimes.begin(), sortedTimes.end(), time) -
		sortedTimes.begin()) + 1;
}

} // namespace rest
