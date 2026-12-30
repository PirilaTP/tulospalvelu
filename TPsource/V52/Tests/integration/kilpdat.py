"""Reads competitor records of an individual competition's KILP.DAT for the tests.

Layout: doc/arkkitehtuuri/tiedostomuodot.md ("KILP.DAT: HK-tietue") and the field
tables of Hk/HkDat.cpp.  Only what the tests look at.
"""

import re
import struct

BASE_SIZE, STAGE_SIZE, SPLIT_SIZE = 360, 152, 8


def record_size(kilpsrj_xml):
    races = int(re.search(r'<FileFormat>.*?<Races>(\d+)</Races>', kilpsrj_xml, re.S).group(1))
    splits = int(re.search(r'<FileFormat>.*?<Intermediaries>(\d+)</Intermediaries>', kilpsrj_xml, re.S).group(1))
    return BASE_SIZE + races * (STAGE_SIZE + (splits + 2) * SPLIT_SIZE), splits


def _text(rec, off, n):
    return rec[off:off + 2 * n].decode('utf-16-le').split('\x00')[0]


class Competitor:
    def __init__(self, rec, splits):
        self.kilpno = struct.unpack_from('<H', rec, 2)[0]
        self.surname = _text(rec, 48, 25)
        self.first_name = _text(rec, 98, 25)
        self.club = _text(rec, 180, 32)
        self.club_short = _text(rec, 244, 16)
        stage = BASE_SIZE                       # stage 1
        self.badge = struct.unpack_from('<i', rec, stage + 68)[0]
        self.status = chr(struct.unpack_from('<H', rec, stage + 128)[0] or 32)
        # The time entries of stage 1 follow its fields: entry 0 is the start time,
        # relative to the competition's zero time (t0, 12.00 by default, Hk/HkGlobals.cpp),
        # entry 1 the result at the finish, both in milliseconds (result 0: none).
        self.start = struct.unpack_from('<i', rec, stage + STAGE_SIZE)[0]
        self.result = struct.unpack_from('<i', rec, stage + STAGE_SIZE + 1 * SPLIT_SIZE)[0]
        # The finish time is not stored; the program derives it the same way (kilp.maali).
        self.finish = self.start + self.result if self.result else None

    def __repr__(self):
        return '<%d %s %s %s badge %d status %r result %d>' % (
            self.kilpno, self.surname, self.first_name, self.club, self.badge, self.status, self.result)


def competitors(kilp_dat, kilpsrj_xml):
    """Active competitors of a KILP.DAT (bytes), by competition number."""
    recl, splits = record_size(kilpsrj_xml)
    out = {}
    for r in range(1, len(kilp_dat) // recl):
        rec = kilp_dat[r * recl:(r + 1) * recl]
        if struct.unpack_from('<h', rec, 0)[0] == 0:
            c = Competitor(rec, splits)
            out[c.kilpno] = c
    return out
