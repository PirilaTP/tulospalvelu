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

#include "UnitLuenta.h"
#include "UnitEmiTag.h"
#include "TpLaitteet.h"
//---------------------------------------------------------------------------
#pragma package(smart_init)
#pragma resource "*.dfm"
TFormLuenta *FormLuenta;

extern INT32 uusi_emit;
extern INT32 hylatty_emit;
extern INT32 peruttu_emit;
extern INT32 toistettu_emit;
extern int uusi_si_leimat;
extern bool luentaloki;
static FILE *testifl;
static wchar_t testiflnm[] = L"emitrek.lst";
extern luentatesti;

//---------------------------------------------------------------------------
__fastcall TFormLuenta::TFormLuenta(TComponent* Owner)
	: TForm(Owner)
{
	Scaled = false;
	if (Screen->PixelsPerInch != 96) {
		ScaleBy(Screen->PixelsPerInch, 96);
		}
	RGkoodi->Visible = kilpparam.kaksibadge != 0;
	RGkoodi->ItemIndex = 0;
}
//---------------------------------------------------------------------------
__fastcall TFormLuenta::~TFormLuenta(void)
{
	if (luentaFl)
		delete luentaFl;
}
//---------------------------------------------------------------------------
void __fastcall TFormLuenta::Nollaa(void)
{
	PeruValinta();
	uusi_emit = 0;
	NaytettyLeimat = -1;
	ViivakoodiVahvistuksessa = false;
	EdtBadge->Text = L"";
	EdtKilpno->Text = 0;
	EdtOsuus->Text = 0;
	EdtViivakoodi->Text = L"";
}
//---------------------------------------------------------------------------
// No runner is selected any more: a card read now is in the wrong phase. The entry
// fields and a card already read are kept.
void __fastcall TFormLuenta::PeruValinta(void)
{
	int style;

	OdottaaKorttia = false;
	MemoMsg->Visible = false;
	DKilp = 0;
	Kilpno = 0;
	Osuus = -1;
	EdtJoukkue->Text = L"";
	for (int os = 1; os < DG1->RowCount; os++) {
		style = 0;
		Cells[0][os].text = UnicodeString(os)+L". osuus";
		Cells[1][os].text = L"";
		Cells[2][os].text = L"";
		Cells[3][os].text = L"";
		Cells[4][os].text = L"";
		for (int c = 0; c < 5; c++)
			Cells[c][os+1].style = style;
		}
	DG1->Refresh();
}
//---------------------------------------------------------------------------
// The waiting card is given up: remember it, so that a dropped repeat can be reported
static void MuistaPeruttuKortti(void)
{
	if (uusi_emit)
		peruttu_emit = uusi_emit;
}
//---------------------------------------------------------------------------
// A card read before the runner was selected is never saved: it could belong to
// another runner than the one selected next. A cancelled card, Emit or SportIdent, is
// skipped as a repeat of the same reading (ed_em in tall_emit) until the reader has read
// another card, so a card left on the reader does not go to the next runner.
void __fastcall TFormLuenta::NaytaVaaraVaihe(void)
{
	EdtMsg->Text = L"Kortti luettu väärässä vaiheessa";
	EdtMsg->Color = clFuchsia;
	MemoMsg->Text = L"Kortti " + UnicodeString(uusi_emit) + L" luettiin ennen kilpailijan valintaa. "
		L"Paina Esc. Lukija ottaa saman kortin uudelleen vasta, kun välillä on luettu toinen kortti.";
	MemoMsg->Color = clFuchsia;
	MemoMsg->Visible = true;
}
//---------------------------------------------------------------------------
// Palauttaa true, jos edellisen kilpailijan luettu Emit-kortti odottaa vielä
// vahvistusta. Huomauttaa käyttäjälle, palauttaa kenttään odottavan kilpailijan
// numeron ja osuuden ja siirtää kohdistuksen vahvistuskenttään.
bool __fastcall TFormLuenta::EdellinenVahvistamatta(void)
{
	if (!uusi_emit)
		return(false);
	if (!OdottaaKorttia) {
		NaytaVaaraVaihe();
		Application->MessageBoxW(L"Kortti luettu väärässä vaiheessa. Peruuta se ensin (Esc).",
			L"Poikkeama", MB_OK);
		EdtViivakoodi->Text = L"";
		FocusControl(EdtVahvistus);
		return(true);
		}
	Application->MessageBoxW(L"Edellisen kilpailijan Emit-kortti on vielä tallentamatta. Tallenna tai peruuta se ensin.",
		L"Poikkeama", MB_OK);
	EdtViivakoodi->Text = L"";
	if (DKilp > 0 && Osuus >= 0) {
		EdtKilpno->Text = Kilpno;
		EdtOsuus->Text = wosuuskoodi(Kilp.sarja, Osuus, 0, 0);
		}
	FocusControl(EdtVahvistus);
	return(true);
}
//---------------------------------------------------------------------------
luentaIkkParamClass::luentaIkkParamClass(void)
{
	memset(this, 0, sizeof(luentaIkkParamClass));
}
//---------------------------------------------------------------------------
void luentaIkkParamClass::operator=(luentaIkkParamClass& ikkPar)
{
	memcpy(this, &ikkPar, sizeof(luentaIkkParamClass));
}
//---------------------------------------------------------------------------
void TFormLuenta::haeParams(void)
{
	IkkParam.Tunnistus = RGTunnistus->ItemIndex;
	IkkParam.Koodi = RGkoodi->ItemIndex;
	IkkParam.Huomautaohitetusta = Huomautaohitetusta->Checked;
	IkkParam.Huomautasuljetusta = Huomautasuljetusta->Checked;
	IkkParam.EhdOsuus = CBEhdOsuus->Checked;
	IkkParam.EiHuomautaNollaamattomasta = !Huomautanollaamattomasta->Checked;
}
//---------------------------------------------------------------------------

