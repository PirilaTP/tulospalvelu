// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestServer.h.

// Integration tests of com/RestServer.cpp over real sockets on 127.0.0.1.
// Windows only (Winsock); not part of Tests/rest/run.sh. Built by
// VS/Tests/RestTest.vcxproj.

#ifdef _WIN32

#ifndef _WINSOCK_DEPRECATED_NO_WARNINGS
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#endif
#include <winsock2.h>
#include <windows.h>
#include <stdexcept>
#include <string>
#include <vector>
#include "doctest.h"
#include "RestServer.h"

using namespace rest;

namespace {

long long realNowMs()
{
	FILETIME ft;
	GetSystemTimeAsFileTime(&ft);
	ULARGE_INTEGER u;
	u.LowPart = ft.dwLowDateTime;
	u.HighPart = ft.dwHighDateTime;
	return (long long)((u.QuadPart - 116444736000000000ULL) / 10000ULL);
}

class Provider : public DataProvider {
public:
	Provider() : throwNext(false), gate(0) {}
	bool ready() { return true; }
	int stage() { return 1; }
	long long dataVersion() { return 7; }
	SourceInfo source() { SourceInfo s; s.lastUpdateMs = realNowMs(); return s; }
	HandlerResult handle(RouteId, const RouteMatch &, const HttpRequest &, RoleSet, JsonWriter &out)
	{
		if (throwNext) {
			throwNext = false;
			throw std::runtime_error("test failure");
		}
		if (gate)
			WaitForSingleObject(gate, 20000);   // a handler that is stuck (stop test)
		out.field("name", "Testikisa");
		return HandlerResult();
	}
	volatile bool throwNext;
	HANDLE gate;   // if set, the handler waits for it
};

struct LogSink {
	CRITICAL_SECTION cs;
	std::vector<std::string> lines;
	LogSink() { InitializeCriticalSection(&cs); }
	~LogSink() { DeleteCriticalSection(&cs); }
	bool contains(const std::string &part)
	{
		EnterCriticalSection(&cs);
		bool found = false;
		for (size_t i = 0; i < lines.size() && !found; i++)
			found = lines[i].find(part) != std::string::npos;
		LeaveCriticalSection(&cs);
		return found;
	}
};

void logLine(void *ctx, const char *line)
{
	LogSink *s = (LogSink *)ctx;
	EnterCriticalSection(&s->cs);
	s->lines.push_back(line);
	LeaveCriticalSection(&s->cs);
}

// A log that throws once for a line containing a marker: the server logs
// outside the service lock and its try, so this reaches the server threads
// themselves (review of #116, R6).
struct ThrowingLog {
	LogSink sink;
	std::string marker;
	volatile LONG armed;
	ThrowingLog(const std::string &m) : marker(m), armed(1) {}
};

void throwingLogLine(void *ctx, const char *line)
{
	ThrowingLog *t = (ThrowingLog *)ctx;
	if (strstr(line, t->marker.c_str()) && InterlockedExchange(&t->armed, 0))
		throw std::runtime_error("log failure");
	logLine(&t->sink, line);
}

struct Winsock {
	Winsock() { WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); }
	~Winsock() { WSACleanup(); }
};

RestConfig testConfig()
{
	RestConfig c;
	c.server.bindAddress = "127.0.0.1";
	c.server.port = 0;
	c.auth.anonymousRoles = ROLE_PUBLIC;
	return c;
}

AppInfo testApp()
{
	AppInfo a;
	a.application = "HkKisaWin";
	a.appVersion = "5.21";
	a.appBuild = "test";
	a.startedAtMs = realNowMs();
	return a;
}

// A server with its service, provider and log, started on a free port.
struct Fixture {
	Winsock ws;
	Provider data;
	LogSink log;
	RestService service;
	RestServer server;
	Fixture(const RestConfig &cfg = testConfig(), const RestServerTimeouts &t = RestServerTimeouts())
		: service(cfg, testApp(), ApiDescriptions(), &data), server(&service, logLine, &log, t)
	{
		std::string err;
		REQUIRE(server.start(err));
		REQUIRE(server.port() > 0);
	}
};

SOCKET connectTo(int port)
{
	SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	REQUIRE(s != INVALID_SOCKET);
	sockaddr_in a;
	memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET;
	a.sin_port = htons((u_short)port);
	a.sin_addr.s_addr = inet_addr("127.0.0.1");
	REQUIRE(connect(s, (sockaddr *)&a, sizeof(a)) == 0);
	DWORD t = 5000;
	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&t, sizeof(t));
	return s;
}

