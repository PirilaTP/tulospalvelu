#!/usr/bin/env python3
"""Make a relay test competition from the public IOF XML 3.0 start list and
result list of a real relay, with the people replaced (pseudonymised).

Writes into OUTPUT_DIR the files ViestiWin and ViestiMaali open:

  KilpSrj.xml       classes with their legs: course length of each leg and two
                    intermediate time points per leg (controls that every course
                    variant of the leg visits; distances estimated from the
                    split times), class start time from the start list.
  KILP.DAT          the teams as before the start: club, team number, bib,
                    class, and per leg the runner and the emit card. Legs the
                    start list leaves empty stay empty (runner order not given).
  leg_results.csv   what happened in the race, per team and leg, without names:
                    status, leg time and the times at the intermediate points
                    (for simulating the race later).

What is replaced, and what is kept:
  runners      first and last names drawn from common Finnish names by the sex
               the class implies (H men, D women), each pair unique and none an
               original pair;
  emit cards   new unique numbers with as many digits;
  event        title and code replaced.
  Clubs, team names and numbers, bibs, classes, runner order, start times and
  courses are as in the original. Names and cards of the original are searched
  for in every output file at the end; the tool fails if one is found.

The result is reproducible: the same sources and --seed give the same files.

Usage (from TPsource/V52):
  python3 -I Tests/tools/make_relay_competition.py START_LIST.xml RESULTS.xml OUTPUT_DIR
      --title "SM-viesti 2026 (testiaineisto)" --code TESTIVIESTI [--seed 1]

Record layout: doc/arkkitehtuuri/tiedostomuodot.md ("KILP.DAT: viestitietue"),
Juk/VDef.h (kilptietue, osrec; #pragma pack(1)), Juk/vkilp.cpp (nollaa, setNimi).
Strings of the relay record are UTF-8 (Juk/VInit.cpp forces kilpparam.chars to
'8'). Standard library only.
"""

import argparse
import collections
import csv
import datetime
import os
import random
import re
import statistics
import struct
import sys
import xml.etree.ElementTree as ET

NS = {'i': 'http://www.orienteering.org/datastandard/3.0'}

# ---------------------------------------------------------------------------
# Names: common Finnish first names and surnames, as in anonymize_competition.py.

MALE = """Aapo Aarne Aarni Aatu Ahti Aki Aleksi Antero Antti Ari Arto Asko Atte Eemeli
Eero Eetu Elias Elmeri Erkki Esa Harri Heikki Henri Hannu Ilkka Ilmari Jaakko Jani
Janne Jari Jarmo Jere Jesse Johannes Joni Jouko Jouni Juha Juhani Juho Jukka Jussi
Juuso Jyrki Kai Kalle Kari Kasper Keijo Kimmo Kristian Kalevi Lasse Lauri Leevi
Markku Marko Markus Martti Matias Matti Mauri Mika Mikael Mikko Niilo Niko
Olavi Oliver Onni Oskari Otto Paavo Pasi Pauli Pekka Pentti Petri Petteri Raimo
Rasmus Reijo Riku Risto Sakari Sami Samuli Santeri Seppo Simo Sulo Tapani Tapio
Teemu Tero Timo Toni Topi Tuomas Tuomo Urho Valtteri Veikko Veli Vesa Väinö Ville
Viljami Voitto Yrjö""".split()

FEMALE = """Aino Aila Aili Anna Anne Anneli Anni Annika Anu Arja Eeva Eija Eila Elina
Elisa Ella Ellen Elli Emilia Emma Enni Essi Hanna Heidi Heini Helena Helmi Hilkka
Iida Iiris Inkeri Irma Jaana Jenna Jenni Johanna Jonna Julia Kaarina Kaija Katja
Kerttu Kirsi Kristiina Laura Leena Liisa Lotta Maarit Maija Marja Marjatta Marika
Merja Miia Milla Minna Mirja Netta Niina Noora Oona Paula Päivi Pia Pirjo Pirkko
Raili Riikka Riitta Ronja Saara Sanna Sari Satu Seija Siiri Sini Sirpa Sofia
Suvi Taina Tanja Terhi Tiina Tuija Tuula Ulla Veera Venla Vilma Virpi Aada
Säde Tyyne Hillevi Kyllikki Ilona""".split()

