// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// Result list requests (requirements 5.11); see RestResultDocs.h.

#include "RestResultDocs.h"

#include "RestCache.h"

namespace rest {

namespace {

std::string decimal(long long n)
{
	bool neg = n < 0;
	unsigned long long v = neg ? (unsigned long long)0 - (unsigned long long)n : (unsigned long long)n;
	char buf[24];
	int i = 23;
	buf[i] = 0;
	do {
		buf[--i] = (char)('0' + v % 10);
		v /= 10;
	} while (v);
	if (neg)
		buf[--i] = '-';
	return std::string(buf + i);
}

// Non-negative integer 0..max; false for anything else.
bool smallInt(const std::string &s, int max, int &out)
{
	if (s.empty() || s.size() > 6)
		return false;
	long v = 0;
	for (size_t i = 0; i < s.size(); i++) {
		if (s[i] < '0' || s[i] > '9')
			return false;
		v = v * 10 + (s[i] - '0');
	}
	if (v > max)
		return false;
	out = (int)v;
	return true;
}

bool boolParam(const std::string &s, bool &out)
{
	if (s == "true" || s == "1") {
		out = true;
		return true;
	}
	if (s == "false" || s == "0") {
		out = false;
		return true;
	}
	return false;
}

// V-TLS-10 parameters not implemented in this version (batch 3c, 12.9).
const char *const NOT_YET[] = {
	"subclass", "typed", 0
};

// A string inside the job spec: bytes other than ASCII letters, digits,
// '_', '.' and '-' as %XX, so ';' and ',' cannot end it.
std::string specString(const std::string &s)
{
	static const char hex[] = "0123456789ABCDEF";
	std::string o;
	for (size_t i = 0; i < s.size(); i++) {
		unsigned char c = (unsigned char)s[i];
		bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'
			|| c == '.' || c == '-';
		if (ok)
			o += (char)c;
		else {
			o += '%';
			o += hex[c >> 4];
			o += hex[c & 15];
		}
	}
	return o;
}

int hexDigit(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

// Reads a specString up to ';', ',' or the end.
bool readSpecString(const std::string &s, size_t &pos, std::string &out)
{
	out.clear();
	while (pos < s.size() && s[pos] != ';' && s[pos] != ',') {
		if (s[pos] == '%') {
			if (pos + 2 >= s.size())
				return false;
			int h = hexDigit(s[pos + 1]), l = hexDigit(s[pos + 2]);
			if (h < 0 || l < 0)
				return false;
			out += (char)(h * 16 + l);
			pos += 3;
		}
		else
			out += s[pos++];
	}
	return true;
}

void splitList(const std::string &s, std::vector<std::string> &out);

// Values of the batch 3c parameters.
bool listParam(const std::string &v, std::vector<std::string> &out, size_t max)
{
	out.clear();
	if (v.empty())
		return false;
	splitList(v, out);
	if (out.size() > max)
		return false;
	for (size_t i = 0; i < out.size(); i++)
		if (out[i].empty() || out[i].size() > 60)
			return false;
	return true;
}

void splitList(const std::string &s, std::vector<std::string> &out)
{
	size_t pos = 0;
	while (pos <= s.size()) {
		size_t c = s.find(',', pos);
		if (c == std::string::npos)
			c = s.size();
		out.push_back(s.substr(pos, c - pos));
		pos = c + 1;
	}
}

std::string safeName(const std::string &s)
{
	std::string o;
	for (size_t i = 0; i < s.size(); i++) {
		char c = s[i];
		bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-'
			|| c == '_';
		o += ok ? c : '_';
	}
	return o;
}

const int MAX_CLASSES = 200;

// Parameters of the class and leg lists; the IOF XML list is always of the
// whole competition and refuses them (V-TLS-40).
const char *const LIST_PARAMS[] = {
	"classes", "point", "from_rank", "to_rank", "style", "fragment", "lang", "club", "district", "sex",
	"age_class", "include", "only", "start_times", "combined", "legs", "subclass", "typed", "page_break", 0
};

// /api/v1/results/iof.xml: stage, splits=true|false and download
// (V-TLS-42, V-TLS-7); other names are ignored as in the other lists.
bool parseIofQuery(const HttpRequest &req, ResultDocQuery &q, std::string &code, std::string &message)
{
	for (size_t i = 0; i < req.query.size(); i++) {
		const std::string &n = req.query[i].name;
		const std::string &v = req.query[i].value;
		for (int k = 0; LIST_PARAMS[k]; k++) {
			if (n == LIST_PARAMS[k]) {
				message = "Parameter " + n + " is not for iof.xml: the IOF XML list is of the whole competition.";
				return false;
			}
		}
		if (n == "splits") {
			if (!boolParam(v, q.splits)) {
				message = "splits must be true or false.";
				return false;
			}
		}
		else if (n == "stage") {
			if (!smallInt(v, 99, q.stage) || q.stage < 1) {
				message = "stage must be 1..99.";
				return false;
			}
		}
		else if (n == "download") {
			if (!boolParam(v, q.download)) {
				message = "download must be true or false.";
				return false;
			}
		}
	}
	code.clear();
	message.clear();
	return true;
}

} // namespace

bool isResultDocRoute(RouteId id)
{
	return id == R_V1_RESULTS_CLASS_HTML || id == R_V1_RESULTS_LEG_HTML || id == R_V1_RESULTS_HTML ||
		id == R_V1_RESULTS_CLASS_JSON || id == R_V1_RESULTS_LEG_JSON || id == R_V1_RESULTS_JSON ||
		id == R_V1_RESULTS_IOF || id == R_V1_RESULTS_CLASS_PDF || id == R_V1_RESULTS_LEG_PDF ||
		id == R_V1_RESULTS_PDF;
}

int resultDocRouteFormat(RouteId id)
{
	if (id == R_V1_RESULTS_IOF)
		return DOC_IOF;
	if (id == R_V1_RESULTS_CLASS_PDF || id == R_V1_RESULTS_LEG_PDF || id == R_V1_RESULTS_PDF)
		return DOC_PDF;
	return (id == R_V1_RESULTS_CLASS_JSON || id == R_V1_RESULTS_LEG_JSON || id == R_V1_RESULTS_JSON) ? DOC_JSON : DOC_HTML;
}

bool resultDocRouteLeg(RouteId id)
{
	return id == R_V1_RESULTS_LEG_HTML || id == R_V1_RESULTS_LEG_JSON || id == R_V1_RESULTS_LEG_PDF;
}

bool resultDocRouteMulti(RouteId id)
{
	return id == R_V1_RESULTS_HTML || id == R_V1_RESULTS_JSON || id == R_V1_RESULTS_PDF;
}

bool parseResultDocQuery(RouteId id, const RouteMatch &m, const HttpRequest &req, ResultDocQuery &q,
	std::string &code, std::string &message)
{
	q = ResultDocQuery();
	code = "invalid_parameter";
	q.format = resultDocRouteFormat(id);
	if (q.format == DOC_IOF)
		return parseIofQuery(req, q, code, message);
	bool haveSelect = false;   // include or only given
	if (!resultDocRouteMulti(id)) {
		const std::string *c = m.param("class");
		if (!c || c->empty()) {
			message = "Class missing.";
			return false;
		}
		q.classes.push_back(*c);
		if (resultDocRouteLeg(id)) {
			const std::string *l = m.param("leg");
			int leg = 0;
			if (!l || !smallInt(*l, 99, leg) || leg < 1) {
				message = "leg must be 1..99.";
				return false;
			}
			q.leg = *l;
		}
	}
	for (size_t i = 0; i < req.query.size(); i++) {
		const std::string &n = req.query[i].name;
		const std::string &v = req.query[i].value;
		for (int k = 0; NOT_YET[k]; k++) {
			if (n == NOT_YET[k]) {
				code = "not_supported";
				message = "Parameter " + n + " is not supported by this version.";
				return false;
			}
		}
		if (n == "classes") {
			if (!resultDocRouteMulti(id)) {
				message = "classes is for /api/v1/results.html, .json and .pdf only.";
				return false;
			}
			splitList(v, q.classes);
		}
		else if (n == "point") {
			if (v.empty() || v.size() > 10) {
				message = "point must be finish or a control code.";
				return false;
			}
			q.point = v == "finish" ? std::string() : v;
		}
		else if (n == "from_rank" || n == "to_rank") {
			int r = 0;
			if (!smallInt(v, 99999, r) || r < 1) {
				message = n + " must be a positive number.";
				return false;
			}
			(n == "from_rank" ? q.fromRank : q.toRank) = r;
		}
		else if (n == "style") {
			if (v != "mobile" && v != "default") {
				message = "style must be default or mobile.";
				return false;
			}
			q.mobile = v == "mobile";
			if (q.mobile && q.format == DOC_PDF) {
				message = "style=mobile is for HTML lists; the PDF uses the program's printer format.";
				return false;
			}
		}
		else if (n == "fragment") {
			if (!boolParam(v, q.fragment)) {
				message = "fragment must be true or false.";
				return false;
			}
			if (q.fragment && q.format != DOC_HTML) {
				message = "fragment is for HTML lists only.";
				return false;
			}
		}
		else if (n == "download") {
			if (!boolParam(v, q.download)) {
				message = "download must be true or false.";
				return false;
			}
		}
		else if (n == "lang") {
			if (v != "fi" && v != "en") {
				message = "lang must be fi or en.";
				return false;
			}
			q.lang = v;
		}
		else if (n == "club") {
			if (!listParam(v, q.clubs, MAX_DOC_CLUBS)) {
				message = "club must be 1..15 comma separated club names.";
				return false;
			}
		}
		else if (n == "district") {
			if (!listParam(v, q.districts, 200)) {
				message = "district must be comma separated district numbers or names.";
				return false;
			}
		}
		else if (n == "sex") {
			std::vector<std::string> l;
			bool ok = listParam(v, l, 10);
			q.sex.clear();
			for (size_t k = 0; ok && k < l.size(); k++) {
				char c = l[k].size() == 1 ? l[k][0] : 0;
				if (c >= 'a' && c <= 'z')
					c = (char)(c - 'a' + 'A');
				ok = c >= 'A' && c <= 'Z';
				q.sex += c;
			}
			if (!ok) {
				message = "sex must be comma separated letters, e.g. M,N.";
				return false;
			}
		}
		else if (n == "age_class") {
			bool ok = listParam(v, q.ageClasses, 40);
			for (size_t k = 0; ok && k < q.ageClasses.size(); k++) {
				std::string &a = q.ageClasses[k];
				int num = 0;
				if (a == "y" || a == "a")
					a[0] = (char)(a[0] - 'a' + 'A');
				ok = a == "Y" || a == "A" || (smallInt(a, 9999, num) && num > 0);
			}
			if (!ok) {
				message = "age_class must be comma separated ages (e.g. 35) or Y or A.";
				return false;
			}
		}
		else if (n == "include") {
			std::vector<std::string> l;
			if (!v.empty())
				splitList(v, l);
			bool dnf = false, dsq = false, other = false;
			for (size_t k = 0; k < l.size(); k++) {
				if (l[k] == "dnf")
					dnf = true;
				else if (l[k] == "dsq")
					dsq = true;
				else if (l[k] == "dns" || l[k] == "unchecked")
					other = true;
				else {
					message = "include takes dnf, dsq, dns and unchecked.";
					return false;
				}
			}
			if (other || dnf != dsq) {
				code = "not_supported";
				message = "include supports dnf,dsq (the default) or an empty value (results only); "
					"use only= for one group.";
				return false;
			}
			if (haveSelect) {
				message = "include and only exclude each other.";
				return false;
			}
			haveSelect = true;
			q.select = dnf ? SEL_FINISHED : SEL_RESULTS;
		}
		else if (n == "only") {
			static const char *const names[] = { "dnf", "dsq", "dns", "open", "unchecked", 0 };
			static const int sel[] = { SEL_DNF, SEL_DSQ, SEL_DNS, SEL_OPEN, SEL_UNCHECKED };
			int k = 0;
			while (names[k] && v != names[k])
				k++;
			if (!names[k]) {
				message = "only must be dnf, dsq, dns, open or unchecked.";
				return false;
			}
			if (haveSelect) {
				message = "include and only exclude each other.";
				return false;
			}
			haveSelect = true;
			q.select = sel[k];
		}
		else if (n == "splits") {
			if (v != "all" && v != "none") {
				message = "splits must be all or none.";
				return false;
			}
			q.splitsAll = v == "all";
		}
		else if (n == "start_times") {
			if (!boolParam(v, q.startTimes)) {
				message = "start_times must be true or false.";
				return false;
			}
		}
		else if (n == "stage") {
			if (!smallInt(v, 99, q.stage) || q.stage < 1) {
				message = "stage must be 1..99.";
				return false;
			}
		}
		else if (n == "combined") {
			if (!boolParam(v, q.combined)) {
				message = "combined must be true or false.";
				return false;
			}
		}
		else if (n == "page_break") {
			if (v != "class" && v != "auto") {
				message = "page_break must be class or auto.";
				return false;
			}
			if (q.format != DOC_PDF) {
				message = "page_break is for PDF lists only.";
				return false;
			}
			q.pageBreak = v == "class";
		}
		else if (n == "legs") {
			if (v != "all") {
				message = "legs must be all.";
				return false;
			}
			if (resultDocRouteLeg(id)) {
				message = "legs=all is for the team results of a class.";
				return false;
			}
			q.legsAll = true;
		}
	}
	if (q.select != SEL_FINISHED && (q.fromRank || q.toRank)) {
		message = "from_rank and to_rank go with the default selection only.";
		return false;
	}
	if (resultDocRouteMulti(id)) {
		if (q.classes.empty()) {
			message = "classes is required (comma separated names or ids).";
			return false;
		}
		if ((int)q.classes.size() > MAX_CLASSES) {
			message = "Too many classes.";
			return false;
		}
		for (size_t i = 0; i < q.classes.size(); i++) {
			if (q.classes[i].empty()) {
				message = "Empty class in classes.";
				return false;
			}
		}
	}
	if (q.fromRank && q.toRank && q.fromRank > q.toRank) {
		message = "from_rank is greater than to_rank.";
		return false;
	}
	code.clear();
	message.clear();
	return true;
}

std::string ResultDocSpec::encode() const
{
	std::string s = "f=" + decimal(format) + ";c=";
	for (size_t i = 0; i < classes.size(); i++) {
		if (i)
			s += ",";
		s += decimal(classes[i]);
	}
	s += ";l=" + decimal(leg) + ";p=" + decimal(point) + ";r=" + decimal(fromRank) + "-" + decimal(toRank)
		+ ";m=" + (mobile ? "1" : "0") + ";g=" + (fragment ? "1" : "0") + ";k=" + decimal(language)
		+ ";x=" + (restricted ? "1" : "0");
	s += ";s=" + decimal(select) + ";a=" + (splitsAll ? "1" : "0") + ";t=" + (startTimes ? "1" : "0")
		+ ";y=" + (combined ? "1" : "0") + ";o=" + (legsAll ? "1" : "0") + ";sx=" + specString(sex) + ";ag=";
	for (size_t i = 0; i < ageClasses.size(); i++)
		s += (i ? "," : "") + decimal(ageClasses[i]);
	s += ";di=";
	for (size_t i = 0; i < districts.size(); i++)
		s += (i ? "," : "") + decimal(districts[i]);
	s += std::string(";pb=") + (pageBreak ? "1" : "0");
	s += std::string(";sp=") + (splits ? "1" : "0") + ";ns=";
	for (size_t i = 0; i < noSplits.size(); i++)
		s += (i ? "," : "") + decimal(noSplits[i]);
	s += ";cl=";
	for (size_t i = 0; i < clubs.size(); i++)
		s += (i ? "," : "") + specString(clubs[i]);
	return s;
}

namespace {

bool readInt(const std::string &s, size_t &pos, int &out)
{
	bool neg = false;
	if (pos < s.size() && s[pos] == '-') {
		neg = true;
		pos++;
	}
	size_t start = pos;
	long v = 0;
	while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9' && pos - start < 9)
		v = v * 10 + (s[pos++] - '0');
	if (pos == start)
		return false;
	out = (int)(neg ? -v : v);
	return true;
}

bool expect(const std::string &s, size_t &pos, const char *lit)
{
	std::string l(lit);
	if (s.compare(pos, l.size(), l) != 0)
		return false;
	pos += l.size();
	return true;
}

} // namespace

bool ResultDocSpec::decode(const std::string &s, ResultDocSpec &out)
{
	ResultDocSpec r;
	size_t p = 0;
	int v = 0;
	if (!expect(s, p, "f=") || !readInt(s, p, r.format) || !expect(s, p, ";c="))
		return false;
	while (p < s.size() && s[p] != ';') {
		if (!readInt(s, p, v))
			return false;
		r.classes.push_back(v);
		if (p < s.size() && s[p] == ',')
			p++;
	}
	if (!expect(s, p, ";l=") || !readInt(s, p, r.leg) || !expect(s, p, ";p=") || !readInt(s, p, r.point)
		|| !expect(s, p, ";r=") || !readInt(s, p, r.fromRank) || !expect(s, p, "-")
		|| !readInt(s, p, r.toRank) || !expect(s, p, ";m=") || !readInt(s, p, v))
		return false;
	r.mobile = v != 0;
	if (!expect(s, p, ";g=") || !readInt(s, p, v))
		return false;
	r.fragment = v != 0;
	if (!expect(s, p, ";k=") || !readInt(s, p, r.language) || !expect(s, p, ";x=") || !readInt(s, p, v))
		return false;
	r.restricted = v != 0;
	int a = 0, t = 0, y = 0, o = 0;
	if (!expect(s, p, ";s=") || !readInt(s, p, r.select) || !expect(s, p, ";a=") || !readInt(s, p, a)
		|| !expect(s, p, ";t=") || !readInt(s, p, t) || !expect(s, p, ";y=") || !readInt(s, p, y)
		|| !expect(s, p, ";o=") || !readInt(s, p, o) || !expect(s, p, ";sx=") || !readSpecString(s, p, r.sex)
		|| !expect(s, p, ";ag="))
		return false;
	r.splitsAll = a != 0;
	r.startTimes = t != 0;
	r.combined = y != 0;
	r.legsAll = o != 0;
	while (p < s.size() && s[p] != ';') {
		if (!readInt(s, p, v))
			return false;
		r.ageClasses.push_back(v);
		if (p < s.size() && s[p] == ',')
			p++;
	}
	if (!expect(s, p, ";di="))
		return false;
	while (p < s.size() && s[p] != ';') {
		if (!readInt(s, p, v))
			return false;
		r.districts.push_back(v);
		if (p < s.size() && s[p] == ',')
			p++;
	}
	if (!expect(s, p, ";pb=") || !readInt(s, p, v))
		return false;
	r.pageBreak = v != 0;
	if (!expect(s, p, ";sp=") || !readInt(s, p, v) || !expect(s, p, ";ns="))
		return false;
	r.splits = v != 0;
	while (p < s.size() && s[p] != ';') {
		if (!readInt(s, p, v))
			return false;
		r.noSplits.push_back(v);
		if (p < s.size() && s[p] == ',')
			p++;
	}
	if (!expect(s, p, ";cl="))
		return false;
	while (p < s.size()) {
		std::string c;
		if (!readSpecString(s, p, c))
			return false;
		r.clubs.push_back(c);
		if (p < s.size() && s[p] == ',')
			p++;
		else if (p < s.size())
			return false;
	}
	if (p != s.size())
		return false;
	out = r;
	return true;
}

std::string resultDocKey(const ResultDocSpec &s)
{
	return std::string("results:") + s.encode();
}

const char *resultDocContentType(int format)
{
	switch (format) {
	case DOC_JSON: return "application/json; charset=utf-8";
	case DOC_PDF: return "application/pdf";
	case DOC_IOF: return "application/xml; charset=utf-8";
	}
	return "text/html; charset=utf-8";
}

std::string resultDocFilename(const std::vector<std::string> &classNames, const std::string &leg,
	const std::string &point, int format)
{
	std::string n = "tulokset";
	if (classNames.size() == 1) {
		n += "_" + safeName(classNames[0]);
		if (!leg.empty())
			n += "_osuus" + safeName(leg);
		if (!point.empty())
			n += "_" + safeName(point);
	}
	const char *ext = format == DOC_JSON ? ".json" : format == DOC_PDF ? ".pdf" : format == DOC_IOF ? ".xml"
		: ".html";
	return n + ext;
}

namespace {

char lower(char c)
{
	return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

// Position of the ASCII text t in s, ignoring case; npos if none.
size_t findNoCase(const std::string &s, const char *t, size_t from)
{
	size_t n = std::string(t).size();
	for (size_t i = from; i + n <= s.size(); i++) {
		size_t k = 0;
		while (k < n && lower(s[i + k]) == t[k])
			k++;
		if (k == n)
			return i;
	}
	return std::string::npos;
}

std::string two(int v)
{
	std::string s;
	s += (char)('0' + (v / 10) % 10);
	s += (char)('0' + v % 10);
	return s;
}

} // namespace

std::string docStatusText(int lang, int year, int month, int day, int hour, int minute, int second)
{
	if (lang == 1)
		return "Result list made " + decimal(year) + "-" + two(month) + "-" + two(day) + " " + two(hour) + ":" +
			two(minute) + ":" + two(second) + ". The results are preliminary.";
	return "Tulosluettelo muodostettu " + decimal(day) + "." + decimal(month) + "." + decimal(year) + " klo " +
		decimal(hour) + "." + two(minute) + "." + two(second) + ". Tulokset ovat alustavia.";
}

std::string addDocStatusLine(const std::string &html, const std::string &utf8Line)
{
	std::string out = html;
	// Charset of the head only (a fragment has none).
	size_t headEnd = findNoCase(out, "</head", 0);
	size_t cs = findNoCase(out, "charset=", 0);
	if (cs != std::string::npos && headEnd != std::string::npos && cs < headEnd) {
		size_t v = cs + 8;
		size_t e = v;
		while (e < out.size() && out[e] != '"' && out[e] != '\'' && out[e] != ';' && out[e] != ' ' &&
			out[e] != '/' && out[e] != '>')
			e++;
		out.replace(v, e - v, "utf-8");
	}
	std::string line;
	for (size_t i = 0; i < utf8Line.size(); i++) {
		char c = utf8Line[i];
		if (c == '<')
			line += "&lt;";
		else if (c == '>')
			line += "&gt;";
		else if (c == '&')
			line += "&amp;";
		else
			line += c;
	}
	std::string p = "<p class=\"api-status\">" + line + "</p>\n";
	size_t body = findNoCase(out, "<body", 0);
	size_t pos = 0;
	if (body != std::string::npos) {
		size_t gt = out.find('>', body);
		pos = gt == std::string::npos ? out.size() : gt + 1;
		if (pos < out.size() && out[pos] == '\n')
			pos++;
	}
	out.insert(pos, p);
	return out;
}

std::string httpDate(long long msUtc)
{
	static const char *const DAYS[] = { "Thu", "Fri", "Sat", "Sun", "Mon", "Tue", "Wed" };
	static const char *const MONTHS[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep",
		"Oct", "Nov", "Dec" };
	long long secs = msUtc / 1000;
	if (msUtc < 0 && msUtc % 1000)
		secs--;
	long long days = secs / 86400;
	long long rem = secs % 86400;
	if (rem < 0) {
		rem += 86400;
		days--;
	}
	int wd = (int)(((days % 7) + 7) % 7);
	// Civil date from days since 1970-01-01 (H. Hinnant's algorithm).
	long long z = days + 719468;
	long long era = (z >= 0 ? z : z - 146096) / 146097;
	long long doe = z - era * 146097;
	long long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	long long y = yoe + era * 400;
	long long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	long long mp = (5 * doy + 2) / 153;
	long long d = doy - (153 * mp + 2) / 5 + 1;
	long long mo = mp < 10 ? mp + 3 : mp - 9;
	if (mo <= 2)
		y++;
	char b[40];
	int h = (int)(rem / 3600), mi = (int)(rem % 3600 / 60), s = (int)(rem % 60);
	std::string out = std::string(DAYS[wd]) + ", ";
	b[0] = (char)('0' + d / 10);
	b[1] = (char)('0' + d % 10);
	b[2] = 0;
	out += b;
	out += " ";
	out += MONTHS[(int)mo - 1];
	out += " " + decimal(y) + " ";
	b[0] = (char)('0' + h / 10);
	b[1] = (char)('0' + h % 10);
	b[2] = ':';
	b[3] = (char)('0' + mi / 10);
	b[4] = (char)('0' + mi % 10);
	b[5] = ':';
	b[6] = (char)('0' + s / 10);
	b[7] = (char)('0' + s % 10);
	b[8] = 0;
	out += b;
	out += " GMT";
	return out;
}

void writeDocResponse(HttpResponse &r, const HttpRequest &req, const Document &d, const std::string &filename,
	bool download, bool stale, long long ageMs)
{
	r.setHeader("ETag", d.etag);
	r.setHeader("Last-Modified", httpDate(d.builtAtMs));
	r.setHeader("Cache-Control", "no-cache");
	r.setHeader("X-Result-Version", d.version);
	if (stale) {
		r.setHeader("Age", decimal(ageMs / 1000));
		r.setHeader("X-Stale", "true");
	}
	const std::string *inm = req.header("If-None-Match");
	if (inm && etagMatches(*inm, d.etag)) {
		r.status = 304;
		r.body.clear();
		return;
	}
	r.status = 200;
	r.setHeader("Content-Type", d.contentType.empty() ? std::string("text/html; charset=utf-8") : d.contentType);
	r.setHeader("Content-Disposition", std::string(download ? "attachment" : "inline") + "; filename=\"" +
		filename + "\"");
	r.body = d.body;
}

} // namespace rest
