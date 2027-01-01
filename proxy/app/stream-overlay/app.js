// Stream overlay of an online control (requirements V-PRX-10..15, V-PRX-17,
// V-PRX-18). Plain JavaScript, relative API paths only, the key only in
// sessionStorage (shared with the other applications of this server).
//
// With ?control=<code> the page is a 1920x1080 overlay for a video mixer:
// the control's name and the competition time; after the first passing the
// latest passings with the gap to the first and the running time from the
// first passing. Without control the page builds the overlay address.
//
// Time: the server's clock is followed from the generated time of every
// answer (whole seconds, so the offset is narrowed between the bounds of
// several answers). The overlay shows the moment server time - delay: a
// passing appears when its punch time is that old, so the graphics can be
// held back to match a video that is behind real time. A passing that
// arrives later than that is shown at once.
//
// Data: the passings of the control over REST (since = last seq), then,
// when the server has WebSocket, as events; without it, or while the
// connection is broken, the list polls every 2 s (V-PRX-17).
'use strict';

const KEY = 'tulospalvelu.key';
const API_MAJOR = '1';            // app.json "api": "v1"
const POLL_MS = 2000;
const RETRY_MS = 5000;
const CLOCK_SYNC_MS = 60000;      // competition (server_time) read again
const KEEP = 3000;                // passings kept in memory
const FRESH_MS = 6000;            // a new row is highlighted this long
const HUD_MS = 4000;

const $ = id => document.getElementById(id);
const P = new URLSearchParams(location.search);

const state = {
  relay: false, websocket: false, competition: null, classes: [], controls: [],
  tz: null,                      // offset of the competition time, minutes
  lo: -Infinity, hi: Infinity,   // bounds of server time - Date.now(), ms
  seq: 0, passings: new Map(),   // key bib|leg|index -> passing
  ws: null, wsDelay: 1000, wsTimer: null, live: false, poll: null,
  errorText: '', zeroMs: null, afterMs: null, hudTimer: null, help: false
};

// ---------------------------------------------------------------- helpers

function key() { return sessionStorage.getItem(KEY) || ''; }

async function api(path) {
  const headers = { 'Accept': 'application/json' };
  if (key()) headers['Authorization'] = 'Bearer ' + key();
  const t0 = Date.now();
  const res = await fetch(path, { headers, cache: 'no-cache' });
  const t1 = Date.now();
  let body = null;
  try { body = await res.json(); } catch (e) { /* empty or not JSON */ }
  if (!res.ok) {
    const err = new Error((body && body.message) || res.statusText || ('HTTP ' + res.status));
    err.status = res.status;
    err.code = body && body.error;
    err.retryAfter = parseInt(res.headers.get('Retry-After') || '0', 10);
    throw err;
  }
  if (body && body.generated) serverTime(body.generated, t0, t1);
  return body;
}

// Server time stamps have whole seconds: the server's clock was at least
// the stamp when the answer was made (between t0 and t1) and less than a
// second past it. Each answer narrows the bounds; a contradiction (a clock
// that was set) starts again from that answer.
function serverTime(iso, t0, t1) {
  const s = Date.parse(iso);
  if (isNaN(s)) return;
  if (state.tz == null) state.tz = tzOf(iso);
  const lo = s - t1, hi = s + 1000 - t0;
  if (lo > state.hi || hi < state.lo) { state.lo = lo; state.hi = hi; return; }
  state.lo = Math.max(state.lo, lo);
  state.hi = Math.min(state.hi, hi);
}

function serverNow() {
  const off = isFinite(state.lo) && isFinite(state.hi) ? (state.lo + state.hi) / 2 : 0;
  return Date.now() + off;
}

const MAX_DELAY = 86400;          // s; a replay of an earlier race is also possible

function delayMs() { return Math.round(num(P.get('delay'), 0, 0, MAX_DELAY) * 1000); }

// The moment the overlay shows.
function shownNow() { return serverNow() - delayMs(); }