SURNAMES = """Ahonen Aho Airaksinen Anttila Auvinen Eskola Halonen Hakala Hämäläinen
Hannula Harju Heikkinen Heinonen Heiskanen Helenius Hiltunen Hirvonen Holopainen
Honkanen Huttunen Hyvönen Ikonen Jaakkola Jokinen Jääskeläinen Kallio Karjalainen
Karppinen Kauppinen Keskinen Kettunen Kinnunen Kivelä Koivisto Koivula Kokkonen
Korhonen Koskinen Kurki Kuusisto Kärkkäinen Laakso Lahtinen Laine Laitinen Lampinen
Lehtonen Leinonen Leppänen Lindholm Lindroos Lundqvist Luoma Mattila Miettinen
Mustonen Mäkelä Mäkinen Mäkiranta Määttä Nevala Niemi Nieminen Nurmi Nyström
Ojala Oksanen Paananen Parviainen Peltonen Pesonen Pietilä Pitkänen Pulkkinen
Rantanen Rautio Räsänen Saarinen Salminen Salonen Savolainen Seppälä Sirola
Söderberg Tanskanen Tikkanen Toivonen Tuominen Turunen Vainio Valtonen Vartiainen
Virtanen Väisänen Wikström Ylönen Ahola Alanko Huhtala Hurme Juntunen Kangas
Kantola Kiiskinen Kemppainen Kolehmainen Lindqvist Manninen Moilanen Nykänen
Pajunen Penttinen Rissanen Ruotsalainen Sundqvist Tervo Tolonen Vilén Österman
Öhman Åkerman Blomqvist Grönroos Hägg Sjöberg Lönnqvist""".split()

# ---------------------------------------------------------------------------
# Relay record (doc/arkkitehtuuri/tiedostomuodot.md, "KILP.DAT: viestitietue")

BASE_SIZE = 138                 # kilprecsize0
LEG_SIZE = 148                  # osrecsize0 (HAJONTA 8)
SPLIT_SIZE = 6                  # vatp: INT32 aika, INT16 sija
TMAALI0 = -24 * 3600 * 1000     # "no time" (Tp/TpDef.h)
INTERMEDIARIES = 2              # intermediate time points per leg
HEADER_TIMES = 16               # maaliajat[10] after the dbboxm header fields

# kilptietue: kilpstatus 0, kilpno 2, paivitys 4, seura[51] 8, joukkue 59,
# sarja 61, maa[4] 63, joukkid 67, joukknimi[31] 71, piiri 102, ilmlista 104,
# pisteet[3] 106, era 118, txt[14] 120, flag[4] 134
B_KILPNO, B_SEURA, B_JOUKKUE, B_SARJA, B_MAA = 2, 8, 59, 61, 63
# osrec: nimi[41] 0, lisno 41, osseura[31] 45, arvo[16] 76, hajonta[9] 92,
# badge[2] 101, laina[2] 109, union 111, uusi 126, seuranta 127, kone 128,
# ossija 130, ylahto 132, lahtolaji 136, keskhyl 137, ampsakot[6] 138, sakko 144
L_NIMI, L_BADGE, L_YLAHTO, L_KESKHYL = 0, 101, 132, 137


def put_text(buf, off, size, text):
    """UTF-8 text in a char[size] field, cut at a character boundary."""
    data = text.encode('utf-8')
    while len(data) > size - 1:
        text = text[:-1]
        data = text.encode('utf-8')
    buf[off:off + len(data)] = data


def leg_bytes(valuku, name='', badge=0):
    """One leg as osrec::nollaa leaves it, with a runner and card when given."""
    leg = bytearray(LEG_SIZE + (valuku + 1) * SPLIT_SIZE)
    if name:
        put_text(leg, L_NIMI, 41, name)
    struct.pack_into('<i', leg, L_BADGE, badge)
    struct.pack_into('<i', leg, L_YLAHTO, TMAALI0)
    leg[L_KESKHYL] = ord('-')
    for i in range(valuku + 1):
        struct.pack_into('<ih', leg, LEG_SIZE + i * SPLIT_SIZE, TMAALI0, 0)
    return leg


# ---------------------------------------------------------------------------
# Sources

def text(node, path):
    return (node.findtext(path, namespaces=NS) or '').strip()


def seconds_of_day(iso):
    t = datetime.datetime.fromisoformat(iso)
    return t.hour * 3600 + t.minute * 60 + t.second


class Team:
    def __init__(self, cls, name, club, bib):
        self.cls, self.name, self.club, self.bib = cls, name, club, bib
        self.legs = {}          # leg number -> (family, given, card)


