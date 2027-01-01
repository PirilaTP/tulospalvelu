// penalty-laps: penalty laps skied by bib at the penalty loop of a biathlon
// competition, and the list of shooting penalties and laps by competitor.
// Role entry, operation penalty_laps (the list also with penalties):
//   GET /api/v1/ping (key check and link to the main computer),
//   GET/POST /api/v1/competitors/{bib}/penalty-laps (individual),
//   GET/POST /api/v1/teams/{bib}/legs/{leg}/penalty-laps (relay),
//   GET /api/v1/penalties?filter= (list).
// A POST adds laps to the count and is not idempotent, so a write is never
// repeated by the application: after a failure the operator sees the
// count read again. Individual competition: the laps stay in the lap log
// of the computer that runs the API (lap_store local_log); relay: in the
// record of the team (record), see V-SYO-28. Plain JavaScript, relative
// API paths, key only in sessionStorage, as the example application
// mobile-status. See /developer/#apps and /developer/#entry.
'use strict';

const KEY = 'tulospalvelu.key';   // shared by the applications of this server
const RECENT = 'tulospalvelu.penalty-laps.recent';
const MODE = 'tulospalvelu.penalty-laps.mode';
const API_MAJOR = '1';            // app.json "api": "v1"
const PING_MS = 15000;            // link to the main computer
const REFRESH_MS = 20000;         // the competitor on the screen
const LIST_MS = 15000;            // the list while it is shown
const MAX_LEGS = 20;              // relay legs probed at most
const MAX_PER_ENTRY = 20;         // POST .../penalty-laps: laps -20..20
const RECENT_MAX = 15;
const DOT = ' ' + String.fromCharCode(183) + ' ';    // middle dot
const ARROW = ' ' + String.fromCharCode(8594) + ' '; // right arrow
const EMPTY = String.fromCharCode(8211);             // en dash: not recorded
const MINUS = String.fromCharCode(8722);
// Status letters (statusGroup in Tp/RestStandings.cpp), shown so that a
// wrong bib is noticed.
const STATUS_TEXT = { H: 'hylätty', M: 'hylätty', K: 'keskeyttänyt', O: 'keskeyttänyt', X: 'keskeyttänyt',
  P: 'poissa', V: 'poissa', E: 'ei lähtenyt', B: 'ei lähtenyt' };

const $ = id => document.getElementById(id);
let relay = false;
let mode = sessionStorage.getItem(MODE) === 'count' ? 'count' : 'single';
let view = 'entry';
let pingTimer = null;
let refreshTimer = null;
let listTimer = null;
let busy = false;                 // a write is under way
let lapStore = null;              // 'local_log' or 'record', from the answers
// The competitor on the screen: bib, legs (relay: [{leg, data, error}]),
// leg (selected relay leg), data (PenaltyLaps of the bib or the leg).
let cur = null;
let pending = null;               // { laps } waiting for the operator's confirmation

function key() { return sessionStorage.getItem(KEY) || ''; }

async function api(path, opts) {
  opts = opts || {};
  const headers = { 'Accept': 'application/json' };
  if (key() && !opts.anonymous) headers['Authorization'] = 'Bearer ' + key();
  const init = { method: opts.method || 'GET', headers, cache: 'no-store' };
  if (opts.body !== undefined) {
    headers['Content-Type'] = 'application/json';
    init.body = JSON.stringify(opts.body);
  }
  const res = await fetch(path, init);
  let body = null;
  try { body = await res.json(); } catch (e) { /* empty or not JSON */ }
  if (!res.ok) {
    const err = new Error((body && body.message) || res.statusText || ('HTTP ' + res.status));
    err.status = res.status;
    err.code = body && body.error;
    err.retryAfter = parseInt(res.headers.get('Retry-After') || '0', 10);
    throw err;
  }
  return body;
}

function message(text) {
  $('message').textContent = text || '';
  $('message').hidden = !text;
}

function askKey(reason) {
  stopTimers();
  message(reason);
  $('entry').hidden = true;
  $('list').hidden = true;
  $('tabs').hidden = true;
  $('keyform').hidden = false;
  $('key').focus();
}

