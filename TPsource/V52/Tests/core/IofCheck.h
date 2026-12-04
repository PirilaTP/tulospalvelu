// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// Helpers of the IOF XML result list tests (V-TST-4 c, batch 4): the
// attributes of the ResultList element and the normalised form that is
// compared with the samples in Tests/iof/ (validated against the IOF XML
// 3.0 schema by Tests/iof/ValidateIof.java).

#ifndef IOFCHECK_H
#define IOFCHECK_H

#include <string>

namespace iofcheck {

// Value of the attribute name="..." of the first element that has it; ""
// if none.
inline std::string attr(const std::string &xml, const char *name)
{
	std::string n = std::string(name) + "=\"";
	size_t p = xml.find(n);
	if (p == std::string::npos)
		return std::string();
	p += n.size();
	size_t e = xml.find('"', p);
	return e == std::string::npos ? std::string() : xml.substr(p, e - p);
}

inline std::string setAttr(const std::string &xml, const char *name, const std::string &value)
{
	std::string n = std::string(name) + "=\"";
	size_t p = xml.find(n);
	if (p == std::string::npos)
		return xml;
	p += n.size();
	size_t e = xml.find('"', p);
	if (e == std::string::npos)
		return xml;
	return xml.substr(0, p) + value + xml.substr(e);
}

inline bool digit(char c)
{
	return c >= '0' && c <= '9';
}

// The time and the program build of the header and the time zone offset
// of every time ("...:ss+03:00<") replaced by fixed values, so that the
// sample stays the same on every machine and in every season (and stays
// valid against the schema).
inline std::string normalize(const std::string &xml)
{
	std::string creator = attr(xml, "creator");
	size_t sp = creator.find(' ');
	std::string s = setAttr(xml, "createTime", "2026-12-03T12:00:00+02:00");
	s = setAttr(s, "creator", creator.substr(0, sp) + " test");
	for (size_t p = 0; p + 7 <= s.size(); p++) {
		if ((s[p] == '+' || s[p] == '-') && p > 0 && digit(s[p - 1]) && digit(s[p + 1]) && digit(s[p + 2]) &&
			s[p + 3] == ':' && digit(s[p + 4]) && digit(s[p + 5]) && s[p + 6] == '<')
			s.replace(p, 6, "+02:00");
	}
	return s;
}

// xml without the lines that contain text.
inline std::string withoutLines(const std::string &xml, const char *text)
{
	std::string out;
	size_t p = 0;
	while (p < xml.size()) {
		size_t e = xml.find('\n', p);
		e = e == std::string::npos ? xml.size() : e + 1;
		std::string line = xml.substr(p, e - p);
		if (line.find(text) == std::string::npos)
			out += line;
		p = e;
	}
	return out;
}

// s without carriage returns (the samples are LF in git).
inline std::string withoutCr(const std::string &s)
{
	std::string out;
	for (size_t i = 0; i < s.size(); i++)
		if (s[i] != '\r')
			out += s[i];
	return out;
}

inline int count(const std::string &s, const char *text)
{
	int n = 0;
	std::string t(text);
	for (size_t p = s.find(t); p != std::string::npos; p = s.find(t, p + t.size()))
		n++;
	return n;
}

} // namespace iofcheck

#endif
