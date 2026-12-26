# Kuuluttajanäkymä

Esimerkkisovellus [Tulospalvelun MQTT-rajapinnalle](../webadmin/MQTT-API.md).
Näyttää kisan tilanteen reaaliajassa kuuluttajalle: kuka juuri ohitti pisteen,
mikä on sarjan järjestys ja miten valitut kilpailijat suhtautuvat toisiinsa.

Sovellus on **pelkkä rajapinnan kuluttaja** — se ei tiedä mitään KILP.DAT:ista
tai Pirilän UDP-protokollasta, vain topiceista ja JSON-viesteistä. Se on
tarkoitettu myös malliksi omille kuulutus- ja grafiikkatyökaluille.

## Näkymät

| Välilehti | Mitä |
|---|---|
| **Ohitukset** | Live-syöte ohituksista, suodatus sarjan ja pisteen mukaan. Nimi, seura, aika, sija pisteellä, ero kärkeen. |
| **Tilanne** | Yhden sarjan järjestys yhdellä pisteellä — myös väliaikapisteellä, ei vain maalissa. Keskeyttäneet ja hylätyt omana lohkonaan. |
| **Kärkitaistelu** | 2–5 kilpailijaa rinnakkain, väliajat pisteittäin, nopein korostettuna. |

## Ajaminen

```bash
npm install
npm run dev        # http://localhost:5173
```

Oletuksena sovellus yhdistää `ws://<sama host>:8083`:een, eli olettaa brokerin
olevan samalla koneella joka tarjoilee sivun. Muualla:

```
http://localhost:5173/?broker=ws://kisakone.local:8083&prefix=tp
```

Osoitteen voi vaihtaa myös ratasymbolista; valinta muistetaan `localStorage`iin.

Brokeriin tarvitaan **WebSocket-listener** — selain ei osaa avata raakaa
MQTT-socketia. Sekä `mqtt/mosquitto.conf` että webadminin sisäänrakennettu
brokeri avaavat sen porttiin 8083, ja sama osoite toimii molempia vasten.

### Testidataa ilman kisaa

`DemoFeed` julkaisee demokilpailun brokeriin ja generoi sille väliaikoja, joten
näkymiä voi kokeilla ilman HkMaalia. Kevyin tapa käyttää webadminin omaa
brokeria, jolloin mitään ei tarvitse asentaa:

```bash
cd ../webadmin && mvn -o test-compile exec:java \
    -Dexec.classpathScope=test \
    -Dexec.mainClass=in.virit.pirila.live.mqtt.DemoFeed \
    -Dexec.args=embedded
```

Ulkoista mosquittoa vasten: `cd ../mqtt && docker compose up -d`, sitten sama
komento ilman `-Dexec.args`.

## Osaksi webadminia

```bash
cd ../webadmin && mvn package -Pannouncer
```

Profiili ajaa `npm run build`:n ja pakkaa tuloksen jariin, jolloin näkymä löytyy
osoitteesta `http://localhost:8080/announcer/`. Ilman profiilia webadmin
kääntyy tavalliseen tapaan ilman node-työkaluja.

## Rakenne

```
src/api/types.ts        rajapinnan JSON-tyypit, 1:1 MQTT-API.md:n kanssa
src/api/useLiveEvent.ts ainoa MQTT-koodi: tilaus + tilan ylläpito
src/api/format.ts       aikojen ja erojen muotoilu
src/views/              kolme näkymää, pelkkää Reactia
```

Koko MQTT-logiikka on yhdessä hookissa ja on lyhyt, koska kilpailijoiden tila
on brokerissa *retained*: tilaus palauttaa nykytilanteen ja sen jälkeen tulevat
vain muutokset. Erillistä snapshot-hakua tai replay-logiikkaa ei tarvita.