// Clock time of this device, for notes made here (not competition times).
function deviceClock(d) {
  const p = (n) => String(n).padStart(2, '0');
  return p(d.getHours()) + '.' + p(d.getMinutes()) + '.' + p(d.getSeconds());
}

function showLink(connected) {
  const el = $('link');
  el.hidden = false;
  el.className = 'link ' + (connected ? 'up' : 'down');
  el.textContent = connected ? 'Yhteys pääkoneeseen kunnossa'
    : 'Ei yhteyttä pääkoneeseen: kirjauksia ei voi nyt tehdä';
}

function who(bib, leg) { return 'Nro ' + bib + (leg ? ', ' + leg + '. osuus' : ''); }

// Error text for the operator. ctx: 'read' or 'write'.
function errText(e, ctx, bib) {
  switch (e.code) {
    case 'competitor_not_found': case 'team_not_found': return 'Kilpailunumeroa ' + bib + ' ei löydy.';
    case 'leg_not_found': return 'Osuutta ei löydy.';
    case 'penalties_not_used': return relay ? 'Osuudella ei ole ammuntoja.' : 'Sarjassa ei ole ammuntoja.';
    case 'unsupported_penalty_type':
      return 'Kilpailun sakkotapa ei ole ampumahiihdon sakko, joten kierroksia ei voi kirjata tällä sovelluksella.';
    case 'parallel_leg': return 'Osuudella on useita juoksijoita. Kirjaa kierrokset ohjelmassa.';
    case 'invalid_laps': return 'Kierroksia ei voi kirjata näin: ' + e.message;
    case 'entry_disabled': return 'Tietojen syöttö ei ole käytössä ohjelmassa (restapi.xml: entry enabled).';
    case 'operation_not_allowed':
      return 'Tällä avaimella ei saa kirjata sakkokierroksia (toiminto penalty_laps).';
    case 'not_saved': return 'Ohjelma ei tallentanut kirjausta. Tarkista ohjelmasta.';
    case 'stale_replica': return 'Ei yhteyttä pääkoneeseen. Kirjausta ei tehty; yritä hetken päästä uudelleen.';
    case 'stage_mismatch': return 'Rajapintakone ja pääkone eivät ole samassa vaiheessa. Kirjausta ei tehty.';
    case 'not_ready': return 'Ohjelma ei ole vielä valmis. Yritä hetken päästä uudelleen.';
    case 'not_available': return 'Tietojen syöttö ei ole käytettävissä tässä ohjelmassa.';
    case 'precondition_failed': return 'Tiedot muuttuivat välillä. Tarkista ja kirjaa uudelleen.';
  }
  if (e.status === 429) return 'Liikaa pyyntöjä. Odota ' + (e.retryAfter || 30) + ' s ja yritä uudelleen.';
  if (e.status === 503) return 'Ohjelma ei vastaa (' + (e.code || 'ei käytettävissä') + '). Yritä hetken päästä uudelleen.';
  if (!e.status) {
    return ctx === 'write' ? 'Ei yhteyttä palvelimeen: kirjauksen tila ei ole varma. Tarkista luku ennen uutta kirjausta.'
      : 'Ei yhteyttä palvelimeen.';
  }
  return (ctx === 'write' ? 'Kirjaus epäonnistui: ' : 'Haku epäonnistui: ') + e.message + ' (' + e.status + ')';
}

// Key problems need a new key; returns true when handled.
function keyProblem(e) {
  if (e.status === 401) { askKey(key() ? 'Avainta ei hyväksytty.' : 'Anna API-avain.'); return true; }
  if (e.status === 403 && (e.code === 'forbidden' || !e.code)) {
    askKey('Tällä avaimella ei ole syöttöoikeutta (rooli entry). Anna toinen avain.');
    return true;
  }
  return false;
}

function lapsPath(bib, leg) {
  return relay ? '/api/v1/teams/' + bib + '/legs/' + leg + '/penalty-laps'
    : '/api/v1/competitors/' + bib + '/penalty-laps';
}

