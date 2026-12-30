// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila 

// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.

// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.

// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.
//---------------------------------------------------------------------------

#include <vcl.h>
#pragma hdrstop
#include <process.h>

#include "UnitSakkoKierr.h"
//---------------------------------------------------------------------------
#pragma package(smart_init)
#pragma resource "*.dfm"
TFormSakkoKierr *FormSakkoKierr;

bool haeAvoimetThreadOn = false;
void HaeAvoimetTh(LPVOID lpCn);
CRITICAL_SECTION sakkoKierrCriticalSection;

//---------------------------------------------------------------------------
// Penalty lap log (see UnitSakkoKierr.h). The REST API thread and the
// window both use it, so every access takes cs. The file of the current
// stage is read once and rewritten after each change through a temporary
// file (H-086: "at" empties the file); a stage change reads the file of the
// new stage (review of #126). A change that cannot be stored is undone in
// memory, so the lines always match the file (third review of #126).
// Lock order: tall_CriticalSection before cs; cs is never held while
// taking another lock.
namespace {
struct LapLog {
	CRITICAL_SECTION cs;
	std::vector<std::wstring> lines;
	bool loaded;
	int stage;      // k_pv of the lines
	int version;
	LapLog() : loaded(false), stage(-1), version(0) { InitializeCriticalSection(&cs); }
	~LapLog() { DeleteCriticalSection(&cs); }
};
LapLog lapLogData;

// SakkoKierr.txt for stage 1 (the name of the original window), SakkoKierrN.txt
// for stage N > 1: penalties are per stage, so are the laps.
void lapLogFileName(wchar_t *fn, int pv)
{
	if (pv > 0)
		swprintf(fn, L"SakkoKierr%d.txt", pv + 1);
	else
		wcscpy(fn, L"SakkoKierr.txt");
}

// Bib of a line "hh.mm.ss bib name": the number after the first space.
int lapLineBib(const std::wstring &ln)
{
	size_t sp = ln.find(L' ');
	return sp == std::wstring::npos ? 0 : _wtoi(ln.c_str() + sp + 1);
}

// Under cs. Reads the file of the current stage when not yet read.
void lapLogLoadLocked(void)
{
	wchar_t fn[40];

	if (lapLogData.loaded && lapLogData.stage == k_pv)
		return;
	lapLogData.loaded = true;
	lapLogData.stage = k_pv;
	lapLogData.lines.clear();
	lapLogFileName(fn, lapLogData.stage);
	TextFl *f = new TextFl(fn, L"rt", L'8');
	if (f->IsOpen()) {
		while (!f->Feof()) {
			wchar_t line[200];
			line[0] = 0;
			f->ReadLine(line, 198);
			wtrimline(line);
			if (wcslen(line) > 15)
				lapLogData.lines.push_back(line);
			}
		}
	delete f;
	lapLogData.version++;
}

// A line as lapLogLoadLocked keeps it: trimmed, NULL if it is too short.
const wchar_t *lapLogLineText(wchar_t *buf, int len, const wchar_t *ln)
{
	wcsncpy(buf, ln, len - 1);
	buf[len - 1] = 0;
	wtrimline(buf);
	return wcslen(buf) > 15 ? buf : NULL;
}

// Under cs. Writes all lines to fn and reads the file back. True only if
// every line was written and the file holds exactly these lines: TextFl
// reports no error from Flush or Close, so a full disk shows up only as a
// short file (third review of #126).
bool lapLogWrite(wchar_t *fn)
{
	bool ok = false;
	TextFl *f = new TextFl(fn, L"wt", L'8');
	if (f->IsOpen()) {
		ok = true;
		for (size_t i = 0; ok && i < lapLogData.lines.size(); i++) {
			std::wstring ln = lapLogData.lines[i] + L"\n";
			if (f->WriteLine((wchar_t *)ln.c_str()) < 0)
				ok = false;
			}
		f->Flush();
		}
	delete f;
	if (!ok)
		return false;
	f = new TextFl(fn, L"rt", L'8');
	ok = f->IsOpen();
	size_t n = 0;
	while (ok && !f->Feof()) {
		wchar_t line[200], want[200];
		line[0] = 0;
		f->ReadLine(line, 198);
		wtrimline(line);
		if (wcslen(line) <= 15)
			continue;
		// Lines too short to keep are not in lines (lapLogLoadLocked).
		while (n < lapLogData.lines.size() &&
			!lapLogLineText(want, 200, lapLogData.lines[n].c_str()))
			n++;
		if (n >= lapLogData.lines.size() || wcscmp(line, want) != 0)
			ok = false;
		n++;
		}
	delete f;
	if (ok) {
		wchar_t want[200];
		for (; n < lapLogData.lines.size(); n++)
			if (lapLogLineText(want, 200, lapLogData.lines[n].c_str()))
				ok = false;
		}
	return ok;
}

// Under cs. The lines go to a temporary file that then replaces the log, so
// a crash during the write leaves the old log whole. If the temporary file
// is not whole or cannot replace the log, the log is not touched: the lines
// go back to before (the lines of the file) and the caller reports the
// error (third review of #126).
bool lapLogSaveLocked(std::vector<std::wstring> &before)
{
	wchar_t fn[40], tmp[48];

	lapLogFileName(fn, lapLogData.stage);
	wcscpy(tmp, fn);
	wcscat(tmp, L".tmp");
	bool ok = lapLogWrite(tmp) &&
		MoveFileExW(tmp, fn, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
	if (!ok) {
		DeleteFileW(tmp);
		lapLogData.lines.swap(before);
		}
	lapLogData.version++;
	return ok;
}
} // namespace

int lapLogCount(int kno)
{
	int n = 0;
	EnterCriticalSection(&lapLogData.cs);
	lapLogLoadLocked();
	for (size_t i = 0; i < lapLogData.lines.size(); i++)
		if (lapLineBib(lapLogData.lines[i]) == kno)
			n++;
	LeaveCriticalSection(&lapLogData.cs);
	return n;
}

int lapLogAdd(int kno, int n, const wchar_t *name)
{
	wchar_t ln[80];
	SYSTEMTIME t;
	GetLocalTime(&t);
	// The form of the window's lines (kello(): "hh.mm.ss").
	swprintf(ln, L"%02d.%02d.%02d %04d %-30.30s", t.wHour, t.wMinute, t.wSecond, kno,
		name ? name : L"");
	EnterCriticalSection(&lapLogData.cs);
	lapLogLoadLocked();
	std::vector<std::wstring> before = lapLogData.lines;
	int count = 0;
	for (size_t i = 0; i < lapLogData.lines.size(); i++)
		if (lapLineBib(lapLogData.lines[i]) == kno)
			count++;
	if (n < 0 && count < -n) {
		LeaveCriticalSection(&lapLogData.cs);
		return -1;
		}
	if (n > 0) {
		for (int i = 0; i < n; i++)
			lapLogData.lines.push_back(ln);
		}
	else {
		// The latest laps of kno come off first.
		int left = -n;
		for (size_t i = lapLogData.lines.size(); i > 0 && left > 0; i--)
			if (lapLineBib(lapLogData.lines[i-1]) == kno) {
				lapLogData.lines.erase(lapLogData.lines.begin() + (i-1));
				left--;
				}
		}
	count += n;
	if (n != 0 && !lapLogSaveLocked(before))
		count = -2;
	LeaveCriticalSection(&lapLogData.cs);
	return count;
}

void lapLogBibs(std::vector<int> &bibs)
{
	bibs.clear();
	EnterCriticalSection(&lapLogData.cs);
	lapLogLoadLocked();
	for (size_t i = 0; i < lapLogData.lines.size(); i++)
		bibs.push_back(lapLineBib(lapLogData.lines[i]));
	LeaveCriticalSection(&lapLogData.cs);
}

int lapLogVersion(void)
{
	EnterCriticalSection(&lapLogData.cs);
	lapLogLoadLocked();
	int v = lapLogData.version;
	LeaveCriticalSection(&lapLogData.cs);
	return v;
}

void lapLogLines(std::vector<std::wstring> &lines, int &version)
{
	EnterCriticalSection(&lapLogData.cs);
	lapLogLoadLocked();
	lines = lapLogData.lines;
	version = lapLogData.version;
	LeaveCriticalSection(&lapLogData.cs);
}

int lapLogRemoveLine(int index, const wchar_t *line)
{
	int at = -1, ret = 0;
	EnterCriticalSection(&lapLogData.cs);
	lapLogLoadLocked();
	std::vector<std::wstring> before = lapLogData.lines;
	// The line may have moved since the list was shown (laps removed
	// through the REST API): remove only a line with the same text, the
	// one at index if it still has it (review of #126).
	if (index >= 0 && index < (int)lapLogData.lines.size() && lapLogData.lines[index] == line)
		at = index;
	else {
		for (int i = (int)lapLogData.lines.size() - 1; i >= 0; i--)
			if (lapLogData.lines[i] == line) {
				at = i;
				break;
				}
		}
	if (at >= 0) {
		lapLogData.lines.erase(lapLogData.lines.begin() + at);
		ret = lapLogSaveLocked(before) ? 1 : -1;
		}
	LeaveCriticalSection(&lapLogData.cs);
	return ret;
}

bool lapLogClear(void)
{
	EnterCriticalSection(&lapLogData.cs);
	lapLogLoadLocked();
	std::vector<std::wstring> before = lapLogData.lines;
	lapLogData.lines.clear();
	bool ok = lapLogSaveLocked(before);
	LeaveCriticalSection(&lapLogData.cs);
	return ok;
}

// The lap log could not be stored: the entry is not made (third review
// of #126).
static void lapLogNotSaved(void)
{
	wchar_t fn[40], msg[200];

	lapLogFileName(fn, k_pv);
	swprintf(msg, L"Kirjausta ei tehty, koska tiedostoon %s ei voitu kirjoittaa. "
		L"Tarkista levytila ja tiedoston kirjoitusoikeus.", fn);
	Application->MessageBoxW(msg, L"Virhe", MB_OK);
}

//---------------------------------------------------------------------------
__fastcall TFormSakkoKierr::TFormSakkoKierr(TComponent* Owner)
	: TForm(Owner)
{
	Scaled = false;
	if (Screen->PixelsPerInch != 96) {
		ScaleBy(Screen->PixelsPerInch, 96);
	}
}
//---------------------------------------------------------------------------
void __fastcall TFormSakkoKierr::Poistakaikkimerkinnt1Click(TObject *Sender)
{
	LBKirjatut->Clear();
	// No entries left: every penalty lap is open again (H-183).
	if (!lapLogClear())
		lapLogNotSaved();
	NaytaKirjaukset();
	LaskeKierrokset();
	LaskeAvoimet();
}
//---------------------------------------------------------------------------
void __fastcall TFormSakkoKierr::Vaihdatiedosto1Click(TObject *Sender)
{
//
}
//---------------------------------------------------------------------------
void __fastcall TFormSakkoKierr::Suljekaavake1Click(TObject *Sender)
{
	Close();
}
//---------------------------------------------------------------------------
void TFormSakkoKierr::PaivitaAvoimet(void)
{
	int r = 0;
	int d;
	EnterCriticalSection(&sakkoKierrCriticalSection);
	EnterCriticalSection(&idindex_CriticalSection);
//	for (int kno = minkilpno; kno <= maxkilpno; kno++) {
	d = getpos(minkilpno, true);
	while (d > 0) {
		if (Avoimet[d]) {
			wchar_t st[40];
			kilptietue kilp;

			kilp.GETREC(d);
			if (SGAvoimet->RowCount < r+1)
				SGAvoimet->RowCount = r+1;
			SGAvoimet->Cells[0][r] = kilp.id();
			SGAvoimet->Cells[1][r] = kilp.nimi(st, 30, false);
			SGAvoimet->Cells[2][r] = Avoimet[d];
			r++;
			}
		d = nextpos();
		}
	LeaveCriticalSection(&idindex_CriticalSection);
	if (r > 0)
		SGAvoimet->RowCount = r;
	else {
		SGAvoimet->RowCount = 1;
		SGAvoimet->Cells[0][r] = L"";
		SGAvoimet->Cells[1][r] = L"";
		SGAvoimet->Cells[2][r] = L"";
		}
	memcpy(EdAvoimet, Avoimet, (maxrec+1)*sizeof(int));
	LeaveCriticalSection(&sakkoKierrCriticalSection);
}
//---------------------------------------------------------------------------
void TFormSakkoKierr::LaskeAvoimet(void)
{
	EnterCriticalSection(&tall_CriticalSection);
	for (int d = 1; d < nrec && haeAvoimetThreadOn && FormSakkoKierr && FormSakkoKierr->Visible; d++) {
		kilptietue kilp;
		kilp.GETREC(d);
		if (kilp.kilpstatus != 0)
			continue;
		// Laps already skied come from the list of this window (Kierretyt,
		// LaskeKierrokset). The record has no room for a counter in the
		// individual competition: ampsakot holds LSAKKO characters only
		// (H-183, review of #126).
		Avoimet[d] = kilp.asakkolkm() - Kierretyt[d];
		}
	LeaveCriticalSection(&tall_CriticalSection);
}
//---------------------------------------------------------------------------
void TFormSakkoKierr::LaskeKierrokset(void)
{
/*
	memset(Kierretyt, 0, (maxrec+1)*sizeof(int));
	for (int r = 0; r < LBKirjatut->Count; r++) {
		int d, kno;
		wchar_t knost[6];
		if (LBKirjatut->Items->Strings[r].Length() > 15) {
			kno = _wtoi(LBKirjatut->Items->Strings[r].SubString(10,4).c_str());
			if ((d = getpos(kno)) > 0)
				Kierretyt[d]++;
			}
		}
*/
	// Laps skied per record from the lap log of this computer, which also
	// holds the laps entered through the REST API; so the count survives a
	// restart on this machine (H-183).
	std::vector<int> bibs;
	lapLogBibs(bibs);
	memset(Kierretyt, 0, (maxrec+1)*sizeof(int));
	for (size_t r = 0; r < bibs.size(); r++) {
		int d = getpos(bibs[r]);
		if (d > 0 && d <= maxrec)
			Kierretyt[d]++;
		}
}
//---------------------------------------------------------------------------
// Shows the lines of the lap log in LBKirjatut; the selection stays on the
// same line when it still exists, even if lines before it were removed
// through the REST API (review of #126), else on the same row.
void TFormSakkoKierr::NaytaKirjaukset(void)
{
	std::vector<std::wstring> lines;
	int sel = LBKirjatut->ItemIndex;
	std::wstring seltext;
	if (sel >= 0 && sel < LBKirjatut->Count)
		seltext = LBKirjatut->Items->Strings[sel].c_str();
	lapLogLines(lines, NaytettyVersio);
	LBKirjatut->Items->BeginUpdate();
	LBKirjatut->Items->Clear();
	for (size_t r = 0; r < lines.size(); r++)
		LBKirjatut->Items->Add(lines[r].c_str());
	LBKirjatut->Items->EndUpdate();
	if (!seltext.empty() && !(sel < (int)lines.size() && lines[sel] == seltext)) {
		for (int r = (int)lines.size() - 1; r >= 0; r--)
			if (lines[r] == seltext) {
				sel = r;
				break;
				}
		}
	if (sel >= LBKirjatut->Count)
		sel = LBKirjatut->Count - 1;
	LBKirjatut->ItemIndex = sel;
}
//---------------------------------------------------------------------------
void __fastcall TFormSakkoKierr::EdtKirjausKeyPress(TObject *Sender, System::WideChar &Key)
{
	if (Key == L'\r') {
		int kno, d;
		Key = 0;
		kno = _wtoi(EdtKirjaus->Text.c_str());
		if ((d = getpos(kno)) > 0) {
			kilptietue kilp;
			wchar_t st[40];

			// Only the name is read; the lap goes to the lap log of this
			// computer (H-183), which LaskeKierrokset counts.
			EnterCriticalSection(&tall_CriticalSection);
			kilp.GETREC(d);
			LeaveCriticalSection(&tall_CriticalSection);
			if (lapLogAdd(kno, 1, kilp.nimi(st, 30, false)) == -2)
				lapLogNotSaved();
			NaytaKirjaukset();
			LBKirjatut->ItemIndex = LBKirjatut->Count-1;
			LaskeKierrokset();
			LaskeAvoimet();
			if (memcmp(Avoimet, EdAvoimet, (maxrec+1)*sizeof(int))) {
				PaivitaAvoimet();
				}
			EdtKirjaus->Text = L"";
			}
		}
}
//---------------------------------------------------------------------------
void __fastcall TFormSakkoKierr::FormCreate(TObject *Sender)
{
	wcscpy(KierrFlName, L"SakkoKierr.txt");
//	Kierretyt = new int[maxrec+1];
	Kierretyt = new int[maxrec+1];
	Avoimet = new int[maxrec+1];
	EdAvoimet = new int[maxrec+1];
//	memset(Kierretyt, 0, (maxrec+1)*sizeof(int));
	memset(Kierretyt, 0, (maxrec+1)*sizeof(int));
	memset(Avoimet, 0, (maxrec+1)*sizeof(int));
	memset(EdAvoimet, 0, (maxrec+1)*sizeof(int));
	SGAvoimet->ColWidths[0] = 40 * Screen->PixelsPerInch / 96;
	SGAvoimet->ColWidths[1] = 140 * Screen->PixelsPerInch / 96;
	SGAvoimet->ColWidths[2] = 40 * Screen->PixelsPerInch / 96;
	haeAvoimetThreadOn = true;
	_beginthread(HaeAvoimetTh, 8192, 0);
	InitializeCriticalSection(&sakkoKierrCriticalSection);
}
//---------------------------------------------------------------------------
void __fastcall TFormSakkoKierr::FormDestroy(TObject *Sender)
{
	haeAvoimetThreadOn = false;
	Sleep(1500);
	if (KierrFile)
		delete KierrFile;
	DeleteCriticalSection(&sakkoKierrCriticalSection);
	delete[] EdAvoimet;
	delete[] Avoimet;
//	delete[] Kierretyt;
	delete[] Kierretyt;
}
//---------------------------------------------------------------------------
void __fastcall TFormSakkoKierr::FormShow(TObject *Sender)
{
	// The lap log (lapLog*) reads SakkoKierr.txt once and keeps the laps
	// of earlier sessions; it replaces the file handle KierrFile of the
	// window (H-183, REST batch 7).
	NaytaKirjaukset();
	LaskeKierrokset();
	LaskeAvoimet();
}
//---------------------------------------------------------------------------
void __fastcall TFormSakkoKierr::FormResize(TObject *Sender)
{
	SGAvoimet->Height = ClientHeight - SGAvoimet->Top - 6 * Screen->PixelsPerInch / 96;
	BtnPeruuta->Top = ClientHeight - BtnPeruuta->Height - 6 * Screen->PixelsPerInch / 96;
	EdtKirjaus->Top = BtnPeruuta->Top;
	Label3->Top = EdtKirjaus->Top - 17 * Screen->PixelsPerInch / 96;
	LBKirjatut->Height = Label3->Top - LBKirjatut->Top - 6 * Screen->PixelsPerInch / 96;
}
//---------------------------------------------------------------------------

void __fastcall TFormSakkoKierr::BtnPeruutaClick(TObject *Sender)
{
	// No selected row: nothing to cancel (H-183).
	if (LBKirjatut->ItemIndex >= 0 &&
		LBKirjatut->Items->Strings[LBKirjatut->ItemIndex].Length() > 15) {
		// The rows of the list are the lines of the lap log in the same
		// order (NaytaKirjaukset); the lap comes off the count when
		// LaskeKierrokset below reads the log (H-183). The text of the row
		// decides which line goes, not only its position.
		if (lapLogRemoveLine(LBKirjatut->ItemIndex,
			LBKirjatut->Items->Strings[LBKirjatut->ItemIndex].c_str()) < 0)
			lapLogNotSaved();
		}
	NaytaKirjaukset();
	LaskeKierrokset();
	LaskeAvoimet();
}
//---------------------------------------------------------------------------

MESSAGE void __fastcall TFormSakkoKierr::HaeAvoimetHandler(TMyMessage &msg)
{
	if (!FormSakkoKierr->Visible)
		return;
	// Laps entered through the REST API since the list was shown.
	if (lapLogVersion() != NaytettyVersio) {
		NaytaKirjaukset();
		LaskeKierrokset();
		}
	LaskeAvoimet();
	if (memcmp(Avoimet, EdAvoimet, (maxrec+1)*sizeof(int))) {
		PaivitaAvoimet();
		}
}
//---------------------------------------------------------------------------

void HaeAvoimetTh(LPVOID lpCn)
	{
	while (taustaon && !vaiheenvaihto && haeAvoimetThreadOn) {
		Sleep(1000);
		SendMessage(FormSakkoKierr->Handle, WM_MYHAEAVOIMET, 0, 0);
		}
}
//---------------------------------------------------------------------------