int TFormLuenta::applyParams(void)
{
	RGTunnistus->ItemIndex = IkkParam.Tunnistus;
	RGkoodi->ItemIndex = IkkParam.Koodi;
	Huomautaohitetusta->Checked = IkkParam.Huomautaohitetusta;
	Huomautasuljetusta->Checked = IkkParam.Huomautasuljetusta;
	CBEhdOsuus->Checked = IkkParam.EhdOsuus;
	Huomautanollaamattomasta->Checked = !IkkParam.EiHuomautaNollaamattomasta;
	return(0);
}
//---------------------------------------------------------------------------
int __fastcall TFormLuenta::NaytaJoukkue(void)
{
	wchar_t st[80];
	int style, ret = 0;
	bool huomautettu = false;

	OdottaaKorttia = false;
	MemoMsg->Visible = false;
	Kilp.getrec(DKilp);
	if (Osuus >= Sarjat[Kilp.sarja].osuusluku) {
		PeruValinta();
		EdtMsg->Text = L"Numero tai osuus virheellinen";
		EdtMsg->Color = clFuchsia;
		return(1);
		}
	EdtJoukkue->Text = Kilp.Joukkue(st, 60);
	EdtKilpno->Text = Kilpno;
	EdtOsuus->Text = wosuuskoodi(Kilp.sarja, Osuus, 0, 0);
	DG1->RowCount = Sarjat[Kilp.sarja].osuusluku+1;
	DG1->FixedRows = 0;
	for (int os = 0; os < Sarjat[Kilp.sarja].osuusluku; os++) {
		style = 0;
		Cells[0][os+1].text = UnicodeString("Osuus ") + wosuuskoodi(Kilp.sarja, os, 0, 0);
		Cells[1][os+1].text = Kilp.Nimi(st, kilpparam.lnimi, os, -1);
		Cells[2][os+1].text = Kilp.ostiet[os].badge[RGkoodi->ItemIndex];
		Cells[3][os+1].text = aikatowstr_cols_n(st, Kilp.Maali(os, 0), t0, 0, 8);
		Cells[4][os+1].text = Kilp.TarkStr(os, true);
		if (os == Osuus) {
			style = ((Kilp.wTark(os, false) == L'-' && Kilp.ostiet[os].badge[RGkoodi->ItemIndex] == 0 &&
				Kilp.Maali(os, 0) == TMAALI0) ? 1 : 2);
			if (!huomautettu && Huomautasuljetusta->Checked && Kilp.wTark(os, 1) != L'-') {
				if (Application->MessageBoxW(L"Joukkue suljettu tai kilpailijalla tarkastusmerkintä. Kirjataanko silti",
					L"Poikkeama", MB_YESNO) != IDYES)
					ret = 1;
				huomautettu = true;
				}
			}
		if (!huomautettu && Huomautaohitetusta->Checked && Kilp.yOsuus(os) < Kilp.yOsuus(Osuus) &&
			Kilp.ostiet[os].badge[RGkoodi->ItemIndex] == 0) {
			if (Application->MessageBoxW(SIsana(L"Aiemmalla osuudella ei emit-koodia. Kirjataanko silti").c_str(),
				L"Poikkeama", MB_YESNO) != IDYES)
				ret = 1;
			huomautettu = true;
			}
		for (int c = 0; c < 5; c++)
			Cells[c][os+1].style = style;
		}
	DG1->Refresh();
	// Answered No, or a card was read while the question was open: nobody is selected
	if (ret || uusi_emit) {
		PeruValinta();
		EdtKilpno->Text = 0;
		EdtOsuus->Text = 0;
		if (uusi_emit)
			NaytaVaaraVaihe();
		else {
			EdtMsg->Text = L"Kilpailijaa ei valittu";
			EdtMsg->Color = clYellow;
			}
		return(1);
		}
	UnicodeString huom;
	// Valitulla osuudella on jo Emit-koodi: uusi kortti korvaisi sen
	if (Kilp.ostiet[Osuus].badge[RGkoodi->ItemIndex] != 0)
		huom = L"  Osuudella on jo Emit-koodi " + UnicodeString(Kilp.ostiet[Osuus].badge[RGkoodi->ItemIndex]) +
			L". Uusi kortti korvaa sen.  ";
	if (toupper(Kilp.ostiet[Osuus].seuranta) == 'G') {
		if (huom.Length() > 0)
			huom += L"\r\n";
		huom += L"  Kilpailija osallisena GPS-seurantaan. Lähetin haettava.  ";
		}
	if (huom.Length() > 0) {
		MemoMsg->Text = huom;
		MemoMsg->Color = clYellow;
		MemoMsg->Visible = true;
		}
	OdottaaKorttia = true;
	return(0);
}
//---------------------------------------------------------------------------
// Message for the selected runner: asks for the card, or reports the card that waits
void __fastcall TFormLuenta::NaytaKorttiViesti(void)
{
	if (!uusi_emit) {
		EdtMsg->Text = IsSportidentInUse() ? L"Lue SPORTident" : L"Lue Emit-kortti";
		EdtMsg->Color = clLime;
		return;
		}
	NaytettyLeimat = uusi_si_leimat;
	if (NaytettyLeimat >= 0 && Huomautanollaamattomasta->Checked) {
		EdtMsg->Text = NaytettyLeimat > 0 ?
			L"Kortti nollaamatta (" + UnicodeString(NaytettyLeimat) + L" leimaa)!" :
			UnicodeString(L"Kortti nollaamatta (maaliaika)!");
		EdtMsg->Color = clYellow;
		}
	else {
		EdtMsg->Text = L"Kortti luettu. Tallenna tai peruuta";
		EdtMsg->Color = clWindow;
		}
	TarkKoodi(uusi_emit);
}
//---------------------------------------------------------------------------
void __fastcall TFormLuenta::DG1DrawCell(TObject *Sender, int ACol, int ARow, TRect &Rect,
		  TGridDrawState State)
{
   Graphics::TBitmap *pBitmap = new Graphics::TBitmap();
   TRect Rect1;
   pBitmap->Width = Rect.Width();
   pBitmap->Height = Rect.Height();
   Rect1.Left = 0;
   Rect1.Top = 0;
   Rect1.Right = pBitmap->Width;
   Rect1.Bottom = pBitmap->Height;
   if (ARow == 0)
	  pBitmap->Canvas->Brush->Color = clBtnFace;
	else {
		switch (Cells[ACol][ARow].style) {
			case 0:
				pBitmap->Canvas->Brush->Color = clWindow;
				break;
			case 1:
				pBitmap->Canvas->Brush->Color = clYellow;
				break;
			case 2:
				pBitmap->Canvas->Brush->Color = clFuchsia;
				break;
			}
		pBitmap->Canvas->Font->Style = TFontStyles();
		}
   pBitmap->Canvas->FillRect(Rect1);
   pBitmap->Canvas->Font->Size = 10;
   pBitmap->Canvas->TextOut(1,1,Cells[ACol][ARow].text);
   DG1->Canvas->Draw(Rect.Left, Rect.Top, pBitmap);
   delete pBitmap;
}
//---------------------------------------------------------------------------
void __fastcall TFormLuenta::EdtViivakoodiKeyPress(TObject *Sender, System::WideChar &Key)
{
	int alios = 0, yos = 0, srj = -1;

	if (Key == L'\r') {
		if (EdellinenVahvistamatta()) {
			Key = 0;
			return;
			}
		PeruValinta();
		if (EdtViivakoodi->Text.Length() > 2 && wcswcind(EdtViivakoodi->Text.c_str()[0], L"*%") >= 0) {
			wchar_t st[20];
			wcsncpy(st, EdtViivakoodi->Text.c_str(), 19);
			st[19] = 0;
			Osuus = -1;
			Kilpno = 0;
			if (st[0] == L'*') {
				wchar_t *p;
				for (p = st+wcslen(st)-1; p > st + 1; p--) {
					if (*p >= L'A')
						alios = towupper(*p) - L'A';
					if (*p > L'0' && *p <= L'9') {
						yos = *p - L'1';
						*p = 0;
						break;
						}
					}
				Osuus = _wtoi(st+wcslen(st)-1) - 1;
				st[wcslen(st)-1] = 0;
				Kilpno = _wtoi(st+1);
				}
			else if (wcslen(st) > 5) {
				if (st[wcslen(st)-1] >= L'A')
					alios = towupper(st[wcslen(st)-1]) - L'A';
				yos = _wtoi(st+5) - 1;
				st[5] = 0;
				Kilpno = _wtoi(st+1);
				}
			Osuus = yos;
			if (kilpparam.maxnosuus > 1 && (DKilp = getpos(Kilpno)) > 0) {
				kilptietue kilp;
				kilp.getrec(DKilp);
				srj = kilp.sarja;
				if (yos < Sarjat[srj].ntosuus)
					Osuus = Sarjat[srj].aosuus[yos] + 1 + alios;
				}
			if (Osuus >= 0 && Osuus < kilpparam.osuusluku && (DKilp = getpos(Kilpno)) > 0) {
				if (!NaytaJoukkue()) {
					Key = 0;
					NaytaKorttiViesti();
					FocusControl(EdtVahvistus);
					}
				else
					Key = 1;
				}
			else
				Key = ESC;
			}
		else
			Key = ESC;
		if (Key == ESC) {
			EdtMsg->Text = L"Viivakoodi virheellinen";
			EdtMsg->Color = clFuchsia;
			}
		}
	if (Key == ESC || Key == 1) {
		EdtViivakoodi->Text = L"";
		Key = 0;
		}
}
//---------------------------------------------------------------------------
void __fastcall TFormLuenta::RGTunnistusClick(TObject *Sender)
{
	EdtViivakoodi->Enabled = RGTunnistus->ItemIndex == 0;
	EdtViivakoodi->TabStop = EdtViivakoodi->Enabled;
	EdtViivakoodi->Color = EdtViivakoodi->Enabled ? clWindow : clBtnFace;
	EdtKilpno->TabStop = !EdtViivakoodi->Enabled;
	EdtOsuus->TabStop = !EdtViivakoodi->Enabled;
	EdtKilpno->ReadOnly = EdtViivakoodi->Enabled;
	EdtOsuus->ReadOnly = EdtViivakoodi->Enabled;
	CBEhdOsuus->Visible = !EdtViivakoodi->Enabled;
}
//---------------------------------------------------------------------------
void __fastcall TFormLuenta::FormCreate(TObject *Sender)
{
	wchar_t flname[] = L"luentaloki.txt";

	Cells[0][0].text = L"Osuus";
	Cells[1][0].text = L"Nimi";
	Cells[2][0].text = L"Badge";
	Cells[3][0].text = L"Maali";
	Cells[4][0].text = L"Tark";
	DG1->ColWidths[1] = 160 * Screen->PixelsPerInch / 96;
	DG1->ColWidths[3] = 70 * Screen->PixelsPerInch / 96;
	SG1->Cells[0][0] = L"Badge";
	SG1->Cells[1][0] = L"Joukkue";
	SG1->Cells[2][0] = L"Osuus";
	if (luentaloki) {
		if (!luentaFl) {
			luentaFl = new TextFl(flname, L"a");
			}
		if (luentaFl && !luentaFl->IsOpen()) {
			delete luentaFl;
			luentaFl = NULL;
			}
		}
}
//---------------------------------------------------------------------------
void __fastcall TFormLuenta::EdtVahvistusKeyPress(TObject *Sender, System::WideChar &Key)

