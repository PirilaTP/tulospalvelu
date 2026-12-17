// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// REST API, phase 4 batch 5: PDF result lists through the program's GDI
// printer pipeline (V-TLS-30 - V-TLS-34, V-TVM-8).
// - GdiCapture records the drawing calls of a print (GdiRecorder in
//   include/tputil.h) while the pipeline runs under the program's locks;
//   text is measured on the PDF printer's information context.
// - replayGdi plays the commands on the PDF printer into a file, outside
//   the locks.
// This layer is the only one that knows the printer driver: a PDF writer
// of the program's own can replace replayGdi later (V-TLS-34, V-TLS-35).
// Windows only (GDI). Include after tputil.h.

#ifndef PDFOUTPUT_H
#define PDFOUTPUT_H

#include <windows.h>
#include <string>
#include <vector>

namespace tp {

#pragma pack(push, 8)

// One recorded GDI call.
struct GdiCmd {
	enum Kind { START_DOC, START_PAGE, FONT, TEXT, END_PAGE, END_DOC, ABORT_DOC };
	int kind;
	int x;                     // TEXT: device units of the printer
	int y;
	int font;                  // FONT: index of fonts()
	std::wstring text;         // TEXT
	GdiCmd() : kind(START_DOC), x(0), y(0), font(0) {}
};

class GdiCapture : public GdiRecorder {
public:
	// drawOnDevice: the calls are also made on the device (direct print,
	// tests); output: the file of StartDoc for a direct print, or 0.
	explicit GdiCapture(bool drawOnDevice = false, const wchar_t *output = 0);
	bool draw();
	const wchar_t *output();
	void startDoc();
	void startPage();
	void selectFont(void *hfont);
	void textOut(int x, int y, const wchar_t *s, int n);
	void endPage();
	void endDoc();
	void abortDoc();

	const std::vector<GdiCmd> &commands() const { return cmds_; }
	const std::vector<LOGFONTW> &fonts() const { return fonts_; }
	int pages() const;                         // START_PAGE commands
	bool aborted() const;
	// A call could not be recorded (out of memory). The recording methods
	// keep their exceptions inside, because they are called from the
	// print pipeline under the program's locks (review of PR #118,
	// finding 1); the capture is then incomplete and must not be used.
	bool failed() const { return failed_; }
	// The text of every page, lines "y x text"; pages separated by "\f\n".
	std::wstring pageText() const;

private:
	bool draw_;
	bool failed_;
	std::wstring output_;
	std::vector<GdiCmd> cmds_;
	std::vector<LOGFONTW> fonts_;
};

// Plays c on the printer into file (V-TVM-8 step 2, V-TLS-31) and waits at
// most waitMs for the spooler to finish the file (the printer writes it
// after EndDoc). False with the reason when the printer cannot be opened,
// a GDI call fails or the file is not finished (answered 503
// pdf_unavailable, V-TLS-32).
bool replayGdi(const GdiCapture &c, const wchar_t *printer, const wchar_t *file, std::string &error,
	long waitMs = 30000);

// Waits at most waitMs until the printer has finished file: it can be
// opened without sharing and ends with %%EOF.
bool waitForPdf(const wchar_t *file, long waitMs);

// Whether the printer can be opened (an information context).
bool pdfPrinterAvailable(const wchar_t *printer);

// Pages of a PDF file: the objects "/Type /Page" (not /Pages). For the
// tests and the log.
int pdfPageCount(const std::string &pdf);

#pragma pack(pop)

} // namespace tp

#endif