function num(v, def, min, max) {
  const n = parseFloat(v);
  return isFinite(n) ? Math.min(Math.max(n, min), max) : def;
}

// Offset of an ISO time (minutes), null without one.
function tzOf(iso) {
  const m = /(?:([+-])(\d\d):?(\d\d)|Z)$/.exec(iso || '');
  if (!m) return null;
  return m[1] ? (m[1] === '-' ? -1 : 1) * (parseInt(m[2], 10) * 60 + parseInt(m[3], 10)) : 0;
}

function pad(n) { return String(n).padStart(2, '0'); }

// Clock time of a moment in the competition's time zone (the API writes
// local competition time with its offset, V-API-5).
function clockText(ms) {
  const d = new Date(ms + (state.tz || 0) * 60000);
  return pad(d.getUTCHours()) + '.' + pad(d.getUTCMinutes()) + '.' + pad(d.getUTCSeconds());
}

// Duration m:ss or h:mm:ss, tenths when asked (truncated, as the results).
function durText(ms, tenths) {
  if (ms < 0) ms = 0;
  const t = Math.floor(ms / 100);
  const s = Math.floor(t / 10), h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60;
  const body = h ? h + ':' + pad(m) + ':' + pad(s % 60) : Math.floor(s / 60) + ':' + pad(s % 60);
  return tenths ? body + ',' + (t % 10) : body;
}

// "11:30" or "11:30:15" on the competition day, as an instant.
function clockParam(v) {
  const m = /^(\d{1,2})[:.](\d\d)(?:[:.](\d\d))?$/.exec((v || '').trim());
  if (!m || !state.competition) return null;
  const date = state.competition.date || (state.competition.server_time || '').slice(0, 10);
  if (!/^\d{4}-\d\d-\d\d$/.test(date)) return null;
  const tz = state.tz || 0;
  const off = (tz < 0 ? '-' : '+') + pad(Math.floor(Math.abs(tz) / 60)) + ':' + pad(Math.abs(tz) % 60);
  const ms = Date.parse(date + 'T' + pad(m[1]) + ':' + m[2] + ':' + (m[3] || '00') + off);
  return isNaN(ms) ? null : ms;
}

function el(tag, text, cls) {
  const e = document.createElement(tag);
  if (text != null) e.textContent = text;
  if (cls) e.className = cls;
  return e;
}

function classList() { return (P.get('classes') || '').split(',').map(s => s.trim()).filter(Boolean); }

function legParam() { const n = parseInt(P.get('leg') || '', 10); return n > 0 ? n : null; }

// ---------------------------------------------------------------- overlay

function controlTitle(code) {
  if (P.get('title')) return P.get('title');
  return code === 'finish' ? 'Maali' : 'Rasti ' + code;
}

// Distance of the control in the selected class (the first one using it).
function controlSub(code) {
  if (P.has('subtitle')) return P.get('subtitle');
  const c = state.controls.find(x => x.code === code);
  if (!c) return '';
  const classes = classList();
  const leg = legParam();
  const use = (c.used_in || []).find(u => (!classes.length || classes.includes(u.class)) && (!leg || !u.leg || u.leg === leg))
    || (c.used_in || [])[0];
  if (!use || use.distance_m == null) return '';
  return (use.distance_m / 1000).toFixed(1).replace('.', ',') + ' km';
}

// Start of the race clock: zero=, else the earliest start of the selected
// classes (the leg's mass start in a relay).
function raceZero() {
  const z = clockParam(P.get('zero'));
  if (z != null) return z;
  const classes = classList();
  const leg = legParam();
  let best = null;
  for (const c of state.classes) {
    if (classes.length && !classes.includes(c.name) && !classes.includes(String(c.id))) continue;
    let iso = c.first_start;
    if (state.relay && leg && c.mass_starts && c.mass_starts[leg - 1]) iso = c.mass_starts[leg - 1];
    const ms = Date.parse(iso || '');
    if (!isNaN(ms) && (best == null || ms < best)) best = ms;
  }
  return best;
}