function setHash() {
  let h = '';
  if (view === 'list') h = '#list';
  else if (cur) h = '#bib=' + cur.bib + (relay && cur.leg ? '&leg=' + cur.leg : '');
  history.replaceState(null, '', location.pathname + location.search + h);
}

function hashParams() {
  const raw = location.hash.slice(1);
  if (raw === 'list') return { list: true };
  const p = new URLSearchParams(raw);
  const bib = parseInt(p.get('bib') || '', 10);
  const leg = parseInt(p.get('leg') || '', 10);
  return { bib: bib > 0 ? bib : null, leg: leg > 0 ? leg : null };
}

// "12", relay also "31-2" or "31/2" (bib and leg).
function parseBib(text) {
  const m = /^\s*(\d{1,5})(?:\s*[-/]\s*(\d{1,2}))?\s*$/.exec(text);
  if (!m) return null;
  const bib = parseInt(m[1], 10);
  const leg = m[2] ? parseInt(m[2], 10) : null;
  if (!(bib > 0) || (leg !== null && !(leg > 0))) return null;
  if (leg && !relay) return null;
  return { bib, leg };
}

function shown(v) { return v === null || v === undefined ? EMPTY : String(v); }
function signed(n) { return n < 0 ? MINUS + (-n) : '+' + n; }

function noteStore(store) {
  if (!store || store === lapStore) return;
  lapStore = store;
  const el = $('store-note');
  el.hidden = false;
  el.textContent = store === 'local_log'
    ? 'Henkilökilpailussa kierretyt kierrokset tallentuvat vain rajapintakoneen sakkokierroslokiin '
      + '(SakkoKierr.txt), ja ne näkyvät sen koneen sakkokierrosikkunassa. Ne eivät siirry muille '
      + 'koneille, eivätkä muiden koneiden sakkokierrosikkunassa kirjatut kierrokset näy tässä.'
    : 'Viestissä kierretyt kierrokset tallentuvat joukkueen tietoihin, ja ohjelma lähettää ne muille '
      + 'koneille kuten sakkokierrosikkunan kirjauksen.';
}

// ---- Look up -------------------------------------------------------------

// Relay: the leg to record on. The leg given; else the only leg with
// laps open; else the only leg with shootings; else none (the operator
// chooses).
function pickLeg(legs, wantLeg) {
  if (wantLeg && legs.some(l => l.leg === wantLeg)) return wantLeg;
  const usable = legs.filter(l => l.data);
  const open = usable.filter(l => l.data.laps_open > 0);
  if (open.length === 1) return open[0].leg;
  if (usable.length === 1) return usable[0].leg;
  return null;
}

// Reads the competitor (relay: every leg). Returns true when cur.data is set.
async function lookup(bib, wantLeg) {
  stopRefresh();
  pending = null;
  cur = { bib, legs: [], leg: null, data: null, error: null, note: null };
  message('');
  if (!relay) {
    try {
      cur.data = await api(lapsPath(bib));
      noteStore(cur.data.lap_store);
    } catch (e) {
      if (keyProblem(e)) return false;
      cur.error = errText(e, 'read', bib);
    }
  } else {
    // Probe the legs one by one until the team has no more legs.
    for (let leg = 1; leg <= MAX_LEGS; leg++) {
      try {
        const d = await api(lapsPath(bib, leg));
        noteStore(d.lap_store);
        cur.legs.push({ leg, data: d, error: null });
      } catch (e) {
        if (keyProblem(e)) return false;
        if (e.code === 'leg_not_found') break;                 // past the last leg
        if (e.status === 422) {                                // this leg only (no shootings, parallel leg)
          cur.legs.push({ leg, data: null, error: errText(e, 'read', bib) });
          continue;
        }
        cur.error = errText(e, 'read', bib);                   // unknown team, no link, no right...
        cur.legs = [];
        break;
      }
    }
    if (!cur.error && !cur.legs.length) cur.error = 'Kilpailunumeroa ' + bib + ' ei löydy.';
    if (!cur.error) {
      const leg = pickLeg(cur.legs, wantLeg);
      if (leg) selectLeg(leg, true);
      else cur.note = 'Valitse osuus.';
    }
  }
  setHash();
  render();
  scheduleRefresh();
  return !!cur.data;
}

