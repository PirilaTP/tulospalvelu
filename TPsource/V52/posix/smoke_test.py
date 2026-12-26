#!/usr/bin/env python3
"""Smoke test of the POSIX build of HkMaali and JukMaali (posix/README.md).

Runs the programs in a temporary directory with the stdio console back end, sends
keys and reads the screen from TP_CONSOLE_DUMP. HkMaali: start, create KILP.DAT,
add a competitor whose names have Finnish letters, start again and read the
competitor back; KILP.DAT must hold the names as UTF-16LE at the offsets of the
Windows format. JukMaali: start up to its opening screen.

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
    finally:
        p.stop()

    data = open(os.path.join(work, 'KILP.DAT'), 'rb').read()
    # Record 1 starts after the header record; surname at 48, first name at 98,
    # club at 180, club abbreviation at 244, country at 340 (Hk/HkDat.cpp kilp_fields).
    recsize = len(data) // 2
    for text, offset in (('Äijälä', 48), ('Örjan', 98), ('Seura ÅÄÖ', 180), ('SÅÖ', 244), ('FIN', 340)):
        want = text.encode('utf-16-le')
        got = data[recsize + offset:recsize + offset + len(want)]
        if got != want:
            raise AssertionError('KILP.DAT offset %d: %r, expected %r' % (recsize + offset, got, want))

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


def main():
    build = os.path.join(V52, sys.argv[1] if len(sys.argv) > 1 else os.path.join('build', os.uname().sysname))
    failed = 0
    for name, check in (('HkMaali', check_hkmaali), ('JukMaali', check_jukmaali)):
        work = tempfile.mkdtemp(prefix='tp-smoke-')
        try:
            check(os.path.join(build, name), work)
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
