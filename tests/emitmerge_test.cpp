// Yksikkotestit emitmerge.h:n emitmerge_lisaa-funktiolle (toisen kortin leimojen
// yhdistaminen). Ei riippuvuuksia tietokantaan tai kayttoliittymaan.
//
// Kaannos ja ajo: tests/run-tests.ps1
// Kielistandardi: C++03.

#include <stdio.h>
#include <string.h>
#include <emitmerge.h>

static int checks = 0;
static int failures = 0;

#define CHECK(cond) \
	do { \
		checks++; \
		if (!(cond)) { \
			failures++; \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
			} \
		} while (0)

const int N = 50;

// Taulukko, jossa leimat (koodi, aika) ja niiden jalkeen nollia.
template <class C>
struct Kortti {
	C code[N];
	unsigned short time[N];
	Kortti() { memset(code, 0, sizeof(code)); memset(time, 0, sizeof(time)); }
	void aseta(int i, int c, int t) { code[i] = (C) c; time[i] = (unsigned short) t; }
};

// Lisays rivien valiin: jarjestys sailyy ja lukija siirtyy yhden eteenpain.
template <class C>
static void testKeskelle(void)
{
	Kortti<C> k;
	k.aseta(0, 31, 100);
	k.aseta(1, 33, 300);
	k.aseta(2, 250, 500);

	CHECK(emitmerge_lisaa(k.code, k.time, N, 2, (C) 32, (unsigned short) 200) == 1);
	CHECK(k.code[0] == (C) 31 && k.time[0] == 100);
	CHECK(k.code[1] == (C) 32 && k.time[1] == 200);
	CHECK(k.code[2] == (C) 33 && k.time[2] == 300);
	CHECK(k.code[3] == (C) 250 && k.time[3] == 500);
	CHECK(k.code[4] == 0 && k.time[4] == 0);
}

// Aikaisin leima menee alkuun.
template <class C>
static void testAlkuun(void)
{
	Kortti<C> k;
	k.aseta(0, 31, 100);
	k.aseta(1, 250, 500);

	CHECK(emitmerge_lisaa(k.code, k.time, N, 1, (C) 30, (unsigned short) 50) == 0);
	CHECK(k.code[0] == (C) 30 && k.time[0] == 50);
	CHECK(k.code[1] == (C) 31 && k.time[1] == 100);
	CHECK(k.code[2] == (C) 250 && k.time[2] == 500);
}

// Myohaisin leima menee juuri ennen lukijaa, ei lukijan jalkeen.
template <class C>
static void testLoppuun(void)
{
	Kortti<C> k;
	k.aseta(0, 31, 100);
	k.aseta(1, 250, 500);

	CHECK(emitmerge_lisaa(k.code, k.time, N, 1, (C) 40, (unsigned short) 900) == 1);
	CHECK(k.code[0] == (C) 31);
	CHECK(k.code[1] == (C) 40 && k.time[1] == 900);
	CHECK(k.code[2] == (C) 250 && k.time[2] == 500);
}

// Samanaikaisista leimoista jo taulukossa oleva jaa ensimmaiseksi.
template <class C>
static void testSamaAika(void)
{
	Kortti<C> k;
	k.aseta(0, 31, 100);
	k.aseta(1, 32, 200);
	k.aseta(2, 250, 500);

	CHECK(emitmerge_lisaa(k.code, k.time, N, 2, (C) 99, (unsigned short) 200) == 2);
	CHECK(k.code[1] == (C) 32);
	CHECK(k.code[2] == (C) 99 && k.time[2] == 200);
	CHECK(k.code[3] == (C) 250);
}

// Lukijan jalkeiset toistuvat lukijarivit (aika nolla) sailyvat; ne siirtyvat mukana.
template <class C>
static void testToistuvatLukijarivit(void)
{
	Kortti<C> k;
	k.aseta(0, 31, 100);
	k.aseta(1, 33, 300);
	k.aseta(2, 250, 500);
	k.aseta(3, 250, 0);
	k.aseta(4, 250, 0);

	CHECK(emitmerge_lisaa(k.code, k.time, N, 2, (C) 32, (unsigned short) 200) == 1);
	CHECK(k.code[0] == (C) 31);
	CHECK(k.code[1] == (C) 32 && k.time[1] == 200);
	CHECK(k.code[2] == (C) 33);
	CHECK(k.code[3] == (C) 250 && k.time[3] == 500);
	CHECK(k.code[4] == (C) 250 && k.time[4] == 0);
	CHECK(k.code[5] == (C) 250 && k.time[5] == 0);
	CHECK(k.code[6] == 0);
}

