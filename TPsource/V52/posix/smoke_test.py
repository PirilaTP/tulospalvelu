#!/usr/bin/env python3
"""Smoke test of the POSIX build of HkMaali and JukMaali (posix/README.md).

Runs the programs in a temporary directory with the stdio console back end, sends
keys and reads the screen from TP_CONSOLE_DUMP. HkMaali: start, create KILP.DAT,
add a competitor whose names have Finnish letters, start again and read the
competitor back; KILP.DAT must hold the names as UTF-16LE at the offsets of the
Windows format. JukMaali: start up to its opening screen.

Terminal: HkMaali on a pseudo-terminal. A small VT emulator turns what the
program writes into a screen, which must equal the console buffer; F1 in two
escape sequence forms opens the help and Esc closes it; P)oistu, and in another
run SIGTERM, ends the program and the terminal is restored. On a 30-row
terminal the last row must say how large the terminal must be.

Usage: python3 -I posix/smoke_test.py [build/Linux]   (from TPsource/V52)
Exit code 0 when every check passes. Standard library only.
"""

import os
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
V52 = os.path.dirname(HERE)
TIMEOUT = 20


class Program:
    def __init__(self, exe, cwd):
        self.dump = os.path.join(cwd, 'screen.txt')
        if os.path.exists(self.dump):
            os.remove(self.dump)
        self.stderr = open(os.path.join(cwd, 'stderr.txt'), 'wb')
        env = dict(os.environ, TP_CONSOLE_DUMP=self.dump)
        self.proc = subprocess.Popen([exe], cwd=cwd, env=env, stdin=subprocess.PIPE,
                                     stdout=subprocess.DEVNULL, stderr=self.stderr)

    def screen(self):
        try:
            with open(self.dump, encoding='utf-8') as f:
                return f.read()
        except FileNotFoundError:
            return ''

    def expect(self, text):
        """Waits until text is on the screen."""
        end = time.time() + TIMEOUT
        while time.time() < end:
            if text in self.screen():
                return
            if self.proc.poll() is not None:
                break
            time.sleep(0.05)
        raise AssertionError('not on screen: %r\n--- screen ---\n%s' % (text, self.screen()))

    def keys(self, text, pause=0.15):
        self.proc.stdin.write(text.encode('utf-8'))
        self.proc.stdin.flush()
        time.sleep(pause)

    def stop(self):
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait()
        self.stderr.close()


def check_hkmaali(exe, work):
    shutil.copy(os.path.join(V52, 'Tests', 'data', 'hk', 'run1_kilpsrj.xml'),
                os.path.join(work, 'KilpSrj.xml'))

    p = Program(exe, work)
    try:
        p.expect('HENKILÖKOHTAISEN KILPAILUN TULOSPALVELUOHJELMISTO')
        p.expect('H)yväksy valinnat')
        p.keys('H')
        p.expect('Luodaan uusi tiedosto')
        p.keys('\r')
        p.expect('PÄÄVALIKKO')
        p.keys('K')
        p.expect('KORJAUKSET')
        p.keys('L')
        p.expect('LISÄYS')
        # Fields in order: surname, first name, Arvo, Lisenssi, Kilpailukortti, (one
        # more), Seura, Seuralyh, Alue, Maa, (one more), Sarja.
        p.keys('Äijälä\r')
        p.keys('Örjan\r')
        p.keys('\r\r\r\r')
        p.keys('Seura ÅÄÖ\r')
        p.keys('SÅÖ\r')
        p.keys('\r')
        p.keys('FIN\r')
        p.keys('\r')
        p.keys('H21\r')
        p.expect('Sarja : H21')
        p.keys('+', pause=0.5)
        p.expect('Nimi : ____')
        # A second competitor in one write, as pasted text or a script gives it:
        # more than the 64 bytes the key decoder holds, and nothing may be lost.
        pasted = ('Mäkelä-Yhdysnimi\rMaija-Liisa Kaarina\r\r\r\r\r'
                  'Pohjois-Hämeen Rasti\rPHR\r\rFIN\r\rH21\r')
        assert len(pasted.encode('utf-8')) > 64
        p.keys(pasted, pause=0.5)
        p.expect('Sarja : H21')
        p.keys('+', pause=0.5)
        p.expect('Nimi : ____')
    finally:
        p.stop()

    data = open(os.path.join(work, 'KILP.DAT'), 'rb').read()
    # Record 1 starts after the header record; surname at 48, first name at 98,
    # club at 180, club abbreviation at 244, country at 340 (Hk/HkDat.cpp kilp_fields).
    recsize = len(data) // 3
    for text, offset in (('Äijälä', 48), ('Örjan', 98), ('Seura ÅÄÖ', 180), ('SÅÖ', 244), ('FIN', 340)):
        want = text.encode('utf-16-le')
        got = data[recsize + offset:recsize + offset + len(want)]
        if got != want:
            raise AssertionError('KILP.DAT offset %d: %r, expected %r' % (recsize + offset, got, want))
    for text, offset in (('Mäkelä-Yhdysnimi', 48), ('Maija-Liisa Kaarina', 98),
                         ('Pohjois-Hämeen Rasti', 180), ('PHR', 244), ('FIN', 340)):
        want = text.encode('utf-16-le')
        got = data[2*recsize + offset:2*recsize + offset + len(want)]
        if got != want:
            raise AssertionError('KILP.DAT offset %d: %r, expected %r' % (2*recsize + offset, got, want))

    p = Program(exe, work)
    try:
        p.expect('H)yväksy valinnat')
        p.keys('H')
        p.expect('PÄÄVALIKKO')
        p.keys('K')
        p.expect('KORJAUKSET')
        p.keys('K')
        p.expect('<Ret>: Hyv, S)eur.')
        p.keys('8000\r')
        p.expect('Äijälä')
        p.expect('Örjan')
        p.expect('Seura : Seura ÅÄÖ')
        p.expect('Maa : FIN')
    finally:
        p.stop()


