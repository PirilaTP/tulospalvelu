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

#ifndef UnitSakkoKierrH
#define UnitSakkoKierrH
//---------------------------------------------------------------------------
#include <System.Classes.hpp>
#include <Vcl.Controls.hpp>
#include <Vcl.StdCtrls.hpp>
#include <Vcl.Forms.hpp>
#include <Vcl.Grids.hpp>
#include <Vcl.Menus.hpp>
#include "HkDeclare.h"
#include <string>
#include <vector>

//---------------------------------------------------------------------------
class TFormSakkoKierr : public TForm
{
__published:	// IDE-managed Components
	TLabel *Label1;
	TLabel *Label2;
	TEdit *EdtKirjaus;
	TButton *BtnPeruuta;
	TLabel *Label3;
	TStringGrid *SGAvoimet;
	TMainMenu *MainMenu1;
	TMenuItem *iedosto1;
	TMenuItem *Poistakaikkimerkinnt1;
	TMenuItem *Vaihdatiedosto1;
	TMenuItem *Suljekaavake1;
	TListBox *LBKirjatut;
	void __fastcall Poistakaikkimerkinnt1Click(TObject *Sender);
	void __fastcall Vaihdatiedosto1Click(TObject *Sender);
	void __fastcall Suljekaavake1Click(TObject *Sender);
	void __fastcall EdtKirjausKeyPress(TObject *Sender, System::WideChar &Key);
	void __fastcall FormCreate(TObject *Sender);
	void __fastcall FormDestroy(TObject *Sender);
	void __fastcall FormShow(TObject *Sender);
	void __fastcall FormResize(TObject *Sender);
	void __fastcall BtnPeruutaClick(TObject *Sender);
private:	// User declarations
	MESSAGE void __fastcall HaeAvoimetHandler(TMyMessage &msg);

BEGIN_MESSAGE_MAP
	MESSAGE_HANDLER(WM_MYHAEAVOIMET, TMyMessage, HaeAvoimetHandler);
END_MESSAGE_MAP(TComponent)
	void LaskeKierrokset(void);
	void LaskeAvoimet(void);
	void PaivitaAvoimet(void);
	void NaytaKirjaukset(void);
	int NaytettyVersio;         // lapLogVersion() shown in LBKirjatut
	TextFl *KierrFile;
	wchar_t KierrFlName[200];
	int *Kierretyt;
	int *EdAvoimet;
	int *Avoimet;
public:		// User declarations
	__fastcall TFormSakkoKierr(TComponent* Owner);
   wchar_t Kohde[30];
};
//---------------------------------------------------------------------------
extern PACKAGE TFormSakkoKierr *FormSakkoKierr;
//---------------------------------------------------------------------------
// Penalty lap log of this computer, one file per stage (SakkoKierr.txt for
// stage 1, SakkoKierrN.txt for stage N): one line per lap skied,
// "hh.mm.ss bib name" (H-183). The functions use the current stage (k_pv).
// Shared by the penalty loop window and the REST API (Hk/HkRest.cpp,
// batch 7); thread safe. The window need not be open. The log is not sent
// to other computers. A change that cannot be stored in the file is not
// made (the file and the lines stay as before).
int lapLogCount(int kno);
// n > 0: n laps of kno; n < 0: takes the -n latest laps of kno off.
// Returns the count of kno after the change, -1 if there were fewer than
// -n laps, -2 if the log could not be stored (nothing is changed then).
int lapLogAdd(int kno, int n, const wchar_t *name);
// Bib of every line, in file order.
void lapLogBibs(std::vector<int> &bibs);
// Change counter: grows with every change.
int lapLogVersion(void);
void lapLogLines(std::vector<std::wstring> &lines, int &version);
// Removes the line at index if it has the text line, else the last line
// with that text. 1 removed, 0 there is none, -1 the log could not be stored.
int lapLogRemoveLine(int index, const wchar_t *line);
// False if the log could not be stored.
bool lapLogClear(void);
//---------------------------------------------------------------------------
#endif
