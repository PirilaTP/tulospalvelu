// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// REST API, phase 4 batch 6: background links of competitors (V-KLP-4).
// The program's "Tietoa" button (TFormKilpailijaOnline::BtnTietoaClick,
// cbHk/UnitKilpailijaOnline.cpp) reads a link list, by default
// Tietolista.txt, with lines "key link":
// - the key and the link are separated by blanks, a tab or ';';
// - a numeric key is the national licence number, compared as 8 digits;
//   another key is compared in upper case (country code + IOF id);
// - the key TIEDOSTO gives the base for links that start with '#'.
// The competitor's key is lisno[0] as "%08d", or, without it, the country
// and lisno[1] as "%3.3s%08d" in upper case.
// The API gives only http and https links: a file link would name a file
// on the timing computer. Pure unit, C++03. Tested in
// Tests/rest/RestLinksTest.cpp.

#ifndef RESTLINKS_DEFINED
#define RESTLINKS_DEFINED

#include <map>
#include <string>

namespace rest {

#pragma pack(push, 8)

class BackgroundLinks {
public:
	// Reads the list (UTF-8, or Windows-1252 when it is not valid UTF-8);
	// replaces the earlier content.
	void parse(const std::string &text);
	// The link of a competitor, or "" when there is none or it is not an
	// http(s) link.
	std::string find(long long nationalId, long long iofId, const std::string &country) const;
	size_t size() const { return links_.size(); }
private:
	std::string base_;
	std::map<std::string, std::string> links_;
};

// The key of the "Tietoa" button; "" when the competitor has no id.
std::string backgroundKey(long long nationalId, long long iofId, const std::string &country);

#pragma pack(pop)

} // namespace rest

#endif
