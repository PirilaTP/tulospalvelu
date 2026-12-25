# Jakaminen internetiin

Lähtöpaikalta ei aina pääse käyttäjäverkkoon. Silloin [Ei lähteneet](sovellukset.md#ei-lahteneet)
-sovelluksen voi jakaa internetiin tunnelipalvelulla, esimerkiksi Cloudflare Tunnelilla tai ngrokilla.
Rajapintakoneella ajettava ohjelma (`cloudflared` tai `ngrok`) avaa itse yhteyden palveluun, ja
palvelu antaa https-osoitteen, jonka lähtöpaikan puhelin avaa mobiiliverkosta. Palomuuriin ei
avata portteja.

```mermaid
flowchart LR
    P[Puhelin lähtöpaikalla] -- https --> S[Cloudflare tai ngrok]
    S -- tunneli --> A[cloudflared / ngrok<br/>rajapintakoneella]
    A --> C[Caddy 127.0.0.1:8090<br/>vain Ei lähteneet]
    C --> O[Ohjelma 127.0.0.1:8080]
```

!!! warning "Mitä jakaminen tarkoittaa"
    - Osoitteen voi avata kuka tahansa, joka sen tietää. Merkinnät suojaa vain API-avain.
    - Palveluntarjoaja purkaa salauksen omilla palvelimillaan ja näkee liikenteen, myös avaimen.
    - Käytä tunnelissa vain lähtöpaikan omaa avainta (`entry_ops="dns"`), jolla on
      voimassaoloaika. Älä käytä tunnelissa toimiston tai tulospalvelun avaimia.
    - Suuntaa tunneli vain alla kuvattuun erilliseen kuuntelijaan, ei tavalliseen Caddyn
      osoitteeseen: muuten internetiin näkyisivät myös portaali, kaikki sovellukset ja koko
      rajapinta.
    - Sulje tunneli ja poista avain kilpailun jälkeen.

Ohje on kokeiltu Cloudflaren pikatunnelilla (`cloudflared` 2026.12.2) ja HkKisaWinillä:
polkujen rajaus, merkintä, palautus, lista ja asiakkaan todellinen osoite toimivat. ngrokin
asetukset on kokeiltu vain paikallisesti ngrokin otsakkeita jäljitellen, ja nimetyn tunnelin
komennot ovat Cloudflaren ohjeen mukaisia. Palvelut muuttavat komentojaan, joten tarkista ne
palvelun ajantasaisesta ohjeesta.

## 1. Lähtöpaikan avain

Ota syöttö käyttöön ja lisää lähtöpaikalle oma avain (`restapi.xml`, ks.
[Tietojen syöttö](tietojen-syotto.md#avaimet)):

```xml
<key client_id="lahto-tunneli" description="Lähtö, internetin kautta" sha256="..."
     roles="entry" entry_ops="dns" expires="2027-06-15"/>
...
<entry enabled="yes" source="replica" operations="dns,badge,penalties"/>
```

Älä rajaa avainta osoitteisiin (määre `ip`): mobiiliverkon osoite vaihtuu.

## 2. Caddyn tunnelikuuntelija

Lisää paketin `Caddyfile`-tiedoston loppuun oma kuuntelija osoitteeseen `127.0.0.1:8090`.
Siitä pääsee vain sovellukseen `/app/dns/` ja niihin rajapinnan polkuihin, joita sovellus käyttää.
Muut osoitteet vastaavat 404.

```
# Tunnel listener for Cloudflare Tunnel or ngrok: only the DNS application
# (/app/dns/) and the API paths it uses. Everything else answers 404. The
# tunnel agent (cloudflared or ngrok) runs on this machine and connects to
# 127.0.0.1:8090; nothing listens on the network for it. The site has no
# host name: the tunnel passes the public host name (Host header) on, and a
# site named 127.0.0.1 would answer it with an empty 200.
http://:8090 {
	bind 127.0.0.1
	root * {$TULOSPALVELU_PROXY_ROOT:.}

	log {
		output file caddy-tunnel-access.log
		format filter {
			wrap json
			fields {
				request>headers>Authorization delete
				request>headers>X-Api-Key delete
				request>uri query {
					replace key ***
				}
			}
		}
	}

	map {client_ip} {tp_forwarded_for} {
		~^(.*:.*)$ "\"[${1}]\""
		default {client_ip}
	}

	redir / /app/dns/
	redir /app/dns /app/dns/

	@api path_regexp ^/api/(version|v1/(ping|competition|dns|competitors/[0-9]+(/dns)?|teams/[0-9]+(/legs/[0-9]+/dns)?))$
	handle @api {
		reverse_proxy 127.0.0.1:8080 {
			# Every request comes from the tunnel agent on this machine
			# (127.0.0.1, a trusted proxy of the application), so the
			# Forwarded and X-Forwarded-For headers of the client are not
			# passed on: only the address Caddy determined is.
			header_up Forwarded "for={tp_forwarded_for}"
			header_up X-Forwarded-For {client_ip}
			# A tunnel may pass a request without Content-Length (Cloudflare
			# does for a POST without a body); Caddy would then send it on
			# chunked, which the application refuses (501). Buffering the
			# body lets Caddy send Content-Length.
			request_buffers 64KiB
		}
	}

	handle /app/dns/* {
		header Cache-Control no-cache
		file_server
	}

	handle {
		respond "Not found." 404
	}
}
```

| Polku | Miksi |
|---|---|
| `/app/dns/` | sovellus (`/` ohjaa tänne) |
| `/api/version`, `/api/v1/ping` | rajapinnan versio, avaimen ja pääkoneyhteyden tarkistus |
| `/api/v1/competition`, `/api/v1/competitors/{nro}`, `/api/v1/teams/{nro}` | kilpailun nimi ja kilpailijan tiedot ennen merkintää (julkiset tiedot) |
| `/api/v1/competitors/{nro}/dns`, `/api/v1/teams/{nro}/legs/{osuus}/dns`, `/api/v1/dns` | merkintä, palautus ja lista |

Kuuntelijan kolme yksityiskohtaa ovat välttämättömiä:

- **Ei palvelinnimeä** (`http://:8090`, ei `http://127.0.0.1:8090`). Tunneli välittää julkisen
  nimen (`…trycloudflare.com`) `Host`-otsakkeessa. Nimelle `127.0.0.1` rajattu kuuntelija
  vastaisi kaikkeen tyhjällä 200-vastauksella. `bind 127.0.0.1` pitää kuuntelijan silti vain
  tämän koneen käytössä.
- **Asiakkaan otsakkeita ei välitetä.** Kaikki tunnelin pyynnöt tulevat Caddylle koneelta
  itseltään (`127.0.0.1`), jonka osoittamaa asiakasosoitetta ohjelma uskoo (`trusted_proxies`).
  Jos kuuntelija välittäisi asiakkaan omat `Forwarded`- ja `X-Forwarded-For`-otsakkeet, kuka
  tahansa voisi kirjoittaa audit-lokiin haluamansa osoitteen.
- **Rungon puskurointi** (`request_buffers`). Cloudflare välittää rungottoman POST-pyynnön
  ilman `Content-Length`-otsaketta. Ilman puskurointia Caddy lähettäisi pyynnön ohjelmalle
  `chunked`-muodossa, ja ohjelma hylkäisi merkinnän (501 `transfer_encoding_not_supported`).

### Asiakkaan todellinen osoite

Ilman lisäasetusta ohjelman lokeissa jokaisen tunnelin käyttäjän osoite on `127.0.0.1`, ja
ilman avainta tulevien pyyntöjen raja (`rate_limit`, osoitetta kohden) on kaikille yhteinen.
Todellisen osoitteen saa, kun Caddyn yleisasetuksiin (tiedoston alun `{ ... }`) lisätään
käytetyn palvelun otsake. Valitse yksi:

Cloudflare Tunnel (Cloudflare asettaa otsakkeen itse, asiakas ei voi väärentää sitä):

```
{
	auto_https off
	servers 127.0.0.1:8090 {
		trusted_proxies static 127.0.0.1/32
		client_ip_headers Cf-Connecting-Ip
	}
}
```

ngrok (otsakkeen oikeanpuoleisin osoite on ngrokin lisäämä):

```
{
	auto_https off
	servers 127.0.0.1:8090 {
		trusted_proxies static 127.0.0.1/32
		client_ip_headers X-Forwarded-For
		trusted_proxies_strict
	}
}
```

Älä käytä Cloudflaren asetusta ngrokin kanssa: ngrok välittää asiakkaan itse kirjoittaman
`Cf-Connecting-Ip`-otsakkeen sellaisenaan.

### Tarkistus

Tarkista asetus komennolla `caddy validate --config Caddyfile` ja käynnistä Caddy uudelleen.
Rajapintakoneella:

- `http://127.0.0.1:8090/` avaa Ei lähteneet -sovelluksen;
- `http://127.0.0.1:8090/portal/` ja `http://127.0.0.1:8090/api/v1/classes` vastaavat
  *Not found*.

## 3a. Tunneli: Cloudflare Tunnel

Asenna `cloudflared` rajapintakoneelle: `winget install --id Cloudflare.cloudflared`.

**Nopea kokeilu ilman tiliä.** Komento antaa satunnaisen osoitteen
`https://<sana-sana>.trycloudflare.com`:

```
cloudflared tunnel --url http://127.0.0.1:8090
```

Osoite vaihtuu joka käynnistyksellä, eikä Cloudflare lupaa pikatunnelille käytettävyyttä. Se
sopii kokeiluun, ei kilpailuun.

**Kilpailuun: nimetty tunneli.** Tarvitaan Cloudflare-tili ja Cloudflaressa hallittu
verkkotunnus. Esimerkissä osoite on `lahto.example.fi`.

```
cloudflared tunnel login
cloudflared tunnel create tulospalvelu-lahto
cloudflared tunnel route dns tulospalvelu-lahto lahto.example.fi
```

Asetustiedosto `%USERPROFILE%\.cloudflared\config.yml` (`create` kertoo tunnistetiedoston nimen):

```yaml
tunnel: tulospalvelu-lahto
credentials-file: C:\Users\<käyttäjä>\.cloudflared\<tunnelin tunnus>.json
ingress:
  - hostname: lahto.example.fi
    service: http://127.0.0.1:8090
  - service: http_status:404
```

Käynnistys: `cloudflared tunnel run tulospalvelu-lahto`. Saman voi tehdä myös Cloudflaren
hallintasivulla (*Zero Trust → Networks → Tunnels*). Silloin tunnelin julkiseksi palveluksi
annetaan `http://127.0.0.1:8090`, ja tunneli käynnistetään sivun antamalla komennolla
`cloudflared tunnel run --token <tunniste>`.

**Lisäsuoja.** Cloudflare Accessilla (*Zero Trust → Access → Applications*) osoitteen eteen saa
kirjautumisen. Esimerkiksi sähköpostiin tuleva kertakoodi päästää sovellukseen vain luetellut
osoitteet. Sovellus toimii sen takana, koska sovellus ja rajapinta ovat samassa osoitteessa.

## 3b. Tunneli: ngrok

1. Asenna ngrok (`winget install --id Ngrok.Ngrok`), luo tili ja tallenna tilin tunniste:
   `ngrok config add-authtoken <tunniste>`.
2. Käynnistä tunneli:

    ```
    ngrok http 127.0.0.1:8090
    ```

    Rivi *Forwarding* kertoo osoitteen, esimerkiksi `https://<tunnus>.ngrok-free.app`.

3. Pysyvä osoite: ngrok antaa tilille kiinteän osoitteen. Käytä sitä:
   `ngrok http 127.0.0.1:8090 --url https://<oma-osoite>.ngrok-free.app`
   (vanhemmissa ngrok-versioissa `--domain <oma-osoite>.ngrok-free.app`).

Ilmaisversiossa selain näyttää ensimmäisellä avauksella ngrokin varoitussivun. Jatka sivulta
painikkeella *Visit Site*.

**Lisäsuoja.** ngrokin OAuth-kirjautumisella pääsyn voi rajata, esimerkiksi
`--oauth google --oauth-allow-email lahto@example.fi`. Perustunnistus (`--basic-auth`) ei sovi:
sovellus lähettää API-avaimen samassa `Authorization`-otsakkeessa, jota perustunnistus käyttää.

## 4. Lähtöpaikalla

- Anna lähtöpaikalle osoite (esimerkiksi QR-koodina) ja avain erikseen. Sovellus kysyy avaimen
  kerran välilehteä kohden.
- Tarkista ennen ensimmäistä lähtöä otsikon alta *Yhteys pääkoneeseen kunnossa*. Tee
  koemerkintä ja palauta se.
- Jos puhelimen yhteys katkeaa, merkintä ei tallennu. Sovellus näyttää virheen eikä yritä
  uudelleen itse. Kirjaa numerot paperille ja syötä ne yhteyden palattua listana
  (*Merkitse useita kerralla*).
- Tunneli lisää viivettä. Vastaus tulee, kun ohjelma on tallentanut merkinnän.

## 5. Kilpailun jälkeen

- Pysäytä `cloudflared` tai `ngrok` (Ctrl+C tai palvelun pysäytys).
- Poista lähtöpaikan avain `restapi.xml`:stä tai anna sen vanhentua.
- Cloudflare: poista tarpeeton tunneli (`cloudflared tunnel delete tulospalvelu-lahto`) ja sen
  DNS-tietue.
- Poista tunnelikuuntelija Caddyfilestä, jos sitä ei enää tarvita.

## Kortin vaihto samalla tavalla

[Kortin vaihto](sovellukset.md#kortin-vaihto) -sovelluksen voi jakaa samalla tavalla omalla
kuuntelijallaan (esimerkiksi `http://:8091`, `bind 127.0.0.1`) ja avaimella `entry_ops="badge"`. Vaihda
kuuntelijan polkurajaukseen `dns` → `badge` (rajapinnan polut `competitors/[0-9]+(/badge)?` ja
`teams/[0-9]+(/legs/[0-9]+/badge)?`, ei listapolkua) ja sovelluskansioksi `/app/badge/`.

## Vianetsintä

| Oire | Syy |
|---|---|
| Tunnelin osoite vastaa 200 tyhjällä sivulla | Kuuntelijan osoitteessa on palvelinnimi (`http://127.0.0.1:8090`). Käytä muotoa `http://:8090` ja `bind 127.0.0.1`. |
| Merkintä antaa *Merkintä epäonnistui: … (501)* | Kuuntelijasta puuttuu `request_buffers`. |
| Palvelun virhesivu (esim. *Bad gateway*) | `cloudflared` tai `ngrok` ei saa yhteyttä Caddyyn. Tarkista, että Caddy on käynnissä ja kuuntelee osoitetta `127.0.0.1:8090`. |
| *Not found* sovelluksen osoitteessa | Osoitteen pitää päättyä `/app/dns/` tai olla pelkkä juuri `/`. Tunnelikuuntelija ei näytä muita sovelluksia. |
| *Avainta ei hyväksytty* | Väärä avain, tai avain on vanhentunut (`expires`). |
| *Tällä avaimella ei saa merkitä ei lähteneitä* | Avaimelta puuttuu `entry_ops="dns"`, tai `<entry operations>` ei sisällä `dns`. |
| *Ohjelma ei vastaa (503)* | Ohjelma käynnistyy tai on käynnistetty uudelleen. Caddy tarkistaa ohjelman 10 s välein. |
| Lokeissa osoite on aina `127.0.0.1` | Yleisasetus `servers 127.0.0.1:8090` puuttuu (ks. *Asiakkaan todellinen osoite*). |