// Taysi taulukko: ei muutu, palauttaa -1.
template <class C>
static void testTaysi(void)
{
	Kortti<C> k;
	for (int i = 0; i < N-1; i++)
		k.aseta(i, 1 + i, 10 + i);
	k.aseta(N-1, 250, 1000);
	Kortti<C> kopio = k;

	CHECK(emitmerge_lisaa(k.code, k.time, N, N-1, (C) 99, (unsigned short) 5) == -1);
	CHECK(memcmp(k.code, kopio.code, sizeof(k.code)) == 0);
	CHECK(memcmp(k.time, kopio.time, sizeof(k.time)) == 0);
}

// Viimeinen vapaa paikka kay: taulukko tayttyy.
template <class C>
static void testViimeinenPaikka(void)
{
	Kortti<C> k;
	for (int i = 0; i < N-2; i++)
		k.aseta(i, 1 + i, 10 + i);
	k.aseta(N-2, 250, 1000);

	CHECK(emitmerge_lisaa(k.code, k.time, N, N-2, (C) 99, (unsigned short) 5) == 0);
	CHECK(k.code[0] == (C) 99 && k.time[0] == 5);
	CHECK(k.code[N-1] == (C) 250 && k.time[N-1] == 1000);
}

// Lukija taulukon ulkopuolella: ei muutu.
template <class C>
static void testVirheellinenLukija(void)
{
	Kortti<C> k;
	k.aseta(0, 31, 100);
	k.aseta(1, 250, 500);
	Kortti<C> kopio = k;

	CHECK(emitmerge_lisaa(k.code, k.time, N, -1, (C) 32, (unsigned short) 200) == -1);
	CHECK(emitmerge_lisaa(k.code, k.time, N, N, (C) 32, (unsigned short) 200) == -1);
	CHECK(memcmp(k.code, kopio.code, sizeof(k.code)) == 0);
	CHECK(memcmp(k.time, kopio.time, sizeof(k.time)) == 0);
}

// Useita lisayksia perakkain tuottaa aikajarjestyksen.
template <class C>
static void testUseita(void)
{
	Kortti<C> k;
	k.aseta(0, 31, 100);
	k.aseta(1, 250, 900);
	int lukija = 1;
	const int koodit[] = {35, 33, 34, 32};
	const int ajat[]   = {500, 300, 400, 200};

	for (int i = 0; i < 4; i++) {
		CHECK(emitmerge_lisaa(k.code, k.time, N, lukija, (C) koodit[i], (unsigned short) ajat[i]) >= 0);
		lukija++;
		}
	for (int i = 1; i < lukija; i++)
		CHECK(k.time[i-1] <= k.time[i]);
	CHECK(k.code[lukija] == (C) 250);
	CHECK(k.code[1] == (C) 32 && k.code[2] == (C) 33 && k.code[3] == (C) 34 && k.code[4] == (C) 35);
}

// Kellosiirto: kortin 2 ja kortin 1 kellot ovat eri nollakohdissa.
static void testSiirto(void)
{
	// Sama kello ja sama lukemishetki: ei siirtoa.
	CHECK(emitmerge_siirto(500, 500, 10000, 10000, 10, 100) == 0);
	// Kortti 2 luettu 60 s (600 yksikkoa, ksek/sek = 1/10 s) myohemmin, kortin 2 kello
	// kulunut myos 60 s enemman: siirto 0.
	CHECK(emitmerge_siirto(500, 560, 10000, 10600, 1, 10) == 0);
	// Kortin 2 kello on 100 s edella samalla lukemishetkella: leimat siirtyvat -100 s.
	CHECK(emitmerge_siirto(500, 600, 10000, 10000, 1, 10) == -100);
	// Kortti 2 luettu 30 s myohemmin, mutta sen kello nollattu (L2 pienempi): siirto positiivinen.
	CHECK(emitmerge_siirto(500, 100, 10000, 10300, 1, 10) == 500 - 100 + 30);
}

// Laajennus: uusi sisaltaa vanhan ja enemman leimoja.
template <class C>
static void testLaajennus(void)
{
	Kortti<C> a, b, c;
	a.aseta(0, 31, 100); a.aseta(1, 33, 300); a.aseta(2, 250, 500);
	b.aseta(0, 31, 100); b.aseta(1, 32, 200); b.aseta(2, 33, 300); b.aseta(3, 250, 500);
	c.aseta(0, 31, 100); c.aseta(1, 32, 200); c.aseta(2, 33, 301); c.aseta(3, 250, 500);

	CHECK(emitmerge_laajennus(a.code, a.time, b.code, b.time, N));
	CHECK(!emitmerge_laajennus(b.code, b.time, a.code, a.time, N));	// vahemman leimoja
	CHECK(!emitmerge_laajennus(a.code, a.time, a.code, a.time, N));	// ei enemman
	CHECK(!emitmerge_laajennus(a.code, a.time, c.code, c.time, N));	// vanhan leiman aika muuttunut
}

