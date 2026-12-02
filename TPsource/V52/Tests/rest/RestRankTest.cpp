// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestRank.h.

// Ranks follow sijat2 (Hk/HkTulostus.cpp) and merk_sijat (Juk/vApu.cpp):
// position in the ordered list, equal key to the previous entry keeps the
// previous rank (V-VM-3, V-TST-3). Arrival estimate V-ARV-1.

#include "doctest.h"
#include "RestRank.h"
#include <string>

using namespace rest;

static std::vector<long long> ll(const long long *v, size_t n)
{
	return std::vector<long long>(v, v + n);
}

TEST_CASE("rankOrdered gives competition ranks like sijat2") {
	const long long keys[] = { 100, 100, 105, 110, 110, 110, 120 };
	std::vector<int> r;
	rankOrdered(ll(keys, 7), r);
	REQUIRE(r.size() == 7);
	CHECK(r[0] == 1);
	CHECK(r[1] == 1);
	CHECK(r[2] == 3);
	CHECK(r[3] == 4);
	CHECK(r[4] == 4);
	CHECK(r[5] == 4);
	CHECK(r[6] == 7);
}

TEST_CASE("rankOrdered compares only with the previous entry") {
	// The program's list is ordered; if it were not, a key equal to an
	// earlier but not the previous entry does not share the rank. Same as
	// sijat2, which compares tls1 with the last tls only.
	const long long keys[] = { 100, 105, 100 };
	std::vector<int> r;
	rankOrdered(ll(keys, 3), r);
	CHECK(r[0] == 1);
	CHECK(r[1] == 2);
	CHECK(r[2] == 3);
}

TEST_CASE("rankOrdered empty and single") {
	std::vector<int> r(5, 9);
	rankOrdered(std::vector<long long>(), r);
	CHECK(r.empty());
	rankOrdered(std::vector<long long>(1, 42), r);
	REQUIRE(r.size() == 1);
	CHECK(r[0] == 1);
}

TEST_CASE("rankValues sorts, skips invalid and keeps ties in input order") {
	const long long v[] = { 300, 100, 999, 200, 100 };
	std::vector<bool> valid(5, true);
	valid[2] = false;
	std::vector<int> r, order;
	rankValues(ll(v, 5), valid, r, &order);
	CHECK(r[0] == 4);
	CHECK(r[1] == 1);
	CHECK(r[2] == 0);
	CHECK(r[3] == 3);
	CHECK(r[4] == 1);
	REQUIRE(order.size() == 4);
	CHECK(order[0] == 1);
	CHECK(order[1] == 4);
	CHECK(order[2] == 3);
	CHECK(order[3] == 0);
}

TEST_CASE("rankValues with a short valid vector treats the rest as invalid") {
	const long long v[] = { 5, 3 };
	std::vector<int> r;
	rankValues(ll(v, 2), std::vector<bool>(1, true), r, 0);
	CHECK(r[0] == 1);
	CHECK(r[1] == 0);
}

TEST_CASE("gapsToLeader") {
	const long long v[] = { 61000, 60000, 1, 75500 };
	std::vector<bool> valid(4, true);
	valid[2] = false;
	std::vector<long long> g;
	gapsToLeader(ll(v, 4), valid, g);
	CHECK(g[0] == 1000);
	CHECK(g[1] == 0);
	CHECK(g[2] == -1);
	CHECK(g[3] == 15500);

	gapsToLeader(ll(v, 4), std::vector<bool>(4, false), g);
	CHECK(g[0] == -1);
	CHECK(g[3] == -1);
}

TEST_CASE("median odd, even and empty") {
	long long m = 0;
	const long long odd[] = { 9, 1, 5 };
	CHECK(median(ll(odd, 3), m));
	CHECK(m == 5);
	const long long even[] = { 10, 1, 4, 7 };
	CHECK(median(ll(even, 4), m));
	CHECK(m == 5);   // (4 + 7) / 2 rounded down
	const long long two[] = { 2, 3 };
	CHECK(median(ll(two, 2), m));
	CHECK(m == 2);
	m = 77;
	CHECK_FALSE(median(std::vector<long long>(), m));
	CHECK(m == 77);
}

TEST_CASE("estimateLeg uses the median leg time with enough samples") {
	const long long legs[] = { 120000, 0, 130000, 125000, -5 };
	Estimate e = estimateLeg(ll(legs, 5), 3, std::vector<PaceSample>(), 0);
	CHECK(e.method == ESTIMATE_MEDIAN_LEG);
	CHECK(e.samples == 3);
	CHECK(e.duration == 125000);
	CHECK(std::string(estimateMethodName(e.method)) == "median_leg");
}

TEST_CASE("estimateLeg falls back to the median pace") {
	const long long legs[] = { 120000, 130000 };
	std::vector<PaceSample> pace;
	pace.push_back(PaceSample(600000, 2000));   // 300 s/km
	pace.push_back(PaceSample(660000, 2000));   // 330 s/km
	pace.push_back(PaceSample(900000, 3000));   // 300 s/km
	pace.push_back(PaceSample(0, 3000));        // ignored
	pace.push_back(PaceSample(500000, 0));      // ignored
	Estimate e = estimateLeg(ll(legs, 2), 3, pace, 500);
	CHECK(e.method == ESTIMATE_MEDIAN_PACE);
	CHECK(e.samples == 3);
	CHECK(e.duration == 150000);
	CHECK(std::string(estimateMethodName(e.method)) == "median_pace");
}

TEST_CASE("estimateLeg without distance or samples is none") {
	const long long legs[] = { 120000 };
	std::vector<PaceSample> pace(1, PaceSample(600000, 2000));
	Estimate e = estimateLeg(ll(legs, 1), 3, pace, 0);
	CHECK(e.method == ESTIMATE_NONE);
	CHECK(e.duration == -1);
	CHECK(std::string(estimateMethodName(e.method)) == "none");

	e = estimateLeg(ll(legs, 1), 3, std::vector<PaceSample>(), 800);
	CHECK(e.method == ESTIMATE_NONE);
	CHECK(e.samples == 0);
}

TEST_CASE("estimateLeg minSamples below one means one") {
	const long long legs[] = { 90000 };
	Estimate e = estimateLeg(ll(legs, 1), 0, std::vector<PaceSample>(), 0);
	CHECK(e.method == ESTIMATE_MEDIAN_LEG);
	CHECK(e.duration == 90000);
}

TEST_CASE("virtualRank") {
	const long long t[] = { 100, 200, 200, 300 };
	std::vector<long long> s = ll(t, 4);
	CHECK(virtualRank(s, 50) == 1);
	CHECK(virtualRank(s, 100) == 1);
	CHECK(virtualRank(s, 150) == 2);
	CHECK(virtualRank(s, 200) == 2);
	CHECK(virtualRank(s, 250) == 4);
	CHECK(virtualRank(s, 400) == 5);
	CHECK(virtualRank(std::vector<long long>(), 10) == 1);
}