void sendText(SOCKET s, const std::string &text)
{
	REQUIRE(send(s, text.data(), (int)text.size(), 0) == (int)text.size());
}

struct Response {
	int status;
	std::string head;
	std::string body;
	Response() : status(0) {}
	bool has(const std::string &headerLine) const { return head.find(headerLine) != std::string::npos; }
};

// Reads one response; buf keeps bytes after it. status 0 = connection
// closed or timed out first. headOnly: a HEAD response has no body.
Response readResponse(SOCKET s, std::string &buf, bool headOnly = false)
{
	Response r;
	char tmp[4096];
	for (;;) {
		size_t end = buf.find("\r\n\r\n");
		if (end != std::string::npos) {
			std::string head = buf.substr(0, end + 2);
			size_t len = 0;
			size_t cl = head.find("Content-Length: ");
			if (cl != std::string::npos)
				len = (size_t)atoi(head.c_str() + cl + 16);
			if (headOnly)
				len = 0;
			if (buf.size() >= end + 4 + len) {
				r.head = head;
				r.status = atoi(head.c_str() + 9);
				r.body = buf.substr(end + 4, len);
				buf.erase(0, end + 4 + len);
				return r;
			}
		}
		int n = recv(s, tmp, sizeof(tmp), 0);
		if (n <= 0)
			return r;
		buf.append(tmp, (size_t)n);
	}
}

// True if the peer closes the connection (recv returns 0) within the
// socket's receive timeout and sends nothing more.
bool closedByServer(SOCKET s)
{
	char c;
	return recv(s, &c, 1, 0) == 0;
}

bool waitFor(RestServer &srv, int connections)
{
	for (int i = 0; i < 200; i++) {
		if (srv.connections() == connections)
			return true;
		Sleep(10);
	}
	return false;
}

const char *GET_VERSION = "GET /api/version HTTP/1.1\r\nHost: t\r\n\r\n";

} // namespace

TEST_CASE("server: keep-alive, envelope and access log") {
	Fixture f;
	CHECK(f.log.contains("listening 127.0.0.1:"));
	SOCKET s = connectTo(f.server.port());
	std::string buf;
	sendText(s, GET_VERSION);
	Response a = readResponse(s, buf);
	CHECK(a.status == 200);
	CHECK(a.has("X-Api-Version: " REST_API_VERSION));
	CHECK_FALSE(a.has("Connection: close"));
	CHECK(a.body.find("\"application\":\"HkKisaWin\"") != std::string::npos);
	CHECK(waitFor(f.server, 1));

	sendText(s, "GET /api/v1/competition HTTP/1.1\r\nHost: t\r\n\r\n");
	Response b = readResponse(s, buf);
	CHECK(b.status == 200);
	CHECK(b.body.find("\"name\":\"Testikisa\"") != std::string::npos);
	CHECK(b.body.find("\"data_version\":7") != std::string::npos);
	closesocket(s);
	CHECK(waitFor(f.server, 0));
	CHECK(f.log.contains("127.0.0.1 GET /api/v1/competition 200"));
}

TEST_CASE("server: pipelined requests are answered in order") {
	Fixture f;
	SOCKET s = connectTo(f.server.port());
	std::string buf;
	sendText(s, std::string(GET_VERSION) + "GET /api/nothing HTTP/1.1\r\nHost: t\r\n\r\n"
		"GET /api/version HTTP/1.1\r\nHost: t\r\nConnection: close\r\n\r\n");
	CHECK(readResponse(s, buf).status == 200);
	CHECK(readResponse(s, buf).status == 404);
	Response last = readResponse(s, buf);
	CHECK(last.status == 200);
	CHECK(last.has("Connection: close"));
	CHECK(closedByServer(s));
	closesocket(s);
}

TEST_CASE("server: HEAD sends headers only") {
	Fixture f;
	SOCKET s = connectTo(f.server.port());
	std::string buf;
	sendText(s, "HEAD /api/version HTTP/1.1\r\nHost: t\r\n\r\n" + std::string(GET_VERSION));
	Response h = readResponse(s, buf, true);
	CHECK(h.status == 200);
	CHECK(h.has("Content-Length: "));
	// The next response must start right after the HEAD headers.
	Response g = readResponse(s, buf);
	CHECK(g.status == 200);
	CHECK_FALSE(g.body.empty());
	closesocket(s);
}

