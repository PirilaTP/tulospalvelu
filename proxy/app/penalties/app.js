// penalties: misses of each shooting by bib, for the shooting range of a
// biathlon competition. Role entry, operation penalties:
//   GET /api/v1/ping (key check and link to the main computer),
//   GET/PUT /api/v1/competitors/{bib}/penalties[/{n}] (individual),
//   GET/PUT /api/v1/teams/{bib}/legs/{leg}/penalties[/{n}] (relay).
// One shooting is written at a time (PUT .../penalties/{n}, no If-Match,
// V-SYO-18), so two range terminals never undo each other's other
// shootings. A write is never repeated by the application: the operator
// sees the result of every tap. Plain JavaScript, relative API paths, key
// only in sessionStorage, as the example application mobile-status.
// See /developer/#apps and /developer/#entry.
'use strict';

const KEY = 'tulospalvelu.key';   // shared by the applications of this server
const RECENT = 'tulospalvelu.penalties.recent';
const API_MAJOR = '1';            // app.json "api": "v1"
const PING_MS = 15000;            // link to the main computer
const REFRESH_MS = 20000;         // the competitor on the screen
const MAX_LEGS = 20;              // relay legs probed at most
const RECENT_MAX = 15;
const DOT = ' ' + String.fromCharCode(183) + ' ';    // middle dot
const ARROW = ' ' + String.fromCharCode(8594) + ' '; // right arrow
const EMPTY = String.fromCharCode(8211);             // en dash: not recorded
// Status letters (statusGroup in Tp/RestStandings.cpp): dsq H M, dnf K O X,
// dns P V E B. Penalties may be entered in every state (decision 172); the
// state is shown so that a wrong bib is noticed.
const STATUS_TEXT = { H: 'hylätty', M: 'hylätty', K: 'keskeyttänyt', O: 'keskeyttänyt', X: 'keskeyttänyt',
  P: 'poissa', V: 'poissa', E: 'ei lähtenyt', B: 'ei lähtenyt' };

const $ = id => document.getElementById(id);
let relay = false;
let pingTimer = null;
let refreshTimer = null;
let busy = false;                 // a write is under way
// The competitor on the screen: bib, legs (relay: [{leg, data, error}]),
// leg (selected relay leg), data (Penalties of the bib or the leg).
let cur = null;
let rowState = new Map();         // shooting number -> { cls, text }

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
  $('bibform').hidden = true;
  $('card').hidden = true;
  $('keyform').hidden = false;
  $('key').focus();
}

// Clock time of this device, for notes made here (not competition times).
function deviceClock(d, sep = '.') {
  const p = (n) => String(n).padStart(2, '0');
  return p(d.getHours()) + sep + p(d.getMinutes()) + sep + p(d.getSeconds());
}

function showLink(connected) {
  const el = $('link');
  el.hidden = false;
  el.className = 'link ' + (connected ? 'up' : 'down');
  el.textContent = connected ? 'Yhteys pääkoneeseen kunnossa'
    : 'Ei yhteyttä pääkoneeseen: kirjauksia ei voi nyt tehdä';
}