function selectLeg(leg, quiet) {
  const l = cur.legs.find(x => x.leg === leg);
  cur.leg = leg;
  cur.data = l ? l.data : null;
  cur.note = l ? l.error : null;
  pending = null;
  if (!quiet) {
    setHash();
    render();
    focusAction();
  }
}

// Reads the competitor on the screen again (selected leg only).
async function refreshCurrent() {
  if (!cur || busy || !cur.data) return;
  const bib = cur.bib, leg = cur.leg;
  try {
    const d = await api(lapsPath(bib, leg));
    if (busy || !cur || cur.bib !== bib || cur.leg !== leg || !cur.data) return;
    applyData(d);
    render();
  } catch (e) {
    if (keyProblem(e)) return;
    // Shown at the next write; the link indicator tells about the link.
  }
}

function applyData(d) {
  cur.data = d;
  noteStore(d.lap_store);
  if (relay) {
    const l = cur.legs.find(x => x.leg === cur.leg);
    if (l) l.data = d;
  }
}

// ---- Write ---------------------------------------------------------------

function showResult(text, cls) {
  const el = $('result');
  el.hidden = !text;
  el.className = 'result' + (cls ? ' ' + cls : '');
  el.textContent = text || '';
}

// Adds laps (negative: takes them off) for the competitor on the screen.
// confirmed: the operator has accepted laps beyond the misses.
async function addLaps(laps, confirmed) {
  if (busy || !cur || !cur.data || !laps) return false;
  const d0 = cur.data;
  if (laps > 0 && !confirmed && d0.laps_open - laps < 0) {
    pending = { laps };
    $('confirm-text').textContent = d0.laps_open <= 0
      ? 'Kilpailijalla ei ole avoimia sakkokierroksia (ohilaukauksia ' + d0.total + ', kierretty '
        + d0.laps_skied + '). Kirjataanko silti ' + laps + '?'
      : 'Avoimia sakkokierroksia on vain ' + d0.laps_open + '. Kirjataanko silti ' + laps + '?';
    render();
    $('confirm-yes').focus();
    return false;
  }
  pending = null;
  busy = true;
  render();
  const bib = cur.bib, leg = cur.leg, name = d0.name;
  const entry = { time: deviceClock(new Date()), bib, leg: relay ? leg : null, name, laps, result: '' };
  let ok = false;
  try {
    const d = await api(lapsPath(bib, leg), { method: 'POST', body: { laps } });
    if (cur && cur.bib === bib && cur.leg === leg) applyData(d);
    entry.added = d.added;
    entry.skied = d.laps_skied;
    entry.open = d.laps_open;
    entry.result = 'ok';
    const what = d.added >= 0 ? (d.added === 1 ? '1 kierros kirjattu' : d.added + ' kierrosta kirjattu')
      : (-d.added === 1 ? '1 kierros peruttu' : (-d.added) + ' kierrosta peruttu');
    showResult(who(bib, relay ? leg : null) + ' ' + name + ': ' + what + '. Kierretty ' + d.laps_skied + ' / '
      + d.total + ', avoinna ' + d.laps_open + '.', d.laps_open < 0 ? 'warn' : '');
    ok = true;
  } catch (e) {
    busy = false;
    if (keyProblem(e)) return false;
    if (e.code === 'stale_replica' || e.code === 'stage_mismatch') showLink(false);
    const text = errText(e, 'write', bib);
    entry.result = text;
    showResult(who(bib, relay ? leg : null) + ': ' + text, 'err');
    // The count may have changed (no answer): read it again.
    if (!e.status) refreshCurrent();
  }
  addRecent(entry);
  busy = false;
  render();
  scheduleRefresh();
  return ok;
}

// "Kierros kerrallaan": the bib (relay: and the leg) records one lap.
async function singleLap(bib, leg) {
  showResult('');
  if (!(await lookup(bib, leg))) {
    if (cur && (cur.error || cur.note)) showResult(cur.error || cur.note, cur.error ? 'err' : 'warn');
    if (cur && cur.note && !cur.error) $('legs').querySelector('button') && $('legs').querySelector('button').focus();
    return;
  }
  const ok = await addLaps(1, false);
  if (ok) readyForNext();
}

