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

// REST API: the messages of the WebSocket connection (V-WS-3, V-WS-4,
// V-VER-5), independent of sockets:
// - client messages {"op":"subscribe"|"unsubscribe", "controls":[...],
//   "classes":[...], "types":[...], "since":n} and {"op":"ping"};
// - the subscription state of one connection and the event filter;
// - the server messages hello, subscribed, event, gap, pong and error.
//
// Subscription model: nothing is sent before the first subscribe.
// subscribe adds the given controls, classes and types to the sets of the
// connection, unsubscribe removes them; unsubscribe without any list ends
// the subscription. An event is sent when it matches every non-empty set
// (an empty set means all, also after its last item was removed). Controls use the point ids
// of V-API-4: "start", "finish", "{code}" (first pass of the code) and
// "{code}.{n}" (n:th pass). An event whose pass is unknown (occurrence 0)
// matches every pass of its code.
//
// Pure unit, C++03. Tested in Tests/rest/RestSubscribeTest.cpp.

#ifndef RESTSUBSCRIBE_DEFINED
#define RESTSUBSCRIBE_DEFINED

#include <string>
#include <vector>
#include "RestEvents.h"
#include "RestPassings.h"

namespace rest {

struct AppInfo;   // RestService.h, which includes this header

// Fixed layout for all structures here: tputil.h sets 1-byte packing for
// bcc32 in the adapters that include this header (V-ARK-9).
#pragma pack(push, 8)

// One control of a subscription.
struct WsPoint {
	int point;        // EVENT_POINT_START, EVENT_POINT_FINISH or 1 (a split, see code)
	int code;         // control code of a split; 0 for start and finish
	int occurrence;   // pass of the code, 1..
	WsPoint() : point(EVENT_POINT_FINISH), code(0), occurrence(1) {}
	bool operator==(const WsPoint &o) const
	{
		return point == o.point && code == o.code && occurrence == o.occurrence;
	}
};

enum WsClientOp {
	WS_CLIENT_SUBSCRIBE = 0,
	WS_CLIENT_UNSUBSCRIBE,
	WS_CLIENT_PING
};

// A parsed client message.
struct WsClientMessage {
	int op;                       // WsClientOp
	std::vector<WsPoint> points;
	std::vector<std::string> pointIds;   // as given, for the acknowledgement
	std::vector<int> classIds;    // class index + 1
	unsigned int typeMask;        // bit (1 << EventType); 0 = none given
	unsigned int derivedMask;     // bit (1 << WsDerived); 0 = none given (V-PST-6)
	int topN;                     // top_n: N of the top_n events; 0 = not given
	bool hasSince;
	long long since;              // subscribe: send buffered events after this seq
	std::string id;               // optional client id, echoed back
	WsClientMessage() : op(WS_CLIENT_SUBSCRIBE), typeMask(0), derivedMask(0), topN(0), hasSince(false),
		since(0) {}
};

// Parses a text message. classNames: index = classId - 1 (names or ids are
// accepted, V-API-8). False with an error code (invalid_message,
// unknown_op, invalid_parameter, class_not_found, control_not_found) and a
// message for an error reply; the connection stays open.
bool parseWsClientMessage(const std::string &text, const std::vector<std::string> &classNames,
	WsClientMessage &out, std::string &errCode, std::string &message);

// Point id of V-API-4 to a WsPoint; false if not "start", "finish",
// "{code}" or "{code}.{n}".
bool parseWsPoint(const std::string &id, WsPoint &out);

// Derived CIS events (V-PST-6). They are not stored in the event buffer:
// each is a passing event (EVENT_PASSING) sent again under another type
// to the connections that asked for it, with the seq of the passing.
// new_leader: the passing has rank 1 at its point (a new leader or an
// equal time with the leader); top_n: rank 1..N, N from the subscription
// (top_n, 1..50, default 3); vip_passing: the competitor has a VIP
// highlight class (Event::vip 1..3).
enum WsDerived {
	WS_DERIVED_NEW_LEADER = 0,
	WS_DERIVED_TOP_N,
	WS_DERIVED_VIP_PASSING,
	WS_DERIVED_COUNT
};

const int WS_TOP_N_DEFAULT = 3;
const int WS_TOP_N_MAX = 50;

// "new_leader", "top_n", "vip_passing"; -1 / "" for others.
int wsDerivedFromName(const std::string &name);
const char *wsDerivedName(int d);

// Subscription state of one connection.
struct WsSubscription {
	bool active;                  // false until the first subscribe
	std::vector<WsPoint> points;  // empty = all
	std::vector<std::string> pointIds;
	std::vector<int> classIds;    // empty = all
	unsigned int typeMask;        // 0 = all (none when derivedMask is set)
	unsigned int derivedMask;     // derived CIS events wanted (V-PST-6)
	int topN;                     // N of top_n
	WsSubscription() : active(false), typeMask(0), derivedMask(0), topN(WS_TOP_N_DEFAULT) {}
};

// Applies subscribe or unsubscribe (ping changes nothing).
void applyWsMessage(WsSubscription &s, const WsClientMessage &m);

// True if the event is sent to a connection with this subscription.
bool wsMatches(const WsSubscription &s, const Event &e);

// Messages of one event for the subscription: the event itself if
// wsMatches, then the derived events it gives (V-PST-6). Appends to out.
void wsMessagesFor(const WsSubscription &s, const Event &e, const PassingsContext &c,
	std::vector<std::string> &out);

// Query for the events after since that the subscription may want, in
// seq order (the caller still filters with wsMatches): at most limit.
EventQuery wsResumeQuery(const WsSubscription &s, long long since, size_t limit);

// Server messages (one JSON object each).
// {"type":"hello", api_version, app_version, app_build, protocol, application,
//  domain, stage, last_seq, server_time}: first message after the upgrade (V-VER-5).
std::string wsHelloMessage(const AppInfo &app, int stage, long long lastSeq, long long nowMs,
	int utcOffsetMin);
// {"type":"subscribed", id, controls, classes, types, last_seq}
std::string wsSubscribedMessage(const WsSubscription &s, const WsClientMessage &m,
	const std::vector<std::string> &classNames, long long lastSeq);
// One event in the passings format (V-WS-4) with "type" set to its event type.
std::string wsEventMessage(const Event &e, const PassingsContext &c);
// {"type":"gap", since, oldest_seq, last_seq}: events after since were
// already dropped from the buffer; the client re-reads the state over REST.
std::string wsGapMessage(long long since, long long oldestSeq, long long lastSeq);
// {"type":"pong", id, server_time}
std::string wsPongMessage(const std::string &id, long long nowMs, int utcOffsetMin);
// {"type":"error", error, message, id}
std::string wsErrorMessage(const std::string &code, const std::string &message, const std::string &id);

#pragma pack(pop)

} // namespace rest

#endif
