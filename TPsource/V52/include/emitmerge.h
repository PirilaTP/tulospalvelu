// emitmerge.h - emit-kortin leimataulukon yhdistaminen (toinen kortti)
//
// Puhtaat, muusta ohjelmasta riippumattomat apufunktiot, joita kayttavat seka
// henkilokilpailu (Hk) etta viesti (Juk). Erillaan, jotta ne voi testata
// ilman tietokantaa ja kayttoliittymaa (ks. tests/).
//
// Kielistandardi: C++03.

#ifndef EMITMERGE_H
#define EMITMERGE_H

#include <stdlib.h>

// Lisaa leiman (ncode, ntime) leimataulukkoon code[0..n-1] / time[0..n-1]
// aikajarjestyksessa ennen lukijan koodia.
//
//  n       taulukon koko (MAXNLEIMA)
//  lukija  lukijan koodin indeksi taulukossa
//
// Taulukossa on leimat aikajarjestyksessa, lukijan koodi viimeisena ja sen
// jalkeen mahdollisesti toistuvia lukijarivejae seka nollia. Kaikki lisayskohdan
// jalkeiset rivit siirretaan yhden eteenpain, myos lukijan jalkeiset rivit.
// Samanaikaisista leimoista jo taulukossa oleva jaa ensimmaiseksi.
//
// Palauttaa lisayskohdan tai -1, jos lukija on taulukon ulkopuolella tai
// taulukossa ei ole tilaa (taulukko ei muutu).
template <class C>
int emitmerge_lisaa(C *code, unsigned short *time, int n, int lukija,
	C ncode, unsigned short ntime)
{
	int ins, l, viim;

	if (lukija < 0 || lukija >= n)
		return(-1);
	for (viim = n-1; viim > 0 && !code[viim]; viim--)
		;
	if (viim >= n-1)
		return(-1);
	for (ins = 0; ins < lukija; ins++)
		if (time[ins] > ntime)
			break;
	for (l = viim; l >= ins; l--) {
		code[l+1] = code[l];
		time[l+1] = time[l];
		}
	code[ins] = ncode;
	time[ins] = ntime;
	return(ins);
}

// Kortin 2 leimaaikojen siirto kortin 1 kelloon. Kortin leimat ovat sekunteja
// kortin omasta kellosta, joten kahden kortin ajat eivat ole suoraan
// vertailukelpoisia. Leiman absoluuttinen aika on
//   T - (ksek/sek) * (L - c)     (T = lukemishetki, L = kortin kello lukuhetkella,
//                                 c = leiman aika kortin kellossa).
// Kortin 2 leiman aika kortin 1 kellossa on siten c2 + siirto, missa
//   siirto = L1 - L2 - (T1 - T2) * ksek / sek.
// Ajat T ovat ohjelman sisaisessa aikayksikossa (kerroin ksek/sek sekunteina).
inline long emitmerge_siirto(long L1, long L2, long T1, long T2, long ksek, long sek)
{
	return(L1 - L2 - ((T1 - T2) * ksek) / sek);
}

// Tosi, jos uusi leimataulukko on vanhan laajennus: siina on enemman leimoja ja
// jokainen vanhan leima (koodi ja aika) loytyy myos uudesta. Kayttaa vastaanottaja
// erottamaan taydennetyn tietueen tavallisesta kaksoiskappaleesta.
template <class C>
bool emitmerge_laajennus(const C *vanha, const unsigned short *vaika,
	const C *uusi, const unsigned short *uaika, int n)
{
	int i, j, nv = 0, nu = 0;

	for (i = 0; i < n; i++) {
		if (vanha[i])
			nv++;
		if (uusi[i])
			nu++;
		}
	if (nu <= nv)
		return(false);
	for (i = 0; i < n; i++) {
		if (!vanha[i])
			continue;
		for (j = 0; j < n; j++)
			if (uusi[j] == vanha[i] && uaika[j] == vaika[i])
				break;
		if (j == n)
			return(false);
		}
	return(true);
}

// Muuntaa henkilokilpailun tarkastuksen tuloksen (tarkista_oik) sovittimen
// tarkista-funktion arvoksi: 0 kaikki rastit kunnossa, >0 ei hyvaksytty, <0 virhe
// (rataa ei loydy). Arvo -2 tarkoittaa, etta kortin kello on nollattu kesken
// radan: kortti ei ole hyvaksytty, joten se ei saa tulla tulkituksi
// onnistuneeksi tarkastukseksi.
inline int emitmerge_tulos(int er)
{
	if (er == 0)
		return(0);
	if (er == -1)
		return(-1);
	return(er > 0 ? er : 1);
}