// Sovitin testia varten: rata 31, 32, 33; lukija 250; kaikki ajat samassa kellossa
// (siirto asetetaan erikseen).
template <class C>
struct TestiEm {
	C ctrlcode[N];
	unsigned short ctrltime[N];
	TestiEm() { memset(ctrlcode, 0, sizeof(ctrlcode)); memset(ctrltime, 0, sizeof(ctrltime)); }
	void aseta(int i, int c, int t) { ctrlcode[i] = (C) c; ctrltime[i] = (unsigned short) t; }
};

template <class C>
struct TestiSovitin {
	bool rata;
	long delta;
	TestiSovitin() : rata(true), delta(0) {}
	bool kelvollinen(void) { return rata; }
	int tarkista(TestiEm<C> *em, int *oik)
	{
		int ensimmainen = 0;
		*oik = 0;
		for (int r = 31; r <= 33; r++) {
			bool on = false;
			for (int i = 0; i < N; i++)
				if (em->ctrlcode[i] == (C) r) on = true;
			if (on)
				(*oik)++;
			else if (!ensimmainen)
				ensimmainen = r - 30;
		}
		return ensimmainen;
	}
	int lukija(TestiEm<C> *em)
	{
		for (int i = 0; i < N; i++)
			if (em->ctrlcode[i] == (C) 250) return i;
		return 0;
	}
	bool kelpaa(TestiEm<C> *em, int j)
	{
		return em->ctrlcode[j] >= (C) 31 && em->ctrlcode[j] <= (C) 33;
	}
	int kerrat(TestiEm<C> *, int) { return 1; }
	long siirto(TestiEm<C> *, TestiEm<C> *) { return delta; }
};