def check_jukmaali(exe, work):
    p = Program(exe, work)
    try:
        p.expect('VIESTISUUNNISTUKSEN TULOSPALVELUOHJELMISTO')
        p.expect('Pekka Pirilä')
    finally:
        p.stop()


class Vt:
    """The part of a VT/xterm screen that posix/terminal.cpp uses."""

    def __init__(self, rows, cols):
        self.rows, self.cols = rows, cols
        self.grid = [[' '] * cols for _ in range(rows)]
        self.y = self.x = 0
        self.pending = b''
        self.alternate = False

    def feed(self, data):
        data = self.pending + data
        self.pending = b''
        i = 0
        while i < len(data):
            b = data[i]
            if b == 0x1B:
                if i + 1 >= len(data):
                    break
                if data[i + 1] == ord('['):
                    j = i + 2
                    while j < len(data) and not (0x40 <= data[j] <= 0x7E):
                        j += 1
                    if j >= len(data):
                        break
                    self.csi(data[i + 2:j].decode(), chr(data[j]))
                    i = j + 1
                    continue
                if data[i + 1] == ord(']'):
                    j = data.find(b'\x07', i)
                    if j < 0:
                        break
                    i = j + 1
                    continue
                i += 2
                continue
            n = 1 if b < 0x80 else 2 if b >> 5 == 6 else 3 if b >> 4 == 14 else 4
            if i + n > len(data):
                break
            ch = data[i:i + n].decode('utf-8', 'replace')
            if self.y < self.rows and self.x < self.cols:
                self.grid[self.y][self.x] = ch
            self.x += 1
            i += n
        self.pending = data[i:]

    def csi(self, params, final):
        if final == 'H':
            parts = (params.split(';') + ['1', '1'])[:2]
            self.y, self.x = int(parts[0] or 1) - 1, int(parts[1] or 1) - 1
        elif final == 'J' and params == '2':
            self.grid = [[' '] * self.cols for _ in range(self.rows)]
        elif final in 'hl' and params == '?1049':
            self.alternate = final == 'h'

    def text(self):
        return '\n'.join(''.join(r).rstrip() for r in self.grid).rstrip('\n')