// Rastien lukumaara, jotka kortin leimat tayttavat radan jarjestyksessa (pisin yhteinen
// osajono). Ohjelman tarkastus (tarkista_oik) laskee vain radan LOPUSSA olevan katkeamattoman
// ketjun, joka ei kasva, kun lisataan aiempi rasti ja myohempi puuttuu viela. Tama lukumaara
// kasvaa jokaisesta oikeaan kohtaan lisatysta rastista, joten toinen kortti voi tayttaa usean
// aukon (myos silloin, kun jokin rasti puuttuu viela). Huonossa jarjestyksessa oleva leima
// ei kasvata lukumaaraa.
//
// M: sovitin, jonka funktiot
//   bool rasti(int k)          radan paikka k on leimattava rasti
//   bool leima(int j)          leima j lasketaan (radan rasti, ei lukija)
//   bool vastaa(int k, int j)  leima j kelpaa radan paikalle k
// nrata: radan paikkojen maara, nleima: tarkistettavien leimojen maara (lukijan eteen asti)
template <class M>
int emitmerge_jarjestetyt(int nrata, int nleima, M &m)
{
	const int MAXJ = 256;
	int rivi0[MAXJ+1], rivi1[MAXJ+1], *vanha = rivi0, *uusi = rivi1, *tmp, k, j;

	if (nleima > MAXJ)
		nleima = MAXJ;
	for (j = 0; j <= nleima; j++)
		vanha[j] = 0;
	for (k = 0; k < nrata; k++) {
		if (!m.rasti(k))
			continue;
		uusi[0] = 0;
		for (j = 1; j <= nleima; j++) {
			uusi[j] = vanha[j] > uusi[j-1] ? vanha[j] : uusi[j-1];
			if (m.leima(j-1) && m.vastaa(k, j-1) && vanha[j-1] + 1 > uusi[j])
				uusi[j] = vanha[j-1] + 1;
			}
		tmp = vanha;
		vanha = uusi;
		uusi = tmp;
		}
	return(vanha[nleima]);
}

