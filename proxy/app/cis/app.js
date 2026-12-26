// CIS, the commentator information system (requirements V-PRX-10..15,
// V-PRX-17, V-PRX-18; doc/rest-api-toteutus.md 9.9). Plain JavaScript,
// relative API paths only, the key only in sessionStorage (shared with the
// other applications of this server), version check before anything else.
// Standings and competitor poll every 5 s (the answers carry an ETag, and
// fetch with cache: 'no-cache' revalidates, so an unchanged class costs a
// 304). Passings: the first list over REST, then, when the server has
// WebSocket (features.websocket, phase 3), new passings arrive as events
// (subscribe with since = the last seq, V-WS-3, V-WS-4); without it, or
// while the connection is broken, the list polls every 3 s with since. A
// broken connection is opened again with a growing delay (V-PRX-17). The
// view is kept in the URL fragment (#view=...&class=...), so a commentator
// can bookmark it.
'use strict';

const KEY = 'tulospalvelu.key';
const API_MAJOR = '1';            // app.json "api": "v1"
const POLL_MS = 5000;
const PASSINGS_POLL_MS = 3000;
const PASSINGS_KEEP = 200;
const FRESH_S = 60;               // rows newer than this are highlighted
const STALE_S = 60;               // data older than this are flagged (V-PRX-17)

const $ = id => document.getElementById(id);
const state = { relay: false, classes: [], controls: [], timer: null, lastSeq: 0, passings: [],
  websocket: false, ws: null, live: false, wsWanted: false, wsDelay: 1000, wsTimer: null };

const STATUS_TEXT = {
  Disqualified: 'hyl.', DidNotFinish: 'kesk.', DidNotStart: 'ei läht.', DidNotEnter: 'poissa',
  MissingPunch: 'leimapuute', OverTime: 'aikaraja', NotCompeting: 'ei kilp.'
};

function key() { return sessionStorage.getItem(KEY) || ''; }