function readyForNext() {
  $('bib').value = '';
  $('bib').focus();
}

// ---- Recent list ---------------------------------------------------------

function recentList() {
  try { return JSON.parse(sessionStorage.getItem(RECENT) || '[]'); } catch (e) { return []; }
}

function saveRecent(list) {
  sessionStorage.setItem(RECENT, JSON.stringify(list.slice(0, RECENT_MAX)));
}

function addRecent(entry) {
  entry.id = Date.now() + '-' + Math.random().toString(36).slice(2, 7);
  saveRecent([entry].concat(recentList()));
  renderRecent();
}

// Takes the laps of a recent entry off again.
async function undo(id) {
  if (busy) return;
  const list = recentList();
  const r = list.find(x => x.id === id);
  if (!r || r.result !== 'ok' || r.undone || !r.added) return;
  if (!cur || cur.bib !== r.bib || (relay && cur.leg !== r.leg)) {
    if (!(await lookup(r.bib, r.leg))) return;
    if (relay && cur.leg !== r.leg) selectLeg(r.leg, true);
  }
  const ok = await addLaps(-r.added, true);
  if (ok) {
    const l2 = recentList();
    const x = l2.find(e => e.id === id);
    if (x) x.undone = true;
    saveRecent(l2);
    renderRecent();
  }
}

function renderRecent() {
  const list = recentList();
  $('recent').hidden = !list.length;
  $('recent-list').replaceChildren(...list.map(r => {
    const li = document.createElement('li');
    const t = document.createElement('span');
    t.className = 't';
    t.textContent = r.time;
    let what;
    if (r.result === 'ok') {
      what = signed(r.added) + ' kierr.' + DOT + 'kierretty ' + r.skied + ', avoinna ' + r.open;
      if (r.undone) li.className = 'undone';
    } else {
      what = signed(r.laps) + ' kierr.' + DOT + r.result;
      li.className = 'err';
    }
    li.append(t, 'nro ' + r.bib + (r.leg ? '-' + r.leg : '') + ' ' + (r.name || '') + DOT + what);
    if (r.result === 'ok' && !r.undone && r.added > 0) {
      const b = document.createElement('button');
      b.type = 'button';
      b.textContent = 'Peru';
      b.setAttribute('aria-label', 'Peru kirjaus nro ' + r.bib + ' ' + signed(r.added));
      b.disabled = busy;
      b.addEventListener('click', () => undo(r.id));
      li.append(b);
    }
    return li;
  }));
}

// ---- Render --------------------------------------------------------------