// Error text for the operator. ctx: 'read' or 'write'.
function errText(e, ctx) {
  const bib = cur ? cur.bib : '';
  switch (e.code) {
    case 'competitor_not_found': case 'team_not_found': return 'Kilpailunumeroa ' + bib + ' ei löydy.';
    case 'leg_not_found': return 'Osuutta ei löydy.';
    case 'penalties_not_used': return relay ? 'Osuudella ei ole ammuntoja.' : 'Sarjassa ei ole ammuntoja.';
    case 'unsupported_penalty_type':
      return 'Kilpailun sakkotapa ei ole ampumahiihdon sakko, joten sitä ei voi kirjata tällä sovelluksella. Kirjaa ohjelmassa.';
    case 'parallel_leg': return 'Osuudella on useita juoksijoita. Kirjaa sakot ohjelmassa.';
    case 'invalid_penalty': return 'Arvoa ei hyväksytty: ' + e.message;
    case 'entry_disabled': return 'Tietojen syöttö ei ole käytössä ohjelmassa (restapi.xml: entry enabled).';
    case 'operation_not_allowed': return 'Tällä avaimella ei saa kirjata sakkoja (toiminto penalties).';
    case 'not_saved': return 'Ohjelma ei tallentanut kirjausta. Tarkista ohjelmasta ja yritä uudelleen.';
    case 'stale_replica': return 'Ei yhteyttä pääkoneeseen. Kirjausta ei tehty; yritä hetken päästä uudelleen.';
    case 'stage_mismatch': return 'Rajapintakone ja pääkone eivät ole samassa vaiheessa. Kirjausta ei tehty.';
    case 'not_ready': return 'Ohjelma ei ole vielä valmis. Yritä hetken päästä uudelleen.';
    case 'not_available': return 'Tietojen syöttö ei ole käytettävissä tässä ohjelmassa.';
    case 'precondition_failed': return 'Tiedot muuttuivat välillä. Tarkista ja kirjaa uudelleen.';
  }
  if (e.status === 429) return 'Liikaa pyyntöjä. Odota ' + (e.retryAfter || 30) + ' s ja yritä uudelleen.';
  if (e.status === 503) return 'Ohjelma ei vastaa (' + (e.code || 'ei käytettävissä') + '). Yritä hetken päästä uudelleen.';
  if (!e.status) return 'Ei yhteyttä palvelimeen' + (ctx === 'write' ? ': kirjausta ei tehty.' : '.');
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

function penaltiesPath(bib, leg) {
  return relay ? '/api/v1/teams/' + bib + '/legs/' + leg + '/penalties'
    : '/api/v1/competitors/' + bib + '/penalties';
}

function setHash() {
  const h = cur ? '#bib=' + cur.bib + (relay && cur.leg ? '&leg=' + cur.leg : '') : '';
  history.replaceState(null, '', location.pathname + location.search + h);
}

function hashParams() {
  const p = new URLSearchParams(location.hash.slice(1));
  const bib = parseInt(p.get('bib') || '', 10);
  const leg = parseInt(p.get('leg') || '', 10);
  return { bib: bib > 0 ? bib : null, leg: leg > 0 ? leg : null };
}

// ---- Look up -------------------------------------------------------------

// Relay: the leg to show first. The highest leg with a recorded shooting if
// it still has an empty one; else the next leg with shootings; else the
// first leg with shootings.
function pickLeg(legs) {
  const usable = legs.filter(l => l.data);
  if (!usable.length) return legs.length ? legs[0].leg : null;
  let last = null;
  for (const l of usable) if (l.data.shootings.some(s => s !== null)) last = l;
  if (!last) return usable[0].leg;
  if (last.data.shootings.some(s => s === null)) return last.leg;
  const next = usable.find(l => l.leg > last.leg);
  return (next || last).leg;
}

async function lookup(bib, wantLeg) {
  stopRefresh();
  rowState = new Map();
  cur = { bib, legs: [], leg: null, data: null, error: null };
  message('');
  $('c-saved').textContent = '';
  if (!relay) {
    try {
      cur.data = await api(penaltiesPath(bib));
    } catch (e) {
      if (keyProblem(e)) return;
      cur.error = errText(e, 'read');
    }
  } else {
    // Probe the legs one by one until the team has no more legs.
    for (let leg = 1; leg <= MAX_LEGS; leg++) {
      try {
        cur.legs.push({ leg, data: await api(penaltiesPath(bib, leg)), error: null });
      } catch (e) {
        if (keyProblem(e)) return;
        if (e.code === 'leg_not_found') break;                 // past the last leg
        if (e.status === 422) {                                // this leg only (no shootings, parallel leg)
          cur.legs.push({ leg, data: null, error: errText(e, 'read') });
          continue;
        }
        cur.error = errText(e, 'read');                        // unknown team, no link, no right...
        cur.legs = [];
        break;
      }
    }
    if (!cur.error && !cur.legs.length) cur.error = 'Kilpailunumeroa ' + bib + ' ei löydy.';
    if (!cur.error) selectLeg(cur.legs.some(l => l.leg === wantLeg) ? wantLeg : pickLeg(cur.legs), true);
  }
  setHash();
  render();
  focusFirstEmpty();
  scheduleRefresh();
}

function selectLeg(leg, quiet) {
  const l = cur.legs.find(x => x.leg === leg);
  cur.leg = leg;
  cur.data = l ? l.data : null;
  cur.note = l ? l.error : null;
  rowState = new Map();
  if (!quiet) {
    $('c-saved').textContent = '';
    setHash();
    render();
    focusFirstEmpty();
  }
}

// Reads the competitor on the screen again (selected leg only).
async function refreshCurrent() {
  if (!cur || busy || !cur.data) return;
  const bib = cur.bib, leg = cur.leg;
  try {
    const d = await api(penaltiesPath(bib, leg));
    // Another competitor or leg, or a write, since the request: drop it.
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
  if (relay) {
    const l = cur.legs.find(x => x.leg === cur.leg);
    if (l) l.data = d;
  }
}

// ---- Write ---------------------------------------------------------------

async function save(n, misses) {
  if (busy || !cur || !cur.data) return;
  const before = cur.data.shootings[n - 1];
  busy = true;
  rowState.set(n, { cls: 'saving', text: 'Tallennetaan...' });
  render();
  const bib = cur.bib, leg = cur.leg;
  const entry = { time: deviceClock(new Date()), bib, leg: relay ? leg : null, n, from: before, to: misses };
  try {
    const d = await api(penaltiesPath(bib, leg) + '/' + n, { method: 'PUT', body: { misses } });
    if (cur && cur.bib === bib && cur.leg === leg) applyData(d);
    const prev = d.previous_shootings ? d.previous_shootings[n - 1] : before;
    entry.from = prev;
    rowState.set(n, { cls: 'ok', text: d.changed ? 'Tallennettu ' + entry.time : 'Ei muutosta' });
    $('c-saved').className = 'saved';
    $('c-saved').textContent = d.changed
      ? 'Ammunta ' + n + ': ' + shown(prev) + ARROW + shown(misses) + ' tallennettu. Yhteensä ' + d.total + '.'
      : 'Ammunta ' + n + ': arvo oli jo ' + shown(misses) + '.';
    entry.result = d.changed ? 'ok' : 'unchanged';
    addRecent(entry);
  } catch (e) {
    busy = false;
    if (keyProblem(e)) return;
    if (e.code === 'stale_replica' || e.code === 'stage_mismatch') showLink(false);
    const text = errText(e, 'write');
    rowState.set(n, { cls: 'err', text: 'Ei tallennettu' });
    $('c-saved').className = 'saved err';
    $('c-saved').textContent = 'Ammunta ' + n + ': ' + text;
    entry.result = text;
    addRecent(entry);
  }
  busy = false;
  render();
  scheduleRefresh();
}

function shown(v) { return v === null || v === undefined ? EMPTY : String(v); }

// ---- Recent list ---------------------------------------------------------

function recentList() {
  try { return JSON.parse(sessionStorage.getItem(RECENT) || '[]'); } catch (e) { return []; }
}

function addRecent(entry) {
  const list = [entry].concat(recentList()).slice(0, RECENT_MAX);
  sessionStorage.setItem(RECENT, JSON.stringify(list));
  renderRecent();
}

function renderRecent() {
  const list = recentList();
  $('recent').hidden = !list.length;
  $('recent-list').replaceChildren(...list.map(r => {
    const li = document.createElement('li');
    const t = document.createElement('span');
    t.className = 't';
    t.textContent = r.time;
    const who = 'nro ' + r.bib + (r.leg ? ', ' + r.leg + '. osuus' : '');
    let what = 'ammunta ' + r.n + ': ' + shown(r.from) + ARROW + shown(r.to);
    if (r.result === 'unchanged') what += ' (ei muutosta)';
    else if (r.result !== 'ok') { what += DOT + r.result; li.className = 'err'; }
    li.append(t, who + DOT + what);
    return li;
  }));
}

// ---- Render --------------------------------------------------------------

function render() {
  const card = $('card');
  if (!cur) { card.hidden = true; return; }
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
    s.textContent = l.data ? l.data.name + DOT + l.data.shootings.map(shown).join(' ') : 'ei ammuntoja';
    b.append(s);
    b.addEventListener('click', () => { if (!busy) selectLeg(l.leg); });
    return b;
  }));

  const note = cur.error || (relay && !d ? cur.note : '');
  $('c-note').hidden = !note;
  $('c-note').textContent = note || '';

  const box = $('shootings');
  if (!d) {
    box.replaceChildren();
    $('c-total').textContent = '0';
    return;
  }
  box.replaceChildren(...d.shootings.map((v, i) => shotRow(i + 1, v, d.max_misses)));
  $('c-total').textContent = d.total;
}

