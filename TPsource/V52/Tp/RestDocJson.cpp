// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// JSON result lists (phase 4 batch 3b); see RestDocJson.h.

#include <stdio.h>
#include <map>
#include "RestDocJson.h"
#include "RestJson.h"

namespace rest {

namespace {

std::string intStr(int v)
{
	char b[16];
	sprintf(b, "%d", v);
	return b;
}

bool space(char c)
{
	return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

} // namespace

std::string docPlainText(const std::string &s)
{
	std::string t;
	bool tag = false;
	for (size_t i = 0; i < s.size(); i++) {
		char c = s[i];
		if (tag) {
			if (c == '>')
				tag = false;
			continue;
		}
		if (c == '<') {
			tag = true;
			t += ' ';
			continue;
		}
		if (c == '&') {
			static const char *ent[][2] = { {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""},
				{"&nbsp;", " "}, {0, 0} };
			bool done = false;
			for (int k = 0; ent[k][0]; k++) {
				std::string e(ent[k][0]);
				if (s.compare(i, e.size(), e) == 0) {
					t += ent[k][1];
					i += e.size() - 1;
					done = true;
					break;
				}
			}
			if (done)
				continue;
		}
		t += c;
	}
	std::string out;
	bool sp = false;
	for (size_t i = 0; i < t.size(); i++) {
		if (space(t[i])) {
			sp = !out.empty();
			continue;
		}
		if (sp)
			out += ' ';
		sp = false;
		out += t[i];
	}
	return out;
}

DocJsonSink::DocJsonSink(const DocFieldName *fields) : fields_(fields), inRow_(false), maxPoint_(0x7fffffff)
{
}

DocJsonSink::Class &DocJsonSink::current()
{
	if (classes_.empty())
		classes_.push_back(Class());
	return classes_.back();
}

void DocJsonSink::classBegin(int srj, const wchar_t *name)
{
	classes_.push_back(Class());
	classes_.back().srj = srj;
	classes_.back().name = docPlainText(utf8FromWide(name ? name : L""));
}

void DocJsonSink::header(const char *key, const wchar_t *text)
{
	std::string v = docPlainText(utf8FromWide(text ? text : L""));
	if (v.empty() || !key)
		return;
	Class &c = current();
	for (size_t i = 0; i < c.header.size(); i++) {
		if (c.header[i].first == key) {
			c.header[i].second = v;
			return;
		}
	}
	c.header.push_back(std::make_pair(std::string(key), v));
}

void DocJsonSink::counts(int started, int dnf, int dq, int open)
{
	Class &c = current();
	c.haveCounts = true;
	c.started = started;
	c.dnf = dnf;
	c.dq = dq;
	c.open = open;
}

bool DocJsonSink::wantColumns() const
{
	return classes_.empty() || (!classes_.back().columnsDone && classes_.back().columns.empty());
}

void DocJsonSink::column(int field, const wchar_t *title, int race, int point)
{
	Class &c = current();
	if (c.columnsDone)
		return;
	Column k;
	k.field = field;
	k.title = docPlainText(utf8FromWide(title ? title : L""));
	k.race = race;
	k.point = point;
	k.label = point == 0 ? std::string("finish") : pointLabel(c.srj, point);
	c.columns.push_back(k);
}

std::string DocJsonSink::pointLabel(int, int point) const
{
	if (point > maxPoint_)
		return "total";
	return intStr(point);
}

void DocJsonSink::rowBegin()
{
	Class &c = current();
	c.columnsDone = true;
	row_.assign(c.columns.size(), std::string());
	inRow_ = true;
}

void DocJsonSink::cell(int col, const wchar_t *value)
{
	if (!inRow_ || col < 0 || col >= (int)row_.size())
		return;
	row_[col] = utf8FromWide(value ? value : L"");
	// The pipeline pads some values for the fixed-width form; the JSON
	// value is the text of the HTML cell without the padding.
	std::string &v = row_[col];
	size_t a = 0, b = v.size();
	while (a < b && v[a] == ' ')
		a++;
	while (b > a && v[b - 1] == ' ')
		b--;
	v = v.substr(a, b - a);
}

void DocJsonSink::rowEnd()
{
	if (!inRow_)
		return;
	current().rows.push_back(row_);
	row_.clear();
	inRow_ = false;
}

size_t DocJsonSink::rowCount() const
{
	size_t n = 0;
	for (size_t i = 0; i < classes_.size(); i++)
		n += classes_[i].rows.size();
	return n;
}

const DocFieldName *DocJsonSink::find(int field) const
{
	for (const DocFieldName *f = fields_; f && f->key; f++)
		if (f->field == field)
			return f;
	return 0;
}

// Keys of the columns of c; "" for columns that are left out (field < 0).
std::vector<std::string> DocJsonSink::keys(const Class &c) const
{
	std::vector<std::string> base(c.columns.size()), out(c.columns.size());
	std::map<std::string, int> uses;
	int maxRace = 0;
	for (size_t i = 0; i < c.columns.size(); i++) {
		const Column &k = c.columns[i];
		if (k.field < 0)
			continue;
		const DocFieldName *f = find(k.field);
		base[i] = f ? std::string(f->key) : "field_" + intStr(k.field);
		uses[base[i]]++;
		if (k.race > maxRace)
			maxRace = k.race;
	}
	std::map<std::string, int> seen;
	for (size_t i = 0; i < c.columns.size(); i++) {
		if (base[i].empty())
			continue;
		const Column &k = c.columns[i];
		std::string key = base[i];
		if (uses[base[i]] > 1) {
			if (k.race != maxRace)
				key += "@stage" + intStr(k.race + 1);
			if (k.point != 0)
				key += "@" + k.label;
		}
		int n = ++seen[key];
		if (n > 1)
			key += "@" + intStr(n);
		out[i] = key;
	}
	return out;
}

std::string DocJsonSink::json(const DocJsonMeta &m) const
{
	JsonWriter w;
	w.beginObject();
	w.key("document").beginObject();
	w.field("title", m.title);
	w.key("texts").beginArray();
	for (size_t i = 0; i < m.texts.size(); i++)
		w.value(m.texts[i]);
	w.endArray();
	w.field("generated", m.generated);
	w.field("status", m.status);
	w.field("version", m.version);
	w.endObject();
	w.key("classes").beginArray();
	for (size_t ci = 0; ci < classes_.size(); ci++) {
		const Class &c = classes_[ci];
		std::vector<std::string> ks = keys(c);
		w.beginObject();
		w.field("name", c.name);
		if (m.leg > 0)
			w.field("leg", m.leg);
		w.key("header").beginObject();
		for (size_t i = 0; i < c.header.size(); i++)
			w.field(c.header[i].first.c_str(), c.header[i].second);
		if (c.haveCounts) {
			w.field("started", c.started);
			w.field("dnf", c.dnf);
			w.field("dq", c.dq);
			if (c.open >= 0)
				w.field("open", c.open);
		}
		w.endObject();
		w.key("columns").beginArray();
		for (size_t i = 0; i < c.columns.size(); i++) {
			if (ks[i].empty())
				continue;
			const Column &k = c.columns[i];
			const DocFieldName *f = find(k.field);
			w.beginObject();
			w.field("key", ks[i]);
			w.field("title", k.title);
			w.field("field", f ? std::string(f->name) : intStr(k.field));
			w.field("stage", k.race + 1);
			w.field("point", k.label);
			w.endObject();
		}
		w.endArray();
		w.key("sections").beginArray();
		w.beginObject();
		w.field("title", "");
		w.key("rows").beginArray();
		for (size_t r = 0; r < c.rows.size(); r++) {
			w.beginObject();
			for (size_t i = 0; i < ks.size(); i++)
				if (!ks[i].empty())
					w.field(ks[i].c_str(), c.rows[r][i]);
			w.endObject();
		}
		w.endArray();
		w.endObject();
		w.endArray();
		w.endObject();
	}
	w.endArray();
	w.endObject();
	return w.str();
}

} // namespace rest