def read_start_list(path):
    """Classes in order, and the teams with their runners."""
    root = ET.parse(path).getroot()
    classes, teams, starts = [], [], collections.defaultdict(list)
    for cs in root.findall('i:ClassStart', NS):
        cls = text(cs, 'i:Class/i:Name')
        classes.append(cls)
        for ts in cs.findall('i:TeamStart', NS):
            team = Team(cls, text(ts, 'i:Name'), text(ts, 'i:Organisation/i:Name'),
                        int(text(ts, 'i:BibNumber')))
            for m in ts.findall('i:TeamMemberStart', NS):
                s = m.find('i:Start', NS)
                leg = int(text(s, 'i:Leg'))
                card = text(s, 'i:ControlCard')
                team.legs[leg] = (text(m, 'i:Person/i:Name/i:Family'),
                                  text(m, 'i:Person/i:Name/i:Given'),
                                  int(card) if card.isdigit() else 0)
                if leg == 1 and text(s, 'i:StartTime'):
                    starts[cls].append(seconds_of_day(text(s, 'i:StartTime')))
            teams.append(team)
    return classes, teams, {c: min(v) for c, v in starts.items()}


def read_results(path):
    """Per class and leg: course length (m), the legs run, and per team and leg
    the result with split times. Also every name and card in the file."""
    root = ET.parse(path).getroot()
    lengths = collections.defaultdict(list)
    runs = collections.defaultdict(list)            # (class, leg) -> [{code: time}, total]
    results = {}                                    # (bib, leg) -> dict
    names = set()
    for cr in root.findall('i:ClassResult', NS):
        cls = text(cr, 'i:Class/i:Name')
        for tr in cr.findall('i:TeamResult', NS):
            bib = int(text(tr, 'i:BibNumber'))
            for m in tr.findall('i:TeamMemberResult', NS):
                names.add((text(m, 'i:Person/i:Name/i:Family'), text(m, 'i:Person/i:Name/i:Given')))
                r = m.find('i:Result', NS)
                leg = int(text(r, 'i:Leg'))
                length = text(r, 'i:Course/i:Length')
                if length.isdigit():
                    lengths[(cls, leg)].append(int(length))
                splits = {}
                for st in r.findall('i:SplitTime', NS):
                    code, t = text(st, 'i:ControlCode'), text(st, 'i:Time')
                    if code.isdigit() and t.isdigit():
                        splits[int(code)] = int(t)
                status = text(r, 'i:Status')
                total = text(r, 'i:Time')
                total = int(total) if total.isdigit() else None
                if status == 'OK' and total:
                    runs[(cls, leg)].append((splits, total))
                results[(bib, leg)] = dict(status=status, time=total, splits=splits)
    return lengths, runs, results, names


def intermediate_points(runs):
    """Two controls every course variant of the leg visits: the one nearest the
    middle and the last one before the finish, with their share of the course."""
    common = None
    for splits, _ in runs:
        common = set(splits) if common is None else common & set(splits)
    if not common:
        return []
    share = {}
    for code in common:
        share[code] = statistics.median(s[code] / total for s, total in runs if total)
    inside = [c for c in common if 0.05 < share[c] < 0.995]
    if not inside:
        return []
    middle = min(inside, key=lambda c: abs(share[c] - 0.5))
    last = max(inside, key=lambda c: share[c])
    points = [middle] if middle == last else [middle, last]
    return [(c, share[c]) for c in sorted(points, key=lambda c: share[c])]


# ---------------------------------------------------------------------------
# Pseudonyms

class Numbers:
    """New unique numbers with as many digits as the originals; none is an original."""

    def __init__(self, rnd, originals):
        self.rnd, self.originals, self.used, self.map = rnd, set(originals), set(), {}

    def __call__(self, n):
        if n == 0:
            return 0
        if n not in self.map:
            digits = len(str(n))
            while True:
                m = self.rnd.randint(10 ** (digits - 1), 10 ** digits - 1)
                if m not in self.originals and m not in self.used:
                    break
            self.used.add(m)
            self.map[n] = m
        return self.map[n]


