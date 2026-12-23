"""HkKisaWin's forms as the tests use them, named as the user sees them.

Field and control names are those of the form's .dfm file (vcl.py finds them).
"""

from hkkisawin import Form


class CompetitorForm(Form):
    """Osanottajat -> Yksi osanottaja: Kilpailijatiedot (cbHk/UnitKilpailijatiedot)."""

    @classmethod
    def open(cls, ws):
        ws.menu('Osanottajat', 'Yksi osanottaja')
        return ws.form('TFormKilpailijatiedot', 'UnitKilpailijatiedot.dfm', cls)

    def fetch(self, kilpno, surname):
        """Shows competitor kilpno; surname: what the form must then show."""
        self.type_into('EdtKilpno', str(kilpno), then='{ENTER}')
        self.ws.wait_for(lambda: self.text('EdtSukunimi') == surname,
                         'competitor %d (%s) on the form' % (kilpno, surname))
        return self

    def edit(self, **fields):
        """Salli muokkaus, the fields (by .dfm name) typed in, Tallenna muutokset."""
        self.press('Salli muokkaus')
        for name, text in fields.items():
            self.type_into(name, text, then='{TAB}')
        self.press('Tallenna muutokset')
        return self


class TimingForm(Form):
    """Tulospalvelu -> Ajanotto -> Ajanotto - 1: the timing queue (cbHk/UnitAjanotto).
    Luo uusi tietue adds a row; its time, competition number and point (M: the
    finish) are typed into the panel under the queue and saved with Tallenna
    muutos, which asks Vahvistus.  Saving sets the competitor's result from the
    time and the start time, and sends the competitor to the other workstations."""

    @classmethod
    def open(cls, ws):
        ws.menu('Tulospalvelu', 'Ajanotto', 'Ajanotto - 1')
        return ws.form('TFormAjanotto', 'UnitAjanotto.dfm', cls)

    def record(self, kilpno, clock, point='M'):
        """clock: hh.mm.ss (hh.mm alone would be read as minutes and seconds)."""
        self.press('Luo uusi tietue valitulle riville (F11)')
        self.type_into('EdAika', clock)
        self.type_into('EdKno', str(kilpno))
        self.type_into('EdPiste', point)
        self.press('Tallenna muutos')
        self.ws.answer('Vahvistus')
        return self


class EmitCodesForm(Form):
    """Osanottajat -> Syötä Emit-koodeja: Emit-koodien syöttö (cbHk/UnitEmitKoodit).
    A table: competition number, Enter (the form fetches the competitor), the
    code, Enter; then Toteuta merkinnät saves every row."""

    @classmethod
    def open(cls, ws):
        ws.menu('Osanottajat', 'Syötä Emit-koodeja')
        return ws.form('TFormEmitKoodit', 'UnitEmitKoodit.dfm', cls)

    def set_codes(self, codes):
        """codes: {kilpno: emit code}."""
        grid = self.control('SG1')
        for kilpno, code in codes.items():
            grid.type_keys('%d{ENTER}%d{ENTER}' % (kilpno, code), set_foreground=True)
        self.press('Toteuta merkinnät')
        return self