// Puuttuva rasti loytyy kortilta 2: lisataan oikeaan kohtaan ja tulos on tayteen.
template <class C>
static void testTaydenna(void)
{
	TestiEm<C> e1, e2;
	TestiSovitin<C> k;
	e1.aseta(0, 31, 100); e1.aseta(1, 33, 300); e1.aseta(2, 250, 500);
	e2.aseta(0, 32, 200); e2.aseta(1, 250, 700);

	CHECK(emitmerge_taydenna(&e1, &e2, k, N) == 1);
	CHECK(e1.ctrlcode[1] == (C) 32 && e1.ctrltime[1] == 200);
	CHECK(e1.ctrlcode[3] == (C) 250);

	// Kortin 2 aika siirretaan kortin 1 kelloon.
	TestiEm<C> f1, f2;
	TestiSovitin<C> k2;
	k2.delta = -50;
	f1.aseta(0, 31, 100); f1.aseta(1, 33, 300); f1.aseta(2, 250, 500);
	f2.aseta(0, 32, 250); f2.aseta(1, 250, 700);
	CHECK(emitmerge_taydenna(&f1, &f2, k2, N) == 1);
	CHECK(f1.ctrlcode[1] == (C) 32 && f1.ctrltime[1] == 200);

	// Yhteinen rasti ankkurina: kellojen siirto (-1000) ei kelpaisi, mutta rasti 31 on
	// molemmilla korteilla ja antaa siirroksi -50. Puuttuva 32 tulee oikeaan kohtaan.
	TestiEm<C> h1, h2;
	TestiSovitin<C> k4;
	k4.delta = -1000;
	h1.aseta(0, 31, 100); h1.aseta(1, 33, 300); h1.aseta(2, 250, 500);
	h2.aseta(0, 31, 150); h2.aseta(1, 32, 250); h2.aseta(2, 33, 350); h2.aseta(3, 250, 700);
	CHECK(emitmerge_taydenna(&h1, &h2, k4, N) == 1);
	CHECK(h1.ctrlcode[0] == (C) 31 && h1.ctrltime[0] == 100);
	CHECK(h1.ctrlcode[1] == (C) 32 && h1.ctrltime[1] == 200);
	CHECK(h1.ctrlcode[2] == (C) 33 && h1.ctrltime[2] == 300);

	// Ankkuri vaikuttaa vain aikaan: kortilla 1 on vain 33, kortilla 2 on 31, 32, 33.
	// Kaikki siirtyvat ankkurin 33 mukaan (-50) ja jarjestys on 31, 32, 33.
	TestiEm<C> m1, m2;
	TestiSovitin<C> k5;
	k5.delta = -1000;
	m1.aseta(0, 33, 300); m1.aseta(1, 250, 500);
	m2.aseta(0, 31, 150); m2.aseta(1, 32, 250); m2.aseta(2, 33, 350); m2.aseta(3, 250, 700);
	CHECK(emitmerge_taydenna(&m1, &m2, k5, N) == 2);
	CHECK(m1.ctrlcode[0] == (C) 31 && m1.ctrltime[0] == 100);
	CHECK(m1.ctrlcode[1] == (C) 32 && m1.ctrltime[1] == 200);
	CHECK(m1.ctrlcode[2] == (C) 33 && m1.ctrltime[2] == 300);

	// Selvitys: siirretty aika alle 1 -> tila 3, ei kelpaa.
	TestiEm<C> s1, s2;
	TestiSovitin<C> k6;
	int tl[N];
	long aj[N];
	k6.delta = -1000;
	s1.aseta(0, 31, 100); s1.aseta(1, 33, 300); s1.aseta(2, 250, 500);
	s2.aseta(0, 32, 200); s2.aseta(1, 250, 700);
	CHECK(emitmerge_taydenna(&s1, &s2, k6, N, tl, aj) == 0);
	CHECK(tl[0] == 3 && aj[0] == -800);

	// Conflict: card 2 has control 33 at a time (500) that does not match card 1 (300), so the
	// cards disagree about the same control. Nothing is added; card 1 stays as it was.
	TestiEm<C> c1, c2;
	TestiSovitin<C> kc;
	c1.aseta(0, 31, 100); c1.aseta(1, 33, 300); c1.aseta(2, 250, 500);
	c2.aseta(0, 31, 100); c2.aseta(1, 32, 200); c2.aseta(2, 33, 500); c2.aseta(3, 250, 700);
	CHECK(emitmerge_taydenna(&c1, &c2, kc, N) == 0);
	CHECK(c1.ctrlcode[1] == (C) 33 && c1.ctrltime[1] == 300 && c1.ctrlcode[2] == (C) 250);

	// The punches without a partner on card 1 are marked 5, so they are not reported as absent from card 2
	int ctl[N];
	CHECK(emitmerge_taydenna(&c1, &c2, kc, N, ctl) == 0);
	CHECK(ctl[0] == 0 && ctl[1] == 5 && ctl[2] == 5);

	// Same visit tolerance is 10 s: control 33 on card 2 is 8 s after card 1 (same visit, 32 is added),
	// 15 s after card 1 it is a different time (conflict, nothing added).
	TestiEm<C> t1, t2, u1, u2;
	TestiSovitin<C> kt;
	t1.aseta(0, 31, 100); t1.aseta(1, 33, 300); t1.aseta(2, 250, 500);
	t2.aseta(0, 31, 100); t2.aseta(1, 32, 200); t2.aseta(2, 33, 308); t2.aseta(3, 250, 700);
	CHECK(emitmerge_taydenna(&t1, &t2, kt, N) == 1);
	CHECK(t1.ctrlcode[1] == (C) 32 && t1.ctrltime[1] == 200);
	u1.aseta(0, 31, 100); u1.aseta(1, 33, 300); u1.aseta(2, 250, 500);
	u2.aseta(0, 31, 100); u2.aseta(1, 32, 200); u2.aseta(2, 33, 315); u2.aseta(3, 250, 700);
	CHECK(emitmerge_taydenna(&u1, &u2, kt, N) == 0);
	CHECK(u1.ctrlcode[1] == (C) 33 && u1.ctrltime[1] == 300);

	// Siirretty aika menisi alle 1: leimaa ei kayteta.
	TestiEm<C> g1, g2;
	TestiSovitin<C> k3;
	k3.delta = -1000;
	g1.aseta(0, 31, 100); g1.aseta(1, 33, 300); g1.aseta(2, 250, 500);
	g2.aseta(0, 32, 200); g2.aseta(1, 250, 700);
	CHECK(emitmerge_taydenna(&g1, &g2, k3, N) == 0);
	CHECK(g1.ctrlcode[1] == (C) 33);
}

// Kortti 1 on jo tayteen, rataa ei ole tai kortilla 2 ei ole puuttuvaa: ei muutu.
template <class C>
static void testTaydennaEiMuutu(void)
{
	TestiEm<C> e1, e2;
	TestiSovitin<C> k;
	e1.aseta(0, 31, 100); e1.aseta(1, 32, 200); e1.aseta(2, 33, 300); e1.aseta(3, 250, 500);
	e2.aseta(0, 32, 250); e2.aseta(1, 250, 700);
	CHECK(emitmerge_taydenna(&e1, &e2, k, N) == 0);
	CHECK(e1.ctrltime[1] == 200);	// ensimmaisen kortin aika sailyy

	TestiEm<C> f1, f2;
	f1.aseta(0, 31, 100); f1.aseta(1, 250, 500);
	f2.aseta(0, 40, 200); f2.aseta(1, 250, 700);	// 40 ei kuulu radalle
	CHECK(emitmerge_taydenna(&f1, &f2, k, N) == 0);
	CHECK(f1.ctrlcode[1] == (C) 250);

	TestiSovitin<C> ei;
	ei.rata = false;
	CHECK(emitmerge_taydenna(&f1, &f2, ei, N) == -1);
}

