// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see RestApp.h.

// Passings of a control from the event log (phase 2, batch 4; V-PST-1..5,
// V-PST-9): the parameters and the JSON payload of
//   GET /api/v1/controls/{code}/passings?classes=&limit=50&since=&types=
// The events come from EventLog (RestChanges.h), not from a read model,
// so the answer is never cached (V-VM-12). Pure unit (V-TST-5), C++03.

#ifndef RESTPASSINGS_DEFINED
#define RESTPASSINGS_DEFINED

#include <string>
#include <vector>
#include "RestEvents.h"
#include "RestHttp.h"
#include "RestJson.h"

namespace rest {

#pragma pack(push, 8)

struct PassingsContext {
	std::vector<std::string> classNames;   // index = classId - 1
	int year, month, day;                  // stage date for clock times; 0 = unknown
	int utcOffsetMin;
	int timeDecimals;
	bool relay;
	bool showCard;                         // "card" field (safety role, V-WS-6)
	PassingsContext() : year(0), month(0), day(0), utcOffsetMin(0), timeDecimals(0), relay(false),
		showCard(false) {}
};

// Reads {code} ("all", "finish" or a control code) and the query
// parameters into q. classes are names or ids (V-API-8). Default types:
// passing and correction. False with status 400 (invalid_parameter) or
// 404 (class_not_found) and a message.
bool parsePassingsQuery(const std::string &code, const HttpRequest &req,
	const std::vector<std::string> &classNames, EventQuery &q, int &status, std::string &errCode,
	std::string &message);

// The fields of one event (V-PST-1) inside an object that the caller opens;
// shared by passings and the WebSocket (V-WS-4).
// typeName: "type" to write in place of the event type (derived CIS
// events, V-PST-6); 0 = the event type.
void writeEventFields(JsonWriter &w, const Event &e, const PassingsContext &c,
	const char *typeName = 0);

// Writes control, last_seq, gap, more and passings (newest first).
void writePassings(JsonWriter &w, const std::string &code, const EventQueryResult &r,
	const PassingsContext &c);

#pragma pack(pop)

} // namespace rest

#endif
