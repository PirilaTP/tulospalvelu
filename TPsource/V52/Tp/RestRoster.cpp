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

#include "RestRoster.h"

#include "RestChanges.h"

namespace rest {

int RosterModel::slotOf(int classIdx, int leg) const
{
	for (size_t i = 0; i < classes.size(); i++)
		if (classes[i].classIdx == classIdx && classes[i].leg == leg)
			return (int)i;
	return -1;
}

void finishRoster(RosterModel &m)
{
	// Slot look-up table by class and leg (classes are few, legs fewer).
	int maxClass = -1, maxLeg = 0;
	for (size_t i = 0; i < m.classes.size(); i++) {
		if (m.classes[i].classIdx > maxClass)
			maxClass = m.classes[i].classIdx;
		if (m.classes[i].leg > maxLeg)
			maxLeg = m.classes[i].leg;
		m.classes[i].leaderMs = -1;
		m.classes[i].rows = 0;
	}
	std::vector<int> table((size_t)(maxClass + 1) * (size_t)(maxLeg + 1), -1);
	for (size_t i = 0; i < m.classes.size(); i++)
		if (m.classes[i].classIdx >= 0)
			table[(size_t)m.classes[i].classIdx * (maxLeg + 1) + m.classes[i].leg] = (int)i;

	for (size_t r = 0; r < m.rows.size(); r++) {
		RosterRow &row = m.rows[r];
		row.slot = -1;
		if (row.classIdx < 0 || row.classIdx > maxClass || row.leg < 0 || row.leg > maxLeg)
			continue;
		row.slot = table[(size_t)row.classIdx * (maxLeg + 1) + row.leg];
		if (row.slot < 0)
			continue;
		RosterClass &c = m.classes[row.slot];
		c.rows++;
		if (row.counted && row.resultMs > 0 && isRunningStatus(row.status) &&
			(c.leaderMs < 0 || row.resultMs < c.leaderMs))
			c.leaderMs = row.resultMs;
	}
}

bool rosterDue(long long version, long long builtVersion, long long nowMs, long long lastStartMs,
	long long intervalMs)
{
	if (version == builtVersion)
		return false;
	return lastStartMs <= 0 || nowMs - lastStartMs >= intervalMs;
}

void writeRosterStats(JsonWriter &w, const RosterStats &s)
{
	w.key("competition_model").beginObject()
		.field("builds", s.builds)
		.field("failures", s.failures)
		.field("rows", s.rows)
		.field("version", s.version)
		.field("build_ms_last", s.lastBuildMs)
		.field("build_ms_max", s.maxBuildMs)
		.field("lock_ms_last", s.lastLockMs)
		.field("lock_ms_max", s.maxLockMs)
		.endObject();
}

} // namespace rest