function shotRow(n, value, max) {
  const row = document.createElement('div');
  const state = rowState.get(n);
  row.className = 'shot' + (state ? ' ' + state.cls : '');
  row.dataset.n = n;
  const head = document.createElement('div');
  head.className = 'shot-head';
  const label = document.createElement('span');
  label.className = 'label';
  label.id = 'shot-' + n;
  label.textContent = 'Ammunta ' + n;
  const st = document.createElement('span');
  st.className = 'state';
  st.textContent = state ? state.text : (value === null ? 'ei kirjattu' : '');
  head.append(label, st);
  const grid = document.createElement('div');
  grid.className = 'misses';
  grid.setAttribute('role', 'group');
  grid.setAttribute('aria-labelledby', 'shot-' + n);
  // Biathlon (at most 5 misses): one row of buttons, also on a phone.
  if (max + 2 <= 7) grid.style.gridTemplateColumns = 'repeat(' + (max + 2) + ', 1fr)';
  for (let m = 0; m <= max; m++) grid.append(missButton(n, m, value));
  grid.append(missButton(n, null, value));
  row.append(head, grid);
  return row;
}

function missButton(n, m, value) {
  const b = document.createElement('button');
  b.type = 'button';
  b.textContent = m === null ? EMPTY : String(m);
  if (m === null) {
    b.className = 'clear';
    b.setAttribute('aria-label', 'tyhjennä');
  }
  b.dataset.n = n;
  b.dataset.m = m === null ? '' : String(m);
  b.setAttribute('aria-pressed', String(value === m));
  b.disabled = busy;
  b.addEventListener('click', () => save(n, m));
  return b;
}

