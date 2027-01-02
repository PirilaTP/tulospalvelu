// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestServer.h.

// REST API Winsock server. See RestServer.h for the threading model.

#ifndef _WINSOCK_DEPRECATED_NO_WARNINGS
#define _WINSOCK_DEPRECATED_NO_WARNINGS   // inet_addr / inet_ntoa (IPv4 only)
#endif
#include <winsock2.h>
#include <windows.h>
#include <process.h>
#include <stdio.h>
#include <string.h>
#include <exception>
#include <vector>
#include "RestServer.h"
#include "RestLock.h"
#include "RestWebSocket.h"

// Older SDK headers (classic bcc32) may lack these.
#ifndef SO_EXCLUSIVEADDRUSE
#define SO_EXCLUSIVEADDRUSE ((int)(~SO_REUSEADDR))
#endif
#ifndef STACK_SIZE_PARAM_IS_A_RESERVATION
#define STACK_SIZE_PARAM_IS_A_RESERVATION 0x00010000
#endif

namespace rest {

struct RestConn;

struct RestServer::Impl {
	RestService *service;
	RestLogFn logFn;
	void *logCtx;
	RestServerTimeouts timeouts;

	CRITICAL_SECTION serviceLock;   // all RestService calls
	CRITICAL_SECTION connLock;      // conns, listenSock
	std::vector<RestConn *> conns;
	HANDLE allClosed;               // manual reset, set while conns is empty

	SOCKET listenSock;
	HANDLE acceptThread;
	volatile LONG stopping;
	bool running;
	bool wsaStarted;
	bool abandoned;                 // threads still running after stop()
	volatile LONG threadErrors;     // exceptions that escaped a server thread
	int boundPort;

