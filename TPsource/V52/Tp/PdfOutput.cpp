// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// PDF result lists: capture and replay of a GDI print; see PdfOutput.h.

#include <tputil.h>
#include "PdfOutput.h"

#include <stdio.h>
#include <string.h>

namespace tp {

GdiCapture::GdiCapture(bool drawOnDevice, const wchar_t *output)
	: draw_(drawOnDevice), failed_(false), output_(output ? output : L"")
{
}

bool GdiCapture::draw()
{
	return draw_;
}

const wchar_t *GdiCapture::output()
{
	return output_.empty() ? 0 : output_.c_str();
}

namespace {

GdiCmd cmd(int kind)
{
	GdiCmd c;
	c.kind = kind;
	return c;
}

} // namespace

// Every recording method catches its own exceptions (failed()).
void GdiCapture::startDoc()
{
	try {
		cmds_.push_back(cmd(GdiCmd::START_DOC));
	}
	catch (...) {
		failed_ = true;
	}
}

void GdiCapture::startPage()
{
	try {
		cmds_.push_back(cmd(GdiCmd::START_PAGE));
	}
	catch (...) {
		failed_ = true;
	}
}

// The font as a LOGFONT: the font handle belongs to the program's font
// table and may be used on another printer later; the replay makes its own.
void GdiCapture::selectFont(void *hfont)
{
	LOGFONTW lf;
	memset(&lf, 0, sizeof(lf));
	if (!hfont || !GetObjectW((HGDIOBJ)hfont, sizeof(lf), &lf))
		return;
	try {
		size_t i = 0;
		while (i < fonts_.size() && memcmp(&fonts_[i], &lf, sizeof(lf)) != 0)
			i++;
		if (i == fonts_.size())
			fonts_.push_back(lf);
		GdiCmd c = cmd(GdiCmd::FONT);
		c.font = (int)i;
		cmds_.push_back(c);
	}
	catch (...) {
		failed_ = true;
	}
}

void GdiCapture::textOut(int x, int y, const wchar_t *s, int n)
{
	try {
		GdiCmd c = cmd(GdiCmd::TEXT);
		c.x = x;
		c.y = y;
		c.text.assign(s, s + n);
		cmds_.push_back(c);
	}
	catch (...) {
		failed_ = true;
	}
}

void GdiCapture::endPage()
{
	try {
		cmds_.push_back(cmd(GdiCmd::END_PAGE));
	}
	catch (...) {
		failed_ = true;
	}
}

void GdiCapture::endDoc()
{
	try {
		cmds_.push_back(cmd(GdiCmd::END_DOC));
	}
	catch (...) {
		failed_ = true;
	}
}

void GdiCapture::abortDoc()
{
	try {
		cmds_.push_back(cmd(GdiCmd::ABORT_DOC));
	}
	catch (...) {
		failed_ = true;
	}
}

int GdiCapture::pages() const
{
	int n = 0;
	for (size_t i = 0; i < cmds_.size(); i++)
		if (cmds_[i].kind == GdiCmd::START_PAGE)
			n++;
	return n;
}

bool GdiCapture::aborted() const
{
	for (size_t i = 0; i < cmds_.size(); i++)
		if (cmds_[i].kind == GdiCmd::ABORT_DOC)
			return true;
	return false;
}

std::wstring GdiCapture::pageText() const
{
	std::wstring s;
	wchar_t b[40];
	for (size_t i = 0; i < cmds_.size(); i++) {
		const GdiCmd &c = cmds_[i];
		if (c.kind == GdiCmd::TEXT) {
			swprintf(b, L"%d %d ", c.y, c.x);       // non-conforming form, as in the program
			s += b;
			s += c.text;
			s += L"\n";
		}
		else if (c.kind == GdiCmd::END_PAGE)
			s += L"\f\n";
	}
	return s;
}

// The printer writes the file through the spooler after EndDoc: the file
// is ready when it can be opened without sharing and ends with %%EOF.
bool waitForPdf(const wchar_t *file, long waitMs)
{
	DWORD start = GetTickCount();
	for (;;) {
		HANDLE h = CreateFileW(file, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
		if (h != INVALID_HANDLE_VALUE) {
			bool done = false;
			DWORD size = GetFileSize(h, NULL);
			if (size != INVALID_FILE_SIZE && size > 16) {
				char tail[64];
				DWORD n = 0, want = size < sizeof(tail) ? size : (DWORD)sizeof(tail);
				if (SetFilePointer(h, -(LONG)want, NULL, FILE_END) != INVALID_SET_FILE_POINTER &&
					ReadFile(h, tail, want, &n, NULL))
					done = std::string(tail, n).find("%%EOF") != std::string::npos;
			}
			CloseHandle(h);
			if (done)
				return true;
		}
		if ((long)(GetTickCount() - start) > waitMs)
			return false;
		Sleep(50);
	}
}

bool replayGdi(const GdiCapture &c, const wchar_t *printer, const wchar_t *file, std::string &error, long waitMs)
{
	DeleteFileW(file);
	const std::vector<GdiCmd> &cmds = c.commands();
	HDC dc = CreateDCW(NULL, printer, NULL, NULL);
	if (!dc) {
		error = "the PDF printer could not be opened";
		return false;
	}
	SetBkMode(dc, TRANSPARENT);
	std::vector<HFONT> fonts(c.fonts().size(), (HFONT)0);
	HGDIOBJ oldFont = 0;
	bool docOpen = false, ok = true;
	for (size_t i = 0; ok && i < cmds.size(); i++) {
		const GdiCmd &k = cmds[i];
		switch (k.kind) {
		case GdiCmd::START_DOC: {
			DOCINFOW di;
			memset(&di, 0, sizeof(di));
			di.cbSize = sizeof(di);
			di.lpszDocName = L"Tulospalvelu";
			di.lpszOutput = file;
			ok = StartDocW(dc, &di) > 0;
			if (!ok)
				error = "StartDoc failed";
			docOpen = ok;
			break;
		}
		case GdiCmd::START_PAGE:
			ok = StartPage(dc) > 0;
			if (!ok)
				error = "StartPage failed";
			SetTextAlign(dc, TA_TOP | TA_LEFT);
			break;
		case GdiCmd::FONT:
			if (k.font >= 0 && k.font < (int)fonts.size()) {
				if (!fonts[k.font])
					fonts[k.font] = CreateFontIndirectW(&c.fonts()[k.font]);
				if (fonts[k.font]) {
					HGDIOBJ o = SelectObject(dc, fonts[k.font]);
					if (!oldFont)
						oldFont = o;
				}
			}
			break;
		case GdiCmd::TEXT:
			ok = TextOutW(dc, k.x, k.y, k.text.c_str(), (int)k.text.size()) != 0;
			if (!ok)
				error = "TextOut failed";
			break;
		case GdiCmd::END_PAGE:
			ok = EndPage(dc) > 0;
			if (!ok)
				error = "EndPage failed";
			break;
		case GdiCmd::END_DOC:
			ok = EndDoc(dc) > 0;
			if (!ok)
				error = "EndDoc failed";
			docOpen = false;
			break;
		case GdiCmd::ABORT_DOC:
			AbortDoc(dc);
			docOpen = false;
			ok = false;
			error = "the print was aborted";
			break;
		}
	}
	if (ok && docOpen) {
		// The pipeline did not end the document: end it here.
		ok = EndDoc(dc) > 0;
		if (!ok)
			error = "EndDoc failed";
		docOpen = false;
	}
	if (docOpen)
		AbortDoc(dc);
	if (oldFont)
		SelectObject(dc, oldFont);
	for (size_t i = 0; i < fonts.size(); i++)
		if (fonts[i])
			DeleteObject(fonts[i]);
	DeleteDC(dc);
	if (ok && !waitForPdf(file, waitMs)) {
		error = "the PDF printer did not finish the file in time";
		ok = false;
	}
	return ok;
}

bool pdfPrinterAvailable(const wchar_t *printer)
{
	HDC ic = CreateICW(NULL, printer, NULL, NULL);
	if (!ic)
		return false;
	DeleteDC(ic);
	return true;
}

int pdfPageCount(const std::string &pdf)
{
	int n = 0;
	const char *key = "/Type";
	for (size_t p = pdf.find(key); p != std::string::npos; p = pdf.find(key, p + 5)) {
		size_t q = p + 5;
		while (q < pdf.size() && (pdf[q] == ' ' || pdf[q] == '\r' || pdf[q] == '\n'))
			q++;
		if (pdf.compare(q, 5, "/Page") == 0 && (q + 5 >= pdf.size() || pdf[q + 5] != 's'))
			n++;
	}
	return n;
}

} // namespace tp