function render() {
  document.body.classList.toggle('individual', !relay);
  $('mode-single').setAttribute('aria-pressed', String(mode === 'single'));
  $('mode-count').setAttribute('aria-pressed', String(mode === 'count'));
  $('bib-go').textContent = mode === 'single' ? '+1 kierros' : 'Hae';
  $('bib-label').textContent = relay && mode === 'single' ? 'Kilpailunumero (tai numero-osuus, esim. 31-2)' : 'Kilpailunumero';
  $('bib-help').textContent = mode === 'single'
    ? 'Enter kirjaa yhden sakkokierroksen heti.'
    : 'Hae kilpailija ja kirjaa kierrosten määrä yhdellä kirjauksella.';
  $('bib-go').disabled = busy;

  const card = $('card');
  if (!cur) { card.hidden = true; renderRecent(); return; }
  card.hidden = false;
  $('c-bib').textContent = cur.bib;
  const d = cur.data;
  $('c-name').textContent = d ? d.name : '';
  const st = d && d.status && d.status !== '-' ? d.status : '';
  $('c-status').hidden = !st;
  $('c-status').textContent = st ? (STATUS_TEXT[st] || 'tila') + ' (' + st + ')' : '';

  const legs = $('legs');
  legs.hidden = !relay || !cur.legs.length;
  legs.replaceChildren(...cur.legs.map(l => {
    const b = document.createElement('button');
    b.type = 'button';
    b.setAttribute('aria-pressed', String(l.leg === cur.leg));
    b.disabled = busy;
    b.append(l.leg + '. osuus');
    const s = document.createElement('small');
    s.textContent = l.data ? l.data.name + DOT + 'avoinna ' + l.data.laps_open : 'ei ammuntoja';
    b.append(s);
    b.addEventListener('click', () => { if (!busy) selectLeg(l.leg); });
    return b;
  }));

  const note = cur.error || (!d ? cur.note : '');
  $('c-note').hidden = !note;
  $('c-note').textContent = note || '';

  $('c-facts').hidden = !d;
  $('c-actions').hidden = !d;
  if (d) {
    $('c-shootings').textContent = d.shootings.map(shown).join(' ');
    $('c-total').textContent = d.total;
    $('c-skied').textContent = d.laps_skied;
    $('c-open').textContent = d.laps_open;
    $('c-open').className = 'value big' + (d.laps_open > 0 ? ' open' : d.laps_open < 0 ? ' over' : '');
    $('add-open').textContent = 'Kaikki avoimet (' + Math.max(d.laps_open, 0) + ')';
    $('add-open').disabled = busy || d.laps_open <= 0;
    $('add').disabled = busy;
    $('add-one').disabled = busy;
    $('take-one').disabled = busy || d.laps_skied <= 0;
  }
  $('confirm').hidden = !pending;
  renderRecent();
}

// Focus where the next action is: the count field in count mode, else the bib.
function focusAction() {
  if (mode === 'count' && cur && cur.data) {
    $('count').value = String(Math.min(Math.max(cur.data.laps_open, 1), MAX_PER_ENTRY));
    $('count').focus();
    $('count').select();
  } else {
    $('bib').focus();
    $('bib').select();
  }
}

// ---- List ----------------------------------------------------------------

async function loadList() {
  if (listTimer) clearTimeout(listTimer);
  listTimer = null;
  if (view !== 'list') return;
  const filter = $('filter').value;
  try {
    const l = await api('/api/v1/penalties?filter=' + encodeURIComponent(filter));
    noteStore(l.lap_store);
    renderList(l);
  } catch (e) {
    if (keyProblem(e)) return;
    $('list-summary').textContent = errText(e, 'read', '');
  }
  if (view === 'list') listTimer = setTimeout(loadList, LIST_MS);
}

function cell(text, cls) {
  const td = document.createElement('td');
  td.textContent = text;
  if (cls) td.className = cls;
  return td;
}

function renderList(l) {
  let open = 0, skied = 0, misses = 0;
  const rows = l.rows.map(r => {
    open += Math.max(r.laps_open, 0);
    skied += r.laps_skied;
    misses += r.total;
    const tr = document.createElement('tr');
    tr.tabIndex = 0;
    const oc = r.laps_open > 0 ? 'num open' : r.laps_open < 0 ? 'num over' : 'num done';
    tr.append(cell(r.bib, 'num'), cell(r.leg || '', 'num leg-col'), cell(r.name, 'name'), cell(r.class),
      cell(r.shootings.map(shown).join(' ')), cell(r.total, 'num'), cell(r.laps_skied, 'num'),
      cell(r.laps_open, oc));
    const open1 = () => openFromList(r.bib, r.leg || null);
    tr.addEventListener('click', open1);
    tr.addEventListener('keydown', ev => { if (ev.key === 'Enter') { ev.preventDefault(); open1(); } });
    return tr;
  });
  $('list-body').replaceChildren(...rows);
  $('list-empty').hidden = rows.length > 0;
  $('list-summary').textContent = (relay ? 'Osuuksia ' : 'Kilpailijoita ') + l.count + DOT + 'ohilaukauksia '
    + misses + DOT + 'kierretty ' + skied + DOT + 'avoimia kierroksia ' + open + DOT + 'päivitetty '
    + deviceClock(new Date());
}