	void log(const std::string &line)
	{
		if (logFn)
			logFn(logCtx, line.c_str());
	}
	void logAll(const std::vector<std::string> &lines)
	{
		for (size_t i = 0; i < lines.size(); i++)
			log(lines[i]);
	}
	bool isStopping() const { return stopping != 0; }
	void removeConn(RestConn *c);
};

struct RestConn {
	RestServer::Impl *srv;
	SOCKET sock;
	std::string peer;
};

static long long nowMs()
{
	FILETIME ft;
	GetSystemTimeAsFileTime(&ft);
	ULARGE_INTEGER u;
	u.LowPart = ft.dwLowDateTime;
	u.HighPart = ft.dwHighDateTime;
	// 100 ns units since 1601 -> ms since 1970
	return (long long)((u.QuadPart - 116444736000000000ULL) / 10000ULL);
}

static int utcOffsetMinutes()
{
	TIME_ZONE_INFORMATION tz;
	DWORD r = GetTimeZoneInformation(&tz);
	long bias = tz.Bias;
	if (r == TIME_ZONE_ID_DAYLIGHT)
		bias += tz.DaylightBias;
	else if (r == TIME_ZONE_ID_STANDARD)
		bias += tz.StandardBias;
	return (int)-bias;
}

static std::string intText(long v)
{
	char b[24];
	sprintf(b, "%ld", v);
	return b;
}

static void setTimeout(SOCKET s, int opt, int ms)
{
	DWORD v = ms > 0 ? (DWORD)ms : 1;
	setsockopt(s, SOL_SOCKET, opt, (const char *)&v, sizeof(v));
}

// Waits until the socket is readable: 1 readable, 0 timed out, -1 stopping
// or error. shutdown() from another thread does not wake a blocking recv()
// on Windows, so the wait is done in short select() slices that also
// check the stop flag.
static int waitReadable(RestServer::Impl *srv, SOCKET s, int timeoutMs)
{
	const int SLICE_MS = 100;
	DWORD start = GetTickCount();
	for (;;) {
		if (srv->isStopping())
			return -1;
		int left = timeoutMs - (int)(GetTickCount() - start);
		if (left <= 0)
			return 0;
		int slice = left < SLICE_MS ? left : SLICE_MS;
		fd_set fs;
		FD_ZERO(&fs);
		FD_SET(s, &fs);
		timeval tv;
		tv.tv_sec = slice / 1000;
		tv.tv_usec = (slice % 1000) * 1000;
		int r = select(0, &fs, 0, 0, &tv);
		if (r > 0)
			return 1;
		if (r < 0)
			return -1;
	}
}

// Sends the whole buffer. False if the peer is gone or the send timed out.
static bool sendAll(SOCKET s, const std::string &data)
{
	size_t pos = 0;
	while (pos < data.size()) {
		size_t left = data.size() - pos;
		int chunk = left > 65536 ? 65536 : (int)left;
		int n = send(s, data.data() + pos, chunk, 0);
		if (n <= 0)
			return false;
		pos += (size_t)n;
	}
	return true;
}

void RestServer::Impl::removeConn(RestConn *c)
{
	rest::CsGuard lk1(&connLock);
	for (size_t i = 0; i < conns.size(); i++) {
		if (conns[i] == c) {
			conns.erase(conns.begin() + i);
			break;
		}
	}
	if (conns.empty())
		SetEvent(allClosed);
	lk1.release();
}

// Calls the service under the lock; exceptions become 500 (V-LUO-1).
static ServiceResult callService(RestServer::Impl *srv, const HttpRequest *req, int parseStatus,
	const char *parseCode, const std::string &peer)
{
	ServiceResult res;
	bool failed = false;
	std::string what;
	rest::CsGuard lk2(&srv->serviceLock);
	try {
		if (req)
			res = srv->service->handle(*req, peer, nowMs(), utcOffsetMinutes());
		else
			res = srv->service->parseError(parseStatus, parseCode, peer, nowMs());
	}
	catch (std::exception &e) {
		failed = true;
		what = e.what();
	}
	catch (...) {
		failed = true;
		what = "unknown exception";
	}
	lk2.release();
	if (failed) {
		res = ServiceResult();
		res.response.status = 500;
		res.response.setHeader("Content-Type", "application/json; charset=utf-8");
		res.response.setHeader("X-Api-Version", REST_API_VERSION);
		res.response.body = RestService::errorBody("internal_error", "Internal server error.");
		res.closeConnection = true;
		res.log.push_back("error exception " + peer + " " + what);
	}
	return res;
}

// A result document that is still being built (phase 4, V-TLS-4): polls
// the document store without the service lock until the worker is done,
// the store's timeout has passed or the server stops, then completes the
// answer. Other connections are served meanwhile.
static void waitDocument(RestServer::Impl *srv, const HttpRequest &req, ServiceResult &res)
{
	DocOutcome o;
	for (;;) {
		o = res.docStore->poll(res.docKey, res.docTicket, res.docSinceMs, nowMs());
		if (o.state != DOC_PENDING)
			break;
		if (srv->isStopping()) {
			o.state = DOC_TIMEOUT;
			break;
		}
		Sleep(5);
	}
	RestService::finishDocument(res, req, o);
}

// Sends a result; returns false if the connection must be closed.
static bool sendResult(RestServer::Impl *srv, RestConn *c, ServiceResult &res)
{
	bool close = res.closeConnection || srv->isStopping();
	if (close)
		res.response.setHeader("Connection", "close");
	srv->logAll(res.log);
	if (!sendAll(c->sock, res.response.serialize(res.headOnly)))
		return false;
	return !close;
}

// ------------------------------------------------------------ WebSocket
//
// After an accepted upgrade the connection thread stays in wsLoop (V-WS-1):
// it reads frames in 100 ms slices, answers client messages, pings and
// closes through the service under serviceLock (short calls only), and
// between the slices asks the service for new events. The event log has
// its own lock, so the save path never waits for a WebSocket client; a
// slow client blocks only its own thread and is closed when it falls
// websocket.max_queue events behind (V-WS-7). Proposal 1 of
// doc/rest-api-toteutus.md 10.4: events are polled every 100 ms (V-WS-5).

enum WsCall { WS_CALL_OPEN, WS_CALL_TEXT, WS_CALL_POLL };

static bool wsService(RestServer::Impl *srv, WsSession &s, WsCall call, const std::string &text,
	std::vector<std::string> &out)
{
	bool ok = true;
	std::string what;
	out.clear();
	rest::CsGuard lk3(&srv->serviceLock);
	try {
		if (call == WS_CALL_OPEN)
			out = srv->service->wsOpen(s, nowMs(), utcOffsetMinutes());
		else if (call == WS_CALL_TEXT)
			out = srv->service->wsText(s, text, nowMs(), utcOffsetMinutes());
		else
			out = srv->service->wsPoll(s, nowMs(), utcOffsetMinutes());
	}
	catch (std::exception &e) {
		ok = false;
		what = e.what();
	}
	catch (...) {
		ok = false;
		what = "unknown exception";
	}
	lk3.release();
	if (!ok) {
		srv->log("error ws_exception " + s.client + " " + what);
		s.closeCode = WS_CLOSE_INTERNAL;
		s.closeReason = "internal error";
	}
	return ok;
}

static bool wsSendTexts(SOCKET sock, const std::vector<std::string> &msgs)
{
	for (size_t i = 0; i < msgs.size(); i++)
		if (!sendAll(sock, wsFrame(WS_OP_TEXT, msgs[i])))
			return false;
	return true;
}

// Returns the log word of the reason the connection ended.
static std::string wsLoop(RestServer::Impl *srv, RestConn *c, WsSession &s, const std::string &early)
{
	int pingMs, maxMessage;
	rest::CsGuard lk4(&srv->serviceLock);
	pingMs = srv->service->config().websocket.pingIntervalS * 1000;
	maxMessage = srv->service->config().server.maxRequestBytes;
	lk4.release();
	if (pingMs <= 0)
		pingMs = 30000;
	WsFrameParser frames(maxMessage > 0 ? (size_t)maxMessage : 16384);

	std::vector<std::string> out;
	wsService(srv, s, WS_CALL_OPEN, std::string(), out);
	if (!wsSendTexts(c->sock, out))
		return "send_failed";
	if (!early.empty())
		frames.feed(early.data(), early.size());

	DWORD lastPing = GetTickCount();
	bool pongPending = false;
	char buf[4096];
	for (;;) {
		WsMessage m;
		WsParseStatus st;
		while ((st = frames.next(m)) == WS_MESSAGE) {
			if (m.opcode == WS_OP_TEXT) {
				wsService(srv, s, WS_CALL_TEXT, m.payload, out);
				if (!wsSendTexts(c->sock, out))
					return "send_failed";
			}
			else if (m.opcode == WS_OP_PING) {
				if (!sendAll(c->sock, wsFrame(WS_OP_PONG, m.payload)))
					return "send_failed";
			}
			else if (m.opcode == WS_OP_PONG) {
				pongPending = false;
			}
			else if (m.opcode == WS_OP_CLOSE) {
				int code = m.closeCode == WS_CLOSE_NO_STATUS ? WS_CLOSE_NORMAL : m.closeCode;
				sendAll(c->sock, wsCloseFrame(code, std::string()));
				return "client_close";
			}
			if (s.closeCode)
				break;
		}
		if (st == WS_ERROR) {
			sendAll(c->sock, wsCloseFrame(frames.errorCode(), frames.errorReason()));
			return "protocol_error " + frames.errorReason();
		}
		if (srv->isStopping()) {
			sendAll(c->sock, wsCloseFrame(WS_CLOSE_GOING_AWAY, "server stopping"));
			return "server_stop";
		}

		if (!s.closeCode) {
			wsService(srv, s, WS_CALL_POLL, std::string(), out);
			if (!wsSendTexts(c->sock, out))
				return "send_failed";
		}
		if (s.closeCode) {
			sendAll(c->sock, wsCloseFrame(s.closeCode, s.closeReason));
			return "closed " + s.closeReason;
		}

		if ((int)(GetTickCount() - lastPing) >= pingMs) {
			if (pongPending) {
				sendAll(c->sock, wsCloseFrame(WS_CLOSE_GOING_AWAY, "no pong"));
				return "no_pong";
			}
			if (!sendAll(c->sock, wsFrame(WS_OP_PING, std::string())))
				return "send_failed";
			pongPending = true;
			lastPing = GetTickCount();
		}

		int w = waitReadable(srv, c->sock, 100);
		if (w < 0 && !srv->isStopping())
			return "socket_error";
		if (w <= 0)
			continue;   // stopping is answered at the top of the loop
		int n = recv(c->sock, buf, sizeof(buf), 0);
		if (n <= 0)
			return "peer_closed";
		frames.feed(buf, (size_t)n);
	}
}

static void wsRun(RestServer::Impl *srv, RestConn *c, ServiceResult &res, HttpRequestParser &parser)
{
	srv->logAll(res.log);
	parser.consume();
	std::string early = parser.remaining();
	std::string reason;
	if (!sendAll(c->sock, res.wsHead))
		reason = "send_failed";
	else {
		srv->log("ws_open " + res.ws.client +
			(res.ws.clientId.empty() ? std::string() : " client=" + res.ws.clientId));
		reason = wsLoop(srv, c, res.ws, early);
	}
	rest::CsGuard lk5(&srv->serviceLock);
	srv->service->wsClosed(res.ws, reason);
	lk5.release();
	char n[24];
	sprintf(n, "%ld", (long)res.ws.messages);
	srv->log("ws_close " + res.ws.client + " " + reason + " messages=" + n);
}

// Logs an exception that escaped a server thread (review of #116, R6): the
// first one and then every 100th, so that a repeating fault cannot fill the
// log. Logging must not throw here.
static void logThreadError(RestServer::Impl *srv, const char *where, const char *peer,
	const char *what)
{
	LONG n = InterlockedIncrement(&srv->threadErrors);
	if (n != 1 && n % 100 != 0)
		return;
	try {
		srv->log(std::string("error thread ") + where + " " + peer + " " + what +
			" (" + intText((long)n) + " in total)");
	}
	catch (...) {
	}
}

// Serves one connection until it is to be closed. May throw: connThread
// catches what escapes and closes the connection.
static void connServe(RestConn *c)
{
	RestServer::Impl *srv = c->srv;

	HttpLimits limits;
	rest::CsGuard lk6(&srv->serviceLock);
	if (srv->service->config().server.maxRequestBytes > 0)
		limits.maxBodyBytes = (size_t)srv->service->config().server.maxRequestBytes;
	lk6.release();

	HttpRequestParser parser(limits);
	setTimeout(c->sock, SO_SNDTIMEO, srv->timeouts.sendMs);

	DWORD requestStart = 0;
	bool started = false;
	char buf[4096];
	HttpParseStatus st = HTTP_NEED_MORE;

	for (;;) {
		while (st == HTTP_COMPLETE) {
			ServiceResult res = callService(srv, &parser.request(), 0, 0, c->peer);
			if (res.docWait)
				waitDocument(srv, parser.request(), res);
			if (res.webSocket) {
				// The connection is a WebSocket from here on (V-WS-1).
				wsRun(srv, c, res, parser);
				return;
			}
			if (!sendResult(srv, c, res))
				return;
			started = false;
			st = parser.parse();
		}
		if (st == HTTP_ERROR) {
			ServiceResult res = callService(srv, 0, parser.errorStatus(), parser.errorCode(), c->peer);
			sendResult(srv, c, res);
			return;
		}
		if (srv->isStopping())
			return;

		// HTTP_NEED_MORE
		if (parser.buffered() > 0) {
			if (!started) {
				started = true;
				requestStart = GetTickCount();
			}
		}
		else
			started = false;

		int timeout = srv->timeouts.idleMs;
		if (started) {
			DWORD used = GetTickCount() - requestStart;
			timeout = srv->timeouts.requestMs - (int)used;
		}
		if (timeout <= 0) {
			ServiceResult res = callService(srv, 0, 408, "request_timeout", c->peer);
			sendResult(srv, c, res);
			return;
		}
		int w = waitReadable(srv, c->sock, timeout);
		if (w == 0 && started) {
			ServiceResult res = callService(srv, 0, 408, "request_timeout", c->peer);
			sendResult(srv, c, res);
		}
		if (w <= 0)
			return;   // idle timeout, stopped or socket error

		int n = recv(c->sock, buf, sizeof(buf), 0);
		if (n > 0) {
			st = parser.feed(buf, (size_t)n);
			continue;
		}
		return;   // closed by the peer or error
	}
}

static unsigned __stdcall connThread(void *arg)
{
	RestConn *c = (RestConn *)arg;
	RestServer::Impl *srv = c->srv;
	try {
		connServe(c);
	}
	catch (std::exception &e) {
		logThreadError(srv, "connection", c->peer.c_str(), e.what());
	}
	catch (...) {
		logThreadError(srv, "connection", c->peer.c_str(), "unknown exception");
	}
	srv->removeConn(c);
	shutdown(c->sock, SD_SEND);
	closesocket(c->sock);
	delete c;
	return 0;
}

// Hands an accepted socket to a connection thread, or answers 503 when the
// server is full. Closes the socket and frees the connection itself if it
// throws before the thread owns them.
static void acceptOne(RestServer::Impl *srv, SOCKET s, const sockaddr_in &addr)
{
	RestConn *c = 0;
	bool listed = false;
	try {
		c = new RestConn;
		c->srv = srv;
		c->sock = s;
		c->peer = inet_ntoa(addr.sin_addr);

		int maxConn;
		rest::CsGuard lk7(&srv->serviceLock);
		maxConn = srv->service->config().server.maxConnections;
		lk7.release();

		bool accepted = false;
		rest::CsGuard lk8(&srv->connLock);
		if (maxConn <= 0 || (int)srv->conns.size() < maxConn) {
			srv->conns.push_back(c);
			ResetEvent(srv->allClosed);
			accepted = listed = true;
		}
		lk8.release();

		if (accepted) {
			HANDLE h = (HANDLE)_beginthreadex(0, 256 * 1024, connThread, c,
				STACK_SIZE_PARAM_IS_A_RESERVATION, 0);
			if (h) {
				CloseHandle(h);
				return;
			}
			srv->removeConn(c);
			listed = false;
			srv->log("error thread_start " + c->peer);
		}
		else {
			// Over server.max_connections: answer 503 without a thread.
			ServiceResult res = callService(srv, 0, 503, "too_many_connections", c->peer);
			res.response.setHeader("Retry-After", "5");
			res.response.setHeader("Connection", "close");
			srv->logAll(res.log);
			setTimeout(s, SO_SNDTIMEO, 1000);
			sendAll(s, res.response.serialize(false));
			shutdown(s, SD_SEND);
		}
	}
	catch (...) {
		if (listed)
			srv->removeConn(c);
		closesocket(s);
		delete c;
		throw;
	}
	closesocket(s);
	delete c;
}

static unsigned __stdcall acceptThread(void *arg)
{
	RestServer::Impl *srv = (RestServer::Impl *)arg;
	for (;;) {
		sockaddr_in addr;
		int len = sizeof(addr);
		SOCKET s = accept(srv->listenSock, (sockaddr *)&addr, &len);
		if (srv->isStopping()) {
			if (s != INVALID_SOCKET)
				closesocket(s);
			break;
		}
		if (s == INVALID_SOCKET) {
			int err = WSAGetLastError();
			if (err == WSAENOTSOCK || err == WSAEINVAL || err == WSANOTINITIALISED)
				break;
			Sleep(50);   // e.g. WSAECONNRESET or out of buffers; do not spin
			continue;
		}
		// The thread keeps listening after a failure with one connection.
		try {
			acceptOne(srv, s, addr);
		}
		catch (std::exception &e) {
			logThreadError(srv, "accept", inet_ntoa(addr.sin_addr), e.what());
		}
		catch (...) {
			logThreadError(srv, "accept", inet_ntoa(addr.sin_addr), "unknown exception");
		}
	}
	return 0;
}

RestServer::RestServer(RestService *service, RestLogFn log, void *logCtx,
	const RestServerTimeouts &timeouts)
	: impl_(new Impl)
{
	impl_->service = service;
	impl_->logFn = log;
	impl_->logCtx = logCtx;
	impl_->timeouts = timeouts;
	InitializeCriticalSection(&impl_->serviceLock);
	InitializeCriticalSection(&impl_->connLock);
	impl_->allClosed = CreateEvent(0, TRUE, TRUE, 0);
	impl_->listenSock = INVALID_SOCKET;
	impl_->acceptThread = 0;
	impl_->stopping = 0;
	impl_->threadErrors = 0;
	impl_->running = false;
	impl_->wsaStarted = false;
	impl_->abandoned = false;
	impl_->boundPort = 0;
}

RestServer::~RestServer()
{
	stop();
	if (impl_->abandoned)
		return;   // a thread may still use impl_: leaked on purpose, the process is closing
	CloseHandle(impl_->allClosed);
	DeleteCriticalSection(&impl_->connLock);
	DeleteCriticalSection(&impl_->serviceLock);
	delete impl_;
}

bool RestServer::start(std::string &error)
{
	Impl *p = impl_;
	error.clear();
	if (p->running)
		return true;

	rest::CsGuard lk9(&p->serviceLock);
	ServerConfig sc = p->service->config().server;
	lk9.release();

	std::string where = sc.bindAddress + ":" + intText(sc.port);

	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
		error = "WSAStartup failed";
		return false;
	}
	p->wsaStarted = true;