// Taydentaa kortin 1 (em1) puuttuvia rasteja kortin 2 (em2) leimoilla. Vain
// puuttuvat rastit lisataan: jos sama rasti on molemmilla korteilla, kortin 1
// aikaleima sailyy. Jokainen kortin 2 leima kokeillaan kortin 1 kopioon ja
// pidetaan vain, jos tasmaavien rastien maara kasvaa. Rasti, jolla on kaksi kayntia
// (perhosrata), tunnistetaan kortilla 1 ajan mukaan, ei vain koodin. Kortin 2 ajat siirretaan
// kortin 1 kelloon: ensisijaisesti molemmilla korteilla olevan (lahimman) rastin
// aikojen erotuksella, muuten korttien lukijarivien avulla (emitmerge_siirto).
//
// EM: emit-tietue, jossa taulukot ctrlcode[] ja ctrltime[] (n alkiota).
// K: sovitin, jonka funktiot
//   bool kelvollinen()            rata on olemassa
//   int  tarkista(EM *, int *oik) <0 virhe, 0 kaikki rastit, >0 puuttuu; oik = tasmaavat
//   int  lukija(EM *)             lukijan koodin indeksi
//   bool kelpaa(EM *, int j)      leima j on rataan kuuluva rastileima (ei lukija)
//   int  kerrat(EM *, int j)      radan paikkojen maara, joille leiman j koodi kelpaa
//   long siirto(EM *, EM *)       ajan siirto kortista 2 kortin 1 kelloon
//
// tilat (valinnainen): kortin 2 leimalle j: 0 ei kasitelty, 1 rasti on jo kortilla 1,
// 2 lisatty, 3 siirretty aika ei kelpaa (ajat[j] = aika, valinnainen), 4 ei parantanut
// tarkastusta (esim. jarjestys ei tasmaa), 5 kortit ovat ristiriidassa (mitaan ei lisata;
// leima on vain kortilla 2).
//
// Palauttaa lisattyjen leimojen maaran tai -1, jos rataa ei ole tai tarkistus
// epaonnistuu.
template <class EM, class K>
int emitmerge_taydenna(EM *em1, EM *em2, K &k, int n, int *tilat = 0, long *ajat = 0)
{
	const int MAXANK = 256;
	EM tmp;
	int lukija1, lukija2, i, j, a, er, ennen = 0, oik = 0, lisatty = 0;
	int na = 0, aidx[MAXANK], paras, etaisyys;
	long delta0, delta, adel[MAXANK], t;
	int m1[MAXANK], bj = -1, bi = -1, n1, n2, ii, nref = 0;
	bool kaytetty[MAXANK];
	long refd[MAXANK], ref, bd = 0, dd;

	if (tilat)
		for (j = 0; j < n; j++)
			tilat[j] = 0;
	if (!k.kelvollinen())
		return(-1);
	er = k.tarkista(em1, &ennen);
	if (er < 0)
		return(-1);
	if (er == 0)
		return(0);
	lukija2 = k.lukija(em2);
	if (lukija2 < 1 || lukija2 > n-1)
		return(0);
	delta0 = k.siirto(em1, em2);

	// Anchors: punches that are on both cards. The same visit was punched on both cards at
	// the same moment, so the time difference of an anchor is the shift of card 2 to the
	// clock of card 1. The place of a missing punch on card 1 is then between the anchors,
	// in the same order as on card 2.
	//
	// A control can be visited twice (butterfly course), so equal codes are not enough:
	// pairs are chosen greedily by the smallest difference between their time shift and a
	// reference shift, and every punch on card 1 is used only once. The reference shift is
	// the median shift of the controls that occur exactly once on both cards, or the clock
	// shift (siirto) if there are none.
	lukija1 = k.lukija(em1);
	if (lukija1 < 0 || lukija1 > n)
		lukija1 = 0;
	for (j = 0; j < MAXANK; j++) {
		m1[j] = -1;
		kaytetty[j] = false;
		}
	for (j = 0; j < lukija2 && j < MAXANK; j++) {
		if (!em2->ctrltime[j] || !k.kelpaa(em2, j))
			continue;
		n1 = 0;
		n2 = 0;
		ii = -1;
		for (i = 0; i < lukija1 && i < MAXANK; i++)
			if (em1->ctrltime[i] && em1->ctrlcode[i] == em2->ctrlcode[j]) {
				n1++;
				ii = i;
				}
		for (a = 0; a < lukija2 && a < MAXANK; a++)
			if (em2->ctrltime[a] && k.kelpaa(em2, a) && em2->ctrlcode[a] == em2->ctrlcode[j])
				n2++;
		if (n1 == 1 && n2 == 1)
			refd[nref++] = (long) em1->ctrltime[ii] - (long) em2->ctrltime[j];
		}
	for (i = 1; i < nref; i++) {		// insertion sort
		t = refd[i];
		for (a = i; a > 0 && refd[a-1] > t; a--)
			refd[a] = refd[a-1];
		refd[a] = t;
		}
	if (nref >= 3)
		ref = refd[nref/2];
	else if (nref > 0) {		// few anchors: the one nearest to the clock shift
		ref = refd[0];
		for (i = 1; i < nref; i++)
			if (labs(refd[i] - delta0) < labs(ref - delta0))
				ref = refd[i];
		}
	else
		ref = delta0;
	for (;;) {
		bj = -1;
		for (j = 0; j < lukija2 && j < MAXANK; j++) {
			if (m1[j] >= 0 || !em2->ctrltime[j] || !k.kelpaa(em2, j))
				continue;
			for (i = 0; i < lukija1 && i < MAXANK; i++) {
				if (kaytetty[i] || !em1->ctrltime[i] || em1->ctrlcode[i] != em2->ctrlcode[j])
					continue;
				dd = labs((long) em1->ctrltime[i] - (long) em2->ctrltime[j] - ref);
				if (nref >= 2 && dd > 10)	// not the same visit: two cards punch a control at the same moment (max ~2 s apart)
					continue;
				if (bj < 0 || dd < bd) {
					bj = j;
					bi = i;
					bd = dd;
					}
				}
			}
		if (bj < 0)
			break;
		m1[bj] = bi;
		kaytetty[bi] = true;
		}
	for (j = 0; j < lukija2 && j < MAXANK; j++) {
		if (m1[j] >= 0) {
			aidx[na] = j;
			adel[na] = (long) em1->ctrltime[m1[j]] - (long) em2->ctrltime[j];
			na++;
			}
		}

	// Conflict: a punch of card 2 has no partner, but card 1 holds the same control at another
	// time that no punch of card 2 matches (the two cards disagree about when it was visited).
	// Merging would leave the control twice on the record, so nothing is added and the
	// competitor stays not approved. A control that the course visits twice (butterfly) is not
	// a conflict: there the two cards may hold different visits.
	if (nref >= 2)
		for (j = 0; j < lukija2 && j < MAXANK; j++) {
			if (m1[j] >= 0 || !em2->ctrltime[j] || !k.kelpaa(em2, j) || k.kerrat(em2, j) != 1)
				continue;
			for (i = 0; i < lukija1 && i < MAXANK; i++)
				if (!kaytetty[i] && em1->ctrltime[i] && em1->ctrlcode[i] == em2->ctrlcode[j] &&
					k.kelpaa(em1, i)) {
					// Tell the caller which punches are on card 2 only, so that they
					// are not reported as missing from it
					if (tilat)
						for (a = 0; a < lukija2 && a < MAXANK; a++)
							if (m1[a] < 0 && em2->ctrltime[a] && k.kelpaa(em2, a))
								tilat[a] = 5;
					return(0);
					}
			}

	// Each punch gets the clock shift of its nearest anchor, so two punches may get different
	// shifts. If that reverses the order in which card 2 recorded them, the corrected times
	// cannot be trusted: nothing is added and the case is left to the operator.
	{
		long uusi[MAXANK];
		bool mukana[MAXANK], ristiriita = false;

		for (j = 0; j < lukija2 && j < MAXANK; j++) {
			mukana[j] = em2->ctrltime[j] && k.kelpaa(em2, j);
			if (!mukana[j])
				continue;
			if (m1[j] >= 0) {
				uusi[j] = (long) em1->ctrltime[m1[j]];
				continue;
				}
			paras = -1;
			for (a = 0; a < na; a++)
				if (paras < 0 || abs(aidx[a] - j) < abs(aidx[paras] - j))
					paras = a;
			uusi[j] = (long) em2->ctrltime[j] + (paras >= 0 ? adel[paras] : delta0);
			if (uusi[j] < 1 || uusi[j] > 65535L)
				mukana[j] = false;		// not added (tila 3)
			}
		for (j = 0; j < lukija2 && j < MAXANK; j++)
			for (a = 0; a < j; a++)
				if (mukana[a] && mukana[j] && (m1[a] < 0 || m1[j] < 0) &&
					em2->ctrltime[a] < em2->ctrltime[j] && uusi[a] >= uusi[j])
					ristiriita = true;
		if (ristiriita) {
			if (tilat)
				for (j = 0; j < lukija2 && j < MAXANK; j++)
					if (m1[j] < 0 && em2->ctrltime[j] && k.kelpaa(em2, j))
						tilat[j] = 5;
			return(0);
			}
	}

	for (j = 0; j < lukija2; j++) {
		if (!em2->ctrltime[j] || !k.kelpaa(em2, j))
			continue;
		delta = delta0;
		paras = -1;
		etaisyys = 0;
		if (j < MAXANK && m1[j] >= 0)
			paras = -2;		// the punch is already on card 1
		else
			for (a = 0; a < na; a++) {
				if (paras < 0 || abs(aidx[a] - j) < etaisyys) {
					paras = a;
					etaisyys = abs(aidx[a] - j);
					}
				}
		if (paras == -2) {
			if (tilat)
				tilat[j] = 1;
			continue;
			}
		if (paras >= 0)
			delta = adel[paras];	// lahin ankkuri kortilla 2
		t = (long) em2->ctrltime[j] + delta;
		if (t < 1 || t > 65535L) {
			if (tilat) {
				tilat[j] = 3;
				if (ajat)
					ajat[j] = t;
				}
			continue;
			}
		if (tilat)
			tilat[j] = 4;
		tmp = *em1;
		lukija1 = k.lukija(&tmp);
		if (emitmerge_lisaa(tmp.ctrlcode, tmp.ctrltime, n, lukija1,
			em2->ctrlcode[j], (unsigned short) t) < 0)
			continue;
		er = k.tarkista(&tmp, &oik);
		if (er < 0)
			continue;
		if (er == 0 || oik > ennen) {
			*em1 = tmp;
			ennen = oik;
			lisatty++;
			if (tilat)
				tilat[j] = 2;
			if (er == 0)
				break;
			}
		}
	return(lisatty);
}

#endif