{
	// Viivakoodi luettu hyväksymiskenttään (alkaa merkillä % tai *): ohitetaan
	// koodin loput merkit ja huomautetaan vasta koodin päättävällä Enterillä.
	// Näin Enter ei tallenna edellisen kilpailijan tietoja eikä sulje huomautusta.
	if (Key == L'%' || Key == L'*')
		ViivakoodiVahvistuksessa = true;
	else if (ViivakoodiVahvistuksessa && Key != ESC) {
		if (Key == L'\r') {
			ViivakoodiVahvistuksessa = false;
			// Ilman odottavaa korttia ei tehdä mitään: viivakoodi hylätään, mutta kilpailija
			// säilyy. Modaalinen ikkuna sulkeutuisi lukijan loppumerkkiin.
			EdellinenVahvistamatta();
			}
		}
	else {
		ViivakoodiVahvistuksessa = false;
		if (Key == L'\r') {
			BtnTallennaClick(Sender);
			}
		if (Key == ESC) {
			BtnPeruutaClick(Sender);
			}
		}
	Key = 0;
}
//---------------------------------------------------------------------------
void __fastcall TFormLuenta::FormResize(TObject *Sender)
{
	DG1->Height = ClientHeight - DG1->Top - 4 * Screen->PixelsPerInch / 96;
	SG1->Height = ClientHeight - SG1->Top - 4 * Screen->PixelsPerInch / 96;
}
//---------------------------------------------------------------------------
int __fastcall TFormLuenta::TarkKoodi(int badge)
{
	int kno, ibdg;
	// Edellisen kortin virheilmoitus ei saa jääd näkyviin uuden kortin luvun jälkeen
	if (MemoMsg->Visible && MemoMsg->Color == clFuchsia)
		MemoMsg->Visible = false;
	if (ViallinenEmit200(badge)) {
		MemoMsg->Text = SIsana(L"Viallinen Emit-kortti (koodi 200). Kortti on vaihdettava. Paina Esc.");
		MemoMsg->Color = clFuchsia;
		MemoMsg->Visible = true;
		FocusControl(EdtVahvistus);
		}
	ibdg = RGkoodi->ItemIndex;
	if ((kno = bdg2kno(badge, &ibdg)) > 0) {
		int d, vap = 0, os;
		kilptietue kilp;

		d = getpos(kno);
		EnterCriticalSection(&tall_CriticalSection);
		kilp.getrec(d);
		if (kno == Kilpno && Osuus >= 0 && badge == kilp.ostiet[Osuus].badge[ibdg]) {
			MemoMsg->Text = L"Kortti jo luettu samalle kilpailijalle. Ei muutettavaa. Paina Esc.";
			MemoMsg->Color = clFuchsia;
			MemoMsg->Visible = true;
			FocusControl(EdtVahvistus);
			vap = 1;
			}
		else {
			for (os = 0; os < Sarjat[kilp.sarja].osuusluku; os++) {
				if (badge == kilp.ostiet[os].badge[ibdg]) {
					if (wcswcind(kilp.wTark(os, false), L"HKEP") >= 0) {
						kilp.ostiet[os].badge[ibdg] = haeVapaaKoodi(badge);
						kilp.Tallenna(d, 0, 0, 0, 0);
						vap = 1;
						}
					else
						vap = 0;
					break;
					}
				}
			}
		LeaveCriticalSection(&tall_CriticalSection);
		if (!vap) {
			MemoMsg->Text = L"Kortti on varattuna joukkueen " + UnicodeString(kno) + L" osuudelle " +
				UnicodeString(os+1) + L". Kortti on vaihdettava. Paina Esc.";
			MemoMsg->Color = clFuchsia;
			MemoMsg->Visible = true;
			FocusControl(EdtVahvistus);
			}
		}
	return(0);
}
//---------------------------------------------------------------------------

