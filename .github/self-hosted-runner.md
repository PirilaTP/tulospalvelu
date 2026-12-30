# Self-hosted GitHub Actions -runner (TPbuilderi)

Windows GUI -ohjelmat (HkKisaWin, ViestiWin) käännetään CI:ssä Embarcadero
C++ Builder Community Editionilla self-hosted-runnerilla. Tämä ohje kuvaa,
miten runner pitää konfiguroida, jotta käännös toimii.

## Miksi runnerin pitää pyöriä interaktiivisesti

Community Edition ei salli komentorivikääntämistä (msbuild/bcc32c), joten
käännös tehdään ajamalla IDE itse: `bds.exe <projekti> -b`. Tästä seuraa kaksi
vaatimusta:

1. **Sama Windows-käyttäjä kuin lisenssin rekisteröijä.** CE-lisenssi on
   käyttäjäkohtainen (HKCU). Jos runner pyörii toisena käyttäjänä, IDE näyttää
   lisenssin rekisteröintidialogin eikä käännä mitään.
2. **Työpöytäistunto.** Windows-palveluna runner pyörii session 0:ssa, jossa
   IDE:n dialogit eivät näy kenellekään. Käännös jää odottamaan ikuisesti,
   ja CI-loki näyttää vain `bds.exe did not finish within 10 minutes`.

Runnerin pitää siis pyöriä kirjautuneen käyttäjän työpöydällä `run.cmd`-
komennolla, ei palveluna.

Hakemistot tässä ohjeessa:

- **Asennushakemisto** `C:\actions-runner`: `run.cmd`, `config.cmd`, `bin`.
- **Työhakemisto** `C:\actions-runner\pirilaTP`: repon checkout
  (`tulospalvelu\tulospalvelu`), `_actions`, `_temp`, `_tool`. Se annettiin
  runnerin asetuksissa (`config.cmd`, "work folder"), eikä siinä ole
  `run.cmd`:tä.
C++ Builder: `C:\Program Files (x86)\Embarcadero\Studio\37.0`.

## 1. Pysäytä ja poista palvelu käytöstä

PowerShell järjestelmänvalvojana. Runnerin rekisteröinti GitHubiin säilyy,
vain käynnistystapa muuttuu.

```powershell
Get-Service actions.runner*                      # katso palvelun nimi
Stop-Service actions.runner*
Set-Service actions.runner* -StartupType Disabled
```

Halutessasi poista palvelu kokonaan:

```powershell
sc.exe delete "<palvelun nimi>"
```

Poista tällöin myös asennushakemistosta `.service`-tiedosto, jos sellainen on.

## 2. Käynnistä runner interaktiivisesti

Kirjaudu koneelle sinä käyttäjänä, joka on rekisteröinyt C++ Builderin
lisenssin. Avaa tavallinen PowerShell tai cmd **ilman** admin-oikeuksia:

```powershell
cd C:\actions-runner
.\run.cmd
```

Ikkuna jää auki ja näyttää `Listening for Jobs`. Jätä se auki.

Jos ensimmäisellä käännöksellä ruudulle tulee lisenssi- tai tervetulodialogi,
kuittaa se kerran. Se ei toistu seuraavilla ajoilla.

## 2b. Windows SDK (RAD Studio 13 vaatii)

RAD Studio 13 vaatii C++-käännöksiin Microsoftin Windows SDK:n ja paikkaa sen
otsikot omaan hakemistoonsa ensimmäisellä käännöksellä. Ilman sitä käännös
päättyy virheeseen `Error creating platform SDK. Active developer path is
invalid`, tai IDE kysyy "Add a New SDK" / "Windows SDK Base path".

1. **Asenna tuettu SDK-versio.** IDE hyväksyy vain tietyt versiot (13.0:n
   syyskuun 2025 päivityksessä 10.0.26100.6584, .4948, .4654 ja .4188).
   Uudempi versio ei toimi, mutta useita versioita voi olla rinnakkain. Hae
   sopiva Microsoftin SDK-arkistosta
   <https://developer.microsoft.com/windows/downloads/sdk-archive/> kohdasta
   "Windows 11 SDK, version 24H2". Tarkista:

   ```powershell
   Get-ChildItem "C:\Program Files (x86)\Windows Kits\10\Include"
   ```

