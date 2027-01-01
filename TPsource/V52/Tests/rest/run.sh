#!/bin/sh
# Builds and runs the REST API unit tests with g++ (32-bit wchar_t, see
# V-TST-5). Run from TPsource/V52:
#   ./Tests/rest/run.sh [doctest options]
#
# The units are first compiled alone as C++03 (V-YHT-3), so a C++11
# construct in the production code fails here and not only under bcc32.
# The tests themselves need C++11 (doctest).
set -e

CXX=${CXX:-g++}
OUT=${OUT:-./RestTest}
UNITS="Tp/RestHash.cpp Tp/RestJson.cpp Tp/RestHttp.cpp Tp/RestAuth.cpp Tp/RestRouter.cpp Tp/RestConfig.cpp Tp/RestService.cpp Tp/RestModel.cpp Tp/RestAtomic.cpp Tp/RestRank.cpp Tp/RestEvents.cpp Tp/RestCache.cpp Tp/RestSnapshot.cpp Tp/RestChanges.cpp Tp/RestReadModel.cpp Tp/RestStandings.cpp Tp/RestCis.cpp Tp/RestPassings.cpp Tp/RestCompetitors.cpp Tp/RestJsonReader.cpp Tp/RestWebSocket.cpp Tp/RestSubscribe.cpp Tp/RestRoster.cpp Tp/RestSafety.cpp Tp/RestDocs.cpp Tp/RestResultDocs.cpp Tp/RestDocJson.cpp Tp/RestLinks.cpp Tp/RestEntry.cpp Tp/RestAudit.cpp"

for u in $UNITS; do
	$CXX -std=c++03 -pedantic -Wall -Wextra -Wno-long-long -Werror -fsyntax-only -I Tp "$u"
done
# Header-only units used by the shared print code (C++03 as well).
$CXX -std=c++03 -pedantic -Wall -Wextra -Wno-long-long -Werror -fsyntax-only -x c++ Tp/PrintReadOnly.h
$CXX -std=c++03 -pedantic -Wall -Wextra -Wno-long-long -Werror -fsyntax-only -x c++ Tp/DocSink.h

# -pthread: RestSnapshotTest runs threads against the spin lock and the
# reference counts.
$CXX -std=c++11 -Wall -Wextra -pthread -o "$OUT" -I Tp -I Tests \
	Tests/DoctestMain.cpp \
	Tests/rest/RestHashTest.cpp \
	Tests/rest/RestJsonTest.cpp \
	Tests/rest/RestHttpTest.cpp \
	Tests/rest/RestAuthTest.cpp \
	Tests/rest/RestRouterTest.cpp \
	Tests/rest/RestConfigTest.cpp \
	Tests/rest/RestServiceTest.cpp \
	Tests/rest/RestSpecTest.cpp \
	Tests/rest/RestModelTest.cpp \
	Tests/rest/RestRankTest.cpp \
	Tests/rest/RestEventsTest.cpp \
	Tests/rest/RestCacheTest.cpp \
	Tests/rest/RestSnapshotTest.cpp \
	Tests/rest/RestChangesTest.cpp \
	Tests/rest/RestReadModelTest.cpp \
	Tests/rest/RestStandingsTest.cpp \
	Tests/rest/RestPassingsTest.cpp \
	Tests/rest/RestJsonReaderTest.cpp \
	Tests/rest/RestWebSocketTest.cpp \
	Tests/rest/RestSubscribeTest.cpp \
	Tests/rest/RestWsServiceTest.cpp \
	Tests/rest/RestRosterTest.cpp \
	Tests/rest/RestSafetyTest.cpp \
	Tests/rest/RestLayoutTest.cpp \
	Tests/rest/RestLayoutPack1.cpp \
	Tests/rest/RestRobustTest.cpp \
	Tests/rest/PrintReadOnlyTest.cpp \
	Tests/rest/RestDocsTest.cpp \
	Tests/rest/RestResultDocsTest.cpp \
	Tests/rest/RestDocJsonTest.cpp \
	Tests/rest/RestLinksTest.cpp \
	Tests/rest/RestEntryTest.cpp \
	Tests/rest/RestDnsTest.cpp \
	Tests/rest/RestStartTest.cpp \
	Tests/rest/RestBadgeTest.cpp \
	Tests/rest/RestPenaltyTest.cpp \
	Tests/rest/RestRunnerTest.cpp \
	Tests/rest/RestReloadTest.cpp \
	Tests/rest/RestCisTest.cpp \
	$UNITS

exec "$OUT" "$@"
