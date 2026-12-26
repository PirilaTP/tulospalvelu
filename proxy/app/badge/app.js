// badge: change the punching card of a competitor by bib. Role entry,
// operation badge:
//   GET /api/v1/ping (key check and link to the main computer),
//   PUT /api/v1/competitors/{bib}/badge (individual),
//   PUT /api/v1/teams/{bib}/legs/{leg}/badge (relay).
// The competitor is shown before the change from the public data
// (GET /api/v1/competitors/{bib}, /api/v1/teams/{bib}), read without the
// key when the entry key has no public role; the public data has no card,
// so the old card is shown from the answer (previous_card). No If-Match
// (optional, decision 164). A write is never repeated by the application.
// Plain JavaScript, relative API paths, key only in sessionStorage, as the
// penalties application. See /developer/#apps and /developer/#entry.
'use strict';

const KEY = 'tulospalvelu.key';   // shared by the applications of this server
const RECENT = 'tulospalvelu.badge.recent';
const API_MAJOR = '1';            // app.json "api": "v1"
const PING_MS = 15000;            // link to the main computer
const RECENT_MAX = 20;
const CARD_MAX = 2147483647;      // BadgeBody card maximum
const DOT = ' ' + String.fromCharCode(183) + ' ';    // middle dot
const ARROW = ' ' + String.fromCharCode(8594) + ' '; // right arrow
const STATUS_TEXT = { '-': 'avoin', T: 'hyväksytty', I: 'tarkastettava', H: 'hylätty', M: 'hylätty',
  K: 'keskeyttänyt', O: 'keskeyttänyt', X: 'keskeyttänyt', P: 'poissa', V: 'poissa',
  E: 'ei lähtenyt', B: 'ei lähtenyt' };

const $ = id => document.getElementById(id);
let relay = false;
let stages = 1;
let pingTimer = null;
let busy = false;
// The competitor on the screen: bib, leg (relay), info, legs (relay),
// error (lookup failed), result (shown under the form).
let cur = null;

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
    : 'Ei yhteyttä pääkoneeseen: vaihtoja ei voi nyt tehdä';
}

function who(bib, leg) { return 'nro ' + bib + (leg ? ', ' + leg + '. osuus' : ''); }
function changeText(slot, from, to) {
  const what = slot ? '2. kortti' : 'Kortti';
  return from === null || from === undefined ? what + ' ' + to + ' (ei aiempaa korttia)' : what + ' ' + from + ARROW + to;
}

function errText(e, ctx) {
  switch (e.code) {
    case 'competitor_not_found': case 'team_not_found': case 'not_found':
      return 'Kilpailunumeroa ei löydy.';
    case 'leg_not_found': return 'Osuutta ei löydy.';
    case 'parallel_leg': return 'Osuudella on useita juoksijoita. Vaihda kortti ohjelmassa.';
    case 'second_card_not_used': return 'Kilpailussa on käytössä vain yksi kortti. Poista valinta "Toinen kortti".';
    case 'entry_disabled': return 'Tietojen syöttö ei ole käytössä ohjelmassa (restapi.xml: entry enabled).';
    case 'operation_not_allowed': return 'Tällä avaimella ei saa vaihtaa kortteja (toiminto badge).';
    case 'force_not_allowed': return 'Tällä avaimella ei saa ohittaa tarkistusta. Vaihda kortti ohjelmassa.';
    case 'not_saved': return 'Ohjelma ei tallentanut vaihtoa. Tarkista ohjelmasta ja yritä uudelleen.';
    case 'stale_replica': return 'Ei yhteyttä pääkoneeseen. Vaihtoa ei tehty; yritä hetken päästä uudelleen.';
    case 'stage_mismatch': return 'Rajapintakone ja pääkone eivät ole samassa vaiheessa. Vaihtoa ei tehty.';
    case 'not_ready': return 'Ohjelma ei ole vielä valmis. Yritä hetken päästä uudelleen.';
    case 'not_available': return 'Tietojen syöttö ei ole käytettävissä tässä ohjelmassa.';
    case 'invalid_body': return 'Kortin numero ei kelpaa.';
    case 'precondition_failed': return 'Tiedot muuttuivat välillä. Hae kilpailija uudelleen.';
  }
  if (e.status === 429) return 'Liikaa pyyntöjä. Odota ' + (e.retryAfter || 30) + ' s ja yritä uudelleen.';
  if (e.status === 503) return 'Ohjelma ei vastaa (' + (e.code || 'ei käytettävissä') + '). Yritä hetken päästä uudelleen.';
  if (!e.status) return 'Ei yhteyttä palvelimeen' + (ctx === 'write' ? ': vaihtoa ei tehty.' : '.');
  return (ctx === 'write' ? 'Vaihto epäonnistui: ' : 'Haku epäonnistui: ') + e.message + ' (' + e.status + ')';
}

