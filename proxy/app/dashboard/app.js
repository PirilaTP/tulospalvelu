// Competition Status Dashboard: the safety picture of the competitors in
// the forest (requirements V-TUR-1..15, V-PRX-13, V-PRX-16..18;
// doc/rest-api-toteutus.md 10.9). Plain JavaScript, relative API paths
// only, the key only in sessionStorage (shared with the other applications
// of this server), version and feature check before anything else.
// The views poll every 10 s (the answers depend on the clock, V-VM-8). When
// the server has WebSocket, a stored passing or status change triggers an
// earlier refresh; the connection is opened again with a growing delay when
// it breaks (V-PRX-17), and polling goes on meanwhile.
'use strict';

const KEY = 'tulospalvelu.key';
const API_MAJOR = '1';            // app.json "api": "v1"
const POLL_MS = 10000;
const EVENT_REFRESH_MS = 1500;    // after a WebSocket event
const STALE_S = 60;

const $ = id => document.getElementById(id);
const state = { relay: false, websocket: false, timer: null, ws: null, wsDelay: 1000, wsTimer: null,
  view: 'summary', refresh: null, classes: [] };

function key() { return sessionStorage.getItem(KEY) || ''; }

async function api(path) {
  const headers = { 'Accept': 'application/json' };
  if (key()) headers['Authorization'] = 'Bearer ' + key();
  const res = await fetch(path, { headers, cache: 'no-store' });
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

// ---------------------------------------------------------------- helpers

function el(tag, text, cls) {
  const e = document.createElement(tag);
  if (text != null) e.textContent = text;
  if (cls) e.className = cls;
  return e;
}

function td(text, cls) { return el('td', text == null ? '' : String(text), cls); }

// Reasons of uncertain (V-TUR-4); start_unknown: no start time (decision 142).
const UNCERTAIN = {
  no_observation: 'ei havaintoa lähdön jälkeen',
  card_not_read: 'korttia ei luettu',
  start_unknown: 'lähtöaika puuttuu',
};

// Clock time of an API time stamp as the competition shows it. The API writes
// local competition time with its offset (V-API-5), so the digits are taken
// from the string; converting to the browser's time zone would show another
// time on a device set to another zone (review of #126).
function apiClock(iso, withSeconds = true, sep = '.') {
  const m = /T(\d{2}):(\d{2})(?::(\d{2}))?/.exec(iso || '');
  if (!m) return '';
  return m[1] + sep + m[2] + (withSeconds ? sep + (m[3] || '00') : '');
}

function clockTime(iso) { return apiClock(iso, false); }

function message(text) {
  $('message').textContent = text || '';
  $('message').hidden = !text;
}

function freshness(body) {
  if (!body || !body.generated) return;
  const age = body.source && body.source.last_update_age_s;
  const stale = body.stale || (age != null && age > STALE_S);
  $('freshness').textContent = 'Päivitetty ' + clockTime(body.generated) +
    (stale ? ' – TIEDOT EIVÄT OLE AJAN TASALLA' + (age != null ? ' (' + Math.round(age / 60) + ' min)' : '') : '');
  $('freshness').classList.toggle('stale', stale);
}

function params() { return new URLSearchParams(location.hash.slice(1)); }
function go(p) { location.hash = new URLSearchParams(p).toString(); }

function schedule(fn, ms) { stop(); state.refresh = fn; state.timer = setTimeout(fn, ms); }
function stop() { if (state.timer) clearTimeout(state.timer); state.timer = null; }

function askKey(reason) {
  stop();
  message(reason);
  $('keyform').hidden = false;
  $('key').focus();
}

function failed(e, retry) {
  if (e.status === 401) askKey(key() ? 'Avainta ei hyväksytty.' : 'Anna API-avain (rooli safety).');
  else if (e.status === 403) askKey('Tällä avaimella ei ole safety-roolia.');
  else if (e.status === 429) { message('Liian monta pyyntöä; odotetaan.'); schedule(retry, (e.retryAfter || 30) * 1000); }
  else if (e.status === 503) { message('Tulospalveluohjelma ei ole valmis (' + (e.code || 'ei saatavilla') + '). Yritetään uudelleen.'); schedule(retry, POLL_MS); }
  else if (e.status === 404 || e.status === 400) { message(e.message); stop(); }
  else { message('Ei yhteyttä palvelimeen: ' + e.message + '. Yritetään uudelleen.'); schedule(retry, POLL_MS); }
}

function card(n, label, cls) {
  const c = el('div', null, 'card' + (cls ? ' ' + cls : ''));
  c.append(el('div', String(n), 'n'), el('div', label, 't'));
  return c;
}

function classLabel(x) { return x.class + (x.leg ? ' / ' + x.leg + '.' : ''); }

// --------------------------------------------------------------- summary

async function loadSummary() {
  try {
    const s = await api('/api/v1/safety/summary');
    const t = s.totals;
    $('cards').replaceChildren(
      card(t.in_forest, 'maastossa', t.in_forest ? 'warn' : ''),
      card(t.overdue, 'myöhässä', t.overdue ? 'alert' : ''),
      card(t.uncertain, 'epäselviä', t.uncertain ? 'warn' : ''),
      card(t.finished, 'maalissa'),
      card(t.dnf, 'keskeyttänyt'),
      card(t.dsq, 'hylätty'),
      card(t.dns, 'ei lähtenyt'),
      card(t.registered, 'ilmoittautunut'),
      ...(state.relay ? [card(t.teams_in_forest || 0, 'joukkuetta maastossa')] : []));
    $('limits').textContent = 'Myöhässä, kun matkalla yli ' + s.limits.max_time_min + ' min, yli ' +
      s.limits.leader_factor + ' × kärjen aika tai yli sarjan aikarajan. Epäselvä: ei havaintoa ' +
      s.limits.start_grace_min + ' min lähdön jälkeen, tai maalissa ilman kortin luentaa.';
    state.classes = s.by_class.map(x => x.class).filter((v, i, a) => a.indexOf(v) === i);
    $('sum-class').tBodies[0].replaceChildren(...s.by_class.map(x => {
      const tr = document.createElement('tr');
      if (x.overdue) tr.className = 'overdue';
      else if (x.uncertain) tr.className = 'uncertain';
      tr.append(td(classLabel(x)), td(x.in_forest, 'num'), td(x.overdue, 'num'), td(x.uncertain, 'num'),
        td(x.finished, 'num'), td(x.dnf, 'num hide-narrow'), td(x.dsq, 'num hide-narrow'),
        td(x.dns, 'num hide-narrow'), td(x.registered, 'num hide-narrow'));
      return tr;
    }));
    $('sum-start').tBodies[0].replaceChildren(...s.by_start.map(x => {
      const tr = document.createElement('tr');
      tr.append(td(x.start == null ? '–' : x.start), td(x.in_forest, 'num'), td(x.overdue, 'num'),
        td(x.uncertain, 'num'), td(x.finished, 'num'));
      return tr;
    }));
    freshness(s);
    message('');
    schedule(loadSummary, POLL_MS);
  } catch (e) { failed(e, loadSummary); }
}

// ------------------------------------------------------------- in forest

function setupForest(p) {
  const items = [['', 'Kaikki']].concat(state.classes.map(c => [c, c]));
  $('f-class').replaceChildren(...items.map(([v, l]) => { const o = el('option', l); o.value = v; return o; }));
  $('f-class').value = p.get('class') || '';
  $('f-overdue').checked = p.get('overdue') === '1';
  $('f-uncertain').checked = p.get('uncertain') === '1';
}

async function loadForest() {
  const q = new URLSearchParams();
  if ($('f-class').value) q.set('class', $('f-class').value);
  try {
    const r = await api('/api/v1/safety/in-forest' + (q.toString() ? '?' + q.toString() : ''));
    let list = r.competitors;
    if ($('f-overdue').checked) list = list.filter(c => c.overdue);
    if ($('f-uncertain').checked) list = list.filter(c => c.uncertain);
    // Overdue first, then uncertain, then the longest time out there.
    list = list.slice().sort((a, b) => (b.overdue - a.overdue) || (b.uncertain - a.uncertain) || (b.running_ms - a.running_ms));
    $('f-table').tBodies[0].replaceChildren(...list.map(c => {
      const tr = document.createElement('tr');
      tr.dataset.bib = c.bib;
      if (c.overdue) tr.className = 'overdue';
      else if (c.uncertain) tr.className = 'uncertain';
      const ls = c.last_seen;
      const seen = ls ? (ls.control_code != null ? 'rasti ' + ls.control_code : (ls.index + '. väliaika')) +
        (ls.time ? ' klo ' + clockTime(ls.time) : '') + (ls.distance_m != null ? ' (' + (ls.distance_m / 1000).toFixed(1) + ' km)' : '')
        : 'ei havaintoa';
      const notes = [];
      if (c.overdue) notes.push('MYÖHÄSSÄ');
      if (c.uncertain) notes.push(UNCERTAIN[c.uncertain_reason] || 'epäselvä');
      const name = el('td', c.name);
      if (c.leg) name.append(el('span', c.leg + '. osuus', 'sub'));
      const start = td(clockTime(c.start_time), 'num');
      if (c.start_place) start.append(el('span', 'lähtö ' + c.start_place, 'sub'));
      tr.append(td(c.bib, 'num'), name, td(c.club, 'hide-narrow'), td(c.class + (c.course ? ' / ' + c.course : '')),
        start, td(c.running_time, 'num'), td(seen), td(clockTime(c.expected_finish), 'num hide-narrow'),
        td(c.card || '', 'num hide-narrow'), td(notes.join(', '), 'flag'));
      return tr;
    }));
    $('f-empty').hidden = list.length > 0;
    freshness(r);
    message('');
    schedule(loadForest, POLL_MS);
  } catch (e) { failed(e, loadForest); }
}

// ------------------------------------------------------------- last seen

async function loadLastSeen() {
  try {
    const r = await api('/api/v1/safety/last-seen');
    const max = Math.max(1, ...r.by_last_seen.map(x => x.count));
    const rows = r.by_last_seen.slice().sort((a, b) => b.count - a.count);
    $('l-table').tBodies[0].replaceChildren(...rows.map(x => {
      const tr = document.createElement('tr');
      const bar = el('span', null, 'bar');
      bar.style.width = Math.round(200 * x.count / max) + 'px';
      const cell = el('td');
      cell.append(bar);
      tr.append(td(x.code === 'start' ? 'lähtö' : x.code), td(x.count, 'num'), cell);
      return tr;
    }));
    freshness(r);
    message('');
    schedule(loadLastSeen, POLL_MS);
  } catch (e) { failed(e, loadLastSeen); }
}

// ------------------------------------------------------------ changeover

async function loadChangeover() {
  try {
    const r = await api('/api/v1/safety/changeover');
    const t = r.total;
    $('c-cards').replaceChildren(card(t.total, 'vaihtoalueella (arvio)', t.total ? 'warn' : ''),
      card(t.waiting_for_handover, 'odottaa vaihtoa'), card(t.finished_unchecked, 'maalissa, tarkastamatta'),
      card(t.waiting_before_start, 'ennen lähtöä'));
    $('c-table').tBodies[0].replaceChildren(...r.by_leg.map(x => {
      const tr = document.createElement('tr');
      tr.append(td(x.class), td(x.leg, 'num'), td(x.waiting_before_start, 'num'), td(x.waiting_for_handover, 'num'),
        td(x.finished_unchecked, 'num'));
      return tr;
    }));
    freshness(r);
    message('');
    schedule(loadChangeover, POLL_MS);
  } catch (e) { failed(e, loadChangeover); }
}

// -------------------------------------------------------------- WebSocket

// A stored passing or status change refreshes the current view soon
// (asyncapi: subscribe, passing, status, gap). The events themselves are
// not shown; the counts come from the safety picture.
function connectEvents() {
  if (!state.websocket || state.ws) return;
  const proto = location.protocol === 'https:' ? 'wss:' : 'ws:';
  const url = proto + '//' + location.host + '/api/v1/ws' + (key() ? '?key=' + encodeURIComponent(key()) : '');
  let ws;
  try { ws = new WebSocket(url, 'tulospalvelu.v1'); } catch (e) { return retryEvents(); }
  state.ws = ws;
  ws.onopen = () => {
    ws.send(JSON.stringify({ op: 'subscribe', types: ['passing', 'status'] }));
  };
  ws.onmessage = ev => {
    let m;
    try { m = JSON.parse(ev.data); } catch (e) { return; }
    if (m.type === 'subscribed') {
      state.wsDelay = 1000;
      $('live').hidden = false;
      $('live').textContent = '· päivittyy heti';
      $('live').classList.add('on');
    } else if (m.type === 'passing' || m.type === 'status' || m.type === 'gap') {
      if (state.refresh && $('keyform').hidden) schedule(state.refresh, EVENT_REFRESH_MS);
    }
  };
  ws.onclose = () => {
    state.ws = null;
    $('live').classList.remove('on');
    $('live').textContent = '· päivitys 10 s välein';
    retryEvents();
  };
}

function retryEvents() {
  if (state.wsTimer) return;
  state.wsTimer = setTimeout(() => { state.wsTimer = null; connectEvents(); }, state.wsDelay);
  state.wsDelay = Math.min(state.wsDelay * 2, 30000);
}

// ---------------------------------------------------------------- routing

async function route() {
  stop();
  const p = params();
  let view = p.get('view') || 'summary';
  if (view === 'changeover' && !state.relay) view = 'summary';
  state.view = view;
  for (const s of document.querySelectorAll('.view')) s.hidden = s.id !== view;
  for (const a of document.querySelectorAll('#tabs a')) a.classList.toggle('active', a.dataset.view === view);
  if (view === 'summary') loadSummary();
  else if (view === 'forest') {
    if (!state.classes.length) {
      try { const s = await api('/api/v1/safety/summary'); state.classes = s.by_class.map(x => x.class).filter((v, i, a) => a.indexOf(v) === i); }
      catch (e) { return failed(e, route); }
    }
    setupForest(p);
    loadForest();
  } else if (view === 'lastseen') loadLastSeen();
  else if (view === 'changeover') loadChangeover();
}

function forestParams() {
  const p = { view: 'forest' };
  if ($('f-class').value) p.class = $('f-class').value;
  if ($('f-overdue').checked) p.overdue = '1';
  if ($('f-uncertain').checked) p.uncertain = '1';
  return p;
}

async function start() {
  stop();
  try {
    const v = await api('/api/version');
    if (String(v.api_version || '').split('.')[0] !== API_MAJOR) {
      message('Tämä sovellus tukee rajapinnan versiota ' + API_MAJOR + ', palvelimella on ' + v.api_version + '.');
      return;
    }
    if (!v.features || !v.features.safety) {
      message('Palvelimen rajapinnassa ei ole tilannekuvaa (features.safety). Päivitä tulospalveluohjelma.');
      return;
    }
    state.relay = v.domain === 'relay';
    state.websocket = !!v.features.websocket;
    const c = await api('/api/v1/competition');
    $('title').textContent = 'Tilannekuva' + (c.name ? ' – ' + c.name : '');
    document.title = (c.name ? c.name + ' – ' : '') + 'tilannekuva';
    $('details').textContent = [c.date, state.relay ? 'viesti' : 'henkilökilpailu'].filter(Boolean).join(' · ');
    await api('/api/v1/safety/summary');   // checks the key's role before the views
  } catch (e) { failed(e, start); return; }
  $('tabs').hidden = false;
  $('tab-changeover').hidden = !state.relay;
  $('forget').hidden = !key();
  $('live').hidden = false;
  $('live').textContent = '· päivitys 10 s välein';
  connectEvents();
  route();
}

// ----------------------------------------------------------------- events

window.addEventListener('hashchange', route);
for (const id of ['f-class', 'f-overdue', 'f-uncertain']) $(id).addEventListener('change', () => go(forestParams()));
$('keyform').addEventListener('submit', ev => {
  ev.preventDefault();
  sessionStorage.setItem(KEY, $('key').value.trim());
  $('key').value = '';
  $('keyform').hidden = true;
  if (state.ws) state.ws.close();
  start();
});
$('forget').addEventListener('click', ev => {
  ev.preventDefault();
  sessionStorage.removeItem(KEY);
  if (state.ws) state.ws.close();
  for (const s of document.querySelectorAll('.view')) s.hidden = true;
  $('tabs').hidden = true;
  askKey('Avain poistettu.');
});
document.addEventListener('visibilitychange', () => {
  if (document.visibilityState === 'visible' && $('keyform').hidden && !$('tabs').hidden) route();
});

start();