// Adapter for a butterfly course: 31, 32, 33, 32, 34 (control 32 is visited twice).
// A check matches the punches of the card in order against the course.
template <class C>
struct TestiSovitinB {
	long delta;
	TestiSovitinB() : delta(0) {}
	bool kelvollinen(void) { return true; }
	int tarkista(TestiEm<C> *em, int *oik)
	{
		static const int rata[5] = {31, 32, 33, 32, 34};
		int pos = 0;
		for (int i = 0; i < N; i++)
			if (em->ctrltime[i] && em->ctrlcode[i] >= (C) 31 && em->ctrlcode[i] <= (C) 34 &&
				pos < 5 && em->ctrlcode[i] == (C) rata[pos])
				pos++;
		*oik = pos;
		return pos == 5 ? 0 : pos + 1;
	}
	int lukija(TestiEm<C> *em)
	{
		for (int i = 0; i < N; i++)
			if (em->ctrlcode[i] == (C) 250) return i;
		return 0;
	}
	bool kelpaa(TestiEm<C> *em, int j)
	{
		return em->ctrlcode[j] >= (C) 31 && em->ctrlcode[j] <= (C) 34;
	}
	int kerrat(TestiEm<C> *em, int j) { return em->ctrlcode[j] == (C) 32 ? 2 : 1; }
	long siirto(TestiEm<C> *, TestiEm<C> *) { return delta; }
};

// Butterfly course: the same control twice must not be taken as "already on card 1"
// just because the code is there.
template <class C>
static void testPerhosrata(void)
{
	TestiSovitinB<C> k;

	// Card 1 lacks the second visit of 32.
	TestiEm<C> a1, a2;
	a1.aseta(0, 31, 100); a1.aseta(1, 32, 200); a1.aseta(2, 33, 300); a1.aseta(3, 34, 500); a1.aseta(4, 250, 600);
	a2.aseta(0, 31, 100); a2.aseta(1, 32, 200); a2.aseta(2, 33, 300); a2.aseta(3, 32, 400); a2.aseta(4, 34, 500);
	a2.aseta(5, 250, 700);
	CHECK(emitmerge_taydenna(&a1, &a2, k, N) == 1);
	CHECK(a1.ctrlcode[1] == (C) 32 && a1.ctrltime[1] == 200);
	CHECK(a1.ctrlcode[3] == (C) 32 && a1.ctrltime[3] == 400);
	CHECK(a1.ctrlcode[4] == (C) 34 && a1.ctrltime[4] == 500);
	CHECK(a1.ctrlcode[5] == (C) 250);

	// Card 1 lacks the first visit of 32 (it has only the second one).
	TestiEm<C> b1, b2;
	b1.aseta(0, 31, 100); b1.aseta(1, 33, 300); b1.aseta(2, 32, 400); b1.aseta(3, 34, 500); b1.aseta(4, 250, 600);
	b2 = a2;
	CHECK(emitmerge_taydenna(&b1, &b2, k, N) == 1);
	CHECK(b1.ctrlcode[1] == (C) 32 && b1.ctrltime[1] == 200);
	CHECK(b1.ctrlcode[3] == (C) 32 && b1.ctrltime[3] == 400);

	// Same, card 2 clock is 50 s ahead: the shift comes from the other controls.
	TestiEm<C> c1, c2;
	TestiSovitinB<C> kc;
	kc.delta = -50;
	c1 = b1;
	c1 = TestiEm<C>();
	c1.aseta(0, 31, 100); c1.aseta(1, 33, 300); c1.aseta(2, 32, 400); c1.aseta(3, 34, 500); c1.aseta(4, 250, 600);
	c2.aseta(0, 31, 150); c2.aseta(1, 32, 250); c2.aseta(2, 33, 350); c2.aseta(3, 32, 450); c2.aseta(4, 34, 550);
	c2.aseta(5, 250, 750);
	CHECK(emitmerge_taydenna(&c1, &c2, kc, N) == 1);
	CHECK(c1.ctrlcode[1] == (C) 32 && c1.ctrltime[1] == 200);

	// Card 1 has the first visit, card 2 has only the second one: it is a different visit
	// (400 s later than card 1's), so it is added.
	TestiEm<C> e1, e2;
	e1.aseta(0, 31, 100); e1.aseta(1, 32, 200); e1.aseta(2, 33, 300); e1.aseta(3, 34, 500); e1.aseta(4, 250, 600);
	e2.aseta(0, 31, 100); e2.aseta(1, 33, 300); e2.aseta(2, 32, 400); e2.aseta(3, 34, 500); e2.aseta(4, 250, 700);
	CHECK(emitmerge_taydenna(&e1, &e2, k, N) == 1);
	CHECK(e1.ctrlcode[3] == (C) 32 && e1.ctrltime[3] == 400);

	// Card 2 lacks the same visit: nothing to add.
	TestiEm<C> f1, f2;
	f1.aseta(0, 31, 100); f1.aseta(1, 32, 200); f1.aseta(2, 33, 300); f1.aseta(3, 34, 500); f1.aseta(4, 250, 600);
	f2 = f1;
	f2.ctrltime[4] = 700;
	CHECK(emitmerge_taydenna(&f1, &f2, k, N) == 0);
	CHECK(f1.ctrlcode[3] == (C) 34 && f1.ctrltime[3] == 500);
}

