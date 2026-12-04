// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// REST API, phase 4 batch 3b: JSON result lists (V-TLS-50 - V-TLS-53).
// DocJsonSink collects what the HTML print pipeline passes to its
// DocSink (Tp/DocSink.h) and writes the JSON document:
//
//   { "document": { "title", "texts", "generated", "status", "version" },
//     "classes": [ { "name", "leg", "header": {...}, "columns": [...],
//                    "sections": [ { "title", "rows": [ {key: value} ] } ] } ] }
//
// The cell values are the strings of the HTML cells. Column keys come from
// the domain's field table (V-TLS-53); a key used by several columns of a
// class gets a qualifier, e.g. "result@101" or "stage_result@stage2".
// Pure unit, C++03. Tested in Tests/rest/RestDocJsonTest.cpp.

#ifndef RESTDOCJSON_DEFINED
#define RESTDOCJSON_DEFINED

#include <string>
#include <vector>
#include "DocSink.h"

namespace rest {

#pragma pack(push, 8)

// One entry of a domain's field table; the table ends with key 0.
struct DocFieldName {
	int field;          // F_* of the domain
	const char *key;    // stable English key, e.g. "rank"
	const char *name;   // internal name, e.g. "F_SJ"
};

// Document level data, known after the capture.
struct DocJsonMeta {
	std::string title;              // competition name (UTF-8)
	std::vector<std::string> texts; // extra texts of the list
	std::string generated;          // ISO 8601 local time with offset
	std::string status;             // "preliminary" or "official" (V-TLS-8)
	std::string version;            // X-Result-Version
	int leg;                        // relay leg list: 1-based leg, 0 = none
	DocJsonMeta() : leg(0) {}
};

class DocJsonSink : public tp::DocSink {
public:
	explicit DocJsonSink(const DocFieldName *fields);
	virtual ~DocJsonSink() {}

	// tp::DocSink
	virtual void classBegin(int srj, const wchar_t *name);
	virtual void header(const char *key, const wchar_t *text);
	virtual void counts(int started, int dnf, int dq, int open);
	virtual bool wantColumns() const;
	virtual void column(int field, const wchar_t *title, int race, int point);
	virtual void rowBegin();
	virtual void cell(int col, const wchar_t *value);
	virtual void rowEnd();

	// Name of a pipeline point in a column: "finish" for 0 and the text
	// from here for the others. Called inside column(), i.e. with the
	// program's locks held, so the domain can read its data. Default:
	// "total" above maxPoint, else the number.
	virtual std::string pointLabel(int srj, int point) const;
	void setMaxPoint(int p) { maxPoint_ = p; }

	// The JSON document. Rows without classBegin go to a class without a
	// name.
	std::string json(const DocJsonMeta &meta) const;

	size_t classCount() const { return classes_.size(); }
	size_t rowCount() const;

private:
	struct Column {
		int field;
		std::string title;
		int race;
		int point;
		std::string label;
	};
	struct Class {
		int srj;
		std::string name;
		std::vector<std::pair<std::string, std::string> > header;
		bool haveCounts;
		int started, dnf, dq, open;
		bool columnsDone;
		std::vector<Column> columns;
		std::vector<std::vector<std::string> > rows;
		Class() : srj(-1), haveCounts(false), started(0), dnf(0), dq(0), open(-1), columnsDone(false) {}
	};
	Class &current();
	std::vector<std::string> keys(const Class &c) const;
	const DocFieldName *find(int field) const;

	const DocFieldName *fields_;
	std::vector<Class> classes_;
	std::vector<std::string> row_;
	bool inRow_;
	int maxPoint_;
};

// Text of a heading part: markup removed, entities &amp; &lt; &gt; &quot;
// &nbsp; decoded, white space collapsed, trimmed.
std::string docPlainText(const std::string &utf8);

#pragma pack(pop)

} // namespace rest

#endif
