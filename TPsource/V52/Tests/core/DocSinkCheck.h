// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// V-TLS-50 / V-TLS-51 checks for the core tests: a DocSink that records
// what the print pipeline passes to it, and the cells of the HTML result
// table of the same run, so a test can compare the two row by row.
// Include after doctest.h.

#ifndef DOCSINKCHECK_H
#define DOCSINKCHECK_H

#include <string>
#include <vector>
#include "DocSink.h"
#include "RestJson.h"

namespace docsinkcheck {

inline std::string trim(const std::string &s)
{
	size_t a = 0, b = s.size();
	while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n'))
		a++;
	while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n'))
		b--;
	return s.substr(a, b - a);
}

struct Recorder : tp::DocSink {
	std::vector<std::string> names;
	std::vector<std::string> titles;     // columns of the first class
	std::vector<int> fields;
	std::vector<std::vector<std::string> > rows;
	std::vector<std::string> row;
	bool columnsDone;
	int nCounts;
	Recorder() : columnsDone(false), nCounts(0) {}
	void classBegin(int, const wchar_t *name)
	{
		names.push_back(rest::utf8FromWide(name));
		columnsDone = !titles.empty();
	}
	void header(const char *, const wchar_t *) {}
	void counts(int, int, int, int) { nCounts++; }
	bool wantColumns() const { return !columnsDone; }
	void column(int field, const wchar_t *title, int, int)
	{
		if (columnsDone)
			return;
		titles.push_back(trim(rest::utf8FromWide(title)));
		fields.push_back(field);
	}
	void rowBegin()
	{
		columnsDone = true;
		row.assign(titles.size(), std::string());
	}
	void cell(int col, const wchar_t *value)
	{
		if (col >= 0 && col < (int)row.size())
			row[col] = trim(rest::utf8FromWide(value));
	}
	void rowEnd() { rows.push_back(row); }
};

inline std::string decode(const std::string &s)
{
	static const char *ent[][2] = { {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""},
		{"&#39;", "'"}, {"&nbsp;", " "}, {0, 0} };
	std::string out;
	for (size_t i = 0; i < s.size(); i++) {
		bool done = false;
		if (s[i] == '&') {
			for (int k = 0; ent[k][0]; k++) {
				std::string e(ent[k][0]);
				if (s.compare(i, e.size(), e) == 0) {
					out += ent[k][1];
					i += e.size() - 1;
					done = true;
					break;
				}
			}
		}
		if (!done)
			out += s[i];
	}
	return out;
}

// Text of a cell: the club line of the responsive name cell (span
// m-sra, a second view of the club column) and other markup removed.
inline std::string cellText(std::string s)
{
	size_t p;
	while ((p = s.find("<span class=m-sra>")) != std::string::npos) {
		size_t e = s.find("</span>", p);
		if (e == std::string::npos)
			break;
		s.erase(p, e + 7 - p);
	}
	std::string t;
	bool tag = false;
	for (size_t i = 0; i < s.size(); i++) {
		if (s[i] == '<')
			tag = true;
		else if (s[i] == '>')
			tag = false;
		else if (!tag)
			t += s[i];
	}
	return trim(decode(t));
}

// Cells of the HTML table rows that have <td> cells (tag case ignored).
inline std::vector<std::vector<std::string> > htmlRows(const std::string &html, const char *cellTag = "td")
{
	std::string low(html);
	for (size_t i = 0; i < low.size(); i++)
		if (low[i] >= 'A' && low[i] <= 'Z')
			low[i] = (char)(low[i] - 'A' + 'a');
	std::vector<std::vector<std::string> > rows;
	std::string open = std::string("<") + cellTag, close = std::string("</") + cellTag + ">";
	size_t pos = 0;
	while ((pos = low.find("<tr", pos)) != std::string::npos) {
		size_t end = low.find("</tr>", pos);
		if (end == std::string::npos)
			break;
		std::vector<std::string> cells;
		size_t c = pos;
		while ((c = low.find(open, c)) != std::string::npos && c < end) {
			size_t gt = low.find('>', c);
			size_t ce = low.find(close, gt);
			if (gt == std::string::npos || ce == std::string::npos || ce > end)
				break;
			cells.push_back(cellText(html.substr(gt + 1, ce - gt - 1)));
			c = ce;
		}
		if (!cells.empty())
			rows.push_back(cells);
		pos = end;
	}
	return rows;
}

} // namespace docsinkcheck

#endif