// Useita puuttuvia rasteja (H75: 10 rastia, koodit 31..40, lukija 250). Sovitin toimii kuten
// ohjelman tarkistus: tarkista_oik laskee vain radan lopun katkeamattoman ketjun (jarj = false),
// emitmerge_jarjestetyt laskee oikeassa kohdassa olevat rastit (jarj = true, ohjelman nykyinen).
template <class C>
struct TestiSovitinS {
	bool jarj;
	long delta;
	TestiSovitinS(bool j) : jarj(j), delta(0) {}
	struct Jm {
		TestiEm<C> *em;
		int lk;
		bool rasti(int) { return true; }
		bool leima(int j) { return j < lk && em->ctrltime[j] && em->ctrlcode[j] >= (C) 31 && em->ctrlcode[j] <= (C) 40; }
		bool vastaa(int k, int j) { return em->ctrlcode[j] == (C) (31 + k); }
	};
	bool kelvollinen(void) { return true; }
	int lukija(TestiEm<C> *em)
	{
		for (int i = 0; i < N; i++)
			if (em->ctrlcode[i] == (C) 250) return i;
		return 0;
	}
	int tarkista(TestiEm<C> *em, int *oik)
	{
		int lk = lukija(em), ketju = 0, k = 9, j = lk - 1;
		while (k >= 0 && j >= 0 && em->ctrltime[j] && em->ctrlcode[j] == (C) (31 + k)) {
			ketju++;
			k--;
			j--;
			}
		*oik = ketju;
		if (jarj) {
			Jm jm;
			jm.em = em;
			jm.lk = lk;
			int o2 = emitmerge_jarjestetyt(10, lk, jm);
			if (o2 > *oik)
				*oik = o2;
			}
		// kaikki rastit oikeassa jarjestyksessa = 10 jarjestettya rastia
		Jm jm2;
		jm2.em = em;
		jm2.lk = lk;
		return emitmerge_jarjestetyt(10, lk, jm2) == 10 ? 0 : 1;
	}
	bool kelpaa(TestiEm<C> *em, int j) { return em->ctrlcode[j] >= (C) 31 && em->ctrlcode[j] <= (C) 40; }
	int kerrat(TestiEm<C> *, int) { return 1; }
	long siirto(TestiEm<C> *, TestiEm<C> *) { return delta; }
};

// Kortti: rastit pos[0..n-1] (1..10) aikoina 100*pos, lukija viimeisena ajassa 2000
template <class C>
static void teeKortti(TestiEm<C> *e, const int *pos, int n)
{
	for (int i = 0; i < n; i++)
		e->aseta(i, 30 + pos[i], 100 * pos[i]);
	e->aseta(n, 250, 2000);
}

template <class C>
static int taydennaS(const int *p1, int n1, const int *p2, int n2, bool jarj, int *taysi)
{
	TestiEm<C> a, b;
	TestiSovitinS<C> k(jarj);
	int o, lisatty;

	teeKortti(&a, p1, n1);
	teeKortti(&b, p2, n2);
	lisatty = emitmerge_taydenna(&a, &b, k, N);
	*taysi = k.tarkista(&a, &o) == 0;
	return lisatty;
}

