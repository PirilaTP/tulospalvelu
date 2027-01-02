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

// REST API: Winsock HTTP/1.1 server around rest::RestService (phase 1,
// batch 2). One accept thread and one thread per connection, at most
// server.max_connections at a time; a connection over the limit gets 503
// and is closed. Keep-alive and pipelining are supported. Idle
// connections are closed after an idle timeout, and a request that has
// started but is not complete within the request timeout gets 408.
//
// Threads: no VCL and no application globals are touched here (V-SUO-3).
// Calls into the RestService are serialised with the server's own lock,
// because the service and its rate limiter are not thread safe. The
// DataProvider is therefore called from one connection thread at a time.
// The log function is called from the server threads without the lock
// and must itself be thread safe.
//
// WebSocket (phase 3, V-WS-1..7): an accepted upgrade of GET /api/v1/ws
// keeps its connection thread; the thread reads frames in 100 ms slices
// and asks the service for new events between them (RestService::ws*,
// under the same lock, short calls only). WebSocket connections count
// towards server.max_connections and websocket.max_clients. stop() gives
// them half a second to send their close frame (1001).
//
// Failure to bind (port in use) is returned from start() and does not
// affect the rest of the program (V-LUO-2). Exceptions from the service
// are caught and answered with 500 (V-LUO-1).
//
// IPv4 only. Built only into HkKisaWin and ViestiWin (V-ARK-7) and into
// the Windows test program (Tests/rest/RestServerTest.cpp). Winsock is
// kept out of this header so that it can be included after <windows.h>
// (winsock.h) in VCL units. C++03.

#ifndef RESTSERVER_DEFINED
#define RESTSERVER_DEFINED

#include <string>
#include "RestService.h"

namespace rest {

// Called with one log line (ASCII, no line end). ctx is the value given
// to the server.
typedef void (*RestLogFn)(void *ctx, const char *line);

#pragma pack(push, 8)

struct RestServerTimeouts {
	int idleMs;      // keep-alive connection without a started request
	int requestMs;   // from the first byte of a request to its end
	int sendMs;      // one send() call
	int stopWaitMs;  // longest wait for each thread group in stop() (review of #113, finding 3)
	RestServerTimeouts() : idleMs(15000), requestMs(30000), sendMs(30000), stopWaitMs(5000) {}
};

#pragma pack(pop)

class RestServer {
public:
	// The service (and its DataProvider) must outlive the server.
	RestServer(RestService *service, RestLogFn log, void *logCtx,
		const RestServerTimeouts &timeouts = RestServerTimeouts());
	~RestServer();   // calls stop()

	// Binds server.bind_address:server.port of the service configuration
	// and starts the accept thread. Port 0 binds a free port (tests).
	// Returns false with a message if the server could not be started.
	bool start(std::string &error);

	// Stops accepting, closes the open connections and waits for the
	// connection threads to end, at most timeouts.stopWaitMs for the accept
	// thread and the same for the connection threads. Returns false if a
	// thread was still running at the end (for example waiting for a lock
	// of the program): the server then keeps its memory (abandoned()) and the
	// caller must not free the service or the data provider. Safe to call
	// more than once.
	bool stop();
	bool abandoned() const;

	bool running() const;
	// Bound port, 0 when not running.
	int port() const;
	// Open connections at the moment.
	int connections() const;

	// Replaces the service configuration under the server's lock
	// (V-KONF-3). Address and port take effect at the next start().
	void setConfig(const RestConfig &cfg);
	// RestService::reload under the server's lock (V-KONF-3, V-AUT-4): the
	// file watch of restApiCheckConfig. log receives the log lines.
	ReloadOutcome reloadConfig(const std::string &who, std::vector<std::string> &log);

	struct Impl;
private:
	RestServer(const RestServer &);
	RestServer &operator=(const RestServer &);
	Impl *impl_;
};

} // namespace rest

#endif