	sockaddr_in addr;
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_port = htons((u_short)sc.port);
	if (sc.bindAddress.empty() || sc.bindAddress == "0.0.0.0")
		addr.sin_addr.s_addr = htonl(INADDR_ANY);
	else {
		addr.sin_addr.s_addr = inet_addr(sc.bindAddress.c_str());
		if (addr.sin_addr.s_addr == INADDR_NONE) {
			error = "invalid server.bind_address " + sc.bindAddress + " (IPv4 address expected)";
			goto fail;
		}
	}
	if (sc.port < 0 || sc.port > 65535) {
		error = "invalid server.port " + intText(sc.port);
		goto fail;
	}

	p->listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (p->listenSock == INVALID_SOCKET) {
		error = "socket() failed, error " + intText(WSAGetLastError());
		goto fail;
	}
	{
		// Another program on the same port must make start() fail
		// instead of sharing the port.
		BOOL on = TRUE;
		setsockopt(p->listenSock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&on, sizeof(on));
	}
	if (bind(p->listenSock, (sockaddr *)&addr, sizeof(addr)) != 0) {
		int err = WSAGetLastError();
		if (err == WSAEADDRINUSE || err == WSAEACCES)
			error = "port in use: " + where;
		else
			error = "bind " + where + " failed, error " + intText(err);
		goto fail;
	}
	if (listen(p->listenSock, SOMAXCONN) != 0) {
		error = "listen " + where + " failed, error " + intText(WSAGetLastError());
		goto fail;
	}
	{
		sockaddr_in bound;
		int len = sizeof(bound);
		getsockname(p->listenSock, (sockaddr *)&bound, &len);
		p->boundPort = ntohs(bound.sin_port);
	}