function keyProblem(e) {
  if (e.status === 401) { askKey(key() ? 'Avainta ei hyväksytty.' : 'Anna API-avain.'); return true; }
  if (e.status === 403 && (e.code === 'forbidden' || !e.code)) {
    askKey('Tällä avaimella ei ole syöttöoikeutta (rooli entry). Anna toinen avain.');
    return true;
  }
  return false;
}

function badgePath(bib, leg) {
  return relay ? '/api/v1/teams/' + bib + '/legs/' + leg + '/badge' : '/api/v1/competitors/' + bib + '/badge';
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

async function lookup(bib, wantLeg) {
  cur = { bib, leg: null, info: null, legs: null, error: null, result: null };
  message('');
  try {
    if (!relay) {
      const c = await readPublic('/api/v1/competitors/' + bib);
      if (c) cur.info = { name: c.name, cls: c.class && c.class.name, club: c.club, status: c.status_code };
    } else {
      const t = await readPublic('/api/v1/teams/' + bib);
      if (t) {
        cur.legs = (t.legs || []).map(l => ({ leg: l.leg, name: l.runner && l.runner.name, status: l.status_code }));
        cur.team = { name: t.team && t.team.name, cls: t.class && t.class.name };
      }
      cur.leg = wantLeg || 1;
      applyLeg();
    }
  } catch (e) {
    if (keyProblem(e)) return;
    cur.error = errText(e, 'read');
  }
  setHash();
  render();
  if (!cur.error) { $('newcard').value = ''; $('newcard').focus(); }
}

function applyLeg() {
  const l = cur.legs && cur.legs.find(x => x.leg === cur.leg);
  cur.info = l ? { name: l.name, cls: cur.team.cls, club: cur.team.name, status: l.status } : null;
  $('leg').value = cur.leg;
}

function selectLeg(leg) {
  if (busy) return;
  cur.leg = leg;
  cur.result = null;
  applyLeg();
  setHash();
  render();
  $('newcard').focus();
}

// ---- Write ---------------------------------------------------------------

async function save(force) {
  if (busy || !cur || cur.error) return;
  const text = $('newcard').value.trim();
  const card = /^\d{1,10}$/.test(text) ? parseInt(text, 10) : 0;
  if (!(card >= 1 && card <= CARD_MAX)) {
    cur.result = { cls: 'err', text: 'Anna kortin numero.' };
    render();
    $('newcard').focus();
    return;
  }
  let leg = null;
  if (relay) {
    leg = parseInt($('leg').value, 10);
    if (!(leg > 0)) { cur.result = { cls: 'err', text: 'Anna osuus.' }; render(); $('leg').focus(); return; }
    cur.leg = leg;
  }
  const body = { card };
  if ($('second').checked) body.slot = 1;
  if ($('rental').value) body.rental = $('rental').value === 'yes';
  if (force) body.force = true;
  const bib = cur.bib;
  busy = true;
  cur.result = { cls: 'info', text: 'Tallennetaan...' };
  render();
  const entry = { time: deviceClock(new Date()), bib, leg, card, slot: body.slot || 0 };
  try {
    const d = await api(badgePath(bib, leg), { method: 'PUT', body });
    entry.name = d.name;
    entry.from = d.previous_card;
    entry.result = d.changed ? 'ok' : 'unchanged';
    if (!cur.info) cur.info = { name: d.name };
    let t = d.changed ? changeText(d.slot, d.previous_card, d.card) + ' tallennettu.'
      : (d.slot ? '2. kortti' : 'Kortti') + ' oli jo ' + d.card + '.';
    if (d.changed && stages > 1 && d.stages && d.stages.length) t += ' Vaiheet ' + d.stages.join(', ') + '.';
    if (d.readout_kept) t += ' Luettu korttitieto jäi kilpailijalle.';
    cur.result = { cls: d.changed ? 'ok' : 'info', text: t };
    addRecent(entry);
    $('newcard').value = '';
    $('second').checked = false;
    $('rental').value = '';
    $('bib').value = '';
    $('bib').focus();
  } catch (e) {
    busy = false;
    if (keyProblem(e)) return;
    if (e.code === 'stale_replica' || e.code === 'stage_mismatch') showLink(false);
    if (e.code === 'card_in_use') {
      const h = e.body && e.body.holder;
      const hl = e.body && e.body.holder_leg;
      const same = h === bib && (!relay || hl === leg);
      cur.result = { cls: 'err',
        text: same ? 'Kortti ' + card + ' on jo tämän kilpailijan toisena korttina.'
          : 'Kortti ' + card + ' on jo ' + (h ? 'kilpailijalla ' + who(h, hl) : 'toisella kilpailijalla') +
            '. Vaihtoa ei tehty: vaihda ensin sille kilpailijalle toinen kortti.',
        holder: !same && h ? { bib: h, leg: hl || null } : null };
    } else if (e.code === 'readout_exists') {
      cur.result = { cls: 'err', force: true,
        text: 'Kilpailijalle on jo luettu kortti tässä vaiheessa. Vaihtoa ei tehty.' };
    } else {
      cur.result = { cls: 'err', text: errText(e, 'write') };
    }
    entry.result = cur.result.text;
    addRecent(entry);
  }
  busy = false;
  render();
}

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
    let what;
    if (r.result === 'ok') what = changeText(r.slot, r.from, r.card).toLowerCase();
    else if (r.result === 'unchanged') what = (r.slot ? '2. kortti ' : 'kortti ') + r.card + ' (oli jo)';
    else { what = (r.slot ? '2. kortti ' : 'kortti ') + r.card + DOT + r.result; li.className = 'err'; }
    li.append(t, who(r.bib, r.leg) + (r.name ? ' ' + r.name : '') + DOT + what);
    return li;
  }));
}

