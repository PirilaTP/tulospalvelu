"""Three workstations connected in a loop: audit finding H-039 (README.md).

HkMaali passes a received change on to all its other connections, and the
messages carry no version.  When the connections form a loop, an older state of a
competitor can arrive by another route after a newer one, and the newer is lost
(doc/tietopohja/vikakortit/H/H-039.md: inferred from the code, not run).

These tests run it.  A, B and C are connected to each other in a triangle with
default forwarding.  A changes a competitor's card twice; the order of what goes
where is forced by blocking single directions in the workstations' firewalls,
as a network fault would do:

  1. B -> C blocked.  A changes the card to 111111 (v1).  All three get it, but
     B's copy of v1 for C waits in B's send queue.
  2. A -> B blocked too.  A changes the card to 222222 (v2).  C gets v2 from A.
  3. B -> C opens, and C -> B is blocked so that B's waiting copy arrives first.

Seen in every run so far: C takes B's v1 over its v2 and passes it on to A, so
all three, A included where v2 was made, show the old value.  When the last
blocks open, A's queued v2 reaches B and, in these runs, the network returns to
v2; with other timings the old value stayed for good.

test_h039_old_value_wins is a defect test, as the core tests have them
(doc/arkkitehtuuri/testaus.md): it passes while the defect shows, by checking its
mechanism (C and then A take the old value), and fails with a message when the
newer value survives: then the defect no longer shows and the register needs an
update.  Any other error is an error, not a pass.

test_loop_broken_with_valita_ei is the control: with VÄLITÄ=EI on the B-C
connection (the remedy the finding names), the same steps keep v2.

Run from TPsource/V52 (needs Docker):
  python3 -I -m unittest discover -s Tests/integration -p test_loop.py -v
"""

import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import workstation  # noqa: E402
from workstation import Link, Network, Workstation  # noqa: E402

COMPETITION = 'kevat2025'
KILPNO = 10
V1, V2 = 111111, 222222


class Loop(unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        workstation.build_image()

    def start(self, b_c_link):
        net = Network()
        self.addCleanup(net.close)
        self.a = Workstation(net, 'a', COMPETITION, peers=['b', 'c'])
        self.b = Workstation(net, 'b', COMPETITION, peers={'a': Link(), 'c': b_c_link})
        self.c = Workstation(net, 'c', COMPETITION, peers={'a': Link(), 'b': b_c_link})
        for ws in (self.a, self.b, self.c):
            ws.start()

    def change_twice_with_a_slow_route(self):
        """Steps 1-3 of the module docstring; returns with B -> C open, C -> B and
        A -> B still blocked."""
        a, b, c = self.a, self.b, self.c
        b.block_to('c')
        a.main_menu().corrections().edit(KILPNO, Kilpailukortti=V1)
        b.eventually(KILPNO, badge=V1)
        c.eventually(KILPNO, badge=V1)

        a.block_to('b')
        a.main_menu().corrections().edit(KILPNO, Kilpailukortti=V2)
        c.eventually(KILPNO, badge=V2)

        c.block_to('b')
        # The steps rely on the blocks: check that they did drop packets, so that a
        # firewall that does not work shows as an error, not as "H-039 did not show".
        for ws, peer in ((b, 'c'), (a, 'b')):
            self.assertGreater(ws.dropped_to(peer), 0,
                               '%s -> %s: the firewall dropped nothing' % (ws.name, peer))
        b.unblock_to('c')

    def test_h039_old_value_wins(self):
        """Defect H-039: an older card number arriving late replaces the newer one,
        on C and, passed on by C, on A where the newer one was made."""
        self.start(Link())
        self.change_twice_with_a_slow_route()
        try:
            self.c.eventually(KILPNO, badge=V1, timeout=30)
            self.a.eventually(KILPNO, badge=V1, timeout=30)
        except AssertionError as e:
            self.fail('H-039 did not show: the newer card number survived (%s). If the '
                      'defect has been fixed, update doc/arkkitehtuuri/rekisteri and this test.' % e)

    def test_loop_broken_with_valita_ei(self):
        """With VÄLITÄ=EI between B and C there is no loop: the newer number stays."""
        self.start(Link(forward=False))
        self.change_twice_with_a_slow_route()
        self.c.never(KILPNO, for_seconds=15, badge=V1)
        self.c.unblock_to('b')
        self.a.unblock_to('b')
        for ws in (self.a, self.b, self.c):
            ws.eventually(KILPNO, badge=V2, timeout=60)


if __name__ == '__main__':
    unittest.main()
