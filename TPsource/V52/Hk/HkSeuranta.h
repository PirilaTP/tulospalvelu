// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// Field extraction of the individual competition for the read models
// (V-ARK-1, V-VM-2): VCL independent, returns structured rows
// (rest::ModelRow, Tp/RestReadModel.h). Used by the REST API
// (Hk/HkRest.cpp); the Tilanne window (cbHk/TulosUnit.cpp) is meant to
// move to the same functions later (V-VM-11), so that the screen and the
// API do not drift apart.
//
// All functions read the globals of the active stage (k_pv, Sarjat,
// kilpparam). The caller holds tall_CriticalSection, and also
// kilpdat_CriticalSection when the record is read in place from kilparr.
// Only in the GUI project (V-ARK-7).

#ifndef HKSEURANTA_DEFINED
#define HKSEURANTA_DEFINED

#include "RestReadModel.h"
#include "RestRoster.h"

class kilptietue;

// Same rule as onMukana in Hk/HkIx.cpp: a competitor absent from the stage
// (P) is not counted in the result service mode, unless POISSAMUKAAN or
// the class's combined points include absent competitors.
bool hkSeurantaMukana(kilptietue &kilp, int i_pv);

// Class of the record in the active stage, -1 for a free (deleted) record
// or a record without a valid class.
int hkSeurantaSarja(kilptietue &kilp);

// Number of points of the class in the active stage: 1 (finish) + splits.
int hkSeurantaPisteet(int srj);

// The row of record d. Points: [0] finish, [1..n] splits. rankKey is
// tulos2 (the key of the program's own ordering, Hk/HkIx.cpp) for
// accepted and counted competitors with a result at the point, else -1.
void hkSeurantaRivi(kilptietue &kilp, int d, rest::ModelRow &row);

// Phase 6 row fields (V-SRJ-9..11, V-KLP-5, V-KLP-6) of the stage k_pv;
// called by hkSeurantaRivi. vip is set by the caller (vipLaji).
void hkSeurantaLisat(kilptietue &kilp, rest::ModelRow &row);

// Whole competition (V-VM-5, phase 3). The class entry of srj without the
// split points and courses (the adapter adds those).
void hkTilanneSarja(int srj, rest::RosterClass &c);

// The row of record d for the competition model, with the rules of the
// Maastossa form (cbHk/UnitMaastossa.cpp): start place = class start (lno)
// and the course's start, start time = own start or the class's first
// start, the last split with a time. cardRead comes from the emit index
// (read under the caller's lock).
void hkTilanneRivi(kilptietue &kilp, int d, bool cardRead, rest::RosterRow &row);

#endif