async function api(path) {
  const headers = { 'Accept': 'application/json' };
  if (key()) headers['Authorization'] = 'Bearer ' + key();
  // no-cache: the browser revalidates with If-None-Match (304 when the
  // read model has not changed, V-PAIV-1).
  const res = await fetch(path, { headers, cache: 'no-cache' });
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

function withSub(main, sub) {
  const cell = td(main);
  if (sub) cell.append(el('span', sub, 'sub'));
  return cell;
}

// Clock time of an API time stamp as the competition shows it. The API writes
// local competition time with its offset (V-API-5), so the digits are taken
// from the string; converting to the browser's time zone would show another
// time on a device set to another zone (review of #126).
function apiClock(iso, withSeconds = true, sep = '.') {
  const m = /T(\d{2}):(\d{2})(?::(\d{2}))?/.exec(iso || '');
  if (!m) return '';
  return m[1] + sep + m[2] + (withSeconds ? sep + (m[3] || '00') : '');
}

function personName(r) {
  if (r.first_name || r.last_name) return [r.last_name, r.first_name].filter(Boolean).join(' ');
  return r.name || '';
}

function statusText(r) { return STATUS_TEXT[r.status] || ''; }

function message(text) {
  $('message').textContent = text || '';
  $('message').hidden = !text;
}

function freshness(body) {
  if (!body || !body.generated) return;
  const age = body.source && body.source.last_update_age_s;
  const stale = age != null && age > STALE_S;
  $('freshness').textContent = 'Päivitetty ' + apiClock(body.generated) +
    (stale ? ' – tiedot ' + Math.round(age / 60) + ' min vanhoja' : '');
  $('freshness').classList.toggle('stale', stale);
}

function params() { return new URLSearchParams(location.hash.slice(1)); }

function go(p) { location.hash = new URLSearchParams(p).toString(); }

function setOptions(select, items, value) {
  select.replaceChildren(...items.map(([v, label]) => {
    const o = el('option', label);
    o.value = v;
    return o;
  }));
  if (value != null && items.some(([v]) => v === String(value))) select.value = String(value);
}

function schedule(fn, ms) { stop(); state.timer = setTimeout(fn, ms); }
function stop() { if (state.timer) clearTimeout(state.timer); state.timer = null; }

function askKey(reason) {
  stop();
  message(reason);
  $('keyform').hidden = false;
  $('key').focus();
}

// Common error handling of every view; retry is the view's own load.
function failed(e, retry) {
  if (e.status === 401) askKey(key() ? 'Avainta ei hyväksytty.' : 'Anna API-avain (rooli commentator).');
  else if (e.status === 403) askKey('Tällä avaimella ei ole commentator-roolia.');
  else if (e.status === 429) { message('Liian monta pyyntöä; odotetaan.'); schedule(retry, (e.retryAfter || 30) * 1000); }
  else if (e.status === 503) { message('Tulospalveluohjelma ei ole valmis (' + (e.code || 'ei saatavilla') + '). Yritetään uudelleen.'); schedule(retry, POLL_MS); }
  else if (e.status === 404 || e.status === 400) { message(e.message); stop(); }
  else { message('Ei yhteyttä palvelimeen: ' + e.message + '. Yritetään uudelleen.'); schedule(retry, POLL_MS); }
}

function classByName(name) { return state.classes.find(c => c.name === name) || state.classes[0]; }

function classPath(cls, leg, what) {
  const c = '/api/v1/classes/' + encodeURIComponent(cls.name);
  return state.relay ? c + '/legs/' + leg + '/' + what : c + '/' + what;
}

// ------------------------------------------------------------- standings

async function setupStandings(p) {
  const cls = classByName(p.get('class'));
  if (!cls) { message('Kilpailussa ei ole sarjoja.'); return null; }
  setOptions($('s-class'), state.classes.map(c => [c.name, c.name]), cls.name);
  const legs = state.relay ? Math.max(1, cls.legs || 1) : 1;
  const leg = Math.min(Math.max(1, parseInt(p.get('leg') || String(legs), 10) || legs), legs);
  $('s-leg-label').hidden = !state.relay;
  setOptions($('s-leg'), Array.from({ length: legs }, (_, i) => [String(i + 1), String(i + 1) + '.']), leg);
  const sp = await api(classPath(cls, leg, 'splits'));
  const points = sp.splits.map(s => [s.point, s.point === 'finish' ? 'Maali' :
    (s.name ? s.name + ' (' + s.point + ')' : s.point)]);
  points.unshift(points.pop());   // the finish first
  points.push(['start', 'Lähtö'], ['dnf', 'Hylätyt ja keskeyttäneet']);
  setOptions($('s-point'), points, p.get('point') || 'finish');
  $('s-out').checked = p.get('out') === '1';
  $('s-splits').checked = p.get('splits') === '1';
  return { cls, leg };
}

async function loadStandings(sel) {
  const q = new URLSearchParams({ point: $('s-point').value || 'finish' });
  if ($('s-out').checked) q.set('include', 'dnf,dsq,dns');
  if ($('s-splits').checked) q.set('splits', 'all');
  try {
    const s = await api(classPath(sel.cls, sel.leg, 'standings') + '?' + q.toString());
    renderStandings(s);
    freshness(s);
    message('');
    schedule(() => loadStandings(sel), POLL_MS);
  } catch (e) { failed(e, () => loadStandings(sel)); }
}

function renderStandings(s) {
  const splitCols = s.rows.length && s.rows[0].splits ? s.rows[0].splits.map(x => x.point) : [];
  const head = [['Sija', 'num'], ['Nro', 'num'], [state.relay ? 'Joukkue / juoksija' : 'Nimi', ''],
    [state.relay ? 'Seura' : 'Seura', 'hide-narrow'], [s.point.point === 'start' ? 'Lähtö' : 'Aika', 'num'],
    ['Ero', 'num'], ['Huom.', '']];
  for (const p of splitCols) head.push([p, 'num hide-narrow']);
  $('s-head').replaceChildren(...head.map(([t, c]) => el('th', t, c)));
  const rows = s.rows.map(r => {
    const tr = document.createElement('tr');
    tr.dataset.bib = r.bib;
    if (r.rank === 1) tr.className = 'lead';
    if (r.result_age_s != null && r.result_age_s < FRESH_S) tr.classList.add('fresh-row');
    const who = state.relay ? withSub((r.team && r.team.name) || r.club || '', personName(r)) : td(personName(r));
    const time = s.point.point === 'start' ? apiClock(r.start_time) : (r.time || '');
    let note = statusText(r);
    if (!note && r.time == null && r.last_passed) note = 'ohitti ' + r.last_passed.point + ' ' + r.last_passed.time +
      (r.last_passed.rank ? ' (' + r.last_passed.rank + '.)' : '');
    const cells = [td(r.rank != null ? r.rank + '.' : '', 'num'), td(r.bib, 'num'), who,
      td(r.club || '', 'hide-narrow'), td(time, 'num'), td(r.rank > 1 ? r.behind || '' : '', 'num'), td(note, note && statusText(r) ? 'out' : '')];
    for (const x of r.splits || []) cells.push(withSub(x.time || '', x.rank ? x.rank + '.' : ''));
    for (const c of cells.slice(7)) c.className = 'num hide-narrow';
    tr.append(...cells);
    return tr;
  });
  $('s-table').tBodies[0].replaceChildren(...rows);
  $('s-empty').hidden = rows.length > 0;
}

// -------------------------------------------------------------- passings

function setupPassings(p) {
  const items = [['finish', 'Maali'], ['all', 'Kaikki']].concat(state.controls.map(c => [c, c]));
  setOptions($('p-control'), items, p.get('control') || (state.controls[0] || 'finish'));
  $('p-classes').value = p.get('classes') || '';
  state.lastSeq = 0;
  state.passings = [];
  $('p-gap').hidden = true;
}

async function loadPassings() {
  const q = new URLSearchParams({ limit: '50' });
  if (state.lastSeq) q.set('since', String(state.lastSeq));
  const classes = $('p-classes').value.replace(/\s+/g, '');
  if (classes) q.set('classes', classes);
  try {
    const r = await api('/api/v1/controls/' + encodeURIComponent($('p-control').value) + '/passings?' + q.toString());
    if (r.gap && state.lastSeq) {
      // Events after our last seq were overwritten: start again (V-PRX-17).
      $('p-gap').hidden = false;
      state.lastSeq = 0;
      state.passings = [];
      return loadPassings();
    }
    const fresh = new Set(r.passings.map(x => x.seq));
    state.passings = r.passings.concat(state.passings).slice(0, PASSINGS_KEEP);
    state.lastSeq = Math.max(state.lastSeq, r.last_seq || 0);
    renderPassings(state.lastSeq && state.passings.length > r.passings.length ? fresh : new Set());
    freshness(r);
    message('');
    if (!state.live) schedule(loadPassings, PASSINGS_POLL_MS);
    openLive();
  } catch (e) { failed(e, loadPassings); }
}

// ------------------------------------------------------- live passings

// True if an event belongs to the selected control: the subscription is
// by class and type only, so that a repeated control code gives every pass
// as the REST list does.
function liveMatches(x) {
  const c = $('p-control').value;
  if (c === 'all') return true;
  if (c === 'finish') return x.point === 'finish';
  return x.point === 'split' && String(x.control_code) === c;
}

function setLive(on) {
  state.live = on;
  $('live').hidden = !state.wsWanted;
  $('live').textContent = on ? '· reaaliaikainen' : '· päivitys 3 s välein';
  $('live').classList.toggle('on', on);
}

function openLive() {
  state.wsWanted = state.websocket;
  if (!state.websocket || state.ws) return;
  const proto = location.protocol === 'https:' ? 'wss:' : 'ws:';
  const url = proto + '//' + location.host + '/api/v1/ws' + (key() ? '?key=' + encodeURIComponent(key()) : '');
  let ws;
  try { ws = new WebSocket(url, 'tulospalvelu.v1'); } catch (e) { return retryLive(); }
  state.ws = ws;
  ws.onopen = () => {
    const m = { op: 'subscribe', types: ['passing', 'correction'], since: state.lastSeq };
    const classes = $('p-classes').value.replace(/\s+/g, '');
    if (classes) m.classes = classes.split(',');
    ws.send(JSON.stringify(m));
  };
  ws.onmessage = ev => {
    let m;
    try { m = JSON.parse(ev.data); } catch (e) { return; }
    if (m.type === 'subscribed') {
      state.wsDelay = 1000;
      stop();   // no more polling while the events come
      setLive(true);
    } else if (m.type === 'passing' || m.type === 'correction') {
      if (m.seq <= state.lastSeq) return;
      state.lastSeq = m.seq;
      if (!liveMatches(m)) return;
      state.passings = [m].concat(state.passings).slice(0, PASSINGS_KEEP);
      renderPassings(new Set([m.seq]));
    } else if (m.type === 'gap') {
      // Events after our seq are gone: reload the list over REST.
      $('p-gap').hidden = false;
      state.lastSeq = 0;
      state.passings = [];
      ws.close();
    } else if (m.type === 'error') {
      message(m.message);
    }
  };
  ws.onclose = () => {
    state.ws = null;
    setLive(false);
    if (!state.wsWanted) return;
    schedule(loadPassings, PASSINGS_POLL_MS);
    retryLive();
  };
}

function retryLive() {
  if (state.wsTimer) return;
  state.wsTimer = setTimeout(() => { state.wsTimer = null; if (state.wsWanted && !state.ws) openLive(); }, state.wsDelay);
  state.wsDelay = Math.min(state.wsDelay * 2, 30000);
}

function closeLive() {
  state.wsWanted = false;
  const ws = state.ws;
  state.ws = null;
  if (ws) {
    // Detached first, so that a view opened right after gets its own connection.
    ws.onclose = null;
    ws.onmessage = null;
    ws.close();
  }
  setLive(false);
}

function renderPassings(fresh) {
  const rows = state.passings.map(x => {
    const tr = document.createElement('tr');
    tr.dataset.bib = x.bib;
    if (x.leg) tr.dataset.leg = x.leg;
    if (fresh.has(x.seq)) tr.className = 'fresh-row';
    let note = statusText(x);
    if (x.type === 'correction') note = x.cleared ? 'aika poistettu' : 'korjaus';
    if (x.point === 'finish' && !note) note = 'maali';
    tr.append(td(apiClock(x.clock_time || x.recorded_at)), td((x.class || '') + (x.leg ? ' / ' + x.leg + '.' : '')),
      td(x.bib, 'num'), td(x.name), td(x.club || ''), td(x.time || '', 'num'),
      td(x.rank ? x.rank + '.' : '', 'num'), td(note, x.type === 'correction' ? 'out' : ''));
    return tr;
  });
  $('p-table').tBodies[0].replaceChildren(...rows);
  $('p-empty').hidden = rows.length > 0;
}

// ---------------------------------------------------------------- search

async function loadSearch(text) {
  $('q-text').value = text;
  if (!text) { $('q-table').tBodies[0].replaceChildren(); $('q-empty').hidden = true; return; }
  // Digits: an IOF or a national id; otherwise a part of the name or a
  // text id (V-KLP-3). The two searches are merged.
  const queries = /^\d+$/.test(text) ? ['iof_id=' + text, 'national_id=' + text]
    : ['name=' + encodeURIComponent(text), 'text_id=' + encodeURIComponent(text)];
  try {
    const seen = new Set();
    const hits = [];
    for (const q of queries) {
      if (q.startsWith('name=') && text.length < 2) continue;
      const r = await api('/api/v1/competitors?' + q);
      freshness(r);
      for (const c of r.competitors) {
        const k = c.bib + '/' + (c.leg || 0);
        if (!seen.has(k)) { seen.add(k); hits.push(c); }
      }
    }
    const rows = hits.map(c => {
      const tr = document.createElement('tr');
      tr.dataset.bib = c.bib;
      if (c.leg) tr.dataset.leg = c.leg;
      tr.append(td(c.bib, 'num'), td(personName(c)), td((c.team && c.team.name) || c.club || ''),
        td(c.class.name + (c.leg ? ' / ' + c.leg + '.' : '')), td(idsText(c.ids), 'ids'));
      return tr;
    });
    $('q-table').tBodies[0].replaceChildren(...rows);
    $('q-empty').hidden = rows.length > 0;
    message('');
  } catch (e) { failed(e, () => loadSearch(text)); }
}

function idsText(ids) {
  if (!ids) return '';
  const parts = [];
  if (ids.iof) parts.push('IOF ' + ids.iof);
  if (ids.national) parts.push('lisenssi ' + ids.national);
  if (ids.text) parts.push(ids.text);
  return parts.join(' · ');
}

// ------------------------------------------------------------ competitor

async function loadCompetitor(bib, leg) {
  const path = state.relay ? '/api/v1/teams/' + encodeURIComponent(bib) + '/legs/' + encodeURIComponent(leg || 1)
    : '/api/v1/competitors/' + encodeURIComponent(bib);
  try {
    const c = await api(path);
    renderCompetitor(c);
    freshness(c);
    message('');
    schedule(() => loadCompetitor(bib, leg), POLL_MS);
  } catch (e) { failed(e, () => loadCompetitor(bib, leg)); }
}

function renderCompetitor(c) {
  $('c-name').textContent = c.bib + ' ' + personName(c);
  const info = [c.class.name + (c.leg ? ', ' + c.leg + '. osuus' : '')];
  if (c.team && c.team.name) info.push(c.team.name);
  else if (c.club) info.push(c.club);
  if (c.country) info.push(c.country);
  if (c.start_time) info.push('lähtö ' + apiClock(c.start_time));
  $('c-info').textContent = info.join(' · ');
  $('c-ids').textContent = idsText(c.ids);
  const st = statusText(c);
  $('c-result').textContent = st ? st : (c.result.time ? c.result.time + (c.result.rank ? ', ' + c.result.rank + '.' : '') +
    (c.result.behind && c.result.rank > 1 ? ' (' + c.result.behind + ')' : '') : '');
  $('c-running').hidden = !c.running;
  if (c.running) $('c-running').textContent = 'Matkalla ' + c.running.elapsed + ', virtuaalinen sija ' + c.running.virtual_rank + '.';
  const rows = c.splits.map(x => {
    const tr = document.createElement('tr');
    tr.append(td(x.point === 'finish' ? 'Maali' : (x.name ? x.name + ' (' + x.point + ')' : x.point)),
      td(x.time || '', 'num'), td(x.rank ? x.rank + '.' : '', 'num'), td(x.behind || '', 'num'),
      td(apiClock(x.clock_time), 'num'));
    return tr;
  });
  $('c-table').tBodies[0].replaceChildren(...rows);
}

// ---------------------------------------------------------------- routing

async function route() {
  stop();
  closeLive();
  const p = params();
  const view = p.get('view') || 'standings';
  for (const s of document.querySelectorAll('.view')) s.hidden = s.id !== view;
  for (const a of document.querySelectorAll('#tabs a')) a.classList.toggle('active', a.dataset.view === view);
  try {
    if (view === 'standings') {
      const sel = await setupStandings(p);
      if (sel) loadStandings(sel);
    } else if (view === 'passings') {
      setupPassings(p);
      loadPassings();
    } else if (view === 'search') {
      loadSearch(p.get('q') || '');
    } else if (view === 'competitor') {
      loadCompetitor(p.get('bib'), p.get('leg'));
    }
  } catch (e) { failed(e, route); }
}

function standingsParams() {
  const p = { view: 'standings', class: $('s-class').value, point: $('s-point').value };
  if (state.relay) p.leg = $('s-leg').value;
  if ($('s-out').checked) p.out = '1';
  if ($('s-splits').checked) p.splits = '1';
  return p;
}

function openCompetitor(tr) {
  const p = { view: 'competitor', bib: tr.dataset.bib, back: location.hash.slice(1) };
  if (state.relay) p.leg = tr.dataset.leg || $('s-leg').value || '1';
  go(p);
}

async function start() {
  stop();
  try {
    const v = await api('/api/version');
    if (String(v.api_version || '').split('.')[0] !== API_MAJOR) {
      message('Tämä sovellus tukee rajapinnan versiota ' + API_MAJOR + ', palvelimella on ' + v.api_version + '.');
      return;
    }
    state.relay = v.domain === 'relay';
    state.websocket = !!(v.features && v.features.websocket);
    const c = await api('/api/v1/competition');
    $('title').textContent = c.name || 'Kuuluttaja';
    document.title = (c.name ? c.name + ' – ' : '') + 'kuuluttaja';
    $('details').textContent = [c.date, state.relay ? 'viesti' : 'henkilökilpailu',
      c.stages > 1 ? 'vaihe ' + c.active_stage + '/' + c.stages : ''].filter(Boolean).join(' · ');
    const cl = await api('/api/v1/classes');
    state.classes = cl.classes;
    const ct = await api('/api/v1/controls');
    state.controls = ct.controls.map(x => x.code);
  } catch (e) { failed(e, start); return; }
  $('tabs').hidden = false;
  $('forget').hidden = !key();
  route();
}

// ----------------------------------------------------------------- events

window.addEventListener('hashchange', route);
for (const id of ['s-class', 's-leg', 's-point', 's-out', 's-splits']) {
  $(id).addEventListener('change', () => {
    const p = standingsParams();
    if (id === 's-class' || id === 's-leg') delete p.point;   // other class: other points
    go(p);
  });
}
$('p-control').addEventListener('change', () => go({ view: 'passings', control: $('p-control').value, classes: $('p-classes').value }));
$('p-classes').addEventListener('change', () => go({ view: 'passings', control: $('p-control').value, classes: $('p-classes').value }));
$('q-form').addEventListener('submit', ev => { ev.preventDefault(); go({ view: 'search', q: $('q-text').value.trim() }); });
for (const id of ['s-table', 'p-table', 'q-table']) {
  $(id).tBodies[0].addEventListener('click', ev => {
    const tr = ev.target.closest('tr[data-bib]');
    if (tr) openCompetitor(tr);
  });
}
$('c-back').addEventListener('click', ev => {
  ev.preventDefault();
  const back = params().get('back');
  location.hash = back || 'view=standings';
});
$('keyform').addEventListener('submit', ev => {
  ev.preventDefault();
  sessionStorage.setItem(KEY, $('key').value.trim());
  $('key').value = '';
  $('keyform').hidden = true;
  start();
});
$('forget').addEventListener('click', ev => {
  ev.preventDefault();
  sessionStorage.removeItem(KEY);
  for (const s of document.querySelectorAll('.view')) s.hidden = true;
  $('tabs').hidden = true;
  askKey('Avain poistettu.');
});
document.addEventListener('visibilitychange', () => {
  if (document.visibilityState === 'visible' && $('keyform').hidden && !$('tabs').hidden) route();
});

start();
