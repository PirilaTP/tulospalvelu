// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// Layout check of the REST structures (V-ARK-9). bcc32 compiles the
// adapters (Hk/HkRest.cpp, Juk/VRest.cpp) after tputil.h has set 1-byte
// packing, while the REST units themselves see the default packing. Every
// structure shared between them must therefore carry its own
// #pragma pack(push, 8); a missing one changed PrepareResult and broke
// HkKisaWin in batch 4 while g++ and MSVC tests passed. RestLayoutPack1.cpp
// includes the headers under #pragma pack(1) and RestLayoutTest.cpp under
// the default, and the test compares the sizes. List every new structure
// here.

#ifndef RESTLAYOUT_DEFINED
#define RESTLAYOUT_DEFINED

#include <stddef.h>
#include <string>
#include <vector>

#define REST_LAYOUT_TYPES(X) \
	X(ApiDescriptions) X(ApiKey) X(AppInfo) X(ArrivalEstimate) X(ArrivalEstimator) X(AuthConfig) X(AuthResult) X(AuthSettings) \
	X(BackgroundLinks) X(BuildState) X(CacheConfig) X(CacheStats) X(CachedResponse) X(ChangeTracker) \
	X(ClassCombination) X(ClassInfo) X(ClassModel) X(ClassStatusInfo) X(CisContext) X(CompetitionInfo) X(CompetitorContext) X(CompetitorSearch) \
	X(ControlQuery) X(ControlUse) X(CourseDef) X(DocBuildResult) X(DocFieldName) X(DocJsonMeta) X(DocJsonSink) X(DocFormatStats) X(DocJob) X(DocLookup) X(DocOutcome) \
	X(DocSettings) X(DocStore) X(Document) X(DocsConfig) X(DocumentsConfig) X(EntryConfig) X(Estimate) \
	X(FormatVersion) X(HistoryPoint) \
	X(Event) X(EventBuffer) X(EventLog) X(EventQuery) X(EventQueryResult) X(HandlerResult) \
	X(HttpHeader) X(HttpLimits) X(HttpRequest) X(HttpRequestParser) X(HttpResponse) \
	X(JsonDocument) X(JsonReaderLimits) X(JsonRef) X(JsonWriter) X(LocalTime) X(ModelLoader) X(ModelPoint) X(ModelRow) X(ModelStore) \
	X(PaceSample) X(PassingsContext) X(PathParam) X(PointRef) X(PrepareResult) X(QueryParam) X(RateLimiter) X(ReloadOutcome) X(RowExtra) \
	X(ResponseCache) X(ResultDocQuery) X(ResultDocSpec) X(RosterClass) X(RosterModel) X(RosterRow) X(RosterStats) X(RowSafety) X(RestConfig) X(RestService) X(RouteDef) X(RouteMatch) X(SafetyClock) X(SafetyConfig) X(SafetyContext) X(SafetyParams) \
	X(ServerConfig) X(ServiceResult) X(Snapshot) X(SnapshotRef) X(SnapshotSlot) X(SourceInfo) \
	X(SpinGuard) X(SpinLock) X(SplitDef) X(SplitPoint) X(StandingsContext) X(StandingsQuery) \
	X(StatusCounts) X(StoreConfig) X(StoreStats) X(VisibilityConfig) X(VisiblePoints) X(WebSocketConfig) \
	X(WsClientMessage) X(WsFrameParser) X(WsHandshake) X(WsMessage) X(WsPoint) X(WsSession) X(WsSubscription)

struct RestLayoutEntry {
	const char *name;
	size_t size;
};

// Sizes as seen under #pragma pack(1) (RestLayoutPack1.cpp).
std::vector<RestLayoutEntry> restLayoutPack1();

#endif
