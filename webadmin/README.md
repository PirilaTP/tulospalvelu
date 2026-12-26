# Pirilä Web Admin

Web-pohjainen emit-korttien vaihtotyökalu Pirilä-tulospalvelujärjestelmään. Toimii millä tahansa laitteella jossa on moderni selain (tietokone, tabletti, puhelin). Emit 250 -lukija toimii Chromium-pohjaisissa selaimissa (Chrome, Edge) Windowsissa, macOS:ssä, Linuxissa ja Androidissa.

## Pikakäyttöönotto

### 1. Asenna Java

Asenna [BellSoft Liberica JDK 21](https://bell-sw.com/pages/downloads/#jdk-21-lts) (tai muu JDK 21 tai uudempi) koneelle joka on tulospalveluverkossa. Liberica JDK:sta löytyy myös 32-bittinen Windows-versio. Windowsissa .msi-asennuspaketti hoitaa PATH-asetukset automaattisesti.

### 2. Valmistele datahakemisto

Luo tai käytä olemassa olevaa Pirilä-datahakemistoa jossa on:

- `KILP.DAT` — kilpailijatietokanta
- `laskenta.cfg` — yhteysasetukset tulospalveluserveriin

Esimerkki `laskenta.cfg`:

```
Kone=W1
Emit
yhteys1=udp:0/192.168.1.204:y1
lähemit1
```

Konfiguroi yhteys osoittamaan koneeseen jossa tulospalveluserveri (HkMaali/HkKisa) pyörii.

### 3. Käynnistä

Kopioi `webadmin.jar` datahakemistoon. Kaksi tapaa käynnistää:

**Tuplaklikkaus** — helpoin tapa. Selain aukeaa automaattisesti. Huom: sammutus onnistuu tällä hetkellä vain Task Managerin kautta (Ctrl+Shift+Esc → etsi `java`/`javaw` → End Task).

**Komentorivi** (suositeltu) — avaa komentokehote/terminaali datahakemistossa ja aja:

```
java -jar webadmin.jar
```

Selain aukeaa automaattisesti. Lokit näkyvät konsolissa ja sovelluksen voi sammuttaa siististi painamalla `Ctrl+C`.

### 4. Konfiguroi

Asetusnäytössä:

- **Asetushakemisto** — polku datahakemistoon (oletus: nykyinen hakemisto, eli OK jos jar on samassa kansiossa)
- **Salasana** — valinnainen, jos haluat estää ulkopuolisia vaihtamasta kortteja

Klikkaa **Aloita**. Vihreä "Yhdistetty" -pallo tarkoittaa että yhteys tulospalveluserveriin on muodostettu.

Asetusnäytön voi ohittaa lisäämällä `application.properties`-tiedoston jar:n viereen:

```properties
tulospalvelu.data-dir=.
tulospalvelu.auto-start=true
```

Tällöin palvelu käynnistyy suoraan annettuun datahakemistoon ilman asetusnäyttöä. Salasanasuojaus ei ole käytössä automaattikäynnistyksessä.

### 5. Vaihda emit-kortteja

1. Skannaa tai syötä uuden kortin numero
2. Hae kilpailija numerolla tai nimellä
3. Valitse kilpailija listasta
4. Klikkaa **Vaihda kortti**

Emit 250 -lukijan voi yhdistää suoraan selaimeen USB:llä — klikkaa "yhdistä lukija". Tämä toimii Chromium-pohjaisissa selaimissa (Chrome, Edge).

## Viestikilpailu

Jos datahakemiston `KilpSrj.xml` on viestikilpailun (ViestiWin, ViestiMaali), webadmin avaa
sen viestin työasemana: valikossa on silloin **Joukkueet**. Siinä haetaan joukkue numerolla,
joukkueen tai juoksijan nimellä ja syötetään tai vaihdetaan osuuksien juoksijat ja
Emit-kortit; selaimen Emit 250 -lukija täyttää valitun osuuden kortin. Kortti, joka on jo
toisella juoksijalla, torjutaan. Tallennus lähettää muuttuneet osuudet tulospalveluun, ja
muiden koneiden muutokset päivittyvät näkymään. Viestiyhteys on toistaiseksi vain UDP.

## Julkiverkkoon (valinnainen)

Jos haluat tarjota palvelun kilpailukeskuksen ulkopuolelle (esim. emit-vaihto ilmoittautumispisteellä eri verkossa), voit käyttää tunnelointia:

- [ngrok](https://ngrok.com/) — `ngrok http 8080`
- [Cloudflare Tunnel](https://developers.cloudflare.com/cloudflare-one/connections/connect-networks/)

Näin saat julkisen osoitteen joka ohjautuu lokaaliin palveluun.

## Kehittäjille

Vaatii `pirila-comm`- ja `pirila-station`-kirjastot asennettuna lokaaliin Maven-repoon:

```bash
cd ../pirila-comm && mvn install -DskipTests=true
cd ../pirila-station && mvn install
```

`pirila-station` on työaseman ydin (yhteys tulospalveluun ja oma KILP.DAT), jota myös
[live-mqtt](../live-mqtt/MQTT-API.md) käyttää. Elävät tulokset MQTT:llä julkaisee live-mqtt
omana ohjelmanaan; webadmin ei julkaise niitä itse.

Sitten tässä hakemistossa, riippuen mitä haluaa tehdä:
```bash
mvn package             # Buildaa tuotanto-JAR target hakemistoon
mvn spring-boot:run     # Käynnistää dev-serverin (http://localhost:8080)
mvn test                # Ajaa testit
```
