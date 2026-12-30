"""Three workstations connected in a loop: audit finding H-039 (README.md).

HkMaali passes a received change on to all its other connections, and the
messages carry no version.  When the connections form a loop, an older state of a
competitor can arrive by another route after a newer one, and the newer is lost
(doc/tietopohja/vikakortit/H/H-039.md).

These tests run it.  A, B and C are connected to each other in a triangle with
default forwarding.  Network faults are made by losing packets at the receiving
end (workstation.block_to), as a broken cable or a bad radio link would; the
senders see no error and keep the changes in their send queues:

  1. The B-C connection is cut, both ways.  A changes the card to 111111 (v1);
     B and C get it from A.  B's and C's copies of v1 for each other wait.
  2. A's packets to B are lost too.  A changes the card to 222222 (v2); C gets it
     from A, and its copy of v2 for B waits; A's copy for B waits as well.
  3. The B-C connection comes back.  The queued copies cross: for a moment all
     three show v1, then all show v2.
  4. A's packets reach B again.  A's queued copies arrive at B after the newer
     state and set off another round.

Seen in every run so far: after step 4 all three show v1, the older value, and
keep it, A included where v2 was made.  Nothing on the screens tells that
anything went wrong.

test_h039_old_value_wins is a defect test, as the core tests have them
(doc/arkkitehtuuri/testaus.md): it passes while the defect shows and fails with
a message when the newer value survives: then the defect no longer shows and the
register needs an update.  Any other error is an error, not a pass.

test_loop_broken_with_valita_ei is the control: with VÄLITÄ=EI on the B-C
connection (the remedy the finding names), the same steps end with v2 everywhere.

An earlier version of these tests dropped packets in the sender's own firewall.
sendto() then fails, HkMaali logs a socket error, and the outcome depended on
timing; in GitHub's CI the defect did not show.  Losing them at the receiver
models a network fault.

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

    def change_twice_with_faults(self, forwarding=True):
        """Steps 1-4 of the module docstring; returns with every connection open.
        forwarding: whether B and C pass changes on to each other."""
        a, b, c = self.a, self.b, self.c
        b.block_to('c')
        c.block_to('b')
        a.main_menu().corrections().edit(KILPNO, Kilpailukortti=V1)
        b.eventually(KILPNO, badge=V1)
        c.eventually(KILPNO, badge=V1)

        a.block_to('b')
        a.main_menu().corrections().edit(KILPNO, Kilpailukortti=V2)
        c.eventually(KILPNO, badge=V2)

        # The steps rely on the faults: check that packets were lost, so that a
        # firewall that does not work shows as an error, not as "H-039 did not show".
        for ws, peer in ((b, 'c'), (c, 'b'), (a, 'b')):
            self.assertGreater(ws.dropped_to(peer), 0,
                               '%s -> %s: the firewall dropped nothing' % (ws.name, peer))
        b.unblock_to('c')
        c.unblock_to('b')
        if forwarding:
            # Step 3 has settled when B, which had v1, has v2 from C.
            for ws in (b, a, c):
                ws.eventually(KILPNO, badge=V2)
        else:
            # Without forwarding B keeps v1 until A reaches it; C must keep v2.
            c.never(KILPNO, for_seconds=5, badge=V1)
        a.unblock_to('b')

    def test_h039_old_value_wins(self):
        """Defect H-039: when the connections come back, the older card number ends
        up on every workstation, A included where the newer one was made."""
        self.start(Link())
        self.change_twice_with_faults()
        try:
            for ws in (self.a, self.b, self.c):
                ws.eventually(KILPNO, badge=V1, timeout=30)
            for ws in (self.a, self.b, self.c):
                ws.never(KILPNO, for_seconds=5, badge=V2)
        except AssertionError as e:
            self.fail('H-039 did not show: the newer card number survived (%s). If the '
                      'defect has been fixed, update doc/arkkitehtuuri/rekisteri and this test.' % e)

    def test_loop_broken_with_valita_ei(self):
        """With VÄLITÄ=EI between B and C there is no loop: the newer number stays."""
        self.start(Link(forward=False))
        self.change_twice_with_faults(forwarding=False)
        for ws in (self.a, self.b, self.c):
            ws.never(KILPNO, for_seconds=5, badge=V1)
        for ws in (self.a, self.b, self.c):
            ws.eventually(KILPNO, badge=V2)

if __name__ == '__main__':
    unittest.main()
