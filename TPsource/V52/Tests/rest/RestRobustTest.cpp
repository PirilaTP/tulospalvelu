// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestLock.h.

// Tests of the fixes of the review of pull request #113 (doc/rest-api-toteutus.md
// chapter 11): the lock guard (finding 1) and the request log limits
// (finding 5). The rest are in RestConfigTest.cpp, RestServiceTest.cpp and
// RestServerTest.cpp.

#include <stdexcept>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <new>
#include <vector>
#include "doctest.h"
#include "RestChanges.h"
#include "RestLock.h"
#include "RestLog.h"

#ifdef _WIN32
#include <windows.h>
#endif

using namespace rest;

// Allocation failure injection for the whole test program: while
// gFailNewIn is 0 the next operator new throws bad_alloc, then it is -1
// (off) again. A positive value counts allocations down first.
static volatile long gFailNewIn = -1;

void *operator new(std::size_t n)
{
	if (gFailNewIn == 0) {
		gFailNewIn = -1;
		throw std::bad_alloc();
	}
	if (gFailNewIn > 0)
		gFailNewIn = gFailNewIn - 1;
	void *p = malloc(n ? n : 1);
	if (!p)
		throw std::bad_alloc();
	return p;
}

void *operator new[](std::size_t n)
{
	return operator new(n);
}

void operator delete(void *p) noexcept
{
	free(p);
}

void operator delete[](void *p) noexcept
{
	free(p);
}

// The whole family is replaced, so that memory from one form is never freed
// by another (AddressSanitizer reports that: std::stable_sort takes its
// temporary buffer with the nothrow form).
void *operator new(std::size_t n, const std::nothrow_t &) noexcept
{
	try {
		return operator new(n);
	}
	catch (...) {
		return 0;
	}
}

void *operator new[](std::size_t n, const std::nothrow_t &) noexcept
{
	try {
		return operator new(n);
	}
	catch (...) {
		return 0;
	}
}

void operator delete(void *p, const std::nothrow_t &) noexcept
{
	free(p);
}

void operator delete[](void *p, const std::nothrow_t &) noexcept
{
	free(p);
}

namespace {

// A lock that counts, to test the guard on every platform.
struct CountLock {
	int enters;
	int leaves;
	CountLock() : enters(0), leaves(0) {}
	int held() const { return enters - leaves; }
};

struct CountOps {
	static void enter(CountLock *l) { l->enters++; }
	static void leave(CountLock *l) { l->leaves++; }
};

typedef ScopedLockT<CountLock, CountOps> Guard;

void throwsInside(CountLock &l)
{
	Guard g(&l);
	std::string s(10, 'x');
	if (s.size() == 10)
		throw std::runtime_error("bad_alloc stand-in");
}

std::string readAll(const std::string &path)
{
	std::string out;
	FILE *f = fopen(path.c_str(), "rb");
	if (!f)
		return out;
	char b[1024];
	size_t n;
	while ((n = fread(b, 1, sizeof(b), f)) > 0)
		out.append(b, n);
	fclose(f);
	return out;
}

void removeLog(const std::string &path)
{
	remove(path.c_str());
	remove((path + ".1").c_str());
}

} // namespace

TEST_CASE("guard: the lock is released at the end of the scope") {
	CountLock l;
	{
		Guard g(&l);
		CHECK(l.held() == 1);
		CHECK(g.held());
	}
	CHECK(l.held() == 0);
	CHECK(l.enters == 1);
}

TEST_CASE("guard: an exception inside the scope releases the lock (finding 1)") {
	CountLock l;
	CHECK_THROWS_AS(throwsInside(l), std::runtime_error);
	CHECK(l.enters == 1);
	CHECK(l.leaves == 1);
	CHECK(l.held() == 0);
}

TEST_CASE("guard: early release is allowed and releases only once") {
	CountLock l;
	{
		Guard g(&l);
		g.release();
		CHECK(l.held() == 0);
		CHECK_FALSE(g.held());
		g.release();
		CHECK(l.leaves == 1);
	}
	CHECK(l.leaves == 1);
}

TEST_CASE("guard: nested guards leave in reverse order") {
	CountLock outer, inner;
	{
		Guard a(&outer);
		{
			Guard b(&inner);
			CHECK(outer.held() == 1);
			CHECK(inner.held() == 1);
		}
		CHECK(inner.held() == 0);
		CHECK(outer.held() == 1);
	}
	CHECK(outer.held() == 0);
}

#ifdef _WIN32
namespace {

CRITICAL_SECTION *gLock = 0;
volatile LONG gGotIt = 0;

DWORD WINAPI tryLock(LPVOID)
{
	if (TryEnterCriticalSection(gLock)) {
		InterlockedExchange(&gGotIt, 1);
		LeaveCriticalSection(gLock);
	}
	return 0;
}

bool otherThreadGetsLock(CRITICAL_SECTION *cs)
{
	gLock = cs;
	gGotIt = 0;
	HANDLE h = CreateThread(0, 0, tryLock, 0, 0, 0);
	WaitForSingleObject(h, 5000);
	CloseHandle(h);
	return gGotIt == 1;
}

void throwWhileLocked(CRITICAL_SECTION *cs)
{
	CsGuard g(cs);
	throw std::runtime_error("failure under the lock");
}

} // namespace