TEST_CASE("server: malformed and oversized requests are rejected and closed") {
	Fixture f;
	{
		SOCKET s = connectTo(f.server.port());
		std::string buf;
		sendText(s, "GARBAGE\r\n\r\n");
		Response r = readResponse(s, buf);
		CHECK(r.status == 400);
		CHECK(r.has("Connection: close"));
		CHECK(closedByServer(s));
		closesocket(s);
	}
	{
		SOCKET s = connectTo(f.server.port());
		std::string buf;
		sendText(s, "POST /api/v1/competition HTTP/1.1\r\nHost: t\r\nContent-Length: 100000\r\n\r\n");
		Response r = readResponse(s, buf);
		CHECK(r.status == 413);
		CHECK(closedByServer(s));
		closesocket(s);
	}
	CHECK(f.log.contains("reject 127.0.0.1"));
}

TEST_CASE("server: idle connection is closed, slow request gets 408") {
	RestServerTimeouts t;
	t.idleMs = 200;
	t.requestMs = 400;
	Fixture f(testConfig(), t);
	{
		SOCKET s = connectTo(f.server.port());
		DWORD start = GetTickCount();
		CHECK(closedByServer(s));
		CHECK(GetTickCount() - start < 3000);
		closesocket(s);
	}
	{
		SOCKET s = connectTo(f.server.port());
		std::string buf;
		sendText(s, "GET /api/version HTTP/1.1\r\n");
		Sleep(150);
		sendText(s, "Host: t\r\n");   // still incomplete; the deadline is not reset
		Response r = readResponse(s, buf);
		CHECK(r.status == 408);
		CHECK(closedByServer(s));
		closesocket(s);
	}
}

TEST_CASE("server: connections over max_connections get 503") {
	RestConfig cfg = testConfig();
	cfg.server.maxConnections = 2;
	Fixture f(cfg);
	SOCKET a = connectTo(f.server.port());
	SOCKET b = connectTo(f.server.port());
	REQUIRE(waitFor(f.server, 2));
	SOCKET c = connectTo(f.server.port());
	std::string buf;
	Response r = readResponse(c, buf);
	CHECK(r.status == 503);
	CHECK(r.has("Retry-After: 5"));
	CHECK(closedByServer(c));
	closesocket(c);
	closesocket(a);
	REQUIRE(waitFor(f.server, 1));
	SOCKET d = connectTo(f.server.port());
	sendText(d, GET_VERSION);
	CHECK(readResponse(d, buf).status == 200);
	closesocket(d);
	closesocket(b);
}

TEST_CASE("server: port in use and invalid address fail without side effects (V-LUO-2)") {
	Fixture f;
	RestConfig cfg = testConfig();
	cfg.server.port = f.server.port();
	Provider data;
	LogSink log;
	RestService service(cfg, testApp(), ApiDescriptions(), &data);
	RestServer second(&service, logLine, &log);
	std::string err;
	CHECK_FALSE(second.start(err));
	CHECK(err.find("port in use") != std::string::npos);
	CHECK_FALSE(second.running());
	CHECK(log.contains("start_failed"));

	cfg.server.port = 0;
	cfg.server.bindAddress = "not-an-address";
	second.setConfig(cfg);
	CHECK_FALSE(second.start(err));
	CHECK(err.find("bind_address") != std::string::npos);

	// The first server still answers.
	SOCKET s = connectTo(f.server.port());
	std::string buf;
	sendText(s, GET_VERSION);
	CHECK(readResponse(s, buf).status == 200);
	closesocket(s);
}

TEST_CASE("server: exception in the data provider gives 500 (V-LUO-1)") {
	Fixture f;
	f.data.throwNext = true;
	SOCKET s = connectTo(f.server.port());
	std::string buf;
	sendText(s, "GET /api/v1/competition HTTP/1.1\r\nHost: t\r\n\r\n");
	Response r = readResponse(s, buf);
	CHECK(r.status == 500);
	CHECK(r.body.find("internal_error") != std::string::npos);
	closesocket(s);
	CHECK(f.log.contains("error exception 127.0.0.1 test failure"));
	SOCKET t = connectTo(f.server.port());
	sendText(t, GET_VERSION);
	CHECK(readResponse(t, buf).status == 200);
	closesocket(t);
}

TEST_CASE("server: stop closes open connections and can restart") {
	Fixture f;
	SOCKET s = connectTo(f.server.port());
	REQUIRE(waitFor(f.server, 1));
	DWORD start = GetTickCount();
	f.server.stop();
	CHECK(GetTickCount() - start < 2000);
	CHECK_FALSE(f.server.running());
	CHECK(f.server.port() == 0);
	CHECK(f.server.connections() == 0);
	CHECK(closedByServer(s));
	closesocket(s);
	f.server.stop();   // second stop is harmless

	std::string err;
	REQUIRE(f.server.start(err));
	SOCKET t = connectTo(f.server.port());
	std::string buf;
	sendText(t, GET_VERSION);
	CHECK(readResponse(t, buf).status == 200);
	closesocket(t);
}