2. **Poista rikkinäinen SDK-merkintä**, jos aiempi yritys epäonnistui:
   runner-käyttäjänä IDE:ssä Tools > Options > Deployment > SDK Manager,
   Windows-alusta, poista merkintä. Vaihtoehtoisesti poista rekisteristä
   `HKCU\Software\Embarcadero\BDS\37.0\PlatformSDKs` alta Windows-merkintä.

3. **Ensimmäinen käännös järjestelmänvalvojana.** IDE kopioi SDK-otsikot
   Program Files -hakemistoon, mihin tavalliset oikeudet eivät riitä.
   Käynnistä RAD Studio 13 runner-käyttäjänä valinnalla "Suorita
   järjestelmänvalvojana", avaa `TPsource\V52\RADStudio10\DBboxm-XE.cbproj`
   ja käännä Ctrl+F9. Kun IDE kysyy SDK:ta, valitse Windows 32-bit ja
   asennettu tuettu versio; peruspolku on `C:\Program Files (x86)\Windows
   Kits\10`. Sulje IDE ja käynnistä runner tavallisena käyttäjänä.

Lähteet: [Windows SDK Installation](https://docwiki.embarcadero.com/RADStudio/Florence/en/Windows_SDK_Installation),
[Windows SDK Problem with RAD Studio 13](https://en.delphipraxis.net/topic/14486-windows-sdk-problem-with-rad-studio-13/).

## 3. Testaa

Käynnistä GitHubissa Actions → Build → *Run workflow*, tai pushaa jotain
main-haaraan. Jobin `Windows GUI programs (C++Builder, self-hosted)` pitäisi
valmistua muutamassa minuutissa ja tuottaa artifaktin `windows-gui-win32`,
jossa ovat `HkKisaWin.exe` ja `ViestiWin.exe`.

## 4. Automaattinen käynnistys kirjautumisen yhteydessä

Jotta runner ei jää pois päältä koneen uudelleenkäynnistyksen jälkeen, lisää
pikakuvake käyttäjän Käynnistys-kansioon (aja runner-käyttäjänä):

```powershell
$startup = [Environment]::GetFolderPath('Startup')
$ws = New-Object -ComObject WScript.Shell
$sc = $ws.CreateShortcut("$startup\GitHub Runner.lnk")
$sc.TargetPath = "C:\actions-runner\run.cmd"
$sc.WorkingDirectory = "C:\actions-runner"
$sc.Save()
```

Lisäksi:

- Aseta kone kirjautumaan runner-käyttäjälle automaattisesti käynnistyksessä
  (`netplwiz` tai Sysinternals Autologon), jos se on koneen käyttötarkoituksen
  kannalta hyväksyttävää.
- Estä nukkuminen virransäästöasetuksista. Näytön lukitus ei haittaa, kunhan
  istunto pysyy kirjautuneena.

## 5. Python ja pywinauto (GUI-ohjelmien E2E-testit)

GUI-ohjelmien päästä päähän -testit (`TPsource/V52/Tests/gui/`)
käynnistävät HkKisaWinin kaksi kertaa samalla koneella ja ohjaavat sen
ikkunoita Pythonista pywinauto-kirjastolla Windowsin UI Automationin kautta.
Koneelle asennetaan käsin vain Python 3 (5.1); kirjastot testityö asentaa
itse (5.3).

Tee kaikki kohdat **runner-käyttäjänä** (sama käyttäjä, jonka työpöydällä
`run.cmd` pyörii), ellei kohdassa sanota toisin.

### 5.1 Python 3

Suositus: Python 3.12, 64-bittinen, vain runner-käyttäjälle asennettuna.
Uudempi 3.x käy myös, kunhan pywinauto ja pywin32 asentuvat (kohta 5.3).

**Vaihtoehto A, winget** (Windows 10/11, tavallinen PowerShell):

```powershell
winget install --exact --id Python.Python.3.12 --scope user
```

**Vaihtoehto B, asennusohjelma** osoitteesta
<https://www.python.org/downloads/windows/> ("Windows installer (64-bit)"):

- Ensimmäisellä sivulla rasti **Add python.exe to PATH**.
- Poista rasti **Use admin privileges when installing py.exe**, jolloin kaikki
  asentuu käyttäjälle.
- Valitse **Install Now**.

### 5.1b Visual C++ -ajonaikaiskirjasto (64-bit)

pywinauton tarvitsema pywin32 käyttää Microsoftin MFC-kirjastoa, joka vaatii
Visual C++ 2015–2022 -ajonaikaiskirjaston 64-bittisen version
(`msvcp140.dll`). Python ei tuo sitä mukanaan, eikä C++ Builder asenna sitä.
Ilman sitä testityö kaatuu virheeseen `DLL load failed while importing
win32ui`, ja työn loki näyttää `msvcp140.dll MISSING`.

PowerShell **järjestelmänvalvojana**:

```powershell
winget install --exact --id Microsoft.VCRedist.2015+.x64
```

tai lataa ja aja <https://aka.ms/vs/17/release/vc_redist.x64.exe>.
Runneria ei tarvitse käynnistää uudelleen tämän takia.

### 5.2 Microsoft Storen python-pikakuvakkeet pois

Windowsissa on valmiina `python.exe`- ja `python3.exe`-"aliakset", jotka
avaavat Microsoft Storen eivätkä aja Pythonia. Jos ne ovat PATHissa ennen
oikeaa Pythonia, komento `python` ei tee mitään tai avaa Storen.

Asetukset > Sovellukset > Sovellusten lisäasetukset > **Sovellusten
suoritusaliakset** (Settings > Apps > Advanced app settings > App execution
aliases): kytke pois **python.exe** ja **python3.exe** ("Sovellusten
asennusohjelma").

### 5.3 Kirjastot: työnkulku asentaa itse

Testityö (`.github/workflows/gui-e2e.yml`) luo ensimmäisellä ajolla oman
Python-virtuaaliympäristön runnerin työkaluhakemistoon
(`<työhakemisto>\_tool\tp-gui-e2e-venv`) ja asentaa sinne kirjastot
tiedostosta `TPsource/V52/Tests/gui/requirements.txt`: `pywinauto` (ohjaa
ikkunoita; tuo mukanaan `pywin32`:n ja `comtypes`:n) ja `pillow`
(kuvakaappaukset, jotka tallentuvat CI-ajon artifakteiksi). Myöhemmillä
ajoilla pip vain tarkistaa ne. Käsin ei tarvitse asentaa mitään.

Älä asenna kirjastoja komennolla `pip install --user`: pywin32 ei toimi
käyttäjäkohtaisena asennuksena luotettavasti (`ImportError: DLL load failed
while importing win32ui`). Jos olet jo asentanut ne niin, ne eivät haittaa,
koska virtuaaliympäristö ei näe niitä.

### 5.4 Tarkista asennus

Python itse, uudessa PowerShell-ikkunassa:

```powershell
python --version                      # Python 3.12.x
python -c "import sys; print('64-bit:', sys.maxsize > 2**32)"
```

Ikkunoiden ohjauksen voi kokeilla käsin samalla tavalla kuin työnkulku sen
tekee:

```powershell
python -m venv $env:TEMP\tp-gui-kokeilu
& $env:TEMP\tp-gui-kokeilu\Scripts\python.exe -m pip install pywinauto pillow
& $env:TEMP\tp-gui-kokeilu\Scripts\python.exe -c "from pywinauto import Desktop; print([w.window_text() for w in Desktop(backend='uia').windows()][:10])"
```

Viimeinen komento listaa työpöydän avoimia ikkunoita, esimerkiksi runnerin
`run.cmd`-ikkunan otsikon. Jos lista on tyhjä tai tulee virhe, UI Automation
ei pääse työpöytään: tarkista, että olet kirjautuneena runner-käyttäjänä etkä
etäistunnossa, joka on katkaistu (katso 5.6).

### 5.5 Käynnistä runner uudelleen

Runner lukee PATHin käynnistyessään, joten se ei näe juuri asennettua
Pythonia ennen uudelleenkäynnistystä.

1. Mene `run.cmd`-ikkunaan (ikkunassa `Listening for Jobs`). Paina **Ctrl+C**. Jos ikkuna kysyy
   `Terminate batch job (Y/N)?`, vastaa `Y`. Sulje ikkuna.
2. Avaa **uusi** PowerShell-ikkuna ilman järjestelmänvalvojan oikeuksia (uusi
   ikkuna saa päivitetyn PATHin) ja käynnistä runner:

   ```powershell
   cd C:\actions-runner
   .\run.cmd
   ```

   Voit ennen `.\run.cmd`:tä tarkistaa samassa ikkunassa, että Python
   löytyy: `python --version`.
3. Odota, että ikkunaan tulee `Listening for Jobs`, ja jätä ikkuna auki.

Jos runner käynnistyy kirjautumisen yhteydessä kohdan 4 pikakuvakkeesta,
voit myös kirjautua ulos ja takaisin sisään. Älä käynnistä toista `run.cmd`:tä
vanhan rinnalle: sama runner voi pyöriä vain kerran.

### 5.6 Työpöytä ja näyttö

Ikkunoiden ohjaus tarvitsee aktiivisen työpöydän:

- **Näytön lukitus pois.** Lukitulla näytöllä Windows ei ota vastaan
  ohjelman lähettämiä näppäimiä eikä hiiren klikkauksia. Asetukset > Tilit >
  Kirjautumisasetukset > "Jos olet ollut poissa, milloin Windowsin pitäisi
  vaatia sinua kirjautumaan uudelleen?" = **Ei koskaan**, eikä
  näytönsäästäjää, joka vaatii kirjautumisen. Näytön sammuminen virransäästön
  takia ei haittaa; koneen nukkuminen haittaa (kohta 4).
- **Etätyöpöytä (RDP).** Jos kirjaudut koneelle etätyöpöydällä, älä sulje
  yhteyttä ikkunan ruksista: istunnon työpöytä lakkaa olemasta aktiivinen,
  ja ikkunoiden ohjaus epäonnistuu. Siirrä istunto takaisin konsoliin
  järjestelmänvalvojan komentokehotteessa ennen yhteyden sulkemista:

  ```
  for /f "skip=1 tokens=3" %s in ('query user %USERNAME%') do tscon.exe %s /dest:console
  ```

- **Älä käytä konetta testien aikana.** Testit kirjoittavat kenttiin ja
  painavat nappeja; samaan aikaan hiirellä tai näppäimistöllä tehty työ
  sotkee ne.

### 5.7 Palomuurin sääntö HkKisaWinille

Kun HkKisaWin avaa ensimmäisen kerran UDP-portin, Windowsin palomuuri voi
avata kysymysikkunan "Windows Defender -palomuuri on estänyt joitakin
ominaisuuksia". Ikkuna jää odottamaan, ja testi aikakatkaistaan. Testit
käyttävät vain koneen sisäistä liikennettä (127.0.0.1), mutta kysymys tulee
silti. Lisää sääntö etukäteen PowerShellissä **järjestelmänvalvojana**;
polku on CI:n käännöksen tulos runnerin työhakemistossa:

```powershell
$exe = "C:\actions-runner\pirilaTP\tulospalvelu\tulospalvelu\TPexe\Hk\V521\HkKisaWin.exe"
New-NetFirewallRule -DisplayName "HkKisaWin (CI-testit)" -Direction Inbound `
    -Program $exe -Protocol UDP -Action Allow -Profile Any
```

Jos runnerin työhakemisto on eri, korjaa polku: se on muotoa
`<työhakemisto>\<repo>\<repo>\TPexe\Hk\V521\HkKisaWin.exe`. Sama
sääntö ViestiWinille lisätään, kun sille tulee testejä.

Sääntö sallii saapuvan UDP-liikenteen mistä tahansa verkosta, vaikka testit
tarvitsevat vain koneen sisäistä liikennettä. Suppeampi sääntö rajaa
lähettäjän: lisää komentoon `-RemoteAddress 127.0.0.1` (tai aseta säännön
ominaisuuksissa Vaikutusalue > Etä-IP-osoite > 127.0.0.1). Rajattua sääntöä
ei ole vielä kokeiltu tällä koneella: jos palomuurin kysymysikkuna palaa,
käytä rajaamatonta sääntöä.

Näytön lukitus on pois ja palomuurissa on aukko, joten koneen pitää olla
vain tätä käyttöä varten. Nykyinen runner on virtuaalikone, jolla ei ole
muuta käyttöä eikä muita tietoja; pidä se sellaisena, äläkä kirjaudu sillä
muihin palveluihin. Testien kuvakaappauksiin tallennetaan vain HkKisaWinin
omat ikkunat, koska ne päätyvät julkisen repon artifakteihin.

## Vianetsintä

- **`bds.exe windows: ...`-rivit CI-lokissa.** Käännösskripti tulostaa 15 s
  välein IDE:n näkyvien ikkunoiden otsikot. Jos siellä näkyy esimerkiksi
  `Register`, `Confirm` tai `Error`, IDE odottaa dialogissa. Tyhjä lista ja
  nolla CPU:ta tarkoittaa, että IDE pyörii ilman työpöytää (palvelu).
- **Käsin testaus.** Aja sama komento runner-käyttäjänä, niin dialogi tulee
  näkyviin:

  ```
  "C:\Program Files (x86)\Embarcadero\Studio\37.0\bin\bds.exe" "C:\actions-runner\pirilaTP\tulospalvelu\tulospalvelu\TPsource\V52\RADStudio10\DBboxm-XE.cbproj" -b -ns -o"C:\Temp\dbboxm.log"
  ```

- **`Error creating platform SDK` tai SDK-kysymykset.** Katso kohta 2b.
- **`Confirm`-dialogi käännöksen jälkeen.** IDE kysyy, tallennetaanko sen
  muistissa päivittämät projektitiedostot. Skripti tunnistaa lokista, että
  käännös on valmis, ja sulkee IDE:n tallentamatta. Ei vaadi toimenpiteitä.
- **"Community Edition EULA Reminder".** CE näyttää ajastetun muistutuksen
  muutama minuutti IDE:n käynnistyksestä, ja se pysäyttää käännöksen
  modaalisena. Skripti tunnistaa sen luokkanimestä (`TCENotificationDialog`)
  ja painaa OK heti (CI-lokissa rivi `known dialog ... -> pressed 'ok'`).
  Tuntemattomat dialogit kuitataan 45 s toimettomuuden jälkeen. Ei vaadi
  toimenpiteitä.
- **CE-lisenssi on voimassa vuoden kerrallaan.** Kun se vanhenee, IDE vaatii
  uudelleenrekisteröinnin ja käännökset alkavat jäädä aikakatkaisuun. Avaa
  IDE kerran käsin ja uusi lisenssi.
- **PowerShellin execution policy.** Workflow ohittaa sen itse
  (`-ExecutionPolicy Bypass`), koneelle ei tarvitse tehdä mitään.
- **`run.cmd`:tä ei löydy.** Se on asennushakemistossa (`C:\actions-runner`),
  ei työhakemistossa (`...\pirilaTP`). Kun runner pyörii, asennushakemiston
  näkee komennolla `Get-CimInstance Win32_Process -Filter
  "name='Runner.Listener.exe'" | Select-Object ExecutablePath`
  (`<asennushakemisto>\bin\Runner.Listener.exe`).
- **Git puuttuu.** `actions/checkout` tarvitsee gitin runner-koneella.
- **GUI-testit: `DLL load failed while importing win32ui`.** Visual C++
  -ajonaikaiskirjasto puuttuu, katso 5.1b.
- **GUI-testit: `python` ei löydy tai avaa Microsoft Storen.** Katso 5.2 ja
  5.5 (runner lukee PATHin käynnistyessään).
- **GUI-testit kaatuvat heti ikkunan etsintään.** Työpöytä ei ole aktiivinen:
  näyttö lukittu tai etäistunto katkaistu (5.6).
- **GUI-testi jää odottamaan ja CI-lokissa näkyy palomuurin ikkuna.** Katso 5.7.

Käännösskripti ja sen parametrit: `TPsource/V52/RADStudio10/build-gui.ps1`.
Workflowt: `.github/workflows/build.yml` (job `gui`, joka pushilla) ja
`.github/workflows/release.yml` (job `gui`, `v*`-tägeistä). Release-workflow
kerää lisäksi ajonaikaiset BPL/DLL-tiedostot IDE:n `bin`-hakemistosta
skriptillä `collect-gui-runtime.ps1`, joten myös se ajetaan tällä koneella.