function passTime(x) {
  const ms = Date.parse(x.clock_time || x.recorded_at || '');
  return isNaN(ms) ? null : ms;
}

function passKey(x) { return x.bib + '|' + (x.leg || 0) + '|' + (x.index == null ? '' : x.index); }

// True if an event belongs to this overlay: the subscription is by class
// and type only, so that a repeated control code gives every pass as the
// REST list does.
function matches(x) {
  const code = P.get('control');
  if (code === 'finish' ? x.point !== 'finish' : !(x.point === 'split' && String(x.control_code) === code)) return false;
  const leg = legParam();
  if (leg && x.leg && x.leg !== leg) return false;
  return true;
}

function take(x) {
  if (x.seq > state.seq) state.seq = x.seq;
  if (x.type !== 'passing' && x.type !== 'correction') return;
  if (!matches(x)) return;
  const k = passKey(x);
  if (x.type === 'correction' && (x.cleared || x.time_ms == null)) { state.passings.delete(k); return; }
  const t = passTime(x);
  if (t == null) return;
  state.passings.set(k, Object.assign({}, x, { t }));
  if (state.passings.size > KEEP) {
    const old = [...state.passings.entries()].sort((a, b) => a[1].t - b[1].t).slice(0, state.passings.size - KEEP);
    for (const [kk] of old) state.passings.delete(kk);
  }
}

function render() {
  const now = shownNow();
  const tenths = P.get('tenths') === '1';
  const after = state.afterMs;
  const seen = [...state.passings.values()].filter(x => x.t <= now && (after == null || x.t >= after))
    .sort((a, b) => a.t - b.t || a.seq - b.seq);
  const card = $('card');
  if (!seen.length) {
    $('o-label').textContent = 'Kilpailuaika';
    $('o-clock').textContent = state.zeroMs != null ? durText(now - state.zeroMs, false) : clockText(now);
    $('o-rows').replaceChildren();
    card.classList.remove('has-rows');
    return;
  }
  const first = seen[0];
  $('o-label').textContent = 'Ensimmäisestä';
  $('o-clock').textContent = durText(now - first.t, tenths);
  const byTime = P.get('gap') === 'time';
  const best = byTime ? Math.min(...seen.filter(x => x.time_ms != null).map(x => x.time_ms)) : null;
  const count = Math.round(num(P.get('count'), 5, 1, 10));
  const rows = [];
  for (let i = seen.length - 1; i >= 0 && rows.length < count; i--) {
    const x = seen[i];
    const li = el('li');
    li.dataset.bib = x.bib;
    const lead = byTime ? x.time_ms === best : i === 0;
    if (lead) li.classList.add('first');
    if (now - x.t < FRESH_MS) li.classList.add('fresh');
    const who = el('span', null, 'who');
    who.append(el('span', x.name || String(x.bib), 'name'));
    const club = (x.team && x.team.name) || x.club;
    if (club) who.append(el('span', club, 'club'));
    let gap;
    if (byTime) gap = x.time_ms == null ? '' : lead ? (x.time || durText(x.time_ms, tenths)) : '+' + durText(x.time_ms - best, tenths);
    else gap = i === 0 ? (x.time || clockText(x.t)) : '+' + durText(x.t - first.t, tenths);
    li.append(el('span', (i + 1) + '.', 'pos'), who, el('span', gap, 'gap'));
    rows.push(li);
  }
  $('o-rows').replaceChildren(...rows);
  card.classList.add('has-rows');
}

function notice(text) {
  state.errorText = text || '';
  const show = state.errorText && P.get('errors') !== '0';
  $('o-notice').textContent = state.errorText;
  $('o-notice').hidden = !show;
}

