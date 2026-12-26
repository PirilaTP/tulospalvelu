// dns: mark competitors not started by bib, at the start. Role entry,
// operation dns:
//   GET /api/v1/ping (key check and link to the main computer),
//   POST/DELETE /api/v1/competitors/{bib}/dns (individual),
//   POST/DELETE /api/v1/teams/{bib}/legs/{leg}/dns (relay),
//   POST /api/v1/dns (a list, each entry decided on its own).
// The competitor is shown before the mark from the public data
// (GET /api/v1/competitors/{bib}, /api/v1/teams/{bib}), read without the
// key when the entry key has no public role. A write is never repeated by
// the application: the official sees the result of every request. Plain
// JavaScript, relative API paths, key only in sessionStorage, as the
// penalties application. See /developer/#apps and /developer/#entry.
'use strict';

const KEY = 'tulospalvelu.key';   // shared by the applications of this server
const RECENT = 'tulospalvelu.dns.recent';
const API_MAJOR = '1';            // app.json "api": "v1"
const PING_MS = 15000;            // link to the main computer
const RECENT_MAX = 30;
const LIST_MAX = 500;             // DnsBatchRequest maxItems
const DOT = ' ' + String.fromCharCode(183) + ' ';    // middle dot
// Status letters of the program (statusGroup in Tp/RestStandings.cpp).
const STATUS_TEXT = { '-': 'avoin', T: 'hyväksytty', I: 'tarkastettava', H: 'hylätty', M: 'hylätty',
  K: 'keskeyttänyt', O: 'keskeyttänyt', X: 'keskeyttänyt', P: 'poissa', V: 'poissa',
  E: 'ei lähtenyt', B: 'ei lähtenyt' };

const $ = id => document.getElementById(id);
let relay = false;
let pingTimer = null;
let busy = false;                 // a write is under way
// The competitor on the screen: bib, leg (relay), info (name, cls, start,
// status; null when the public data cannot be read), legs (relay, from the
// team), error (lookup failed).
let cur = null;
let listEntries = null;           // checked list waiting for confirmation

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
    err.body = body;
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
  $('list').hidden = true;
  $('keyform').hidden = false;
  $('key').focus();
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
    : 'Ei yhteyttä pääkoneeseen: merkintöjä ei voi nyt tehdä';
}

function who(bib, leg) { return 'nro ' + bib + (leg ? ', ' + leg + '. osuus' : ''); }

function statusText(st) { return (STATUS_TEXT[st] || 'tila') + ' (' + st + ')'; }

