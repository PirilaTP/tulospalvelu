// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// Every REST structure has the same size whatever packing is in force
// where its header is included (V-ARK-9, RestLayout.h).

#include "doctest.h"
#include <list>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "RestLayout.h"
#include "RestAtomic.h"
#include "RestAuth.h"
#include "RestDocJson.h"
#include "RestCache.h"
#include "RestChanges.h"
#include "RestCis.h"
#include "RestCompetitors.h"
#include "RestConfig.h"
#include "RestEvents.h"
#include "RestHttp.h"
#include "RestJson.h"
#include "RestLinks.h"
#include "RestJsonReader.h"
#include "RestModel.h"
#include "RestPassings.h"
#include "RestRank.h"
#include "RestReadModel.h"
#include "RestRoster.h"
#include "RestRouter.h"
#include "RestSafety.h"
#include "RestService.h"
#include "RestSnapshot.h"
#include "RestStandings.h"
#include "RestSubscribe.h"
#include "RestWebSocket.h"

using namespace rest;

TEST_CASE("REST structures keep their layout under 1-byte packing (V-ARK-9)") {
	std::vector<RestLayoutEntry> packed = restLayoutPack1();
	std::vector<RestLayoutEntry> normal;
#define REST_LAYOUT_ENTRY(T) { RestLayoutEntry e; e.name = #T; e.size = sizeof(T); normal.push_back(e); }
	REST_LAYOUT_TYPES(REST_LAYOUT_ENTRY)
#undef REST_LAYOUT_ENTRY
	REQUIRE(packed.size() == normal.size());
	for (size_t i = 0; i < normal.size(); i++) {
		INFO(std::string(normal[i].name));
		CHECK(packed[i].size == normal[i].size);
	}
}
