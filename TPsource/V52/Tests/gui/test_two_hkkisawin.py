"""Two HkKisaWin workstations on one Windows machine, connected over UDP
(127.0.0.1): what one does through its windows reaches the other (README.md).

Run on Windows from TPsource/V52, with HkKisaWin.exe built:
  python -m unittest discover -s Tests\\gui -v
TP_GUI_EXE names the program (default: TPexe\\Hk\\V521\\HkKisaWin.exe under the
repository); TP_GUI_OUT a directory for the workstations and what a failed test
leaves (default: a temporary directory).
"""

import os
import tempfile
import unittest

from hkkisawin import V52, Workstation, grab_windows
from forms import CompetitorForm, EmitCodesForm, TimingForm

EXE = os.environ.get('TP_GUI_EXE') or os.path.join(os.path.dirname(os.path.dirname(V52)),
                                                     'TPexe', 'Hk', 'V521', 'HkKisaWin.exe')
OUT = os.environ.get('TP_GUI_OUT') or tempfile.mkdtemp(prefix='tp-gui-')
KILPNO = 10
T0 = 12 * 3600 * 1000       # the competition's zero time, 12.00 by default (Hk/HkGlobals.cpp)


class TwoWorkstations(unittest.TestCase):

    def setUp(self):
        self.root = os.path.join(OUT, self.id().split('.')[-1])
        self.a = Workstation(EXE, self.root, 'a', 1, peers=[2])
        self.b = Workstation(EXE, self.root, 'b', 2, peers=[1])
        for ws in (self.a, self.b):
            self.addCleanup(ws.stop)
        # Registered after the stops, so it runs before them, while the windows
        # are still there.
        self.addCleanup(self.picture)
        self.a.start()
        self.b.start()
        self.original = self.a.competitor(KILPNO)

    def picture(self):
        """The windows of both workstations as the test left them, into the test's
        directory: what was on the screen when a test failed."""
        try:
            pids = set(p for p in (self.a.pid(), self.b.pid()) if p)
            if pids:
                grab_windows(pids, os.path.join(self.root, 'windows_at_end.png'))
        except Exception as e:
            print('no picture of the windows: %s' % e)

    def test_competitor_change(self):
        """A changes a competitor's first name in Kilpailijatiedot; B gets it."""
        self.assertNotEqual(self.original.first_name, 'Säde')
        CompetitorForm.open(self.a).fetch(KILPNO, self.original.surname).edit(EdtEtunimi='Säde')
        self.a.eventually(KILPNO, first_name='Säde')
        self.b.eventually(KILPNO, first_name='Säde', surname=self.original.surname)

    def test_emit_code(self):
        """B gives a competitor a new emit code in Syötä Emit-koodeja; A gets it."""
        self.assertNotEqual(self.original.badge, 123456)
        EmitCodesForm.open(self.b).set_codes({KILPNO: 123456})
        self.b.eventually(KILPNO, badge=123456)
        self.a.eventually(KILPNO, badge=123456, surname=self.original.surname)

    def test_finish_time_and_result(self):
        """A records a finish time for a competitor in Ajanotto; A and B have the
        result (finish - start) and the finish time it derives from."""
        self.assertEqual(self.original.result, 0)
        clock = (12 * 3600 + 34 * 60 + 56) * 1000          # 12.34.56
        finish = clock - T0                                 # as stored, from the zero time
        TimingForm.open(self.a).record(KILPNO, '12.34.56')
        for ws in (self.a, self.b):
            c = ws.eventually(KILPNO, result=finish - self.original.start)
            self.assertEqual(c.finish, finish)
            self.assertEqual(c.start, self.original.start)

    def test_catch_up_after_restart(self):
        """B is closed; A changes a competitor; B gets it when started again."""
        self.b.stop()
        CompetitorForm.open(self.a).fetch(KILPNO, self.original.surname).edit(EdtEtunimi='Säde')
        self.a.eventually(KILPNO, first_name='Säde')
        self.assertNotEqual(self.b.competitor(KILPNO).first_name, 'Säde')
        self.b.start()
        self.b.eventually(KILPNO, first_name='Säde', timeout=60)


if __name__ == '__main__':
    unittest.main()
