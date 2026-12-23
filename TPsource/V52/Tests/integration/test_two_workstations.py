"""Two HkMaali workstations, A and B, on one competition (README.md).

User stories of a competition day, each on a fresh pair of workstations with the
spring 2025 competition (Tests/data/hk/kevat2025: 1 493 competitors, start times
set, everyone open).  A step is done on one workstation as a user does it, with
keys, and checked on the other from the screen or from its KILP.DAT.

Run from TPsource/V52 (builds the image first, needs Docker):
  python3 -I -m unittest discover -s Tests/integration -v
"""

import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import workstation  # noqa: E402
from workstation import Network, Workstation  # noqa: E402

COMPETITION = 'kevat2025'


# -- what a user does ---------------------------------------------------------------

def add_competitor(ws, surname, first_name, club, club_short, country, cls):
    """K)orjaukset, L)isää: fills the form and accepts it with +.  Returns the
    competition number the program gave."""
    ws.keys('K')
    ws.expect('KORJAUKSET')
    ws.keys('L')
    ws.expect('LISÄYS')
    # Fields from the name on: surname, first name, Arvo, Lisenssi, Kilpailukortti,
    # (one more), Seura, Seuralyh, Alue, Maa, (one more), Sarja.
    for text in (surname + '\r', first_name + '\r', '\r\r\r\r', club + '\r', club_short + '\r',
                 '\r', country + '\r', '\r', cls + '\r'):
        ws.keys(text)
    ws.expect('Sarja : ' + cls)
    ws.keys('+', 0.5)
    ws.expect('Nimi : ____')                    # an empty form for the next one
    ws.keys('\x1b', 0.5)
    ws.keys('\x1b', 0.5)
    ws.expect('PÄÄVALIKKO')
    found = [c for c in ws.competitors().values() if (c.surname, c.first_name) == (surname, first_name)]
    assert len(found) == 1, found
    return found[0].kilpno


def change_badge(ws, kilpno, badge):
    """K)orjaukset, K)orjaa: the competitor by number, the card number field, +."""
    ws.keys('K')
    ws.expect('KORJAUKSET')
    ws.keys('K')
    ws.expect('<Ret>: Hyv, S)eur.')
    ws.keys('%d\r' % kilpno, 0.5)
    ws.expect('Kilpno :%4d' % kilpno)
    # From the number: Sarja, Kilpno, (one more), Rata, surname, first name, Arvo,
    # Lisenssi, then Kilpailukortti.  Typing replaces the old number.
    ws.keys('\r' * 9)
    ws.keys('%d\r' % badge)
    ws.keys('+', 0.5)
    ws.keys('\x1b', 0.5)
    ws.keys('\x1b', 0.5)
    ws.expect('PÄÄVALIKKO')


def record_finish(ws, kilpno, hhmm):
    """L)askenta: the competitor by number, the finish time, accept it with +.
    This competition keeps times to the minute, so the time is hh.mm."""
    ws.keys('L')
    ws.expect('LASKENTA')
    ws.keys('%d\r' % kilpno, 0.5)
    ws.expect('Hyväksy aika')
    ws.keys(hhmm.replace('.', '') + '00\r', 0.5)
    ws.expect('+) hyväksy')
    ws.keys('+', 0.5)
    ws.keys('\x1b', 0.5)
    ws.expect('PÄÄVALIKKO')


def minutes(ms):
    return ms // 60000


class TwoWorkstations(unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        workstation.build_image()

    def setUp(self):
        self.net = Network()
        self.addCleanup(self.net.close)
        self.a = Workstation(self.net, 'a', COMPETITION, ['b'])
        self.b = Workstation(self.net, 'b', COMPETITION, ['a'])
        self.a.start()
        self.b.start()

    def test_new_competitor_and_card_change(self):
        """A adds a competitor; B gets the record.  B changes the card number; A gets it."""
        kilpno = add_competitor(self.a, 'Mäkelä', 'Säde', 'Rasti-Jyry', 'Jyry', 'FIN', 'D21A')

        on_b = self.b.wait_for(lambda: self.b.competitor(kilpno), lambda c: c is not None)
        self.assertEqual((on_b.surname, on_b.first_name, on_b.club), ('Mäkelä', 'Säde', 'Rasti-Jyry'))

        change_badge(self.b, kilpno, 424242)
        on_a = self.a.wait_for(lambda: self.a.competitor(kilpno), lambda c: c.badge == 424242)
        self.assertEqual(on_a.surname, 'Mäkelä')

    def test_finish_time(self):
        """A records a finish time; B gets the result."""
        # Competitor 1 starts at 09.25 (the competition's own start list).
        record_finish(self.a, 1, '10.10')
        on_a = self.a.competitor(1)
        self.assertEqual(minutes(on_a.result), 45)
        on_b = self.b.wait_for(lambda: self.b.competitor(1), lambda c: c.result != 0)
        self.assertEqual(minutes(on_b.result), 45)

    def test_catch_up_after_restart(self):
        """B is closed; A changes a card number; B gets it when it is started again."""
        self.b.stop()
        change_badge(self.a, 2, 777001)
        self.b.start()
        on_b = self.b.wait_for(lambda: self.b.competitor(2), lambda c: c.badge == 777001, timeout=60)
        self.assertEqual(on_b.badge, 777001)


if __name__ == '__main__':
    unittest.main()