// Error text for the official. ctx: 'read' or 'write'.
function errText(e, ctx) {
  switch (e.code) {
    case 'competitor_not_found': case 'team_not_found': case 'not_found':
      return 'Kilpailunumeroa ei löydy.';
    case 'leg_not_found': return 'Osuutta ei löydy.';
    case 'parallel_leg': return 'Osuudella on useita juoksijoita. Merkitse ohjelmassa.';
    case 'entry_disabled': return 'Tietojen syöttö ei ole käytössä ohjelmassa (restapi.xml: entry enabled).';
    case 'operation_not_allowed': return 'Tällä avaimella ei saa merkitä ei lähteneitä (toiminto dns).';
    case 'force_not_allowed': return 'Tällä avaimella ei saa ohittaa tarkistusta. Merkitse ohjelmassa.';
    case 'not_saved': return 'Ohjelma ei tallentanut merkintää. Tarkista ohjelmasta ja yritä uudelleen.';
    case 'stale_replica': return 'Ei yhteyttä pääkoneeseen. Merkintää ei tehty; yritä hetken päästä uudelleen.';
    case 'stage_mismatch': return 'Rajapintakone ja pääkone eivät ole samassa vaiheessa. Merkintää ei tehty.';
    case 'not_ready': return 'Ohjelma ei ole vielä valmis. Yritä hetken päästä uudelleen.';
    case 'not_available': return 'Tietojen syöttö ei ole käytettävissä tässä ohjelmassa.';
    case 'too_many_entries': return 'Listassa on liikaa numeroita (enintään ' + LIST_MAX + ').';
    case 'precondition_failed': return 'Tiedot muuttuivat välillä. Hae kilpailija uudelleen.';
  }
  if (e.status === 429) return 'Liikaa pyyntöjä. Odota ' + (e.retryAfter || 30) + ' s ja yritä uudelleen.';
  if (e.status === 503) return 'Ohjelma ei vastaa (' + (e.code || 'ei käytettävissä') + '). Yritä hetken päästä uudelleen.';
  if (!e.status) return 'Ei yhteyttä palvelimeen' + (ctx === 'write' ? ': merkintää ei tehty.' : '.');
  return (ctx === 'write' ? 'Merkintä epäonnistui: ' : 'Haku epäonnistui: ') + e.message + ' (' + e.status + ')';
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

function dnsPath(bib, leg) {
  return relay ? '/api/v1/teams/' + bib + '/legs/' + leg + '/dns' : '/api/v1/competitors/' + bib + '/dns';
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

// Public data with the key, else without it (an entry key has no public
// role). Returns null when neither may read it; a 404 is thrown.
async function readPublic(path) {
  try {
    return await api(path);
  } catch (e) {
    if (e.status === 404) throw e;
    if ((e.status === 403 || e.status === 401) && key()) {
      try { return await api(path, { anonymous: true }); } catch (e2) {
        if (e2.status === 404) throw e2;
      }
    }
    return null;
  }
}

function startClock(iso) {
  return apiClock(iso);
}

async function lookup(bib, wantLeg) {
  cur = { bib, leg: null, info: null, legs: null, error: null, result: null };
  message('');
  try {
    if (!relay) {
      const c = await readPublic('/api/v1/competitors/' + bib);
      if (c) cur.info = { name: c.name, cls: c.class && c.class.name, club: c.club, start: startClock(c.start_time),
        status: c.status_code };
    } else {
      const t = await readPublic('/api/v1/teams/' + bib);
      if (t) {
        cur.legs = (t.legs || []).map(l => ({ leg: l.leg, name: l.runner && l.runner.name, status: l.status_code }));
        cur.team = { name: t.team && t.team.name, cls: t.class && t.class.name };
      }
      const open = cur.legs && cur.legs.find(l => l.status === '-');
      cur.leg = wantLeg || (open ? open.leg : 1);
      applyLeg();
    }
  } catch (e) {
    if (keyProblem(e)) return;
    cur.error = errText(e, 'read');
  }
  setHash();
  render();
  if (!cur.error) $('mark').focus();
}

function applyLeg() {
  const l = cur.legs && cur.legs.find(x => x.leg === cur.leg);
  cur.info = l ? { name: l.name, cls: cur.team.cls, club: cur.team.name, start: '', status: l.status } : null;
  $('leg').value = cur.leg;
}

function selectLeg(leg) {
  if (busy) return;
  cur.leg = leg;
  cur.result = null;
  applyLeg();
  setHash();
  render();
  $('mark').focus();
}

// ---- Write ---------------------------------------------------------------

async function send(action, force) {
  if (busy || !cur || cur.error) return;
  let leg = null;
  if (relay) {
    leg = parseInt($('leg').value, 10);
    if (!(leg > 0)) { cur.result = { cls: 'err', text: 'Anna osuus.' }; render(); $('leg').focus(); return; }
    cur.leg = leg;
  }
  const bib = cur.bib;
  busy = true;
  cur.result = { cls: 'info', text: 'Tallennetaan...' };
  render();
  const entry = { time: deviceClock(new Date()), bib, leg, action };
  const body = force ? { force: true } : undefined;
  try {
    const d = await api(dnsPath(bib, leg), { method: action === 'dns' ? 'POST' : 'DELETE', body });
    afterWrite(d, entry);
    cur.result = { cls: d.changed ? 'ok' : 'info', text: d.message || (d.changed ? 'Tallennettu.' : 'Ei muutosta.') };
    if (d.changed && action === 'dns') {
      // Ready for the next bib at once; the result stays on the screen.
      $('bib').value = '';
      $('bib').focus();
    }
  } catch (e) {
    busy = false;
    if (keyProblem(e)) return;
    if (e.code === 'stale_replica' || e.code === 'stage_mismatch') showLink(false);
    if (e.status === 409 && e.body && e.body.status) {
      // state_conflict: the body is the DNS result with the current status.
      if (cur.info) cur.info.status = e.body.status;
      else cur.info = { name: e.body.name, status: e.body.status };
      cur.result = { cls: 'err', text: e.body.message || e.message, force: action === 'dns' };
      entry.name = e.body.name;
      entry.result = e.body.message || e.message;
    } else {
      cur.result = { cls: 'err', text: errText(e, 'write') };
      entry.result = cur.result.text;
    }
    addRecent(entry);
  }
  busy = false;
  render();
}

function afterWrite(d, entry) {
  entry.name = d.name;
  entry.result = d.changed ? 'ok' : 'unchanged';
  addRecent(entry);
  if (cur && cur.bib === d.bib) {
    if (cur.info) { cur.info.status = d.status; cur.info.name = cur.info.name || d.name; }
    else cur.info = { name: d.name, status: d.status };
    if (cur.legs) {
      const l = cur.legs.find(x => x.leg === (d.leg || entry.leg));
      if (l) l.status = d.status;
    }
  }
}

// Undo from the recent list: DELETE .../dns of that competitor.
async function undo(r) {
  if (busy) return;
  busy = true;
  const entry = { time: deviceClock(new Date()), bib: r.bib, leg: r.leg, action: 'open' };
  try {
    const d = await api(dnsPath(r.bib, r.leg), { method: 'DELETE' });
    afterWrite(d, entry);
  } catch (e) {
    busy = false;
    if (keyProblem(e)) return;
    entry.name = r.name;
    entry.result = e.status === 409 && e.body && e.body.message ? e.body.message : errText(e, 'write');
    addRecent(entry);
  }
  busy = false;
  render();
}

// ---- List ----------------------------------------------------------------

// "101 102, 103" (individual) or "31-1 32/2" (relay: bib and leg).
function parseList(text) {
  const tokens = text.split(/[\s,;]+/).filter(Boolean);
  const entries = [], bad = [], seen = new Set();
  let dup = 0;
  for (const t of tokens) {
    const m = relay ? /^(\d{1,6})[-/.:](\d{1,2})$/.exec(t) : /^(\d{1,6})$/.exec(t);
    if (!m || !(parseInt(m[1], 10) > 0) || (relay && !(parseInt(m[2], 10) > 0))) { bad.push(t); continue; }
    const k = relay ? m[1] + '-' + m[2] : m[1];
    if (seen.has(k)) { dup++; continue; }
    seen.add(k);
    entries.push(relay ? { bib: parseInt(m[1], 10), leg: parseInt(m[2], 10) } : parseInt(m[1], 10));
  }
  return { entries, bad, dup };
}

function entryText(e) { return typeof e === 'number' ? String(e) : e.bib + '-' + e.leg; }

function checkList() {
  const p = parseList($('list-text').value);
  listEntries = null;
  $('list-results').replaceChildren();
  const notes = [];
  if (p.bad.length) notes.push('Ei kelpaa: ' + p.bad.join(' ') + (relay ? ' (anna numero ja osuus, esim. 31-2)' : '') + '.');
  if (p.dup) notes.push(p.dup + ' toistoa poistettu.');
  if (p.entries.length > LIST_MAX) notes.push('Enintään ' + LIST_MAX + ' kerralla.');
  if (!p.entries.length) notes.push('Listassa ei ole kilpailunumeroita.');
  $('list-note').hidden = !notes.length;
  $('list-note').textContent = notes.join(' ');
  const ok = p.entries.length && !p.bad.length && p.entries.length <= LIST_MAX;
  $('list-send').hidden = !ok;
  if (ok) {
    listEntries = p.entries;
    $('list-send').textContent = 'Merkitse ' + p.entries.length + ' ei lähteneeksi: ' +
      p.entries.slice(0, 12).map(entryText).join(' ') + (p.entries.length > 12 ? ' ...' : '');
    $('list-send').focus();
  }
}

async function sendList() {
  if (busy || !listEntries) return;
  const entries = listEntries;
  listEntries = null;
  busy = true;
  $('list-send').hidden = true;
  $('list-note').hidden = false;
  $('list-note').textContent = 'Tallennetaan...';
  try {
    const d = await api('/api/v1/dns', { method: 'POST', body: { entries } });
    $('list-note').textContent = 'Merkitty ' + d.changed + ', virheitä ' + d.failed + ', yhteensä ' + d.total + '.';
    const time = deviceClock(new Date());
    $('list-results').replaceChildren(...d.results.map(r => {
      const li = document.createElement('li');
      li.className = r.error ? 'err' : (r.changed ? 'ok' : '');
      // The API's error texts are English; the DNS texts (no error or
      // state_conflict) are Finnish (decision 157).
      const text = r.error && r.error !== 'state_conflict'
        ? errText({ code: r.error, status: r.http_status, message: r.message }, 'write') : r.message;
      li.textContent = who(r.bib, r.leg) + (r.name ? ' ' + r.name : '') + DOT + text;
      addRecent({ time, bib: r.bib, leg: r.leg || null, action: 'dns', name: r.name,
        result: r.error ? text : (r.changed ? 'ok' : 'unchanged') }, true);
      return li;
    }));
    renderRecent();
    if (!d.failed) $('list-text').value = '';
  } catch (e) {
    busy = false;
    if (keyProblem(e)) return;
    if (e.code === 'stale_replica' || e.code === 'stage_mismatch') showLink(false);
    $('list-note').textContent = errText(e, 'write') + ' Yhtään merkintää ei tehty.';
  }
  busy = false;
}

// ---- Recent list ---------------------------------------------------------

function recentList() {
  try { return JSON.parse(sessionStorage.getItem(RECENT) || '[]'); } catch (e) { return []; }
}

function addRecent(entry, quiet) {
  const list = [entry].concat(recentList()).slice(0, RECENT_MAX);
  sessionStorage.setItem(RECENT, JSON.stringify(list));
  if (!quiet) renderRecent();
}

function renderRecent() {
  const list = recentList();
  $('recent').hidden = !list.length;
  // An undo button for the newest successful mark of each competitor that
  // has not been undone since.
  const later = new Set();
  $('recent-list').replaceChildren(...list.map(r => {
    const id = r.bib + '-' + (r.leg || '');
    const li = document.createElement('li');
    const t = document.createElement('span');
    t.className = 't';
    t.textContent = r.time;
    let what = r.action === 'dns' ? 'ei lähtenyt' : 'palautettu avoimeksi';
    if (r.result === 'unchanged') what += ' (oli jo)';
    else if (r.result !== 'ok') { what += DOT + r.result; li.className = 'err'; }
    li.append(t, who(r.bib, r.leg) + (r.name ? ' ' + r.name : '') + DOT + what);
    if (r.action === 'dns' && r.result === 'ok' && !later.has(id)) {
      const b = document.createElement('button');
      b.type = 'button';
      b.textContent = 'Palauta';
      b.addEventListener('click', () => undo(r));
      li.append(b);
    }
    if (r.result === 'ok' || r.result === 'unchanged') later.add(id);
    return li;
  }));
}

// ---- Render --------------------------------------------------------------

function render() {
  const card = $('card');
  if (!cur) { card.hidden = true; return; }
  card.hidden = false;
  $('c-bib').textContent = cur.bib;
  const i = cur.info;
  $('c-name').textContent = i && i.name ? i.name : (cur.error ? '' : 'nimi ei näy');
  const st = i && i.status;
  $('c-status').hidden = !st;
  $('c-status').textContent = st ? statusText(st) : '';
  $('c-status').className = 'status';
  const facts = [];
  if (i && i.cls) facts.push(i.cls);
  if (i && i.club) facts.push(i.club);
  if (i && i.start) facts.push('lähtö ' + i.start);
  $('c-facts').textContent = facts.join(DOT);

  const legs = $('legs');
  legs.hidden = !relay || !cur.legs || !cur.legs.length || !!cur.error;
  legs.replaceChildren(...(cur.legs || []).map(l => {
    const b = document.createElement('button');
    b.type = 'button';
    b.setAttribute('aria-pressed', String(l.leg === cur.leg));
    b.disabled = busy;
    b.append(l.leg + '. osuus');
    const s = document.createElement('small');
    s.textContent = (l.name || '') + DOT + (STATUS_TEXT[l.status] || l.status || '');
    b.append(s);
    b.addEventListener('click', () => selectLeg(l.leg));
    return b;
  }));
  // Relay without readable team data: the leg is typed.
  $('legrow').hidden = !relay || !!cur.legs || !!cur.error;

  let note = cur.error || '';
  if (!note && !i && !relay) note = 'Kilpailijan tietoja ei voi näyttää ennen merkintää; vastaus kertoo nimen.';
  if (!note && relay && !cur.legs) note = 'Joukkueen tietoja ei voi näyttää ennen merkintää; vastaus kertoo nimen.';
  $('c-note').hidden = !note;
  $('c-note').textContent = note;

  const isDns = st === 'E' || st === 'B';
  $('mark').hidden = !!cur.error || isDns;
  $('reopen').hidden = !!cur.error || !isDns;
  $('mark').disabled = busy;
  $('reopen').disabled = busy;

  const res = $('c-result');
  res.hidden = !cur.result;
  res.replaceChildren();
  if (cur.result) {
    res.className = 'result ' + cur.result.cls;
    res.append(cur.result.text);
    if (cur.result.force) {
      const b = document.createElement('button');
      b.type = 'button';
      b.className = 'secondary';
      b.textContent = 'Merkitse silti (ohita tarkistus, vaatii oikeuden)';
      b.addEventListener('click', () => send('dns', true));
      res.append(b);
    }
  }
}

// ---- Timers --------------------------------------------------------------

function stopTimers() {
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

async function loadCompetition() {
  const c = await readPublic('/api/v1/competition').catch(() => null);
  const parts = [relay ? 'viesti' : 'henkilökilpailu'];
  if (c) {
    $('title').textContent = 'Ei lähteneet' + DOT + c.name;
    document.title = (c.name ? c.name + ' - ' : '') + 'ei lähteneet';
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
  if (!key()) { askKey('Anna lähtöpaikan API-avain (rooli entry).'); return; }
  if (!(await ping())) return;
  message('');
  $('keyform').hidden = true;
  $('bibform').hidden = false;
  $('list').hidden = false;
  $('forget').hidden = false;
  if (relay) $('list-help').textContent = 'Kirjoita kilpailunumero ja osuus (esim. 31-2) välilyönnein, pilkuin tai riveittäin.';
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

$('mark').addEventListener('click', () => send('dns', false));
$('reopen').addEventListener('click', () => send('open', false));
$('leg').addEventListener('keydown', ev => { if (ev.key === 'Enter') { ev.preventDefault(); send('dns', false); } });
$('list-check').addEventListener('click', checkList);
$('list-send').addEventListener('click', sendList);
$('list-text').addEventListener('input', () => { listEntries = null; $('list-send').hidden = true; });

function next() {
  if (busy) return;
  cur = null;
  setHash();
  render();
  $('bib').value = '';
  $('bib').focus();
}
$('next').addEventListener('click', next);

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
  if (ev.key === 'Escape' && !$('card').hidden) { ev.preventDefault(); next(); }
});

document.addEventListener('visibilitychange', () => {
  if (document.visibilityState === 'visible' && $('keyform').hidden && !$('bibform').hidden) ping();
});

start();