def make(start_list, results_xml, out, title, code, seed):
    rnd = random.Random(seed)
    classes, teams, class_start = read_start_list(start_list)
    lengths, runs, results, result_names = read_results(results_xml)
    legs = max(max(t.legs) for t in teams if t.legs)
    valuku = INTERMEDIARIES

    orig_names = set(result_names)
    orig_cards = set()
    for t in teams:
        for family, given, card in t.legs.values():
            orig_names.add((family, given))
            orig_cards.add(card)
    orig_cards.discard(0)
    cards = Numbers(rnd, orig_cards)
    used_pairs = set()

    def new_name(cls):
        firsts = FEMALE if cls.startswith('D') else MALE
        while True:
            pair = (rnd.choice(SURNAMES), rnd.choice(firsts))
            if pair not in used_pairs and pair not in orig_names:
                used_pairs.add(pair)
                return pair

    # Classes: legs, lengths and intermediate points.
    points = {}
    for cls in classes:
        for leg in range(1, legs + 1):
            points[(cls, leg)] = intermediate_points(runs.get((cls, leg), []))

    os.makedirs(out, exist_ok=True)
    write_kilpsrj(os.path.join(out, 'KilpSrj.xml'), title, code, classes, legs, valuku,
                  class_start, lengths, points, results_xml)

    # KILP.DAT
    recl = BASE_SIZE + legs * (LEG_SIZE + (valuku + 1) * SPLIT_SIZE)
    data = bytearray()
    header = bytearray(recl)
    struct.pack_into('<4H', header, 0, 0xFFFF, 0, 0, 1 + len(teams))
    data += header
    stats = collections.Counter()
    for t in teams:
        rec = bytearray(BASE_SIZE)
        struct.pack_into('<h', rec, B_KILPNO, t.bib)
        put_text(rec, B_SEURA, 51, t.club)
        number = re.search(r'(\d+)\s*$', t.name)
        struct.pack_into('<h', rec, B_JOUKKUE, int(number.group(1)) if number else 1)
        struct.pack_into('<h', rec, B_SARJA, classes.index(t.cls))
        put_text(rec, B_MAA, 4, 'FIN')
        for leg in range(1, legs + 1):
            if leg in t.legs:
                family, given = new_name(t.cls)
                rec += leg_bytes(valuku, '%s|%s' % (family, given), cards(t.legs[leg][2]))
                stats['runners'] += 1
            else:
                rec += leg_bytes(valuku)
                stats['open legs'] += 1
        data += rec
        stats['teams'] += 1
    with open(os.path.join(out, 'KILP.DAT'), 'wb') as f:
        f.write(data)

    # leg_results.csv: no names, keyed by bib and leg.
    with open(os.path.join(out, 'leg_results.csv'), 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f)
        w.writerow(['bib', 'class', 'leg', 'status', 'time_s']
                   + ['va%d_s' % (i + 1) for i in range(valuku)])
        for t in teams:
            for leg in range(1, legs + 1):
                r = results.get((t.bib, leg))
                if r is None:
                    continue
                vas = []
                for i in range(valuku):
                    pts = points[(t.cls, leg)]
                    vas.append(r['splits'].get(pts[i][0], '') if i < len(pts) else '')
                w.writerow([t.bib, t.cls, leg, r['status'], r['time'] or ''] + vas)

    check(out, orig_names, orig_cards, recl, legs, valuku)
    return stats, recl, legs, valuku


def km(metres):
    return ('%.1f' % (metres / 1000)).replace('.', ',')