function failed(e, retry) {
  let text;
  if (e.status === 401) text = key() ? 'API-avainta ei hyväksytty.' : 'API-avain puuttuu (rooli commentator). Avaa asetussivu tai lisää #key=… osoitteeseen.';
  else if (e.status === 403) text = 'Avaimella ei ole commentator-roolia.';
  else if (e.status === 429) text = 'Liian monta pyyntöä; odotetaan.';
  else if (e.status === 503) text = 'Tulospalveluohjelma ei ole valmis (' + (e.code || 'ei saatavilla') + ').';
  else if (e.status === 404 || e.status === 400) text = e.message;
  else text = 'Ei yhteyttä palvelimeen: ' + e.message;
  notice(text);
  if (retry && e.status !== 401 && e.status !== 403 && e.status !== 404 && e.status !== 400) {
    schedule(retry, e.status === 429 ? (e.retryAfter || 30) * 1000 : RETRY_MS);
  }
}

function schedule(fn, ms) { if (state.poll) clearTimeout(state.poll); state.poll = setTimeout(fn, ms); }

async function loadPassings() {
  const q = new URLSearchParams({ limit: '500' });
  if (state.seq) q.set('since', String(state.seq));
  const classes = classList();
  if (classes.length) q.set('classes', classes.join(','));
  try {
    const r = await api('/api/v1/controls/' + encodeURIComponent(P.get('control')) + '/passings?' + q.toString());
    if (r.gap && state.seq) {
      // Events after our seq were overwritten: start again (V-PRX-17).
      state.seq = 0;
      state.passings.clear();
      return loadPassings();
    }
    // Oldest first, so that a correction after its passing wins.
    for (const x of r.passings.slice().sort((a, b) => a.seq - b.seq)) take(x);
    state.seq = Math.max(state.seq, r.last_seq || 0);
    notice('');
    if (!state.live) schedule(loadPassings, POLL_MS);
    openLive();
  } catch (e) { failed(e, loadPassings); }
}

function openLive() {
  if (!state.websocket || state.ws) return;
  const proto = location.protocol === 'https:' ? 'wss:' : 'ws:';
  const url = proto + '//' + location.host + '/api/v1/ws' + (key() ? '?key=' + encodeURIComponent(key()) : '');
  let ws;
  try { ws = new WebSocket(url, 'tulospalvelu.v1'); } catch (e) { return retryLive(); }
  state.ws = ws;
  ws.onopen = () => {
    const m = { op: 'subscribe', types: ['passing', 'correction'], since: state.seq };
    const classes = classList();
    if (classes.length) m.classes = classes;
    ws.send(JSON.stringify(m));
  };
  ws.onmessage = ev => {
    let m;
    try { m = JSON.parse(ev.data); } catch (e) { return; }
    if (m.type === 'hello' && m.server_time) {
      const t = Date.now();
      serverTime(m.server_time, t - 1000, t);
    } else if (m.type === 'subscribed') {
      state.wsDelay = 1000;
      state.live = true;
      if (state.poll) clearTimeout(state.poll);
      state.poll = null;
    } else if (m.type === 'passing' || m.type === 'correction') {
      if (m.seq <= state.seq) return;
      take(m);
    } else if (m.type === 'gap') {
      state.seq = 0;
      state.passings.clear();
      ws.close();
    } else if (m.type === 'error') {
      notice(m.message);
    }
  };
  ws.onclose = () => {
    state.ws = null;
    state.live = false;
    schedule(loadPassings, POLL_MS);
    retryLive();
  };
}

function retryLive() {
  if (state.wsTimer) return;
  state.wsTimer = setTimeout(() => { state.wsTimer = null; if (!state.ws) openLive(); }, state.wsDelay);
  state.wsDelay = Math.min(state.wsDelay * 2, 30000);
}

// The competition is read again now and then: it keeps the clock offset
// fresh while the passings come over WebSocket.
async function syncClock() {
  try { await api('/api/v1/competition'); } catch (e) { /* the passings report errors */ }
  setTimeout(syncClock, CLOCK_SYNC_MS);
}

