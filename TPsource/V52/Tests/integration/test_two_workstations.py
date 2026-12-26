"""Two HkMaali workstations, A and B, on one competition (README.md).

Each test is a user story of a competition day on a fresh pair of workstations
with the spring 2025 competition (Tests/data/hk/kevat2025: 1 493 competitors,
start times set, everyone open).  A step is done on one workstation as a user does
it, through its screens (screens.py), and checked on the other from what it
stored (its KILP.DAT): eventually() waits for the data to arrive over UDP.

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
MINUTE = 60000          # results are kept in milliseconds


class TwoWorkstations(unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        workstation.build_image()

    def setUp(self):
        self.net = Network()
        self.addCleanup(self.net.close)
        self.a = Workstation(self.net, 'a', COMPETITION, peers=['b']).start()
        self.b = Workstation(self.net, 'b', COMPETITION, peers=['a']).start()

    def test_new_competitor_and_card_change(self):
        """A adds a competitor; B gets the record.  B changes the card; A gets it."""
        kilpno = self.a.main_menu().corrections().add(
            Sukunimi='Mäkelä', Etunimi='Säde', Seura='Rasti-Jyry', Seuralyh='Jyry',
            Maa='FIN', Sarja='D21A')
        self.b.eventually(kilpno, surname='Mäkelä', first_name='Säde', club='Rasti-Jyry')

        self.b.main_menu().corrections().edit(kilpno, Kilpailukortti=424242)
        self.a.eventually(kilpno, badge=424242)

    def test_finish_time(self):
        """A records a finish time; B gets the result."""
        # Competitor 1 starts at 09.25 by the competition's start list.
        self.a.main_menu().results_entry().finish(1, '10.10')
        self.a.eventually(1, result=45 * MINUTE)
        self.b.eventually(1, result=45 * MINUTE)

    def test_catch_up_after_restart(self):
        """B is closed; A changes a card; B gets it when started again."""
        self.b.stop()
        self.a.main_menu().corrections().edit(2, Kilpailukortti=777001)
        self.b.start()
        self.b.eventually(2, badge=777001, timeout=60)


if __name__ == '__main__':
    unittest.main()