template <class C>
static void testUseitaPuuttuu(void)
{
	static const int kaikki[10] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
	static const int k379[7] = {1, 2, 4, 5, 6, 8, 10};
	static const int k5[9] = {1, 2, 3, 4, 6, 7, 8, 9, 10};
	static const int p37[2] = {3, 7};
	static const int p1_5[5] = {1, 2, 3, 4, 5};
	static const int p4[3] = {4, 6, 5};
	int taysi;

	// 3, 7 ja 9 puuttuvat, kortti 2 on taydellinen: kaikki aukot taytetaan
	CHECK(taydennaS<C>(k379, 7, kaikki, 10, true, &taysi) == 3 && taysi);
	// vanha laskenta (vain lopun ketju): vain viimeinen aukko tayttyy
	CHECK(taydennaS<C>(k379, 7, kaikki, 10, false, &taysi) == 1 && !taysi);
	// kortti 2:lla vain 3 ja 7: molemmat lisataan, 9 puuttuu viela
	CHECK(taydennaS<C>(k379, 7, p37, 2, true, &taysi) == 2 && !taysi);
	CHECK(taydennaS<C>(k379, 7, p37, 2, false, &taysi) == 0 && !taysi);
	// tyhja kortti 1, kortti 2:lla 1..5
	CHECK(taydennaS<C>(k379, 0, p1_5, 5, true, &taysi) == 5 && !taysi);
	CHECK(taydennaS<C>(k379, 0, p1_5, 5, false, &taysi) == 0 && !taysi);
	// yksi aukko: toimii kummallakin tavalla
	CHECK(taydennaS<C>(k5, 9, kaikki, 10, true, &taysi) == 1 && taysi);
	CHECK(taydennaS<C>(k5, 9, kaikki, 10, false, &taysi) == 1 && taysi);
	// vaarassa jarjestyksessa oleva rasti 5 (6:n jalkeen) ei lisaannu
	{
		TestiEm<C> a, b;
		TestiSovitinS<C> k(true);

		teeKortti(&a, k5, 9);
		b.aseta(0, 34, 400);
		b.aseta(1, 36, 600);
		b.aseta(2, 35, 650);
		b.aseta(3, 250, 2000);
		CHECK(emitmerge_taydenna(&a, &b, k, N) == 0);
		(void) p4;
		}
}

