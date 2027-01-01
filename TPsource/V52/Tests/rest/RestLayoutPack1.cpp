// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// The REST headers as the bcc32 adapters see them: after 1-byte packing
// (see RestLayout.h). The standard headers come first so that only the
// REST headers are under the pragma.

#include <list>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "RestLayout.h"

#pragma pack(push, 1)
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
#pragma pack(pop)

using namespace rest;

std::vector<RestLayoutEntry> restLayoutPack1()
{
	std::vector<RestLayoutEntry> v;
#define REST_LAYOUT_ENTRY(T) { RestLayoutEntry e; e.name = #T; e.size = sizeof(T); v.push_back(e); }
	REST_LAYOUT_TYPES(REST_LAYOUT_ENTRY)
#undef REST_LAYOUT_ENTRY
	return v;
}