def check_terminal(exe, work, stop):
    import fcntl
    import pty
    import signal
    import struct
    import termios
    shutil.copy(os.path.join(V52, 'Tests', 'data', 'hk', 'run1_kilpsrj.xml'),
                os.path.join(work, 'KilpSrj.xml'))
    rows, cols = 50, 100
    master, slave = pty.openpty()
    fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack('HHHH', rows, cols, 0, 0))
    before = termios.tcgetattr(slave)
    dump = os.path.join(work, 'screen.txt')
    env = dict(os.environ, TP_CONSOLE_DUMP=dump, TERM='xterm')
    proc = subprocess.Popen([exe], cwd=work, env=env, stdin=slave, stdout=slave,
                            stderr=open(os.path.join(work, 'stderr.txt'), 'wb'),
                            start_new_session=True)
    vt = Vt(rows, cols)

    def pump(seconds):
        end = time.time() + seconds
        while time.time() < end:
            import select
            r, _, _ = select.select([master], [], [], 0.05)
            if r:
                try:
                    vt.feed(os.read(master, 65536))
                except OSError:
                    return

    def expect(text):
        end = time.time() + TIMEOUT
        while time.time() < end:
            pump(0.1)
            if text in vt.text():
                return
        raise AssertionError('not on terminal: %r\n--- terminal ---\n%s' % (text, vt.text()))

    def keys(data):
        os.write(master, data)

    try:
        expect('H)yväksy valinnat')
        if not vt.alternate:
            raise AssertionError('not on the alternate screen')
        keys(b'H')
        expect('Luodaan uusi tiedosto')
        keys(b'\r')
        expect('PÄÄVALIKKO')
        # The clock on the screen ticks every second, so the two can differ for a
        # moment: compare a few times.
        for _ in range(5):
            pump(0.3)
            console = open(dump, encoding='utf-8').read().rstrip('\n')
            if vt.text() == '\n'.join(l.rstrip() for l in console.split('\n')):
                break
        else:
            raise AssertionError('terminal and console differ\n--- terminal ---\n%s\n--- console ---\n%s'
                                 % (vt.text(), console))
        keys(b'\x1bOP')			# F1, SS3 form
        expect('Valitse sivu 1, 2, 3')
        keys(b'\x1b')			# Esc alone
        pump(0.3)
        expect('Valitse toiminto painamalla')
        if 'Valitse sivu' in vt.text():
            raise AssertionError('Esc did not close the help')
        keys(b'\x1b[11~')		# F1, VT220 form
        expect('Valitse sivu 1, 2, 3')
        keys(b'\x1b')
        expect('Valitse toiminto painamalla')
        if stop == 'menu':
            keys(b'P')
            expect('Haluatko varmasti poistua ohjelmasta')
            keys(b'K')
        else:
            proc.send_signal(signal.SIGTERM)
        end = time.time() + TIMEOUT
        while proc.poll() is None and time.time() < end:
            pump(0.1)
        if proc.poll() is None:
            raise AssertionError('the program did not end')
        pump(0.3)
        if vt.alternate:
            raise AssertionError('alternate screen not left at exit')
        after = termios.tcgetattr(slave)
        # PENDIN is state, not a mode: macOS sets it when unread input is left
        # as the terminal goes back to canonical mode.
        pendin = getattr(termios, 'PENDIN', 0)
        if after[3] & ~pendin != before[3] & ~pendin:
            raise AssertionError('terminal modes not restored: lflag %o, was %o' % (after[3], before[3]))
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()
        os.close(master)
        os.close(slave)


def check_small_terminal(exe, work):
    """A 30-row terminal: the program must say how large the terminal must be."""
    import fcntl
    import pty
    import select
    import struct
    import termios
    shutil.copy(os.path.join(V52, 'Tests', 'data', 'hk', 'run1_kilpsrj.xml'),
                os.path.join(work, 'KilpSrj.xml'))
    rows, cols = 30, 100
    master, slave = pty.openpty()
    fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack('HHHH', rows, cols, 0, 0))
    proc = subprocess.Popen([exe], cwd=work, env=dict(os.environ, TERM='xterm'),
                            stdin=slave, stdout=slave,
                            stderr=open(os.path.join(work, 'stderr.txt'), 'wb'),
                            start_new_session=True)
    vt = Vt(rows, cols)
    try:
        def pump(seconds):
            end = time.time() + seconds
            while time.time() < end:
                if select.select([master], [], [], 0.05)[0]:
                    vt.feed(os.read(master, 65536))

        pump(1.5)	# the opening screen is 80 x 25 and fits
        if 'H)yväksy valinnat' not in vt.text():
            raise AssertionError('opening screen not shown\n--- terminal ---\n%s' % vt.text())
        os.write(master, b'H')	# then the program switches to 80 x 50
        pump(1)
        os.write(master, b'\r')	# "KILP.DAT is created"
        want = 'Pääte on 100x30, ohjelma tarvitsee 80x50'
        end = time.time() + TIMEOUT
        while time.time() < end and want not in vt.text():
            if select.select([master], [], [], 0.1)[0]:
                vt.feed(os.read(master, 65536))
        if want not in vt.text():
            raise AssertionError('no size warning\n--- terminal ---\n%s' % vt.text())
        if want not in vt.text().split('\n')[rows - 1]:
            raise AssertionError('size warning not on the last row')
    finally:
        proc.kill()
        proc.wait()
        os.close(master)
        os.close(slave)


def main():
    build = os.path.join(V52, sys.argv[1] if len(sys.argv) > 1 else os.path.join('build', os.uname().sysname))
    failed = 0
    for name, exe, check in (('HkMaali', 'HkMaali', check_hkmaali),
                             ('JukMaali', 'JukMaali', check_jukmaali),
                             ('HkMaali on a terminal, P)oistu', 'HkMaali',
                              lambda exe, work: check_terminal(exe, work, 'menu')),
                             ('HkMaali on a terminal, SIGTERM', 'HkMaali',
                              lambda exe, work: check_terminal(exe, work, 'signal')),
                             ('HkMaali on a small terminal', 'HkMaali', check_small_terminal)):
        work = tempfile.mkdtemp(prefix='tp-smoke-')
        try:
            check(os.path.join(build, exe), work)
            print('PASS', name)
        except Exception as e:
            failed += 1
            print('FAIL', name, e)
            err = os.path.join(work, 'stderr.txt')
            if os.path.exists(err):
                print(open(err, errors='replace').read()[:4000])
        finally:
            shutil.rmtree(work, ignore_errors=True)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
