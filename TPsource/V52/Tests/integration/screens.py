"""HkMaali's screens as a user sees them, for the tests (README.md).

A test says what a user does in the program's own words:

    kilpno = a.main_menu().corrections().add(Sukunimi='Mäkelä', Seura='Rasti-Jyry', ...)
    b.main_menu().corrections().edit(kilpno, Kilpailukortti=424242)
    a.main_menu().results_entry().finish(1, '10.10')

Each class here is one screen: it waits until the screen is shown and knows its
menu letters and form fields.  Form fields are named by their labels on the
screen (Seura, Kilpailukortti, ...).  A form moves between fields with Enter in a
fixed order, so each form lists its fields in that order; on the way the active
field is checked from the screen, where the program marks it with underscores
("Seura : OK77_______"), so that a form that changes fails with a clear message
instead of typing into the wrong field.
"""

import re

from workstation import Key


class Field:
    """A form field: its label, and a pattern of how the screen line looks up to
    the end of the underscores when the field is active (None: the program shows
    no mark for it, so it is not checked)."""

    def __init__(self, name, mark=None):
        self.name = name
        self.mark = re.compile(mark + r'_+$') if mark else None


# The fields of the competitor form in the order Enter moves through them, as
# HkMaali 5.21 has them.  Unnamed ones show no underscores and are only passed.
COMPETITOR_FIELDS = [
    Field('Sukunimi', r'Nimi : [^ ]*'),
    Field('Etunimi', r'Nimi : .*  [^ ]*'),
    Field('Arvo', r'Arvo : [^ ]*'),
    Field('Lisenssi', r'Lisenssi : *\d*'),
    Field('Kilpailukortti', r'Kilpailukortti : *\d*'),
    Field('Oma', r'Oma'),
    Field('Seura', r'Seura : .*'),
    Field('Seuralyh', r'Seuralyh : [^ ]*'),
    Field('Alue'),
    Field('Maa', r'Maa : [^ ]*'),
    Field(None),
    Field('Sarja', r'Sarja : [^ ]*'),
    Field('Kilpno', r'Kilpno : *\d*'),
    Field(None),
    Field('Rata', r'Rata : +[^ ]*'),
]


class Screen:
    """A screen, shown when its title is on the workstation's screen."""

    title = None

    def __init__(self, ws):
        self.ws = ws
        if self.title:
            ws.expect(self.title)


class MainMenu(Screen):
    """PÄÄVALIKKO: the program's main menu."""

    title = 'PÄÄVALIKKO'

    def corrections(self):
        """K)orjaukset: add, correct and delete competitors."""
        self.ws.keys('K')
        return Corrections(self.ws)

    def results_entry(self):
        """L)askenta: results entered by hand, for example from finish sheets."""
        self.ws.keys('L')
        return ResultsEntry(self.ws)


class Form:
    """A form whose fields are visited with Enter, starting at fields[start]."""

    def __init__(self, ws, fields, start):
        self.ws = ws
        self.fields = fields
        self.at = start

    def active_line_tail(self):
        """The screen text up to the end of the first run of underscores."""
        for line in self.ws.screen().split('\n'):
            m = re.search(r'_{2,}', line)
            if m:
                return line[:m.end()]
        return ''

    def go_to(self, name):
        names = [f.name for f in self.fields]
        if name not in names[self.at:]:
            raise AssertionError('no field %s after %s in the form (fields: %s)'
                                 % (name, names[self.at], ', '.join(n for n in names if n)))
        target = names.index(name, self.at)
        self.ws.keys(Key.ENTER * (target - self.at))
        self.at = target
        field = self.fields[target]
        if field.mark:
            try:
                self.ws.wait_for(self.active_line_tail, lambda t: field.mark.search(t) is not None, timeout=5)
            except AssertionError:
                raise AssertionError('%s: expected field %s to be active, but the active field is on '
                                     'the line %r; has the form changed? (COMPETITOR_FIELDS)'
                                     % (self.ws.name, name, self.active_line_tail().strip()))

    def fill(self, **values):
        """Types the values into the fields of those names, in form order."""
        order = [f.name for f in self.fields]
        for name in sorted(values, key=lambda n: order.index(n) if n in order else -1):
            self.go_to(name)
            self.ws.keys('%s%s' % (values[name], Key.ENTER))
            self.at += 1


class Corrections(Screen):
    """KORJAUKSET: L)isää, K)orjaa, E)mitkoodit, P)oista."""

    title = 'KORJAUKSET'

    def add(self, **fields):
        """Adds a competitor with these field values; returns the competition
        number the program gave, read from what it stored."""
        self.ws.keys('L')
        self.ws.expect('LISÄYS')
        form = Form(self.ws, COMPETITOR_FIELDS, start=0)
        form.fill(**fields)
        self.ws.keys('+', 0.5)
        self.ws.expect('Nimi : ____')       # the form is empty for the next one
        self.ws.back_to_main_menu()
        surname, first_name = fields.get('Sukunimi'), fields.get('Etunimi')
        found = [c for c in self.ws.competitors().values()
                 if (c.surname, c.first_name) == (surname, first_name)]
        assert len(found) == 1, 'added %s %s, found %r' % (surname, first_name, found)
        return found[0].kilpno

    def edit(self, kilpno, **fields):
        """K)orjaa: changes these fields of a competitor and accepts with +."""
        self.ws.keys('K')
        self.ws.expect('<Ret>: Hyv, S)eur.')
        self.ws.keys('%d%s' % (kilpno, Key.ENTER), 0.5)
        self.ws.expect('Kilpno :%4d' % kilpno)
        # The form opens at the first stage's row; Enter goes to Sarja next.
        form = Form(self.ws, [Field('(tulosrivi)')] + COMPETITOR_FIELDS[11:] + COMPETITOR_FIELDS[:11],
                    start=0)
        form.fill(**fields)
        self.ws.keys('+', 0.5)
        self.ws.back_to_main_menu()


class ResultsEntry(Screen):
    """LASKENTA: a competitor by number, then the finish time."""

    title = 'LASKENTA'

    def finish(self, kilpno, hhmm):
        """Records a finish time and accepts it.  The competitions here keep times
        to the minute, so the time is hh.mm."""
        self.ws.keys('%d%s' % (kilpno, Key.ENTER), 0.5)
        self.ws.expect('Hyväksy aika')
        self.ws.keys(hhmm.replace('.', '') + '00' + Key.ENTER, 0.5)
        self.ws.expect('+) hyväksy')
        self.ws.keys('+', 0.5)
        self.ws.back_to_main_menu()
