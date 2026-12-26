"""Phase 0 of the GUI end-to-end tests: find out what HkKisaWin shows and what of
it Windows UI Automation can reach, before tests are written (README.md).

Starts HkKisaWin on a copy of the test competition (Tests/data/hk/kevat2025),
with Init.cfg opening it at start-up and one UDP connection to a second
workstation, and records for every window that appears:
its title and class, its control tree (UIA and win32 backends) and a
screenshot.  An unknown dialog is recorded and then answered with Enter, so
that the start-up can go on.  Then a second HkKisaWin is started on another
copy, to see whether two can run at once.

Usage (Windows, Python 3 with pywinauto and Pillow):
  python Tests\\gui\\explore.py <HkKisaWin.exe> <output directory> ["Menu>Item" ...]
Everything goes to the output directory; a summary is printed as well.
"""

import os
import shutil
import subprocess
import sys
import time
import traceback

from pywinauto import Desktop, keyboard

from hkkisawin import grab_windows

HERE = os.path.dirname(os.path.abspath(__file__))
V52 = os.path.dirname(os.path.dirname(HERE))
COMPETITION = os.path.join(V52, 'Tests', 'data', 'hk', 'kevat2025')
PORT = 15900


def log(*args):
    print(*args, flush=True)


def picture(pids, path):
    """Only the programs' own windows (hkkisawin.grab_windows), not the desktop."""
    try:
        grab_windows(pids, path)
    except Exception as e:
        log('  picture failed: %s' % e)


def write_cfg(path, lines):
    # The programs read the settings files as UTF-8 with a BOM.
    with open(path, 'w', encoding='utf-8-sig', newline='') as f:
        f.write('\r\n'.join(lines) + '\r\n')


def prepare(out, name, number, peer_number):
    """A workstation directory: the competition files, laskenta.cfg and Init.cfg."""
    ws = os.path.join(out, 'work', name)
    data = os.path.join(ws, 'kilpailu')
    shutil.copytree(COMPETITION, data)
    write_cfg(os.path.join(data, 'laskenta.cfg'), [
        'KONE=%s' % (name.upper() * 2)[:2],
        'Emit',
        'COMFILE=S',
        'yhteys1=udp:%d/127.0.0.1:%d' % (PORT + peer_number, PORT + number),
    ])
    write_cfg(os.path.join(ws, 'Init.cfg'), [
        'TULOSP',
        'AVAA',
        'CFG=' + os.path.join(data, 'laskenta.cfg'),
    ])
    return ws


def safe(name):
    return ''.join(c if c.isalnum() else '_' for c in name)[:40] or 'untitled'


class Recorder:
    def __init__(self, out):
        self.out = os.path.join(out, 'windows')
        os.makedirs(self.out, exist_ok=True)
        self.seen = set()
        self.n = 0

    def windows(self, pid):
        return [w for w in Desktop(backend='uia').windows() if w.process_id() == pid]

    def record(self, w, why):
        self.n += 1
        base = os.path.join(self.out, '%02d_%s' % (self.n, safe(w.window_text())))
        info = 'title=%r class=%r handle=%s (%s)' % (w.window_text(), w.class_name(), w.handle, why)
        log('WINDOW', self.n, info)
        try:
            with open(base + '_info.txt', 'w', encoding='utf-8') as f:
                f.write(info + '\n\nTexts of the window and its children:\n')
                for c in [w] + w.descendants():
                    try:
                        f.write('  %-14s %-20s %-40r %s\n' % (c.element_info.control_type, c.class_name(),
                                                                c.window_text(), c.rectangle()))
                    except Exception as e:
                        f.write('  ? %s\n' % e)
        except Exception:
            log(traceback.format_exc())
        for backend in ('uia', 'win32'):
            try:
                ww = Desktop(backend=backend).window(handle=w.handle)
                ww.print_control_identifiers(depth=None, filename='%s_tree_%s.txt' % (base, backend))
            except Exception as e:
                log('  tree %s failed: %s' % (backend, e))
        try:
            w.capture_as_image().save(base + '.png')
        except Exception as e:
            log('  screenshot failed: %s' % e)
        return base

    def watch(self, pid, seconds, quiet=8, answer=True):
        """Records new top-level windows of pid until none has appeared for quiet
        seconds (at most seconds).  Answers dialogs with Enter."""
        end = time.time() + seconds
        last_new = time.time()
        while time.time() < end and time.time() - last_new < quiet:
            for w in self.windows(pid):
                key = (w.handle, w.window_text())
                if key in self.seen:
                    continue
                self.seen.add(key)
                last_new = time.time()
                self.record(w, 'new')
                if answer and self.is_dialog(w):
                    log('  -> dialog, pressing Enter')
                    try:
                        w.set_focus()
                    except Exception as e:
                        log('  set_focus failed: %s' % e)
                    keyboard.send_keys('{ENTER}')
                    time.sleep(1)
            time.sleep(0.5)

    @staticmethod
    def is_dialog(w):
        return w.class_name() in ('#32770', 'TMessageForm') or (
            len(w.window_text()) < 60 and w.class_name() not in ('TFormMain',))


