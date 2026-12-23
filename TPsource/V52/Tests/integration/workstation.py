"""Workstations in Docker containers for the integration tests (README.md).

A Workstation is one container running HkMaali on a copy of a competition.  The
test drives it with keys, written to the program's standard input, and reads what
it shows from its screen dump (TP_CONSOLE_DUMP) and what it stored from its
KILP.DAT.  The workstations of a Network talk to each other over UDP.

Each workstation has a fixed IP address, and laskenta.cfg names its peers by
address: HkMaali resolves a peer's name only once, when it starts
(com/WinUDP.cpp, openportUDP), and Docker's name service knows only containers
that are running, so a workstation started before its peer would never find it.

Files go in and out with docker cp and docker exec, not bind mounts, so that the
tests also run where the Docker daemon is on another host (Docker in Docker).
"""

import os
import random
import subprocess
import tempfile
import time
import uuid

V52 = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
IMAGE = os.environ.get('TP_IT_IMAGE', 'tulospalvelu-it:dev')
TIMEOUT = float(os.environ.get('TP_IT_TIMEOUT', '20'))
PORT = 15901


class Key:
    """Keys as the terminal sends them (posix/keys.cpp reads the same bytes)."""
    ENTER = '\r'
    ESC = '\x1b'
    F1 = '\x1bOP'
    F2 = '\x1bOQ'


def docker(*args, check=True, capture=True, input=None):
    r = subprocess.run(['docker'] + list(args), input=input,
                       stdout=subprocess.PIPE if capture else None,
                       stderr=subprocess.PIPE if capture else None)
    if check and r.returncode != 0:
        raise RuntimeError('docker %s: %s' % (' '.join(args), (r.stderr or b'').decode(errors='replace')))
    return r


def build_image():
    """Builds the image from this source tree (Tests/integration/Dockerfile)."""
    docker('build', '-q', '-f', os.path.join(V52, 'Tests', 'integration', 'Dockerfile'), '-t', IMAGE, V52)


class Network:
    """A Docker network of its own for one test, removed with its workstations.
    Workstations get the addresses .10, .11, ... of its subnet, by name."""

    def __init__(self):
        self.name = 'tp-it-' + uuid.uuid4().hex[:8]
        self.workstations = []
        self.addresses = {}
        rnd = random.Random()
        for _ in range(20):
            self.prefix = '172.31.%d.' % rnd.randint(0, 255)
            if docker('network', 'create', '--subnet', self.prefix + '0/24', self.name, check=False).returncode == 0:
                return
        raise RuntimeError('no free subnet for the test network')

    def number(self, name):
        if name not in self.addresses:
            self.addresses[name] = len(self.addresses)
        return self.addresses[name]

    def address(self, name):
        return self.prefix + str(10 + self.number(name))

    def close(self):
        for w in self.workstations:
            w.remove()
        docker('network', 'rm', self.name, check=False)


