#!/usr/bin/env python3
"""Make a test data set from the data of a real individual competition (HK).

Replaces what identifies a person and keeps everything else, so that the data
still looks and behaves like a real competition:

  KILP.DAT  first and last names: drawn from common Finnish names, by the sex the
            class implies (H/M men, D/N women), each pair unique and none an
            original pair (single common names may recur, as in real life);
            licence numbers (lisno) and emit card numbers (badge, per stage):
            new unique numbers with as many digits;
            wrkoodi, arvo, yhdistys, joukkue, selitys: emptied if not empty.
            Clubs, countries, classes, bibs, start times, results: unchanged.
  EMIT.DAT  card numbers (badge, badge0) with the same mapping as KILP.DAT.
  KilpSrj.xml  event titles and event code replaced; classes unchanged.
  radat1.xml, seurat.csv  copied as they are (courses, the public club list).

Nothing else is copied: settings (laskenta.cfg and others), logs, message queues
and SQL files stay behind.  The tests write the workstation settings they need.

The result is reproducible: the same source and --seed give the same files.  At
the end every output file is searched for the original names, licence numbers
and card numbers; the tool fails if one is found.

Usage (from TPsource/V52):
  python3 -I Tests/tools/anonymize_competition.py SOURCE_DIR OUTPUT_DIR
      --title "Kevätrastit 2025" --code TESTI2025 [--seed 1]

Record layouts: doc/arkkitehtuuri/tiedostomuodot.md, Hk/HkDat.cpp (field tables),
Hk/HkDef.h (emittp).  Standard library only.
"""

import argparse
import os
import random
import re
import shutil
import struct
import sys

# ---------------------------------------------------------------------------
# Names: common Finnish first names and surnames (population register statistics,
# the most frequent ones), with Finnish letters on purpose.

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
# KILP.DAT (doc/arkkitehtuuri/tiedostomuodot.md, "KILP.DAT: HK-tietue")

BASE_SIZE = 360                 # kilprecsize0
STAGE_SIZE = 152                # kilppvtpsize0 with HAJONTA 11
SPLIT_SIZE = 8                  # vatulos, vasija, vakoodi
TEXT_FIELDS = {                 # offset, characters
    'wrkoodi': (12, 10), 'sukunimi': (48, 25), 'etunimi': (98, 25), 'arvo': (148, 16),
    'seura': (180, 32), 'seuralyh': (244, 16), 'yhdistys': (276, 16),
    'joukkue': (308, 16), 'maa': (340, 4)}
EMPTIED = ('wrkoodi', 'arvo', 'yhdistys', 'joukkue')
OFF_LISNO = 4                   # INT32[2]
OFF_SARJA = 348                 # INT16, index of the class (ClassNo - 1)
STAGE_BADGE = 68                # INT32[2]
STAGE_SELITYS = (80, 18)

EMIT_RECORD = 188               # sizeof(emittp), Hk/HkDef.h
EMIT_BADGE = 4
EMIT_BADGE0 = 180


def read_text(rec, off, n):
    return rec[off:off + 2 * n].decode('utf-16-le').split('\x00')[0]


def write_text(rec, off, n, text):
    if len(text) > n - 1:
        sys.exit('too long for its field: %r' % text)
    data = text.encode('utf-16-le')
    rec[off:off + 2 * n] = data + b'\x00' * (2 * n - len(data))


def file_format(kilpsrj):
    text = open(kilpsrj, encoding='utf-8-sig').read()
    races = int(re.search(r'<FileFormat>.*?<Races>(\d+)</Races>', text, re.S).group(1))
    splits = int(re.search(r'<FileFormat>.*?<Intermediaries>(\d+)</Intermediaries>', text, re.S).group(1))
    classes = {}
    for no, cid in re.findall(r'<Class ClassNo="(\d+)">\s*<ClassId>([^<]*)</ClassId>', text):
        classes[int(no) - 1] = cid
    return races, splits, classes