def open_menu(pid, path):
    """Chooses a menu item of the main window by sending its command (WM_COMMAND)
    to the window: no clicking, so it works whichever window is in front.  VCL
    main menus are Win32 menus, which the win32 backend reads."""
    from pywinauto import Application
    try:
        main = Application(backend='win32').connect(process=pid).window(class_name='TFormMain')
        menu, item = main.menu(), None
        for name in path:
            items = menu.items()
            texts = [i.text().replace('&', '').split('\t')[0].strip() for i in items]
            log('  menu level: %r' % texts)
            item = items[texts.index(name)]
            if name != path[-1]:
                menu = item.sub_menu()
        log('  menu item %r id %s' % (item.text(), item.item_id()))
        import win32con
        import win32gui
        win32gui.PostMessage(main.handle, win32con.WM_COMMAND, item.item_id(), 0)
        log('  WM_COMMAND sent')
    except Exception as e:
        log('  menu command failed: %r' % e)
        log(traceback.format_exc())


def main(exe, out, menus):
    os.makedirs(out, exist_ok=True)
    log('HkKisaWin:', exe, os.path.getsize(exe), 'bytes')
    log('Python', sys.version)
    rec = Recorder(out)
    procs = []
    try:
        a = prepare(out, 'a', 1, 2)
        log('--- starting A in', a)
        pa = subprocess.Popen([exe], cwd=a)
        procs.append(pa)
        time.sleep(2)
        rec.watch(pa.pid, 90)
        main_windows = rec.windows(pa.pid)
        log('A windows after start-up:', [(w.window_text(), w.class_name()) for w in main_windows])
        for w in main_windows:
            base = rec.record(w, 'after start-up')
            try:
                menu_items = [m.window_text() for m in w.descendants(control_type='MenuItem')]
                log('  menu items:', menu_items)
                buttons = [b.window_text() for b in w.descendants(control_type='Button')]
                log('  buttons:', buttons)
            except Exception as e:
                log('  listing failed: %s' % e)
        picture({pa.pid}, os.path.join(out, 'windows_after_a.png'))

        for n, path in enumerate(menus, 1):
            log('--- A: %s' % ' -> '.join(path))
            open_menu(pa.pid, path)
            time.sleep(2)
            rec.watch(pa.pid, 20, quiet=4, answer=False)
            picture({pa.pid}, os.path.join(out, 'windows_menu_%d.png' % n))

        b = prepare(out, 'b', 2, 1)
        log('--- starting B in', b)
        pb = subprocess.Popen([exe], cwd=b)
        procs.append(pb)
        time.sleep(2)
        rec.watch(pb.pid, 60)
        log('B running:', pb.poll() is None, ' windows:', [(w.window_text(), w.class_name()) for w in rec.windows(pb.pid)])
        picture({pa.pid, pb.pid}, os.path.join(out, 'windows_after_b.png'))
    finally:
        for p in procs:
            if p.poll() is None:
                p.kill()
        time.sleep(1)
        for name in ('a', 'b'):
            d = os.path.join(out, 'work', name, 'kilpailu')
            if os.path.isdir(d):
                log('files of %s:' % name, sorted(os.listdir(d)))
    log('done; %d windows recorded' % rec.n)


if __name__ == '__main__':
    # Further arguments: menu paths to open on A, items separated by '>', e.g.
    # "Osanottajat>Yksi osanottaja" (the default).
    main(os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]),
         [a.split('>') for a in sys.argv[3:]] or [['Osanottajat', 'Yksi osanottaja']])