async function openFromList(bib, leg) {
  setMode('count');
  setView('entry');
  $('bib').value = relay && leg ? bib + '-' + leg : String(bib);
  showResult('');
  if (await lookup(bib, leg)) focusAction();
}

// ---- Views and modes -----------------------------------------------------

function setView(v) {
  view = v;
  $('tab-entry').setAttribute('aria-pressed', String(v === 'entry'));
  $('tab-list').setAttribute('aria-pressed', String(v === 'list'));
  $('entry').hidden = v !== 'entry';
  $('list').hidden = v !== 'list';
  setHash();
  if (v === 'list') {
    stopRefresh();
    loadList();
  } else {
    if (listTimer) clearTimeout(listTimer);
    listTimer = null;
    scheduleRefresh();
  }
}

function setMode(m) {
  mode = m;
  sessionStorage.setItem(MODE, m);
  pending = null;
  render();
}

// ---- Timers --------------------------------------------------------------

function stopRefresh() { if (refreshTimer) clearTimeout(refreshTimer); refreshTimer = null; }
function scheduleRefresh() {
  stopRefresh();
  if (!cur || view !== 'entry') return;
  refreshTimer = setTimeout(async () => { await refreshCurrent(); scheduleRefresh(); }, REFRESH_MS);
}

function stopTimers() {
  stopRefresh();
  if (pingTimer) clearTimeout(pingTimer);
  pingTimer = null;
  if (listTimer) clearTimeout(listTimer);
  listTimer = null;
}

async function ping() {
  if (pingTimer) clearTimeout(pingTimer);
  pingTimer = null;
  let wait = PING_MS;
  try {
    const p = await api('/api/v1/ping');
    showLink(!!p.connected);
  } catch (e) {
    if (keyProblem(e)) return false;
    if (e.status === 429) wait = (e.retryAfter || 30) * 1000;
    const el = $('link');
    el.hidden = false;
    el.className = 'link down';
    el.textContent = e.status ? 'Ohjelma ei vastaa (' + (e.code || e.status) + ')' : 'Ei yhteyttä palvelimeen';
  }
  pingTimer = setTimeout(ping, wait);
  return true;
}

// ---- Start ---------------------------------------------------------------

// Competition name for the header. An entry key may not read it (role
// public); then try without the key, as anonymous users usually may.
async function loadCompetition() {
  let c = null;
  try { c = await api('/api/v1/competition'); } catch (e) {
    if (e.status === 403 && key()) {
      try { c = await api('/api/v1/competition', { anonymous: true }); } catch (e2) { /* not shown */ }
    }
  }
  const parts = [relay ? 'viesti' : 'henkilökilpailu'];
  if (c) {
    $('title').textContent = 'Sakkokierrokset' + DOT + c.name;
    document.title = (c.name ? c.name + ' - ' : '') + 'sakkokierrokset';
    if (c.stages > 1) parts.push('vaihe ' + c.active_stage + ' / ' + c.stages);
  }
  $('details').textContent = parts.join(DOT);
}

async function start() {
  stopTimers();
  let v;
  try {
    v = await api('/api/version');
  } catch (e) {
    // docs.public = "no": even the version needs a valid key.
    if (e.status === 401) askKey(key() ? 'Avainta ei hyväksytty.' : 'Anna API-avain.');
    else if (e.status === 403) askKey('Avainta ei saa käyttää tästä osoitteesta.');
    else { message(errText(e, 'read', '') + ' Yritetään uudelleen.'); pingTimer = setTimeout(start, (e.retryAfter || 15) * 1000); }
    return;
  }
  if (String(v.api_version || '').split('.')[0] !== API_MAJOR) {
    message('Sovellus tukee rajapinnan versiota ' + API_MAJOR + ', palvelimella on ' + v.api_version + '.');
    return;
  }
  relay = v.domain === 'relay';
  if (v.features && v.features.entry === false) {
    message('Tietojen syöttö ei ole käytössä ohjelmassa (restapi.xml: entry enabled="yes"). Yritetään uudelleen.');
    pingTimer = setTimeout(start, 30000);
    return;
  }
  if (!key()) { askKey('Anna sakkokierroksen API-avain (rooli entry).'); return; }
  if (!(await ping())) return;
  message('');
  $('keyform').hidden = true;
  $('tabs').hidden = false;
  $('forget').hidden = false;
  loadCompetition();
  render();
  const h = hashParams();
  if (h.list) {
    setView('list');
  } else {
    setView('entry');
    if (h.bib) {
      $('bib').value = String(h.bib);
      if (await lookup(h.bib, h.leg)) focusAction();
    } else {
      $('bib').focus();
    }
  }
}