class Numbers:
    """Maps numbers to new unique ones with as many digits; 0 stays 0.  A new
    number is never one of the original numbers (forbidden), so that no person
    gets a number another person had."""

    def __init__(self, rnd, forbidden):
        self.rnd = rnd
        self.forbidden = forbidden
        self.map = {}
        self.used = set()

    def __call__(self, n):
        if n <= 0:
            return n
        if n not in self.map:
            digits = len(str(n))
            low, high = (1 if digits == 1 else 10 ** (digits - 1)), 10 ** digits - 1
            while True:
                m = self.rnd.randint(low, high)
                if m not in self.forbidden and m not in self.used:
                    break
            self.used.add(m)
            self.map[n] = m
        return self.map[n]


def anonymize(src, dst, title, code, seed):
    rnd = random.Random(seed)
    races, splits, classes = file_format(os.path.join(src, 'KilpSrj.xml'))
    recl = BASE_SIZE + races * (STAGE_SIZE + (splits + 2) * SPLIT_SIZE)
    data = bytearray(open(os.path.join(src, 'KILP.DAT'), 'rb').read())
    if len(data) % recl:
        sys.exit('KILP.DAT is not a whole number of %d-byte records' % recl)
    count = len(data) // recl
    numrec = struct.unpack_from('<H', data, 6)[0]
    if numrec not in (count, count - 1):
        sys.exit('KILP.DAT header says %d records, the file has %d' % (numrec, count))

    def stage_base(stage):
        return BASE_SIZE + stage * (STAGE_SIZE + (splits + 2) * SPLIT_SIZE)

    def active(r):
        return struct.unpack_from('<h', data, r * recl)[0] == 0

    emit = os.path.join(src, 'EMIT.DAT')
    e = bytearray(open(emit, 'rb').read()) if os.path.exists(emit) else None
    if e is not None and len(e) % EMIT_RECORD:
        sys.exit('EMIT.DAT is not a whole number of %d-byte records' % EMIT_RECORD)

    # The original numbers, all of them, before any is replaced.
    orig_licences, orig_badges = set(), set()
    for r in range(1, count):
        if active(r):
            orig_licences.update(struct.unpack_from('<2i', data, r * recl + OFF_LISNO))
            for stage in range(races):
                orig_badges.update(struct.unpack_from('<2i', data, r * recl + stage_base(stage) + STAGE_BADGE))
    if e is not None:
        for r in range(len(e) // EMIT_RECORD):
            for off in (EMIT_BADGE, EMIT_BADGE0):
                orig_badges.add(struct.unpack_from('<i', e, r * EMIT_RECORD + off)[0])
    # Common first names and surnames recur, so a person is identified by the pair.
    orig_names = set()
    for r in range(1, count):
        if active(r):
            rec = data[r * recl:(r + 1) * recl]
            orig_names.add((read_text(rec, 48, 25), read_text(rec, 98, 25)))
    orig_licences.discard(0)
    orig_badges.discard(0)

    badges, licences = Numbers(rnd, orig_badges), Numbers(rnd, orig_licences)
    names_used = set()
    originals = set()           # personal strings that must not remain in KILP.DAT, EMIT.DAT
    titles = set()              # the event's own names, which must not remain anywhere
    stats = {'competitors': 0, 'emptied': 0}

    # Draw in record order, so that the result depends only on the source and seed.
    for r in range(1, count):
        rec = data[r * recl:(r + 1) * recl]
        if struct.unpack_from('<h', rec, 0)[0] != 0:
            continue            # deleted record
        stats['competitors'] += 1
        sur, first = read_text(rec, 48, 25), read_text(rec, 98, 25)
        cls = classes.get(struct.unpack_from('<h', rec, OFF_SARJA)[0], '')
        pool = FEMALE if cls[:1] in ('D', 'N') else MALE if cls[:1] in ('H', 'M') else rnd.choice((MALE, FEMALE))
        while True:
            pair = (rnd.choice(SURNAMES), rnd.choice(pool))
            if pair not in names_used and pair not in orig_names:
                break
        names_used.add(pair)
        write_text(rec, 48, 25, pair[0])
        write_text(rec, 98, 25, pair[1])
        for name in EMPTIED:
            off, n = TEXT_FIELDS[name]
            if read_text(rec, off, n):
                originals.add(read_text(rec, off, n))
                write_text(rec, off, n, '')
                stats['emptied'] += 1
        for i in range(2):
            lis = struct.unpack_from('<i', rec, OFF_LISNO + 4 * i)[0]
            struct.pack_into('<i', rec, OFF_LISNO + 4 * i, licences(lis))
        for stage in range(races):
            base = stage_base(stage)
            for i in range(2):
                b = struct.unpack_from('<i', rec, base + STAGE_BADGE + 4 * i)[0]
                struct.pack_into('<i', rec, base + STAGE_BADGE + 4 * i, badges(b))
            off, n = STAGE_SELITYS
            if read_text(rec, base + off, n):
                originals.add(read_text(rec, base + off, n))
                write_text(rec, base + off, n, '')
                stats['emptied'] += 1
        data[r * recl:(r + 1) * recl] = rec

    os.makedirs(dst, exist_ok=True)
    open(os.path.join(dst, 'KILP.DAT'), 'wb').write(data)

    if e is not None:
        for r in range(len(e) // EMIT_RECORD):
            for off in (EMIT_BADGE, EMIT_BADGE0):
                pos = r * EMIT_RECORD + off
                struct.pack_into('<i', e, pos, badges(struct.unpack_from('<i', e, pos)[0]))
        open(os.path.join(dst, 'EMIT.DAT'), 'wb').write(e)
        stats['emit records'] = len(e) // EMIT_RECORD

    xml = open(os.path.join(src, 'KilpSrj.xml'), encoding='utf-8-sig', newline='').read()
    for t in re.findall(r'<Title>\s*([^<]*?)\s*</Title>', xml):
        if t:
            titles.add(t)
    xml = re.sub(r'(<EventData>.*?<Title>)\s*[^<]*?\s*(</Title>)', r'\g<1>%s\g<2>' % title, xml, count=1, flags=re.S)
    xml = re.sub(r'(<Race RaceNo="\d+">\s*<Title>)[^<]*(</Title>)', r'\g<1>%s\g<2>' % title, xml)
    xml = re.sub(r'<EventCode>[^<]*</EventCode>', '<EventCode>%s</EventCode>' % code, xml)
    open(os.path.join(dst, 'KilpSrj.xml'), 'w', encoding='utf-8-sig', newline='').write(xml)

    for name in ('radat1.xml', 'seurat.csv'):
        if os.path.exists(os.path.join(src, name)):
            shutil.copyfile(os.path.join(src, name), os.path.join(dst, name))

    # Nothing original may remain, in any encoding the programs use.  The text
    # files hold no personal data (they are copied or only retitled), and a name
    # such as Max would match an XML tag there.
    for name in os.listdir(dst):
        raw = open(os.path.join(dst, name), 'rb').read()
        for t in (originals | titles) if name.endswith('.DAT') else titles:
            for enc in ('utf-16-le', 'utf-8', 'cp1252'):
                try:
                    if t.encode(enc) in raw:
                        sys.exit('%s still contains %r (%s)' % (name, t, enc))
                except UnicodeEncodeError:
                    pass
    for r in range(1, count):
        if not active(r):
            continue
        rec = data[r * recl:(r + 1) * recl]
        if (read_text(rec, 48, 25), read_text(rec, 98, 25)) in orig_names:
            sys.exit('record %d still has an original name' % r)
        for v in struct.unpack_from('<2i', data, r * recl + OFF_LISNO):
            if v in orig_licences:
                sys.exit('record %d still has an original licence number' % r)
        for stage in range(races):
            for v in struct.unpack_from('<2i', data, r * recl + stage_base(stage) + STAGE_BADGE):
                if v in orig_badges:
                    sys.exit('record %d still has an original card number' % r)
    if e is not None:
        for r in range(len(e) // EMIT_RECORD):
            for off in (EMIT_BADGE, EMIT_BADGE0):
                if struct.unpack_from('<i', e, r * EMIT_RECORD + off)[0] in orig_badges:
                    sys.exit('EMIT.DAT record %d still has an original card number' % r)

    stats['card numbers'] = len(badges.map)
    stats['licence numbers'] = len(licences.map)
    return stats


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('source')
    ap.add_argument('output')
    ap.add_argument('--title', required=True)
    ap.add_argument('--code', required=True)
    ap.add_argument('--seed', type=int, default=1)
    a = ap.parse_args()
    stats = anonymize(a.source, a.output, a.title, a.code, a.seed)
    print(', '.join('%s %s' % (k, v) for k, v in stats.items()))


if __name__ == '__main__':
    main()