function fit() {
  const s = Math.min(window.innerWidth / 1920, window.innerHeight / 1080) || 1;
  $('stage').style.transform = 'scale(' + s + ')';
}

// ------------------------------------------------------- delay adjustment

function hud(text, ms) {
  $('o-hud').textContent = text;
  $('o-hud').hidden = false;
  if (state.hudTimer) clearTimeout(state.hudTimer);
  state.hudTimer = ms ? setTimeout(() => { $('o-hud').hidden = true; }, ms) : null;
}

const HELP = 'Viive kuvaan: ↑/↓ 0,5 s · PgUp/PgDn 5 s · +/− 0,1 s · 0 nollaa\nH piilottaa ohjeen';

function setDelay(s) {
  s = Math.round(Math.min(Math.max(s, 0), MAX_DELAY) * 10) / 10;
  if (s) P.set('delay', String(s)); else P.delete('delay');
  // The address keeps the delay, so a reload of the source uses it.
  history.replaceState(null, '', location.pathname + '?' + P.toString() + location.hash);
  hud('Viive ' + s.toFixed(1).replace('.', ',') + ' s' + (state.help ? '\n' + HELP : ''), state.help ? 0 : HUD_MS);
  render();
}

function onKey(ev) {
  const d = delayMs() / 1000;
  const step = { ArrowUp: 0.5, ArrowDown: -0.5, PageUp: 5, PageDown: -5, '+': 0.1, '-': -0.1 }[ev.key];
  if (step != null) { ev.preventDefault(); setDelay(d + step); }
  else if (ev.key === '0') setDelay(0);
  else if (ev.key === 'h' || ev.key === 'H') {
    state.help = !state.help;
    if (state.help) hud('Viive ' + d.toFixed(1).replace('.', ',') + ' s\n' + HELP, 0);
    else $('o-hud').hidden = true;
  }
}

async function startOverlay() {
  document.body.className = 'overlay-page' + (['green', 'black'].includes(P.get('bg')) ? ' bg-' + P.get('bg') : '');
  $('stage').hidden = false;
  const pos = ['bl', 'br', 'tl', 'tr'].includes(P.get('pos')) ? P.get('pos') : 'bl';
  $('card').classList.add('pos-' + pos);
  $('card').style.setProperty('--scale', String(num(P.get('scale'), 1, 0.5, 2)));
  fit();
  window.addEventListener('resize', fit);
  document.addEventListener('keydown', onKey);
  const code = P.get('control');
  $('o-title').textContent = controlTitle(code);
  try {
    const v = await api('/api/version');
    if (String(v.api_version || '').split('.')[0] !== API_MAJOR) {
      notice('Tämä sovellus tukee rajapinnan versiota ' + API_MAJOR + ', palvelimella on ' + v.api_version + '.');
      return;
    }
    state.relay = v.domain === 'relay';
    state.websocket = !!(v.features && v.features.websocket);
    state.competition = await api('/api/v1/competition');
    if (state.competition.server_time) {
      const t = Date.now();
      serverTime(state.competition.server_time, t - 1000, t);
      state.tz = tzOf(state.competition.server_time);
    }
    state.classes = (await api('/api/v1/classes')).classes;
    state.controls = (await api('/api/v1/controls')).controls;
  } catch (e) { failed(e, startOverlay); return; }
  $('o-sub').textContent = controlSub(code);
  state.afterMs = clockParam(P.get('after'));
  state.zeroMs = P.get('clock') === 'race' || P.get('zero') ? raceZero() : null;
  setInterval(render, 100);
  render();
  setTimeout(syncClock, CLOCK_SYNC_MS);
  loadPassings();
}

// ------------------------------------------------------------- setup page

const FIELDS = ['control', 'classes', 'leg', 'title', 'subtitle', 'delay', 'clock', 'zero', 'gap', 'after',
  'tenths', 'count', 'pos', 'scale', 'bg'];
const DEFAULTS = { delay: '0', clock: 'time', gap: 'clock', count: '5', pos: 'bl', scale: '1', bg: 'transparent' };