TEST_CASE("server: many parallel clients") {
	Fixture f;
	const int N = 20;
	SOCKET s[N];
	for (int i = 0; i < N; i++)
		s[i] = connectTo(f.server.port());
	for (int i = 0; i < N; i++)
		sendText(s[i], GET_VERSION);
	int ok = 0;
	for (int i = 0; i < N; i++) {
		std::string buf;
		if (readResponse(s[i], buf).status == 200)
			ok++;
		closesocket(s[i]);
	}
	CHECK(ok == N);
	CHECK(waitFor(f.server, 0));
}

TEST_CASE("server: stop() is bounded when a connection thread is stuck (review of #113, finding 3)") {
	RestServerTimeouts t;
	t.stopWaitMs = 300;
	Fixture f(testConfig(), t);
	HANDLE gate = CreateEvent(0, TRUE, FALSE, 0);
	f.data.gate = gate;
	SOCKET s = connectTo(f.server.port());
	sendText(s, "GET /api/v1/competition HTTP/1.1\r\nHost: t\r\n\r\n");
	Sleep(500);                       // the handler is now waiting inside the service lock
	CHECK(f.server.connections() == 1);

	DWORD t0 = GetTickCount();
	bool clean = f.server.stop();
	DWORD took = GetTickCount() - t0;
	CHECK_FALSE(clean);
	CHECK(f.server.abandoned());
	CHECK_FALSE(f.server.running());
	CHECK(took < 3000);               // it used to wait without limit
	CHECK(f.log.contains("error stop the API did not stop"));
	CHECK(f.log.contains("stopped_with_threads_running"));
	CHECK_FALSE(f.server.stop());     // again: still reports the abandoned threads

	// Let the thread end before the fixture frees the provider and the service.
	SetEvent(gate);
	Sleep(1000);
	closesocket(s);
	CloseHandle(gate);
	f.data.gate = 0;
}

TEST_CASE("server: exception in a connection thread closes the connection only (review of #116, R6)") {
	Winsock ws;
	Provider data;
	ThrowingLog log("/api/version");
	RestService service(testConfig(), testApp(), ApiDescriptions(), &data);
	RestServer server(&service, throwingLogLine, &log);
	std::string err;
	REQUIRE(server.start(err));

	SOCKET s = connectTo(server.port());
	sendText(s, GET_VERSION);   // the access log line throws before the answer is sent
	std::string buf;
	CHECK(readResponse(s, buf).status == 0);
	closesocket(s);
	REQUIRE(waitFor(server, 0));
	CHECK(log.sink.contains("error thread connection 127.0.0.1 log failure (1 in total)"));

	SOCKET t = connectTo(server.port());
	sendText(t, GET_VERSION);
	CHECK(readResponse(t, buf).status == 200);
	closesocket(t);
	CHECK(server.stop());
}

TEST_CASE("server: exception in the accept thread keeps the server listening (review of #116, R6)") {
	Winsock ws;
	Provider data;
	ThrowingLog log("too_many_connections");
	RestConfig cfg = testConfig();
	cfg.server.maxConnections = 1;
	RestService service(cfg, testApp(), ApiDescriptions(), &data);
	RestServer server(&service, throwingLogLine, &log);
	std::string err;
	REQUIRE(server.start(err));

	SOCKET a = connectTo(server.port());
	REQUIRE(waitFor(server, 1));
	SOCKET b = connectTo(server.port());   // over the limit: the 503 log line throws
	CHECK(closedByServer(b));
	closesocket(b);
	for (int i = 0; i < 200 && !log.sink.contains("error thread accept"); i++)
		Sleep(10);
	CHECK(log.sink.contains("error thread accept 127.0.0.1 log failure (1 in total)"));
	CHECK(server.connections() == 1);

	closesocket(a);
	REQUIRE(waitFor(server, 0));
	SOCKET c = connectTo(server.port());
	sendText(c, GET_VERSION);
	std::string buf;
	CHECK(readResponse(c, buf).status == 200);
	closesocket(c);
	CHECK(server.stop());
}

TEST_CASE("server: stop() with a normal connection is clean and returns true") {
	Fixture f;
	SOCKET s = connectTo(f.server.port());
	sendText(s, GET_VERSION);
	std::string buf;
	CHECK(readResponse(s, buf).status == 200);
	CHECK(f.server.stop());
	CHECK_FALSE(f.server.abandoned());
	closesocket(s);
}

#endif // _WIN32
