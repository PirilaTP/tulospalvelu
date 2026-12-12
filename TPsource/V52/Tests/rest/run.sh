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
UNITS="Tp/RestHash.cpp Tp/RestJson.cpp Tp/RestHttp.cpp Tp/RestAuth.cpp Tp/RestRouter.cpp Tp/RestConfig.cpp Tp/RestService.cpp Tp/RestModel.cpp"

for u in $UNITS; do
	$CXX -std=c++03 -pedantic -Wall -Wextra -Wno-long-long -Werror -fsyntax-only -I Tp "$u"
done

$CXX -std=c++11 -Wall -Wextra -o "$OUT" -I Tp -I Tests \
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
	Tests/rest/RestRobustTest.cpp \
	$UNITS

exec "$OUT" "$@"