	p->stopping = 0;
	p->acceptThread = (HANDLE)_beginthreadex(0, 64 * 1024, acceptThread, p,
		STACK_SIZE_PARAM_IS_A_RESERVATION, 0);
	if (!p->acceptThread) {
		error = "accept thread could not be started";
		goto fail;
	}
	p->running = true;
	p->log("listening " + sc.bindAddress + ":" + intText(p->boundPort));
	return true;

fail:
	if (p->listenSock != INVALID_SOCKET) {
		closesocket(p->listenSock);
		p->listenSock = INVALID_SOCKET;
	}
	if (p->wsaStarted) {
		WSACleanup();
		p->wsaStarted = false;
	}
	p->boundPort = 0;
	p->log("start_failed " + error);
	return false;
}

bool RestServer::abandoned() const
{
	return impl_->abandoned;
}

bool RestServer::stop()
{
	Impl *p = impl_;
	if (!p->running)
		return !p->abandoned;
	InterlockedExchange(&p->stopping, 1);
	bool clean = true;

	// Unblocks accept().
	closesocket(p->listenSock);
	p->listenSock = INVALID_SOCKET;
	if (WaitForSingleObject(p->acceptThread, (DWORD)p->timeouts.stopWaitMs) != WAIT_OBJECT_0) {
		p->log("error stop the accept thread did not end");
		clean = false;
	}
	CloseHandle(p->acceptThread);
	p->acceptThread = 0;

	// The connection threads see the stop flag within one 100 ms slice; a
	// WebSocket thread then sends its close frame (1001). Whatever is still
	// open after that is unblocked here; each thread closes its own socket
	// after removing itself from the list.
	if (WaitForSingleObject(p->allClosed, 500) != WAIT_OBJECT_0) {
		rest::CsGuard lk10(&p->connLock);
		for (size_t i = 0; i < p->conns.size(); i++)
			shutdown(p->conns[i]->sock, SD_BOTH);
		lk10.release();
	}

	if (WaitForSingleObject(p->allClosed, (DWORD)p->timeouts.stopWaitMs) != WAIT_OBJECT_0) {
		p->log("error stop the API did not stop: a connection thread is still running");
		clean = false;
	}

	if (clean) {
		WSACleanup();
		p->wsaStarted = false;
	}
	else {
		p->abandoned = true;   // keep Winsock and the memory for the running threads
	}
	p->running = false;
	p->boundPort = 0;
	p->log(clean ? "stopped" : "stopped_with_threads_running");
	return clean;
}

bool RestServer::running() const
{
	return impl_->running;
}

int RestServer::port() const
{
	return impl_->running ? impl_->boundPort : 0;
}

int RestServer::connections() const
{
	rest::CsGuard lk11(&impl_->connLock);
	int n = (int)impl_->conns.size();
	lk11.release();
	return n;
}

ReloadOutcome RestServer::reloadConfig(const std::string &who, std::vector<std::string> &log)
{
	rest::CsGuard lk13(&impl_->serviceLock);
	ReloadOutcome o = impl_->service->reload(who, log);
	lk13.release();
	return o;
}

void RestServer::setConfig(const RestConfig &cfg)
{
	rest::CsGuard lk12(&impl_->serviceLock);
	impl_->service->setConfig(cfg);
	lk12.release();
}

} // namespace rest