// Focus the first button of the first shooting not recorded yet.
function focusFirstEmpty() {
  if (!cur || !cur.data) { $('bib').focus(); $('bib').select(); return; }
  const i = cur.data.shootings.findIndex(s => s === null);
  focusRow(i < 0 ? 1 : i + 1);
}

function focusRow(n) {
  const row = document.querySelector('.shot[data-n="' + n + '"]');
  const btn = row && (row.querySelector('button[aria-pressed="true"]') || row.querySelector('button'));
  if (btn) btn.focus();
  else $('next').focus();
}

// ---- Timers --------------------------------------------------------------

function stopRefresh() { if (refreshTimer) clearTimeout(refreshTimer); refreshTimer = null; }
function scheduleRefresh() {
  stopRefresh();
  refreshTimer = setTimeout(async () => { await refreshCurrent(); if (cur) scheduleRefresh(); }, REFRESH_MS);
}

function stopTimers() {
  stopRefresh();
  if (pingTimer) clearTimeout(pingTimer);
  pingTimer = null;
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
    $('title').textContent = 'Ammunnan sakot' + DOT + c.name;
    document.title = (c.name ? c.name + ' - ' : '') + 'ammunnan sakot';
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
    else { message(errText(e, 'read') + ' Yritetään uudelleen.'); pingTimer = setTimeout(start, (e.retryAfter || 15) * 1000); }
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
  if (!key()) { askKey('Anna ampumapaikan API-avain (rooli entry).'); return; }
  if (!(await ping())) return;
  message('');
  $('keyform').hidden = true;
  $('bibform').hidden = false;
  $('forget').hidden = false;
  loadCompetition();
  renderRecent();
  const h = hashParams();
  if (h.bib) {
    $('bib').value = h.bib;
    lookup(h.bib, h.leg);
  } else {
    $('bib').focus();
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

$('bibform').addEventListener('submit', ev => {
  ev.preventDefault();
  const bib = parseInt($('bib').value.trim(), 10);
  if (!(bib > 0)) { message('Anna kilpailunumero.'); $('bib').focus(); return; }
  if (busy) return;
  lookup(bib, null);
});

function next() {
  if (busy) return;
  stopRefresh();
  cur = null;
  rowState = new Map();
  setHash();
  render();
  $('bib').value = '';
  $('bib').focus();
}

$('next').addEventListener('click', next);
$('reload').addEventListener('click', () => { if (cur && !busy) lookup(cur.bib, cur.leg); });

$('forget').addEventListener('click', ev => {
  ev.preventDefault();
  sessionStorage.removeItem(KEY);
  cur = null;
  render();
  $('link').hidden = true;
  $('forget').hidden = true;
  askKey('Avain poistettu.');
});

// Keyboard: a digit records the shooting that has the focus (or the first
// empty one) and moves to the next; "-", Delete or Backspace clears it;
// Escape goes back to the bib.
document.addEventListener('keydown', ev => {
  if ($('card').hidden || ev.altKey || ev.ctrlKey || ev.metaKey) return;
  const t = ev.target;
  if (t && (t.tagName === 'INPUT' || t.tagName === 'TEXTAREA')) return;
  if (ev.key === 'Escape') { ev.preventDefault(); next(); return; }
  if (!cur || !cur.data || busy) return;
  let m;
  if (/^[0-9]$/.test(ev.key)) m = parseInt(ev.key, 10);
  else if (ev.key === '-' || ev.key === 'Delete' || ev.key === 'Backspace') m = null;
  else return;
  if (m !== null && m > cur.data.max_misses) return;
  const row = t && t.closest ? t.closest('.shot') : null;
  let n = row ? parseInt(row.dataset.n, 10) : 0;
  if (!n) {
    const i = cur.data.shootings.findIndex(s => s === null);
    n = i < 0 ? 1 : i + 1;
  }
  ev.preventDefault();
  const count = cur.data.shootings.length;
  save(n, m).then(() => {
    const st = rowState.get(n);
    if (st && st.cls === 'ok') focusRow(n < count ? n + 1 : 0);
    else focusRow(n);
  });
});

document.addEventListener('visibilitychange', () => {
  // Back on the screen: check the link and the competitor at once.
  if (document.visibilityState === 'visible' && $('keyform').hidden && !$('bibform').hidden) {
    ping();
    refreshCurrent();
  }
});

start();