TEST_CASE("guard: a real critical section is free for another thread after an exception") {
	CRITICAL_SECTION cs;
	InitializeCriticalSection(&cs);
	{
		CsGuard g(&cs);
		CHECK_FALSE(otherThreadGetsLock(&cs));   // held: the other thread must wait
	}
	CHECK(otherThreadGetsLock(&cs));
	CHECK_THROWS_AS(throwWhileLocked(&cs), std::runtime_error);
	CHECK(otherThreadGetsLock(&cs));             // the bug of finding 1: this stayed held
	DeleteCriticalSection(&cs);
}

namespace {

// As the print pipeline inside a document build: takes the lock again with
// a bare call and leaves it at its end, which an exception skips.
void pipelineThrows(CRITICAL_SECTION *cs)
{
	EnterCriticalSection(cs);
	throw std::runtime_error("failure inside the pipeline");
}

void buildThrows(CRITICAL_SECTION *cs)
{
	CsOwnedRestore restore(cs);
	CsGuard g(cs);
	pipelineThrows(cs);
}

} // namespace

TEST_CASE("owned restore: levels left by an exception inside the pipeline are given back (PR #118, finding 1)") {
	CRITICAL_SECTION cs;
	InitializeCriticalSection(&cs);
	CHECK(CsOwnedRestore::owned(&cs) == 0);
	// Without the restore the guard gives back its own level only.
	try {
		CsGuard g(&cs);
		pipelineThrows(&cs);
	}
	catch (std::runtime_error &) {
	}
	CHECK(CsOwnedRestore::owned(&cs) == 1);
	CHECK_FALSE(otherThreadGetsLock(&cs));
	LeaveCriticalSection(&cs);
	CHECK(otherThreadGetsLock(&cs));

	// With the restore every extra level is given back.
	CHECK_THROWS_AS(buildThrows(&cs), std::runtime_error);
	CHECK(CsOwnedRestore::owned(&cs) == 0);
	CHECK(otherThreadGetsLock(&cs));

	// Levels the thread held before the restore was made are kept.
	EnterCriticalSection(&cs);
	CHECK_THROWS_AS(buildThrows(&cs), std::runtime_error);
	CHECK(CsOwnedRestore::owned(&cs) == 1);
	CHECK_FALSE(otherThreadGetsLock(&cs));
	LeaveCriticalSection(&cs);
	CHECK(otherThreadGetsLock(&cs));

	// Normal path: nothing extra to give back.
	{
		CsOwnedRestore restore(&cs);
		CsGuard g(&cs);
		CHECK(CsOwnedRestore::owned(&cs) == 1);
		g.release();
		CHECK(restore.restore() == 0);
	}
	CHECK(otherThreadGetsLock(&cs));
	DeleteCriticalSection(&cs);
}
#endif

namespace {

// Lines of a source file that take or leave a critical section with a bare
// Enter/LeaveCriticalSection call (comments excluded).
std::vector<std::string> bareLockLines(const std::string &path, bool &found)
{
	std::vector<std::string> bad;
	found = false;
	FILE *f = fopen(path.c_str(), "rb");
	if (!f)
		return bad;
	found = true;
	std::string all;
	char b[4096];
	size_t n;
	while ((n = fread(b, 1, sizeof(b), f)) > 0)
		all.append(b, n);
	fclose(f);
	size_t pos = 0;
	while (pos < all.size()) {
		size_t e = all.find('\n', pos);
		if (e == std::string::npos)
			e = all.size();
		std::string line = all.substr(pos, e - pos);
		pos = e + 1;
		size_t first = line.find_first_not_of(" \t\r");
		if (first == std::string::npos || line.compare(first, 2, "//") == 0)
			continue;
		if (line.find("EnterCriticalSection(") != std::string::npos
			|| line.find("LeaveCriticalSection(") != std::string::npos)
			bad.push_back(line);
	}
	return bad;
}

} // namespace

TEST_CASE("the REST code takes its locks only through the guard (finding 1)") {
	// The adapters hold the program's locks (tall, kilpdat); the server and
	// the start-up code hold the service, connection and log locks; the
	// document builders hold print and tall (review of PR #118, finding 1).
	const char *files[] = { "Hk/HkRest.cpp", "Juk/VRest.cpp", "com/RestServer.cpp", "com/RestApp.cpp",
		"Hk/HkRestDoc.cpp", "Juk/VRestDoc.cpp" };
	for (int i = 0; i < 6; i++) {
		bool found = false;
		std::vector<std::string> bad = bareLockLines(files[i], found);
		INFO(files[i]);
		REQUIRE_MESSAGE(found, "run the tests from TPsource/V52");
		CHECK(bad.empty());
		for (size_t k = 0; k < bad.size(); k++)
			MESSAGE("bare lock call: " << bad[k]);
	}
}

