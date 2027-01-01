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

// REST API start-up in HkKisaWin and ViestiWin (V-KONF-1, V-SEC-1,
// V-LUO-2). The parameter parser (Hk/HkInit.cpp, Juk/VInit.cpp) records
// RESTAPI=<file> or RESTAPI=1 with restApiSetParam(). After the
// competition data are loaded the GUI calls the domain's start function
// (Hk/HkRest.cpp, Juk/VRest.cpp), which builds the DataProvider and calls
// restApiStart() here. Without the parameter nothing is started.
//
// The API writes its own log restapi.log in the working folder: start-up,
// the effective settings (RestConfig::describe, no key hashes), access
// and security lines. Implemented in com/RestApp.cpp; only in the GUI
// projects (V-ARK-7).

#ifndef RESTAPP_DEFINED
#define RESTAPP_DEFINED

#include <string>
#include "RestService.h"

// RESTAPI parameter value: "" or "1" = restapi.xml in the working folder.
void restApiSetParam(const wchar_t *value);
bool restApiRequested(void);

namespace rest {

// Reads the configuration, creates the service and starts the server.
// data and app must stay valid until restApiStop(). Returns false with a
// message for the user if the API could not be started; the program goes
// on without it. With a document builder (phase 4) the result lists are
// served: a document store and its worker thread are created
// (com/RestDocWorker, V-TLS-4); the builder must stay valid as long as
// data.
bool restApiStart(DataProvider *data, const AppInfo &app, std::wstring &error,
	DocBuilder *builder = 0);
// Returns false if the server could not end all its threads in time
// (review of #113, finding 3): the service is then left in memory and the
// caller must not free the data provider.
bool restApiStop(void);
bool restApiRunning(void);
// visibility.commentator_min_level of the running configuration (1 if
// not running).
int restApiCommentatorMinLevel(void);
// estimate.min_samples of the running configuration (3 if not running;
// V-ARV-1).
int restApiEstimateMinSamples(void);
// events.buffer_size of the running configuration (5000 if not running,
// V-PST-4).
int restApiEventsBufferSize(void);
// cache.* of the running configuration (defaults if not running).
CacheConfig restApiCacheConfig(void);
// safety.* of the running configuration (defaults if not running).
SafetyConfig restApiSafetyConfig(void);
// documents.* of the running configuration (defaults if not running).
DocumentsConfig restApiDocumentsConfig(void);
// Drops the cached result documents (stage change, V-VM-16).
void restApiClearDocuments(void);
// Background link of a competitor (V-KLP-4) from Tietolista.txt of the
// competition directory, the list of the program's "Tietoa" button
// (RestLinks.h); read again when the file changes (checked at most every
// 10 s). "" when there is none.
std::string restApiBackgroundUrl(long long nationalId, long long iofId, const std::string &country);

// Rereads restapi.xml when its modification time has changed (V-KONF-3,
// V-AUT-4): keys added or removed apply to the next request without a
// restart. Checks at most every 2 s; an invalid file is logged and the
// running settings stay. Called by the adapters' loader thread, outside
// the program's locks.
void restApiCheckConfig(void);

// Appends a line to restapi.log (thread safe).
void restApiLog(const std::string &line);

// Local time zone offset now, in minutes east of UTC.
int restUtcOffsetMinutes(void);
// ms since 1970 UTC.
long long restNowMs(void);

} // namespace rest

#endif