// The time of a control taken from card 2 and the neighbours on card 1 / card 2.
// Course 31..40 (positions 1..10), card 1 has all but position 3 at 100 s * position.
// The check is the program's: a punch that ends up out of course order does not count.
template <class C>
static void testNaapurit(void)
{
	static const int k3[9] = {1, 2, 4, 5, 6, 7, 8, 9, 10};
	int tl[N], o;
	long aj[N];

	// 1. Missing control 3 only on card 2, its time is between controls 2 (200) and 4 (400): added.
	{
		TestiEm<C> a, b;
		TestiSovitinS<C> k(true);

		teeKortti(&a, k3, 9);
		b.aseta(0, 33, 300); b.aseta(1, 250, 2000);
		CHECK(emitmerge_taydenna(&a, &b, k, N) == 1);
		CHECK(a.ctrlcode[2] == (C) 33 && a.ctrltime[2] == 300);
		CHECK(k.tarkista(&a, &o) == 0);
		}
	// 2. Its time is after control 4 (450 > 400): the punch would be out of order, so it is not added.
	{
		TestiEm<C> a, b;
		TestiSovitinS<C> k(true);

		teeKortti(&a, k3, 9);
		b.aseta(0, 33, 450); b.aseta(1, 250, 2000);
		CHECK(emitmerge_taydenna(&a, &b, k, N, tl, aj) == 0);
		CHECK(tl[0] == 4);
		CHECK(a.ctrlcode[2] == (C) 34);
		}
	// 3. Its time is before control 2 (150 < 200): not added.
	{
		TestiEm<C> a, b;
		TestiSovitinS<C> k(true);

		teeKortti(&a, k3, 9);
		b.aseta(0, 33, 150); b.aseta(1, 250, 2000);
		CHECK(emitmerge_taydenna(&a, &b, k, N) == 0);
		CHECK(a.ctrlcode[1] == (C) 32 && a.ctrlcode[2] == (C) 34);
		}
	// 4. Only the order is checked: a time just after control 2 (201 s, 199 s before control 4) is
	//    added; there is no plausibility check of the leg times.
	{
		TestiEm<C> a, b;
		TestiSovitinS<C> k(true);

		teeKortti(&a, k3, 9);
		b.aseta(0, 33, 201); b.aseta(1, 250, 2000);
		CHECK(emitmerge_taydenna(&a, &b, k, N) == 1);
		CHECK(a.ctrlcode[2] == (C) 33 && a.ctrltime[2] == 201);
		}
	// 5. Card 2 has the previous (2) and the next (4) control too, its clock is 60 s ahead: the
	//    two common controls give the shift, control 3 lands at 300.
	{
		TestiEm<C> a, b;
		TestiSovitinS<C> k(true);

		teeKortti(&a, k3, 9);
		b.aseta(0, 32, 260); b.aseta(1, 33, 360); b.aseta(2, 34, 460); b.aseta(3, 250, 2060);
		CHECK(emitmerge_taydenna(&a, &b, k, N, tl, aj) == 1);
		CHECK(tl[0] == 1 && tl[1] == 2);	// 2 already on card 1, 3 added (the merge stops: course complete)
		CHECK(a.ctrlcode[2] == (C) 33 && a.ctrltime[2] == 300);
		CHECK(a.ctrltime[1] == 200 && a.ctrltime[3] == 400);	// card 1 times stay
		}
	// 6. Same, but control 3 on card 2 is far from the other two (card 2 clock was changed): with the
	//    shift of the nearest common control it lands after control 8, out of order: not added.
	{
		TestiEm<C> a, b;
		TestiSovitinS<C> k(true);

		teeKortti(&a, k3, 9);
		b.aseta(0, 32, 260); b.aseta(1, 33, 900); b.aseta(2, 34, 460); b.aseta(3, 250, 2060);
		CHECK(emitmerge_taydenna(&a, &b, k, N) == 0);
		CHECK(a.ctrlcode[2] == (C) 34);
		}
	// 7. Card 2 has only the neighbours (2 and 4), not control 3: nothing is added.
	{
		TestiEm<C> a, b;
		TestiSovitinS<C> k(true);

		teeKortti(&a, k3, 9);
		b.aseta(0, 32, 200); b.aseta(1, 34, 400); b.aseta(2, 250, 2000);
		CHECK(emitmerge_taydenna(&a, &b, k, N) == 0);
		CHECK(a.ctrlcode[2] == (C) 34);
		}
	// 8. Card 2 has the previous control (2) and the missing one (3), not the next: control 2 is the
	//    anchor, control 3 lands at 300 with a 60 s clock difference.
	{
		TestiEm<C> a, b;
		TestiSovitinS<C> k(true);

		teeKortti(&a, k3, 9);
		b.aseta(0, 32, 260); b.aseta(1, 33, 360); b.aseta(2, 250, 2060);
		CHECK(emitmerge_taydenna(&a, &b, k, N) == 1);
		CHECK(a.ctrlcode[2] == (C) 33 && a.ctrltime[2] == 300);
		}
	// 9. Card 2 has the missing one (3) and the next (4), not the previous.
	{
		TestiEm<C> a, b;
		TestiSovitinS<C> k(true);

		teeKortti(&a, k3, 9);
		b.aseta(0, 33, 360); b.aseta(1, 34, 460); b.aseta(2, 250, 2060);
		CHECK(emitmerge_taydenna(&a, &b, k, N) == 1);
		CHECK(a.ctrlcode[2] == (C) 33 && a.ctrltime[2] == 300);
		}
	// Clock corrections must not reverse the order in which card 2 recorded two punches: card 2
	// has 33 before 32, but the shifts from controls 31 and 34 would put 32 first.
	{
		TestiEm<C> a, b;
		TestiSovitinS<C> k(true);
		const int first[] = {1, 4, 5, 6, 7, 8, 9, 10};
		int matched = 0;

		teeKortti(&a, first, 8);
		b.aseta(0, 31, 100);
		b.aseta(1, 33, 200);
		b.aseta(2, 32, 204);
		b.aseta(3, 34, 409);
		b.aseta(4, 250, 2000);
		CHECK(emitmerge_taydenna(&a, &b, k, N) == 0);
		CHECK(k.tarkista(&a, &matched) != 0);
		}
}

template <class C>
static void ajaKaikki(void)
{
	testLaajennus<C>();
	testTaydenna<C>();
	testTaydennaEiMuutu<C>();
	testPerhosrata<C>();
	testUseitaPuuttuu<C>();
	testNaapurit<C>();
	testKeskelle<C>();
	testAlkuun<C>();
	testLoppuun<C>();
	testSamaAika<C>();
	testToistuvatLukijarivit<C>();
	testTaysi<C>();
	testViimeinenPaikka<C>();
	testVirheellinenLukija<C>();
	testUseita<C>();
}

static void testTulos(void)
{
	CHECK(emitmerge_tulos(0) == 0);
	CHECK(emitmerge_tulos(-1) == -1);
	CHECK(emitmerge_tulos(3) == 3);
	// Kello nollattu kesken radan (-2): ei hyvaksytty, ei virhe
	CHECK(emitmerge_tulos(-2) > 0);
}

int main(void)
{
	testTulos();
	testSiirto();
	ajaKaikki<unsigned char>();   // Juk: UCHAR ctrlcode[]
	ajaKaikki<char>();            // Hk: char ctrlcode[] (koodi 250 on etumerkillinen)
	printf("%d tarkistusta, %d virhetta\n", checks, failures);
	return failures == 0 ? 0 : 1;
}
