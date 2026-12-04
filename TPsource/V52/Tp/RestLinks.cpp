// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// Background links (V-KLP-4); see RestLinks.h.

#include "RestLinks.h"

#include <stdio.h>
#include <stdlib.h>

namespace rest {

namespace {

bool validUtf8(const std::string &s)
{
	size_t i = 0;
	while (i < s.size()) {
		unsigned char c = (unsigned char)s[i];
		int n = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
		if (n < 0 || (n > 0 && i + n >= s.size()))
			return false;
		for (int k = 1; k <= n; k++)
			if (((unsigned char)s[i + k] & 0xC0) != 0x80)
				return false;
		i += n + 1;
	}
	return true;
}

// Windows-1252 to UTF-8 (0x80..0x9F as Latin-1: links and keys are ASCII).
std::string latin1ToUtf8(const std::string &s)
{
	std::string o;
	for (size_t i = 0; i < s.size(); i++) {
		unsigned char c = (unsigned char)s[i];
		if (c < 0x80)
			o += (char)c;
		else {
			o += (char)(0xC0 | (c >> 6));
			o += (char)(0x80 | (c & 0x3F));
		}
	}
	return o;
}

bool blank(char c)
{
	return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

std::string trim(const std::string &s)
{
	size_t a = 0, b = s.size();
	while (a < b && blank(s[a]))
		a++;
	while (b > a && blank(s[b - 1]))
		b--;
	return s.substr(a, b - a);
}

std::string upper(const std::string &s)
{
	std::string o(s);
	for (size_t i = 0; i < o.size(); i++)
		if (o[i] >= 'a' && o[i] <= 'z')
			o[i] = (char)(o[i] - 'a' + 'A');
	return o;
}

bool digits(const std::string &s)
{
	return !s.empty() && s[0] >= '0' && s[0] <= '9';
}

std::string eight(long long v)
{
	char b[32];
	sprintf(b, "%08ld", (long)v);
	return b;
}

bool http(const std::string &link)
{
	std::string u = upper(link);
	return u.compare(0, 7, "HTTP://") == 0 || u.compare(0, 8, "HTTPS://") == 0;
}

} // namespace

std::string backgroundKey(long long nationalId, long long iofId, const std::string &country)
{
	if (nationalId > 0)
		return eight(nationalId);
	if (iofId > 0)
		return upper(country.substr(0, 3)) + eight(iofId);
	return std::string();
}

void BackgroundLinks::parse(const std::string &text)
{
	base_.clear();
	links_.clear();
	std::string t = validUtf8(text) ? text : latin1ToUtf8(text);
	if (t.size() >= 3 && t.compare(0, 3, "\xEF\xBB\xBF") == 0)
		t.erase(0, 3);
	size_t pos = 0;
	while (pos < t.size()) {
		size_t e = t.find('\n', pos);
		if (e == std::string::npos)
			e = t.size();
		std::string line = t.substr(pos, e - pos);
		pos = e + 1;
		if (!line.empty() && line[line.size() - 1] == '\r')
			line.erase(line.size() - 1);
		if (line.size() <= 3)
			continue;
		// The key up to the first separator, the link after it (wcstok
		// with " \t;" in the program); both trimmed.
		size_t k = 0;
		while (k < line.size() && (line[k] == ' ' || line[k] == '\t' || line[k] == ';'))
			k++;
		size_t ke = line.find_first_of(" \t;", k);
		if (ke == std::string::npos)
			continue;
		std::string key = upper(trim(line.substr(k, ke - k)));
		std::string link = trim(line.substr(ke + 1));
		if (link.size() > 160)
			link.erase(160);
		if (key.empty() || link.size() < 2)
			continue;
		if (key == "TIEDOSTO") {
			base_ = link;
			continue;
		}
		if (digits(key))
			key = eight(atol(key.c_str()));
		if (links_.find(key) == links_.end())   // the program uses the first match
			links_[key] = link;
	}
}

std::string BackgroundLinks::find(long long nationalId, long long iofId, const std::string &country) const
{
	std::string key = backgroundKey(nationalId, iofId, country);
	if (key.empty())
		return std::string();
	std::map<std::string, std::string>::const_iterator it = links_.find(key);
	if (it == links_.end())
		return std::string();
	std::string link = it->second;
	if (!link.empty() && link[0] == '#')
		link = base_.empty() ? std::string() : base_ + link;
	return http(link) ? link : std::string();
}

} // namespace rest