MESSAGE void __fastcall TFormLuenta::NewCardHandler(TMyMessage &msg)
{
	wchar_t *ctx = NULL;
	if (hylatty_emit) {
		INT32 hylatty = hylatty_emit;
		hylatty_emit = 0;
		MemoMsg->Text = L"Kortti " + UnicodeString(hylatty) + L" luettiin ennen edellisen kortin tallentamista. "
			L"Uutta korttia ei otettu. Tallenna tai peruuta (Esc) edellinen kortti ensin.";
		MemoMsg->Color = clFuchsia;
		MemoMsg->Visible = true;
		if (luentaFl) {
			swprintf(lokiLine, L"%s\tKortti hylätty\t%4d-%d\tEmit\t%d\n", wkello(),
				Kilpno, Osuus + 1, hylatty);
			luentaFl->WriteLine(lokiLine);
			}
		}
	if (toistettu_emit) {
		toistettu_emit = 0;
		// Reported only when a selected runner's card is expected
		if (!uusi_emit && OdottaaKorttia) {
			EdtMsg->Text = L"Sama kortti, lue ensin toinen";
			EdtMsg->Color = clFuchsia;
			}
		}
	if (uusi_emit && (uusi_emit != _wtoi(EdtBadge->Text.c_str()) || uusi_si_leimat != NaytettyLeimat)) {
		if (luentatesti) {
			if (testifl) {
				if (feof(testifl)) {
					Application->MessageBoxW(L"Tiedosto emitrek.lst käsitelty", L"Valmis", MB_OK);
					fclose(testifl);
					testifl = NULL;
					return;
					}
				do {
					wchar_t *p, ln[100] = L"";
					int kno = 0, os = 0, bdg = 0, d;
					fgetws(ln, 99, testifl);
					if (wcslen(ln) > 5) {
						p = wcstok(ln, L",;\t\n", &ctx);
						if (p) {
							kno = _wtoi(p);
							p = wcstok(NULL, L",;\t\n", &ctx);
							}
						if (p) {
							os = _wtoi(p);
							p = wcstok(NULL, L",;\t\n", &ctx);
							}
						if (p) {
							bdg = _wtoi(p);
							}
						if (bdg == uusi_emit && os > 0 && (d = getpos(kno)) > 0) {
							kilptietue kilp;
							EnterCriticalSection(&tall_CriticalSection);
							kilp.getrec(d);
							if (os <= Sarjat[kilp.sarja].osuusluku) {
								kilp.ostiet[os-1].badge[0] = uusi_emit;
								kilp.Tallenna(d, 0, 0, 0, 0);
								}
							LeaveCriticalSection(&tall_CriticalSection);
							if (os <= Sarjat[kilp.sarja].osuusluku) {
								SG1->RowCount++;
								SG1->Row = SG1->RowCount-2;
								SG1->Cells[0][SG1->Row] = uusi_emit;
								SG1->Cells[1][SG1->Row] = kno;
								SG1->Cells[2][SG1->Row] = os;
								}
							break;
							}
						}
					} while(!feof(testifl));
				}
			}
		EdtBadge->Text = uusi_emit;
		NaytettyLeimat = uusi_si_leimat;
		if (luentatesti)
			TarkKoodi(uusi_emit);
		else if (OdottaaKorttia)
			NaytaKorttiViesti();
		else {
			// TarkKoodi is not called: it can release the card from its earlier user
			NaytaVaaraVaihe();
			if (luentaFl) {
				swprintf(lokiLine, L"%s\tVäärä vaihe\t%4d-%d\tEmit\t%d\n", wkello(),
					Kilpno, Osuus + 1, uusi_emit);
				luentaFl->WriteLine(lokiLine);
				}
			}
		}
}
//---------------------------------------------------------------------------

