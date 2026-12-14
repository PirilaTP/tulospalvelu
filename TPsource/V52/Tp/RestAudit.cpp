// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

#include "RestAudit.h"
#include "RestJson.h"
#include "RestService.h"   // RestService::isoTime

namespace rest {

AuditLog::AuditLog(size_t keep) : keep_(keep ? keep : 1), seq_(0)
{
}

bool AuditLog::open(const std::string &path, long maxBytes)
{
	file_.close();
	if (path.empty())
		return true;
	return file_.open(path, maxBytes);
}

void AuditLog::writeEntry(JsonWriter &w, const AuditEntry &e, int utcOffsetMin)
{
	w.beginObject()
		.field("seq", e.seq)
		.field("time", RestService::isoTime(e.timeMs, utcOffsetMin));
	if (e.clientId.empty())
		w.fieldNull("client_id");
	else
		w.field("client_id", e.clientId);
	w.field("client", e.client)
		.field("operation", e.operation)
		.field("method", e.method)
		.field("path", e.path);
	if (e.bib > 0)
		w.field("bib", e.bib);
	else
		w.fieldNull("bib");
	if (e.leg > 0)
		w.field("leg", e.leg);
	else
		w.fieldNull("leg");
	w.field("old", e.oldValue)
		.field("new", e.newValue)
		.field("reason", e.reason)
		.field("force", e.force)
		.field("changed", e.changed)
		.field("status", e.status)
		.field("result", e.result)
		.endObject();
}

long long AuditLog::add(const AuditEntry &e, int utcOffsetMin)
{
	AuditEntry a = e;
	a.seq = ++seq_;
	JsonWriter w;
	writeEntry(w, a, utcOffsetMin);
	if (w.ok())
		file_.writeLine(w.str());
	entries_.push_back(a);
	while (entries_.size() > keep_)
		entries_.pop_front();
	return a.seq;
}

std::vector<AuditEntry> AuditLog::query(long long since, size_t limit) const
{
	std::vector<AuditEntry> out;
	if (limit == 0)
		return out;
	size_t first;
	if (since > 0) {
		first = 0;
		while (first < entries_.size() && entries_[first].seq <= since)
			first++;
	}
	else
		first = entries_.size() > limit ? entries_.size() - limit : 0;
	for (size_t i = first; i < entries_.size() && out.size() < limit; i++)
		out.push_back(entries_[i]);
	return out;
}

} // namespace rest