function overlayUrl() {
  const q = new URLSearchParams();
  for (const f of FIELDS) {
    const input = $('f-' + f);
    if (!input || input.closest('[hidden]')) continue;
    const v = input.type === 'checkbox' ? (input.checked ? '1' : '') : input.value.trim();
    if (v && v !== DEFAULTS[f]) q.set(f, v);
  }
  let url = location.origin + location.pathname + '?' + q.toString();
  if ($('f-key').checked && key()) url += '#key=' + encodeURIComponent(key());
  return url;
}

function updateUrl() {
  const url = overlayUrl();
  // textContent too: the default value is what a saved page or a DOM dump shows.
  $('url').value = $('url').textContent = url;
  $('open').href = url;
}

function setupMessage(text) {
  $('message').textContent = text || '';
  $('message').hidden = !text;
}

async function startSetup() {
  document.body.className = 'setup-page';
  $('setup').hidden = false;
  try {
    const v = await api('/api/version');
    if (String(v.api_version || '').split('.')[0] !== API_MAJOR) {
      setupMessage('Tämä sovellus tukee rajapinnan versiota ' + API_MAJOR + ', palvelimella on ' + v.api_version + '.');
      return;
    }
    state.relay = v.domain === 'relay';
    const c = await api('/api/v1/competition');
    $('details').textContent = [c.name, c.date, state.relay ? 'viesti' : 'henkilökilpailu'].filter(Boolean).join(' · ');
    const ct = await api('/api/v1/controls');
    const items = ct.controls.map(x => [x.code, 'Rasti ' + x.code + ' (' + (x.used_in || []).map(u => u.class +
      (u.leg ? '/' + u.leg : '')).filter((s, i, a) => a.indexOf(s) === i).join(', ') + ')']);
    items.push(['finish', 'Maali']);
    $('f-control').replaceChildren(...items.map(([val, label]) => { const o = el('option', label); o.value = val; return o; }));
  } catch (e) {
    if (e.status === 401 || e.status === 403) { $('keyform').hidden = false; setupMessage('Anna API-avain.'); }
    else setupMessage('Ei yhteyttä palvelimeen: ' + e.message);
    return;
  }
  $('f-leg-label').hidden = !state.relay;
  // Passings need the commentator role: tell now rather than on the stream.
  try {
    await api('/api/v1/controls/' + encodeURIComponent($('f-control').value) + '/passings?limit=1');
    setupMessage('');
  } catch (e) {
    if (e.status === 401 || e.status === 403) {
      $('keyform').hidden = false;
      setupMessage('Rastin ohitukset vaativat API-avaimen, jolla on commentator-rooli.');
    }
  }
  $('forget').hidden = !key();
  updateUrl();
}

// ----------------------------------------------------------------- start

// A key in the fragment (#key=...) goes to sessionStorage and out of the
// address bar; the fragment never reaches the server or its access log.
(function keyFromFragment() {
  const h = new URLSearchParams(location.hash.slice(1));
  if (h.get('key')) {
    sessionStorage.setItem(KEY, h.get('key'));
    h.delete('key');
    const rest = h.toString();
    history.replaceState(null, '', location.pathname + location.search + (rest ? '#' + rest : ''));
  }
})();

$('options').addEventListener('input', updateUrl);
$('options').addEventListener('change', updateUrl);
$('copy').addEventListener('click', async () => {
  try { await navigator.clipboard.writeText($('url').value); } catch (e) { $('url').select(); }
});
$('keyform').addEventListener('submit', ev => {
  ev.preventDefault();
  sessionStorage.setItem(KEY, $('key').value.trim());
  $('key').value = '';
  $('keyform').hidden = true;
  startSetup();
});
$('forget').addEventListener('click', ev => {
  ev.preventDefault();
  sessionStorage.removeItem(KEY);
  $('forget').hidden = true;
  updateUrl();
});

if (P.get('control')) startOverlay(); else startSetup();