void __fastcall TFormLuenta::HaeUusiTietue(void)
{
	SendMessage(Handle,WM_MYMSGNEWCARD,0,0);
}
//---------------------------------------------------------------------------

void __fastcall TFormLuenta::EdtVahvistusEnter(TObject *Sender)
{
	ViivakoodiVahvistuksessa = false;
	EdtVahvistus->Color = clYellow;
}
//---------------------------------------------------------------------------
void __fastcall TFormLuenta::EdtVahvistusExit(TObject *Sender)
{
	EdtVahvistus->Color = clBtnFace;
}
//---------------------------------------------------------------------------
void __fastcall TFormLuenta::EdtKilpnoKeyPress(TObject *Sender, System::WideChar &Key)

{
	if (Key == L'\r' || Key == L'\t') {
		if (EdellinenVahvistamatta()) {
			Key = 0;
			return;
			}
		// The earlier runner is not selected while the next one is being entered
		PeruValinta();
		if (EdtKilpno->Text.Length() > 0 && (Kilpno = _wtoi(EdtKilpno->Text.c_str())) > 0 &&
			(DKilp = getpos(Kilpno)) > 0)
			{
			if (CBEhdOsuus->Checked) {
				int os;
				kilptietue kilp;
				kilp.getrec(DKilp);
				for (os = 0; os < Sarjat[kilp.sarja].osuusluku-1; os++)
					if (kilp.ostiet[os].badge[0] == 0)
						break;
				EdtOsuus->Text = os+1;
				}
			EdtMsg->Text = L"Anna osuus";
			FocusControl(EdtOsuus);
			EdtMsg->Color = clAqua;
			}
		else {
			DKilp = 0;
			EdtMsg->Text = L"Numero virheellinen";
			EdtMsg->Color = clFuchsia;
			}
		Key = 0;
		}
}
//---------------------------------------------------------------------------
void __fastcall TFormLuenta::EdtOsuusKeyPress(TObject *Sender, System::WideChar &Key)
{
	if (Key == L'\r') {
		if (EdellinenVahvistamatta()) {
			Key = 0;
			return;
			}
		// The earlier runner is not selected while the next one is being entered
		PeruValinta();
		if (EdtKilpno->Text.Length() > 0 && (Kilpno = _wtoi(EdtKilpno->Text.c_str())) > 0 &&
			(DKilp = getpos(Kilpno)) > 0 && EdtOsuus->Text.Length() > 0  &&
			(Osuus = tulkOsuuskoodi(sarjaKno(Kilpno), EdtOsuus->Text.c_str())) >= 0 && Osuus < kilpparam.osuusluku) {
			if (!NaytaJoukkue()) {
				NaytaKorttiViesti();
				FocusControl(EdtVahvistus);
            	}
			else
				FocusControl(uusi_emit ? EdtVahvistus : EdtKilpno);
			}
		else {
			EdtMsg->Text = L"Numero tai osuus virheellinen";
			EdtMsg->Color = clFuchsia;
			}
		Key = 0;
		}
	if (Key == ESC) {
		Key = 0;
		MuistaPeruttuKortti();
		Nollaa();
		FocusControl(EdtKilpno);
		}
}
//---------------------------------------------------------------------------
void __fastcall TFormLuenta::BtnTallennaClick(TObject *Sender)
{
	if (!uusi_emit) {
		EdtMsg->Text = SIsana(L"Emitkoodi puuttuu, ei tallennettu");
		EdtMsg->Color = clYellow;
		if (luentaFl) {
			swprintf(lokiLine, L"%s\tTallennusyritys\t%4d-%d\tEmit\tpuuttuu\n", wkello(),
				Kilpno, Osuus + 1);
			luentaFl->WriteLine(lokiLine);
			}
		}
	else if (!OdottaaKorttia || DKilp <= 0 || Osuus < 0) {
		NaytaVaaraVaihe();
		FocusControl(EdtVahvistus);
		return;
		}
	// The number or the leg was edited after the selection: the card would be saved
	// to another runner than the one shown in the fields
	else if (_wtoi(EdtKilpno->Text.c_str()) != Kilpno ||
		EdtOsuus->Text != UnicodeString(wosuuskoodi(Kilp.sarja, Osuus, 0, 0))) {
		EdtKilpno->Text = Kilpno;
		EdtOsuus->Text = wosuuskoodi(Kilp.sarja, Osuus, 0, 0);
		EdtMsg->Text = L"Ei tallennettu. Tarkista numero ja osuus";
		EdtMsg->Color = clFuchsia;
		FocusControl(EdtVahvistus);
		return;
		}
	else {
		kilptietue tkilp;
		INT32 vanha;

		// Osuudella on jo eri Emit-koodi: vahvistetaan korvaus ennen tallennusta
		tkilp.getrec(DKilp);
		vanha = tkilp.ostiet[Osuus].badge[RGkoodi->ItemIndex];
		if (vanha != 0 && vanha != uusi_emit &&
			Application->MessageBoxW((UnicodeString(L"Osuudella on jo Emit-koodi ") + UnicodeString(vanha) +
				L". Korvataanko se koodilla " + UnicodeString(uusi_emit) + L"?").c_str(),
				L"Poikkeama", MB_YESNO) != IDYES) {
			if (luentaFl) {
				swprintf(lokiLine, L"%s\tKorvaus peruttu\t%4d-%d\tEmit\t%d\n", wkello(),
					Kilpno, Osuus + 1, uusi_emit);
				luentaFl->WriteLine(lokiLine);
				}
			EdtMsg->Text = L"Ei tallennettu. Tallenna tai peruuta";
			EdtMsg->Color = clYellow;
			FocusControl(EdtVahvistus);
			return;
			}
		EnterCriticalSection(&tall_CriticalSection);
		Kilp.getrec(DKilp);
		Kilp.ostiet[Osuus].badge[RGkoodi->ItemIndex] = uusi_emit;
		Kilp.Tallenna(DKilp, 0, 0, 0, 0);
		LeaveCriticalSection(&tall_CriticalSection);
		SG1->RowCount++;
		SG1->Row = SG1->RowCount-2;
		SG1->Cells[0][SG1->Row] = uusi_emit;
		SG1->Cells[1][SG1->Row] = Kilp.kilpno;
		SG1->Cells[2][SG1->Row] = wosuuskoodi(Kilp.sarja, Osuus, 0, 0);
		if (luentaFl) {
			swprintf(lokiLine, L"%s\tTallennus\t%4d-%d\tEmit\t%d\n", wkello(),
				Kilp.kilpno, Osuus + 1, uusi_emit);
			luentaFl->WriteLine(lokiLine);
			luentaFl->Flush();
			}
		if (RGTunnistus->ItemIndex == 0) {
			EdtMsg->Text = L"Tallennettu. Lue seuraava viivakoodi";
			}
		else {
			EdtMsg->Text = L"Tallennettu. Syötä seuraava numero";
			}
		EdtMsg->Color = clAqua;
		Nollaa();
		}
	if (RGTunnistus->ItemIndex == 0)
		FocusControl(EdtViivakoodi);
	else
		FocusControl(EdtKilpno);
}
//---------------------------------------------------------------------------
void __fastcall TFormLuenta::BtnPeruutaClick(TObject *Sender)
{
	if (luentaFl) {
		swprintf(lokiLine, L"%s\tPeruutus\t%4d-%d\tEmit\t%d\n", wkello(),
			Kilpno, Osuus + 1, uusi_emit);
		luentaFl->WriteLine(lokiLine);
		}
	if (RGTunnistus->ItemIndex == 0) {
		EdtMsg->Text = L"Peruutettu. Lue seuraava viivakoodi";
		}
	else {
		EdtMsg->Text = L"Peruutettu. Syötä seuraava numero";
		}
	EdtMsg->Color = clAqua;
	MuistaPeruttuKortti();
	Nollaa();
	// the warning of the cancelled card goes with it
	if (MemoMsg->Visible && MemoMsg->Color == clFuchsia)
		MemoMsg->Visible = false;
	if (RGTunnistus->ItemIndex == 0)
		FocusControl(EdtViivakoodi);
	else
		FocusControl(EdtKilpno);
}
//---------------------------------------------------------------------------
void __fastcall TFormLuenta::FormShow(TObject *Sender)
{
	// only SportIdent cards can be checked for old punches
	Huomautanollaamattomasta->Visible = IsSportidentInUse();
	if (luentatesti) {
		if (testifl == NULL)
			testifl = _wfopen(testiflnm, L"rt");
		if (testifl == NULL)
			Application->MessageBoxW(L"Tiedoston emitrek.lst avaaminen ei onnistunut", L"Virhe", MB_OK);
		else
			EdtMsg->Text = SIsana(L"Testi odottaa Emit-koodeja");
		return;
	}
	EdtMsg->Text = L"Lue viivakoodi tai syötä joukkueen numero";
	EdtMsg->Color = clAqua;
	MuistaPeruttuKortti();
	Nollaa();
}
//---------------------------------------------------------------------------