// ---- Events --------------------------------------------------------------

$('keyform').addEventListener('submit', ev => {
  ev.preventDefault();
  sessionStorage.setItem(KEY, $('key').value.trim());
  $('key').value = '';
  $('keyform').hidden = true;
  start();
});

$('bibform').addEventListener('submit', async ev => {
  ev.preventDefault();
  if (busy) return;
  const b = parseBib($('bib').value);
  if (!b) {
    showResult(relay ? 'Anna kilpailunumero, tai numero ja osuus (esim. 31-2).' : 'Anna kilpailunumero.', 'err');
    $('bib').focus();
    return;
  }
  if (mode === 'single') {
    await singleLap(b.bib, b.leg);
  } else {
    showResult('');
    if (await lookup(b.bib, b.leg)) focusAction();
  }
});

function countValue() {
  const n = parseInt($('count').value, 10);
  return n >= 1 && n <= MAX_PER_ENTRY ? n : 0;
}

$('add').addEventListener('click', async () => {
  const n = countValue();
  if (!n) { showResult('Anna kierrosten määrä 1-' + MAX_PER_ENTRY + '.', 'err'); $('count').focus(); return; }
  if (await addLaps(n, false)) readyForNext();
});
$('count').addEventListener('keydown', ev => {
  if (ev.key === 'Enter') { ev.preventDefault(); $('add').click(); }
});
$('add-open').addEventListener('click', async () => {
  if (cur && cur.data && cur.data.laps_open > 0 && await addLaps(Math.min(cur.data.laps_open, MAX_PER_ENTRY), false)) readyForNext();
});
$('add-one').addEventListener('click', () => addLaps(1, false));
$('take-one').addEventListener('click', () => addLaps(-1, true));
$('confirm-yes').addEventListener('click', async () => {
  if (!pending) return;
  const n = pending.laps;
  if (await addLaps(n, true)) readyForNext();
});
$('confirm-no').addEventListener('click', () => {
  pending = null;
  showResult('Ei kirjattu.', 'warn');
  render();
  readyForNext();
});

function next() {
  if (busy) return;
  stopRefresh();
  cur = null;
  pending = null;
  setHash();
  render();
  readyForNext();
}

$('next').addEventListener('click', next);
$('reload').addEventListener('click', () => { if (cur && !busy) lookup(cur.bib, cur.leg); });
$('mode-single').addEventListener('click', () => { setMode('single'); readyForNext(); });
$('mode-count').addEventListener('click', () => { setMode('count'); if (cur && cur.data) focusAction(); else readyForNext(); });
$('tab-entry').addEventListener('click', () => setView('entry'));
$('tab-list').addEventListener('click', () => setView('list'));
$('filter').addEventListener('change', loadList);
$('list-reload').addEventListener('click', loadList);

$('forget').addEventListener('click', ev => {
  ev.preventDefault();
  sessionStorage.removeItem(KEY);
  cur = null;
  render();
  $('link').hidden = true;
  $('forget').hidden = true;
  askKey('Avain poistettu.');
});

document.addEventListener('keydown', ev => {
  if (ev.key === 'Escape' && !$('entry').hidden && !ev.altKey && !ev.ctrlKey && !ev.metaKey) {
    ev.preventDefault();
    if (pending) $('confirm-no').click();
    else next();
  }
});

document.addEventListener('visibilitychange', () => {
  // Back on the screen: check the link, the competitor and the list at once.
  if (document.visibilityState === 'visible' && $('keyform').hidden && !$('tabs').hidden) {
    ping();
    if (view === 'list') loadList(); else refreshCurrent();
  }
});

start();