// ---- Render --------------------------------------------------------------

function render() {
  const box = $('card');
  if (!cur) { box.hidden = true; return; }
  box.hidden = false;
  $('c-bib').textContent = cur.bib;
  const i = cur.info;
  $('c-name').textContent = i && i.name ? i.name : (cur.error ? '' : 'nimi ei näy');
  const st = i && i.status && i.status !== '-' ? i.status : '';
  $('c-status').hidden = !st;
  $('c-status').textContent = st ? (STATUS_TEXT[st] || 'tila') + ' (' + st + ')' : '';
  const facts = [];
  if (i && i.cls) facts.push(i.cls);
  if (i && i.club) facts.push(i.club);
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
    s.textContent = l.name || '';
    b.append(s);
    b.addEventListener('click', () => selectLeg(l.leg));
    return b;
  }));
  $('legrow').hidden = !relay || !!cur.legs || !!cur.error;

  let note = cur.error || '';
  if (!note && !i) note = 'Kilpailijan tietoja ei voi näyttää ennen vaihtoa; vastaus kertoo nimen.';
  $('c-note').hidden = !note;
  $('c-note').textContent = note;
  $('cardform').hidden = !!cur.error;
  $('save').disabled = busy;

  const res = $('c-result');
  res.hidden = !cur.result;
  res.replaceChildren();
  if (cur.result) {
    res.className = 'result ' + cur.result.cls;
    res.append(cur.result.text);
    if (cur.result.holder) {
      const h = cur.result.holder;
      const b = document.createElement('button');
      b.type = 'button';
      b.className = 'secondary';
      b.textContent = 'Avaa ' + who(h.bib, h.leg);
      b.addEventListener('click', () => { $('bib').value = h.bib; lookup(h.bib, h.leg); });
      res.append(b);
    }
    if (cur.result.force) {
      const b = document.createElement('button');
      b.type = 'button';
      b.className = 'secondary';
      b.textContent = 'Vaihda silti (luettu tieto jää kilpailijalle, vaatii oikeuden)';
      b.addEventListener('click', () => save(true));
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
    $('title').textContent = 'Kortin vaihto' + DOT + c.name;
    document.title = (c.name ? c.name + ' - ' : '') + 'kortin vaihto';
    stages = c.stages || 1;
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
  if (!key()) { askKey('Anna API-avain (rooli entry, toiminto badge).'); return; }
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

$('cardform').addEventListener('submit', ev => { ev.preventDefault(); save(false); });
$('leg').addEventListener('keydown', ev => { if (ev.key === 'Enter') { ev.preventDefault(); $('newcard').focus(); } });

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