class Workstation:
    """One HkMaali.  name is its host name on the network and its machine id (Kone=)
    in upper case; peers are the names of the workstations it exchanges data with."""

    def __init__(self, network, name, competition, peers):
        self.network = network
        self.name = name
        self.container = '%s-%s' % (network.name, name)
        self.competition = os.path.join(V52, 'Tests', 'data', 'hk', competition)
        self.proc = None
        docker('create', '--name', self.container, '--hostname', name, '--network', network.name,
               '--ip', network.address(name), '--init', '-i', IMAGE)
        network.workstations.append(self)
        docker('cp', self.competition + '/.', self.container + ':/data')
        self.put_file('laskenta.cfg', self.settings(peers))

    def settings(self, peers):
        """laskenta.cfg: machine id, emit in use, one UDP connection per peer."""
        lines = ['Kone=%s' % (self.name.upper() * 2)[:2], 'Emit']
        for i, peer in enumerate(peers, 1):
            # One port per connection: towards workstation number n the local port is
            # PORT + n, and the peer listens to this one on PORT + (this one's number).
            lines.append('yhteys%d=udp:%d/%s:%d' % (i, PORT + self.network.number(peer),
                                                     self.network.address(peer),
                                                     PORT + self.network.number(self.name)))
            lines.append('lähemit%d' % i)
        return '\ufeff' + '\r\n'.join(lines) + '\r\n'

    def put_file(self, name, text):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, name)
            with open(path, 'w', encoding='utf-8', newline='') as f:
                f.write(text)
            docker('cp', path, '%s:/data/%s' % (self.container, name))

    # -- running ------------------------------------------------------------------

    def start(self):
        """Starts HkMaali and accepts the opening screen; returns at the main menu."""
        self.proc = subprocess.Popen(['docker', 'start', '-ai', self.container], stdin=subprocess.PIPE,
                                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        # Accept the settings, then acknowledge notices ("... Paina Enter"), such as the
        # two test cards of the demo competition that EMIT.DAT and KILP.DAT disagree on.
        end = time.time() + TIMEOUT
        accepted = False
        while time.time() < end:
            s = self.screen()
            if 'PÄÄVALIKKO' in s:
                return self
            if not accepted and 'H)yväksy valinnat' in s:
                self.keys('H', 0.5)
                accepted = True
            elif 'Paina Enter' in s:
                self.keys('\r', 0.5)
            else:
                time.sleep(0.2)
        raise AssertionError('%s: did not reach the main menu\n--- screen ---\n%s' % (self.name, self.screen()))

    def stop(self):
        """Ends the program as closing its window would (SIGTERM, CTRL_CLOSE_EVENT)."""
        docker('stop', '-t', '10', self.container)
        if self.proc:
            self.proc.wait(timeout=TIMEOUT)
            self.proc.stdin.close()
            self.proc = None

    def remove(self):
        if self.proc:
            if self.proc.poll() is None:
                self.proc.kill()
            self.proc.wait()
            self.proc.stdin.close()
            self.proc = None
        docker('rm', '-f', self.container, check=False)

    def keys(self, text, pause=0.2):
        self.proc.stdin.write(text.encode('utf-8'))
        self.proc.stdin.flush()
        time.sleep(pause)

    def screen(self):
        r = docker('exec', self.container, 'cat', '/data/screen.txt', check=False)
        return r.stdout.decode('utf-8', errors='replace') if r.returncode == 0 else ''

    def expect(self, text, timeout=TIMEOUT):
        """Waits until text is on the screen; returns the screen."""
        end = time.time() + timeout
        while True:
            s = self.screen()
            if text in s:
                return s
            if time.time() > end:
                raise AssertionError('%s: not on screen: %r\n--- screen ---\n%s' % (self.name, text, s))
            time.sleep(0.2)

    def read_file(self, name):
        r = docker('exec', self.container, 'cat', '/data/' + name)
        return r.stdout

    def wait_for(self, what, predicate, timeout=TIMEOUT):
        """Waits until predicate(value) of what() holds; returns the value."""
        end = time.time() + timeout
        while True:
            value = what()
            if predicate(value):
                return value
            if time.time() > end:
                raise AssertionError('%s: condition not met in %.0f s; last value: %r' % (self.name, timeout, value))
            time.sleep(0.3)

    def main_menu(self):
        """The main menu, as a screen to act on (screens.py)."""
        from screens import MainMenu
        return MainMenu(self)

    def back_to_main_menu(self):
        """Esc until the main menu is shown, as a user leaves a function."""
        for _ in range(6):
            if 'PÄÄVALIKKO' in self.screen():
                return
            self.keys(Key.ESC, 0.5)
        self.expect('PÄÄVALIKKO')

    # -- what the program stored ----------------------------------------------------

    def competitors(self):
        import kilpdat
        return kilpdat.competitors(self.read_file('KILP.DAT'),
                                   self.read_file('KilpSrj.xml').decode('utf-8-sig'))

    def competitor(self, kilpno):
        return self.competitors().get(kilpno)

    def eventually(self, kilpno, timeout=TIMEOUT, **expected):
        """Waits until this workstation's KILP.DAT has competitor kilpno with these
        values (kilpdat.Competitor attributes: surname, club, badge, result, ...);
        returns the competitor.  On timeout the message shows the last values."""
        def matches(c):
            return c is not None and all(getattr(c, k) == v for k, v in expected.items())
        return self.wait_for(lambda: self.competitor(kilpno), matches, timeout)
