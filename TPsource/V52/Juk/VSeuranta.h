// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// Field extraction of the relay for the read models (V-ARK-1, V-VM-2);
// the relay counterpart of Hk/HkSeuranta.h. A read model is one class
// and one leg (yosuus, 0-based); a row is one team at that leg. For a
// parallel leg (nosuus > 1) the row shows the leg's first runner; the
// ranking key is the team's (jtulos), as in the program.
//
// The caller holds tall_CriticalSection (and kilpdat_CriticalSection
// while reading kilparr). Only in the GUI project (V-ARK-7).

#ifndef VSEURANTA_DEFINED
#define VSEURANTA_DEFINED

#include "RestReadModel.h"
#include "RestRoster.h"

class kilptietue;

// Class of the team record, -1 for a free (deleted) record or an invalid
// class.
int vSeurantaSarja(kilptietue &kilp);

// Number of points of the class at leg yos: 1 (finish) + splits; 0 if
// the class has no such leg.
int vSeurantaPisteet(int srj, int yos);

// The row of team record d at leg yos. False if the class has no such
// leg. Points: [0] leg finish, [1..n] splits. rankKey is jtulos (the key
// of the program's ordering, Juk/VIx.cpp addjarjarr) when the program
// ranks the team at the point, else -1.
bool vSeurantaRivi(kilptietue &kilp, int d, int yos, rest::ModelRow &row);

// Whole competition (V-VM-5, phase 3). The class entry of srj at leg yos
// without the split points and courses (the adapter adds those).
void vTilanneSarja(int srj, int yos, rest::RosterClass &c);

// The row of runner os (ostiet index) of team record d for the competition
// model, with the rules of the Maastossa form (ViestiWin/UnitMaastossa.cpp).
// False if the class has no such runner. cardRead comes from the emit
// index (read under the caller's lock).
bool vTilanneRivi(kilptietue &kilp, int d, int os, bool cardRead, rest::RosterRow &row);

#endif