TEST_CASE("log file: lines are written and the size is counted") {
	std::string path = "RestRobustTest_a.log";
	removeLog(path);
	LogFile f;
	REQUIRE(f.open(path, 0));
	f.writeLine("one");
	f.writeLine("two");
	CHECK(f.size() == 8);
	f.close();
	CHECK(readAll(path) == "one\ntwo\n");

	// Opening again continues the same file and counts what is in it.
	REQUIRE(f.open(path, 0));
	CHECK(f.size() == 8);
	f.writeLine("three");
	f.close();
	CHECK(readAll(path) == "one\ntwo\nthree\n");
	removeLog(path);
}

TEST_CASE("log file: over the limit the file is rotated to .1 (finding 5)") {
	std::string path = "RestRobustTest_b.log";
	removeLog(path);
	LogFile f;
	REQUIRE(f.open(path, 100));
	std::string line(19, 'x');          // 20 bytes with the newline
	for (int i = 0; i < 12; i++)
		f.writeLine(line);
	f.close();
	CHECK(f.rotations() >= 2);
	std::string now = readAll(path), old = readAll(path + ".1");
	CHECK(now.size() <= 100);
	CHECK(old.size() <= 100);
	CHECK(old.size() > 0);
	// Never more than the file and one backup, whatever was written.
	CHECK(now.size() + old.size() <= 200);
	removeLog(path);
}

TEST_CASE("log file: the size over a long run stays bounded") {
	std::string path = "RestRobustTest_c.log";
	removeLog(path);
	LogFile f;
	REQUIRE(f.open(path, 1000));
	std::string line(99, 'y');
	for (int i = 0; i < 1000; i++)
		f.writeLine(line);              // 100 000 bytes in all
	f.close();
	CHECK(readAll(path).size() <= 1000);
	CHECK(readAll(path + ".1").size() <= 1000);
	removeLog(path);
}

TEST_CASE("log file: an unwritable path fails without a crash") {
	LogFile f;
	CHECK_FALSE(f.open("no_such_folder_for_the_rest_test/x.log", 100));
	f.writeLine("ignored");
	CHECK_FALSE(f.isOpen());
	CHECK_FALSE(f.open("", 100));
}

TEST_CASE("line budget: lines over the limit are counted and summarised (finding 5)") {
	LineBudget b(3);
	std::string sum;
	long long t = 1000000;
	int written = 0;
	for (int i = 0; i < 10; i++)
		if (b.allow(t + i, sum))
			written++;
	CHECK(written == 3);
	CHECK(sum.empty());

	// A minute later the first line reports the 7 suppressed ones.
	CHECK(b.allow(t + 61000, sum));
	CHECK(sum == "log_suppressed 7 request lines in the last minute");
	CHECK(b.allow(t + 61001, sum));
	CHECK(sum.empty());
}

TEST_CASE("line budget: no report when nothing was suppressed, 0 means no limit") {
	LineBudget b(5);
	std::string sum;
	for (int i = 0; i < 5; i++)
		CHECK(b.allow(1000 + i, sum));
	CHECK(b.allow(70000, sum));
	CHECK(sum.empty());

	LineBudget open(0);
	for (int i = 0; i < 1000; i++)
		CHECK(open.allow(5, sum));
}

TEST_CASE("line budget: a clock that goes backwards starts a new window") {
	LineBudget b(1);
	std::string sum;
	CHECK(b.allow(500000, sum));
	CHECK_FALSE(b.allow(500001, sum));
	CHECK(b.allow(1000, sum));                // earlier than the window start
	CHECK(sum == "log_suppressed 1 request lines in the last minute");
}

TEST_CASE("shortenTarget cuts long targets (finding 5)") {
	CHECK(shortenTarget("/api/v1/competition", 200) == "/api/v1/competition");
	std::string longTarget = "/" + std::string(2000, 'a');
	std::string cut = shortenTarget(longTarget, 200);
	CHECK(cut.size() == 203);
	CHECK(cut.substr(200) == "...");
	CHECK(shortenTarget(longTarget, 0) == longTarget);
	CHECK(shortenTarget("exactly", 7) == "exactly");
}

TEST_CASE("change tracker: a failed allocation does not lose the change (finding 4)") {
	ChangeTracker ch(2, 1, 100);
	std::vector<int> out;

	// The first push_back of the list of changed records fails.
	bool threw = false;
	gFailNewIn = 0;
	try {
		ch.recordChanged(5, 0, 0, 1000);
	}
	catch (...) {
		threw = true;
	}
	gFailNewIn = -1;
	CHECK_FALSE(threw);
	// The change is not lost: every record is read again, and the record has no
	// mark without a list entry.
	CHECK(ch.takeDirty(out));
	CHECK(out.empty());

	ch.recordChanged(5, 0, 0, 1001);
	CHECK_FALSE(ch.takeDirty(out));
	REQUIRE(out.size() == 1);
	CHECK(out[0] == 5);
	CHECK(ch.version() == 2);
}
