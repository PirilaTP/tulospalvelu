"""One HkKisaWin workstation for the GUI tests: its own directory with a copy of
the test competition, started and driven through Windows UI Automation
(pywinauto), its KILP.DAT read directly (README.md).

HkKisaWin takes no command line.  It reads Init.cfg from its working directory;
there TULOSP, AVAA and CFG=<laskenta.cfg> open the competition at start-up in
results mode (cbHk/WinHk.cpp, lueInit and Aloita).
"""

import os
import shutil
import subprocess
import sys
import time

from pywinauto import Application, Desktop

HERE = os.path.dirname(os.path.abspath(__file__))
V52 = os.path.dirname(os.path.dirname(HERE))
sys.path.append(os.path.join(V52, 'Tests', 'integration'))   # kilpdat.py

import kilpdat  # noqa: E402
import vcl  # noqa: E402

PORT = 15900
TIMEOUT = float(os.environ.get('TP_GUI_TIMEOUT', '20'))
DFM = os.path.join(V52, 'cbHk')


EDGE = 8


def grab_windows(pids, path):
    """Saves a picture of the top-level windows of the processes pids and of nothing
    else: the pictures go into a CI artifact of a public repository, so the rest of
    the desktop is left blank.  False if the processes have no window to show."""
    from PIL import Image, ImageGrab
    rects = []
    for w in Desktop(backend='uia').windows():
        if w.process_id() in pids:
            r = w.rectangle()
            # A minimised window is parked far outside the screen.
            # The rectangle includes the invisible resize border of the window
            # (8 pixels at the sides and the bottom), where the desktop shows.
            if r.width() > 2*EDGE and r.height() > EDGE and r.left > -30000:
                rects.append((r.left + EDGE, r.top, r.right - EDGE, r.bottom - EDGE))
    if not rects:
        return False
    left, top = min(r[0] for r in rects), min(r[1] for r in rects)
    right, bottom = max(r[2] for r in rects), max(r[3] for r in rects)
    picture = Image.new('RGB', (right - left, bottom - top), 'white')
    for r in rects:
        picture.paste(ImageGrab.grab(bbox=r, all_screens=True), (r[0] - left, r[1] - top))
    picture.save(path)
    return True


def write_cfg(path, lines):
    # The programs read their settings files as UTF-8 with a BOM.
    with open(path, 'w', encoding='utf-8-sig', newline='') as f:
        f.write('\r\n'.join(lines) + '\r\n')


def keys_text(text):
    """text for pywinauto's type_keys, with its special characters escaped."""
    return ''.join('{%s}' % c if c in '+^%~(){}[]' else c for c in text)


