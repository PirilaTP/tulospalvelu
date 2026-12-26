"""A competition office: workstations in a star around a server (README.md).

The network follows how offices are set up in practice: every workstation is
connected to the server S1 only, and the server passes changes on to the others
(doc/arkkitehtuuri/tiedonsiirto.md, "Reititys ja välitys").  Not all data goes
everywhere:

    M1  finish (ajanotto)        both ways, no emit data
    L1  stamp check (leimat)     both ways; emit data only from L1 to S1
    IM  results desk (itkumuuri) both ways, emit data both ways
    K1  announcer (kuulutus)     receives only: S1 sends (UDPo), K1 receives (UDPi)

The competition is Tests/data/hk/kevat2025 (1 493 competitors, start times set,
everyone open).  Run from TPsource/V52 (needs Docker):
  python3 -I -m unittest discover -s Tests/integration -p test_office.py -v
"""

import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import workstation  # noqa: E402
from workstation import Link, Network, Workstation  # noqa: E402

COMPETITION = 'kevat2025'
MINUTE = 60000          # results are kept in milliseconds


class Office(unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        workstation.build_image()

    def setUp(self):
        net = self.net = Network()
        self.addCleanup(net.close)
        self.s1 = Workstation(net, 's1', COMPETITION, peers={
            'm1': Link(emit=False),
            'l1': Link(emit='I'),
            'im': Link(),
            'k1': Link(direction='O'),
        })
        self.m1 = Workstation(net, 'm1', COMPETITION, peers={'s1': Link(emit=False)})
        self.l1 = Workstation(net, 'l1', COMPETITION, peers={'s1': Link(emit='O')})
        self.im = Workstation(net, 'im', COMPETITION, peers={'s1': Link()})
        self.k1 = Workstation(net, 'k1', COMPETITION, peers={'s1': Link(direction='I')})
        for ws in (self.s1, self.m1, self.l1, self.im, self.k1):
            ws.start()

    def test_changes_travel_through_the_server(self):
        """A finish time from M1 and a card change from IM reach every workstation
        through S1; a change made on the announcer K1 stays there."""
        # Competitor 1 starts at 09.25 by the competition's start list.
        self.m1.main_menu().results_entry().finish(1, '10.10')
        for ws in (self.s1, self.im, self.l1, self.k1):
            ws.eventually(1, result=45 * MINUTE)

        self.im.main_menu().corrections().edit(2, Kilpailukortti=424242)
        for ws in (self.s1, self.m1, self.l1, self.k1):
            ws.eventually(2, badge=424242)

        self.k1.main_menu().corrections().edit(3, Kilpailukortti=515151)
        self.k1.eventually(3, badge=515151)
        for ws in (self.s1, self.m1, self.im):
            ws.never(3, for_seconds=5, badge=515151)

    def test_announcer_off_the_network(self):
        """K1's cable is out while M1 records a finish time: S1 gets it, K1 does not.
        When the cable is back, S1 sends it again and K1 gets it."""
        self.k1.disconnect()
        self.m1.main_menu().results_entry().finish(7, '14.00')
        result = self.m1.eventually(7).result
        self.assertNotEqual(result, 0)
        self.s1.eventually(7, result=result)
        self.k1.never(7, for_seconds=3, result=result)

        self.k1.reconnect()
        self.k1.eventually(7, result=result, timeout=60)

    def test_server_restart(self):
        """S1 is closed while M1 records finish times; when S1 is started again it
        gets them from M1's send queue and passes them on to IM and K1."""
        self.s1.stop()
        for kilpno in (4, 5, 6):
            self.m1.main_menu().results_entry().finish(kilpno, '14.00')
        results = dict((k, self.m1.eventually(k).result) for k in (4, 5, 6))
        for kilpno, result in results.items():
            self.assertNotEqual(result, 0)
            self.im.never(kilpno, for_seconds=1, result=result)     # nothing without S1

        self.s1.start()
        for ws in (self.s1, self.im, self.k1):
            for kilpno, result in results.items():
                ws.eventually(kilpno, result=result, timeout=60)


if __name__ == '__main__':
    unittest.main()
