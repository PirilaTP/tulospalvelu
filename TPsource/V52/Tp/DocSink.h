// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// Structured copy of an HTML result list (REST API phase 4, batch 3b;
// V-TLS-50, V-TLS-51). When tulostusparamtp::docsink is set, the HTML
// print pipeline (kohde H or M) also passes the class headers, the
// columns and every cell value to the sink, at the same places where it
// writes them as HTML. The values are the strings the HTML cells get, so
// the JSON list made from them cannot differ from the HTML list.
//
// The program's own prints never set docsink (it is cleared by nollaa and
// is null in every parameter set made by the program), so they do not
// change. C++03, no library dependencies (V-YHT-3, V-ARK-7).

#ifndef TP_DOCSINK_H
#define TP_DOCSINK_H

namespace tp {

class DocSink {
public:
	virtual ~DocSink() {}

	// A class starts (the class heading of the HTML list). srj is the
	// class index of the program, name the shown class name.
	virtual void classBegin(int srj, const wchar_t *name) = 0;

	// A part of the class heading, e.g. key "distance" with the text shown
	// in the heading. Markup in text is removed by the sink.
	virtual void header(const char *key, const wchar_t *text) = 0;

	// Counts shown under the heading; -1 = not shown.
	virtual void counts(int started, int dnf, int dq, int open) = 0;

	// True until the columns of the current class have been given.
	virtual bool wantColumns() const = 0;

	// One column, in the order of the HTML table. field is the program's
	// field id (F_*), race the 0-based stage (k_pv), point the pipeline
	// point (0 finish, 1..valuku a split, valuku + 1 the total).
	virtual void column(int field, const wchar_t *title, int race, int point) = 0;

	// One result row. cell() gives the value of the column with index col
	// (order of column()); columns without a value are empty in the row.
	virtual void rowBegin() = 0;
	virtual void cell(int col, const wchar_t *value) = 0;
	virtual void rowEnd() = 0;
};

} // namespace tp

#endif