void __fastcall TFormLuenta::HuomautaohitetustaClick(TObject *Sender)
{
	Huomautaohitetusta->Checked = !Huomautaohitetusta->Checked;
}
//---------------------------------------------------------------------------

void __fastcall TFormLuenta::HuomautasuljetustaClick(TObject *Sender)
{
	Huomautasuljetusta->Checked = !Huomautasuljetusta->Checked;
}
//---------------------------------------------------------------------------

void __fastcall TFormLuenta::HuomautanollaamattomastaClick(TObject *Sender)
{
	Huomautanollaamattomasta->Checked = !Huomautanollaamattomasta->Checked;
}
//---------------------------------------------------------------------------

void __fastcall TFormLuenta::Help1Click(TObject *Sender)
{
	Application->HelpKeyword(L"Emitkoodien luenta");
}
//---------------------------------------------------------------------------

void __fastcall TFormLuenta::EdtViivakoodiEnter(TObject *Sender)
{
	EdtViivakoodi->Color = clYellow;
}
//---------------------------------------------------------------------------

void __fastcall TFormLuenta::EdtViivakoodiExit(TObject *Sender)
{
	EdtViivakoodi->Color = clWindow;
}
//---------------------------------------------------------------------------

void __fastcall TFormLuenta::EdtKilpnoEnter(TObject *Sender)
{
	EdtKilpno->Color = clYellow;
}
//---------------------------------------------------------------------------

void __fastcall TFormLuenta::EdtKilpnoExit(TObject *Sender)
{
	EdtKilpno->Color = clWindow;
}
//---------------------------------------------------------------------------

void __fastcall TFormLuenta::EdtOsuusEnter(TObject *Sender)
{
	EdtOsuus->Color = clYellow;
}
//---------------------------------------------------------------------------

void __fastcall TFormLuenta::EdtOsuusExit(TObject *Sender)
{
	EdtOsuus->Color = clWindow;
}
//---------------------------------------------------------------------------

void __fastcall TFormLuenta::Emitlaitteidenyhteydetjaohjaus1Click(TObject *Sender)

{
	if (!FormEmiTag)
		FormEmiTag = new TFormEmiTag(this);
	FormEmiTag->Show();
	if (FormEmiTag->WindowState == wsMinimized)
		FormEmiTag->WindowState = wsNormal;
	FormEmiTag->BringToFront();
}
//---------------------------------------------------------------------------