def write_kilpsrj(path, title, code, classes, legs, valuku, class_start, lengths, points, results_xml):
    date = ET.parse(results_xml).getroot().findtext('i:Event/i:StartTime/i:Date', namespaces=NS) or ''
    out = ['<?xml version="1.0" encoding="UTF-8" standalone="yes"?>',
           '<Event createTime="%s" creator="make_relay_competition.py">' % (date + 'T00:00:00'),
           '\t<Software>', '\t\t<VersionId>VI520</VersionId>', '\t\t<FileFormat>',
           '\t\t\t<Legs>%d</Legs>' % legs, '\t\t\t<Intermediaries>%d</Intermediaries>' % valuku,
           '\t\t</FileFormat>', '\t</Software>', '\t<EventData>',
           '\t\t<EventCode>%s</EventCode>' % code, '\t\t<Name>%s</Name>' % title,
           '\t\t<Date>%s</Date>' % date, '\t\t<Title>', '\t\t\t%s' % title, '\t\t</Title>',
           '\t\t<Sport>', '\t\t\t<Discipline>Orienteering</Discipline>', '\t\t</Sport>',
           '\t\t<Year>%s</Year>' % date[:4], '\t\t<LegCount>%d</LegCount>' % legs,
           '\t\t<ClassCount>%d</ClassCount>' % len(classes), '\t\t<Badge>Emit</Badge>',
           '\t</EventData>', '\t<Classes>']
    for no, cls in enumerate(classes, 1):
        s = class_start.get(cls, 11 * 3600)
        out += ['\t\t<Class ClassNo="%d">' % no, '\t\t\t<ClassId>%s</ClassId>' % cls,
                '\t\t\t<IdStart>0</IdStart>', '\t\t\t<BibShift>0</BibShift>',
                '\t\t\t<StartTime>%02d:%02d:%02d</StartTime>' % (s // 3600, s // 60 % 60, s % 60),
                '\t\t\t<StartGate>1</StartGate>', '\t\t\t<FinishGate>1</FinishGate>',
                '\t\t\t<Fee>', '\t\t\t\t<Full>0</Full>', '\t\t\t\t<Reduced>0</Reduced>', '\t\t\t</Fee>',
                '\t\t\t<LegCount>%d</LegCount>' % legs, '\t\t\t<ResultListOrder>0</ResultListOrder>',
                '\t\t\t<Legs>']
        for leg in range(1, legs + 1):
            length = statistics.median(lengths[(cls, leg)]) if lengths.get((cls, leg)) else 0
            out += ['\t\t\t\t<Leg LegNo="%d">' % leg, '\t\t\t\t\t<Distance>',
                    '\t\t\t\t\t\t<Value>%s</Value>' % km(length), '\t\t\t\t\t</Distance>']
            pts = points[(cls, leg)]
            if pts:
                out.append('\t\t\t\t\t<Intermediaries>')
                for order, (control, share) in enumerate(pts, 1):
                    out += ['\t\t\t\t\t\t<Intermediary Order="%d">' % order,
                            '\t\t\t\t\t\t\t<Distance>%s</Distance>' % km(length * share),
                            '\t\t\t\t\t\t\t<Id>%d</Id>' % control,
                            '\t\t\t\t\t\t\t<Public>Yes</Public>', '\t\t\t\t\t\t</Intermediary>']
                out.append('\t\t\t\t\t</Intermediaries>')
            out.append('\t\t\t\t</Leg>')
        out += ['\t\t\t</Legs>', '\t\t</Class>']
    out += ['\t</Classes>', '</Event>']
    with open(path, 'w', encoding='utf-8', newline='\r\n') as f:
        f.write('\n'.join(out) + '\n')


def check(out, names, cards, recl, legs, valuku):
    """No original name pair or card number may remain in the output files."""
    names = {(f, g) for f, g in names if f and g}
    for fn in os.listdir(out):
        raw = open(os.path.join(out, fn), 'rb').read()
        if fn == 'KILP.DAT':
            leg_size = LEG_SIZE + (valuku + 1) * SPLIT_SIZE
            for r in range(1, len(raw) // recl):
                for leg in range(legs):
                    base = r * recl + BASE_SIZE + leg * leg_size
                    name = raw[base:base + 41].split(b'\0')[0].decode('utf-8')
                    if '|' in name and tuple(name.split('|', 1)) in names:
                        sys.exit('KILP.DAT still contains the name %r' % name)
                    if struct.unpack_from('<i', raw, base + L_BADGE)[0] in cards:
                        sys.exit('KILP.DAT still contains an original card number')
        else:
            textual = raw.decode('utf-8')
            for family, given in names:
                for form in ('%s %s' % (given, family), '%s %s' % (family, given)):
                    if re.search(r'(?<!\w)%s(?!\w)' % re.escape(form), textual):
                        sys.exit('%s still contains the name %r' % (fn, form))
            for c in cards:
                if re.search(r'(?<!\d)%d(?!\d)' % c, textual):
                    sys.exit('%s still contains the card %d' % (fn, c))


def main():
    p = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    p.add_argument('start_list')
    p.add_argument('results')
    p.add_argument('out')
    p.add_argument('--title', required=True)
    p.add_argument('--code', required=True)
    p.add_argument('--seed', type=int, default=1)
    a = p.parse_args()
    stats, recl, legs, valuku = make(a.start_list, a.results, a.out, a.title, a.code, a.seed)
    print('%s: %d teams, %d runners, %d legs without a runner; %d legs, %d intermediate points, '
          'record %d bytes' % (a.out, stats['teams'], stats['runners'], stats['open legs'],
                               legs, valuku, recl))


if __name__ == '__main__':
    main()