class Workstation:
    """name: a, b, ...; number: 1, 2, ... (its port is PORT + number); peers:
    numbers of the workstations it has a UDP connection to, on 127.0.0.1."""

    def __init__(self, exe, root, name, number, peers, competition='kevat2025'):
        self.exe, self.name, self.number = exe, name, number
        self.dir = os.path.join(root, name)
        self.data = os.path.join(self.dir, 'kilpailu')
        shutil.copytree(os.path.join(V52, 'Tests', 'data', 'hk', competition), self.data)
        lines = ['KONE=%s' % (name.upper() * 2)[:2], 'Emit', 'COMFILE=S']
        for i, peer in enumerate(peers, 1):
            # Towards workstation n the local port is PORT + n, and n listens to
            # this one on PORT + (this one's number), as in the Docker tests.
            lines.append('yhteys%d=udp:%d/127.0.0.1:%d' % (i, PORT + peer, PORT + number))
        write_cfg(os.path.join(self.data, 'laskenta.cfg'), lines)
        write_cfg(os.path.join(self.dir, 'Init.cfg'),
                  ['TULOSP', 'AVAA', 'CFG=' + os.path.join(self.data, 'laskenta.cfg')])
        with open(os.path.join(self.data, 'KilpSrj.xml'), encoding='utf-8', errors='replace') as f:
            self.kilpsrj = f.read()
        self.proc = None

    # --- the program ---------------------------------------------------------

    def start(self):
        self.proc = subprocess.Popen([self.exe], cwd=self.dir)
        self.app = Application(backend='uia').connect(process=self.proc.pid, timeout=TIMEOUT)
        self.main = self.app.window(class_name='TFormMain')
        self.main.wait('visible', timeout=TIMEOUT)
        # The competition is open when the program has made its send queue file.
        self.wait_for(lambda: os.path.exists(os.path.join(self.data, 'COMFILE.DAT')),
                      'the competition open (COMFILE.DAT made)')
        return self

    def stop(self):
        """Ends the program at once, as a crash or a power cut would; what it has
        saved stays in its directory, and start() starts it again on it."""
        if self.proc and self.proc.poll() is None:
            self.proc.kill()
            self.proc.wait()

    def menu(self, *path):
        """Chooses a main menu item by sending its command to the window (no
        clicking, so it does not matter which window is in front)."""
        import win32con
        import win32gui
        main = Application(backend='win32').connect(process=self.proc.pid).window(class_name='TFormMain')
        menu, item = main.menu(), None
        for name in path:
            items = menu.items()
            texts = [i.text().replace('&', '').split('\t')[0].strip() for i in items]
            if name not in texts:
                raise AssertionError('%s: no menu item %r among %r' % (self.name, name, texts))
            item = items[texts.index(name)]
            if name != path[-1]:
                menu = item.sub_menu()
        win32gui.PostMessage(main.handle, win32con.WM_COMMAND, item.item_id(), 0)

    def form(self, vcl_class, dfm_file, form_class=None):
        """A form of the program, once visible, with its controls by .dfm name."""
        w = self.app.window(class_name=vcl_class)
        w.wait('visible', timeout=TIMEOUT)
        return (form_class or Form)(self, w, vcl.read_dfm(os.path.join(DFM, dfm_file)))

    def answer(self, title, buttons=('Yes', 'Kyllä')):
        """Answers a message box of the program (title: its caption) with the first
        of buttons that it has; Windows names MessageBox buttons in its own language.
        UI Automation shows a message box as a child of the form that opened it."""
        def find():
            for w in Desktop(backend='uia').windows(process=self.proc.pid):
                if w.window_text() == title:
                    return w
                for d in w.descendants(control_type='Window'):
                    if d.window_text() == title:
                        return d
        dialog = self.wait_for(find, 'message box %r' % title)
        names = [b.window_text() for b in dialog.descendants(control_type='Button')]
        for name in buttons:
            if name in names:
                [b for b in dialog.descendants(control_type='Button') if b.window_text() == name][0].invoke()
                return
        raise AssertionError('%s: message box %r has no button of %r: %r' % (self.name, title, buttons, names))

    # --- its data ------------------------------------------------------------

    def competitors(self):
        with open(os.path.join(self.data, 'KILP.DAT'), 'rb') as f:
            return kilpdat.competitors(f.read(), self.kilpsrj)

    def competitor(self, kilpno):
        return self.competitors().get(kilpno)

    def wait_for(self, condition, what, timeout=TIMEOUT):
        end = time.time() + timeout
        while True:
            try:
                value = condition()
            except (OSError, ValueError):
                value = None
            if value:
                return value
            if time.time() > end:
                raise AssertionError('%s: not in %.0f s: %s' % (self.name, timeout, what))
            time.sleep(0.5)

    def eventually(self, kilpno, timeout=TIMEOUT, **expected):
        """Waits until competitor kilpno in this workstation's KILP.DAT has these
        values (attributes of kilpdat.Competitor); returns it."""
        last = []

        def check():
            c = self.competitor(kilpno)
            last[:] = [c]
            return c if c and all(getattr(c, k) == v for k, v in expected.items()) else None
        try:
            return self.wait_for(check, 'competitor %d with %r' % (kilpno, expected), timeout)
        except AssertionError as e:
            raise AssertionError('%s; last: %r' % (e, last[0] if last else None))

    def pid(self):
        return self.proc.pid if self.proc and self.proc.poll() is None else None


class Form:
    """A VCL form: controls by their .dfm names (vcl.py), and its buttons by caption."""

    def __init__(self, ws, window, dfm):
        self.ws, self.window, self.dfm = ws, window, dfm

    def control(self, name):
        found = vcl.match(self.dfm, self.window.descendants())
        if name not in found:
            raise AssertionError('%s: control %s not found on %s (found: %s)'
                                 % (self.ws.name, name, self.window.window_text(), sorted(found)))
        return found[name]

    def type_into(self, name, text, then=''):
        """Replaces the text of edit box name, as a user does: focus, select all,
        type; then e.g. '{TAB}' to leave it, which the forms act on (OnExit)."""
        self.control(name).type_keys('^a{DEL}' + keys_text(text) + then, with_spaces=True,
                                     set_foreground=True)

    def text(self, name):
        return self.control(name).get_value()

    def press(self, caption):
        self.window.child_window(title=caption, control_type='Button').invoke()
