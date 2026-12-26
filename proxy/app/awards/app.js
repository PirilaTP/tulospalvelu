// awards: result links per class and whether the first three and first ten
// results of the class are known, for the prize ceremony. Role public:
// /api/v1/classes, /api/v1/classes/{class}/standings (finish and start).
// Plain JavaScript, relative API paths, key only in sessionStorage, as the
// example application mobile-status. See /developer/#apps.
'use strict';

const KEY = 'tulospalvelu.key';   // shared by the applications of this server
const API_MAJOR = '1';            // app.json "api": "v1"
const POLL_MS = 30000;            // classes that can still change
const DONE_POLL_MS = 300000;      // classes where everybody has finished
const PARALLEL = 4;               // standings requests at a time
const TOPS = [3, 10];
const DOT = ' ' + String.fromCharCode(183) + ' ';    // middle dot
// Status letters that end the race (statusGroup in Tp/RestStandings.cpp):
// dsq H M, dnf K O X, dns P V E B. Others are running or accepted.
const ENDED = 'HMKOXPVEB';
// A running time longer than this means the start times are not from today
// (wrong competition date in the program, or a replay): no running time rule.
const MAX_RUNNING_MS = 24 * 3600 * 1000;

const $ = id => document.getElementById(id);
let timer = null;
let competitionId = '';
let relay = false;
let classes = [];                 // ClassItem of /api/v1/classes
const info = new Map();           // class name -> { checkedAt, result }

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

function message(text) {
  $('message').textContent = text || '';
  $('message').hidden = !text;
}

function askKey(reason) {
  stop();
  message(reason);
  $('keyform').hidden = false;
  $('key').focus();
}

// Clock time of this device, for notes made here (not competition times).
function deviceClock(d, sep = '.') {
  const p = (n) => String(n).padStart(2, '0');
  return p(d.getHours()) + sep + p(d.getMinutes()) + sep + p(d.getSeconds());
}

function msOf(iso) {
  const t = iso ? Date.parse(iso) : NaN;
  return isNaN(t) ? null : t;
}

// ------------------------------------------------------- "given" marks
// Kept per competition in localStorage of this browser only.
function givenKey() { return 'tulospalvelu.awards.given.' + competitionId; }
function givenSet() {
  try { return new Set(JSON.parse(localStorage.getItem(givenKey()) || '[]')); } catch (e) { return new Set(); }
}
function setGiven(name, on) {
  const s = givenSet();
  if (on) s.add(name); else s.delete(name);
  try { localStorage.setItem(givenKey(), JSON.stringify([...s])); } catch (e) { /* storage blocked */ }
}

// ------------------------------------------------------------ the rule
// Top n of a class is known when
//  - nobody is left in the race (then also with fewer than n results); or
//  - at least n results are ranked at the finish, and nobody who is still
//    in the race (started, no result, no dnf/dsq/dns) or has not started
//    yet can reach the n-th time: their running time at the server time is
//    already longer than the n-th result.
// The running time rule needs the result to be the time from the
// competitor's own start, so it is not used in a relay (team time over the
// legs) or a pursuit start; there only "nobody left" counts. Neither is it
// used when a running time is over MAX_RUNNING_MS.
// finish: standings at the finish with dnf, dsq and dns rows; start: the
// start list (individual competition only). A registered competitor who
// has no result and is not on the start list keeps every top open.
function judge(cls, finish, start) {
  const ranked = finish.rows.filter(r => r.rank != null && r.time_ms != null);
  const left = Math.max(0, (cls.entries || 0) - finish.rows.length);
  const tops = {};
  let open = [], unlisted = 0;
  if (start) {
    const done = new Set(finish.rows.map(r => r.bib));
    const now = msOf(start.generated) || msOf(finish.generated) || Date.now();
    for (const r of start.rows) {
      if (done.has(r.bib) || ENDED.indexOf((r.status_code || '-').toUpperCase()) >= 0) continue;
      const s = msOf(r.start_time);
      open.push({ bib: r.bib, running: s != null && s <= now ? now - s : null });
    }
    unlisted = Math.max(0, left - open.length);
  } else {
    open = new Array(left).fill({ running: null });
  }
  const badClock = open.some(o => o.running != null && o.running > MAX_RUNNING_MS);
  const timeRule = !!start && cls.start_type !== 'pursuit' && !badClock;
  for (const n of TOPS) {
    if (unlisted > 0) {
      tops[n] = { ready: false, why: unlisted + ' ilmoittautunutta ei ole lähtölistalla' };
    } else if (open.length === 0) {
      tops[n] = { ready: true, why: ranked.length < n ? 'kaikki maalissa, tuloksia ' + ranked.length : 'kaikki maalissa' };
    } else if (ranked.length < n) {
      tops[n] = { ready: false, why: 'tuloksia ' + ranked.length + ' / ' + n };
    } else if (!timeRule) {
      tops[n] = { ready: false, why: open.length + ' vielä radalla' +
        (badClock ? ' (lähtöajat eivät ole tältä päivältä)' : '') };
    } else {
      const limit = ranked[n - 1].time_ms;
      const notStarted = open.filter(o => o.running == null).length;
      const canReach = open.filter(o => o.running != null && o.running <= limit).length;
      if (notStarted + canReach === 0) {
        tops[n] = { ready: true, why: open.length + ' radalla, ei voi enää yltää' };
      } else {
        const parts = [];
        if (canReach) parts.push(canReach + ' radalla voi vielä yltää');
        if (notStarted) parts.push(notStarted + ' ei ole vielä lähtenyt');
        tops[n] = { ready: false, why: parts.join(', ') };
      }
    }
  }
  return { tops, finished: ranked.length, open: open.length + unlisted, settled: open.length + unlisted === 0 };
}

// --------------------------------------------------------------- view
function resultsUrl(cls) {
  return '/api/v1/results/classes/' + encodeURIComponent(cls.name) + '.html';
}

function cell(text, cls) {
  const td = document.createElement('td');
  if (text != null) td.textContent = text;
  if (cls) td.className = cls;
  return td;
}

function topCell(t) {
  const td = cell(null, t ? (t.ready ? 'ready' : 'wait') : '');
  const a = document.createElement('span');
  a.className = 'state';
  a.textContent = !t ? String.fromCharCode(8211) : t.ready ? 'Selvillä' : 'Ei vielä';
  td.append(a);
  if (t && t.why) {
    const w = document.createElement('span');
    w.className = 'why';
    w.textContent = t.why;
    td.append(w);
  }
  return td;
}

function render() {
  const given = givenSet();
  const onlyReady = $('only-ready').checked;
  const hideDone = $('hide-done').checked;
  const rows = [];
  for (const cls of classes) {
    const i = info.get(cls.name);
    const r = i && i.result;
    if (onlyReady && !(r && r.tops && r.tops[3].ready)) continue;
    if (hideDone && given.has(cls.name)) continue;
    const tr = document.createElement('tr');
    tr.dataset.class = cls.name;
    const name = cell(null, 'cls');
    if (cls.hidden_results) {
      name.textContent = cls.name;
    } else {
      const a = document.createElement('a');
      a.href = resultsUrl(cls);
      a.target = '_blank';
      a.rel = 'noopener';
      a.textContent = cls.name;
      name.append(a);
    }
    if (r && r.tops) {
      const c = document.createElement('span');
      c.className = 'counts';
      c.textContent = 'maalissa ' + r.finished + DOT + 'radalla ' + r.open;
      name.append(c);
    }
    tr.append(name);
    if (cls.hidden_results) {
      tr.append(cell('Tulokset piilotettu', 'wait'), cell('', ''), cell('', 'num'), cell('', 'num'));
    } else if (r && r.error) {
      tr.append(cell(r.error, 'wait'), cell('', ''), cell('', 'num'), cell('', 'num'));
    } else {
      tr.append(topCell(r && r.tops && r.tops[3]), topCell(r && r.tops && r.tops[10]),
        cell(r && r.tops ? r.finished : '', 'num'), cell(r && r.tops ? r.open : '', 'num'));
    }
    const g = cell(null, 'given');
    const box = document.createElement('input');
    box.type = 'checkbox';
    box.checked = given.has(cls.name);
    box.setAttribute('aria-label', 'Palkinnot jaettu: ' + cls.name);
    box.addEventListener('change', () => { setGiven(cls.name, box.checked); render(); });
    g.append(box);
    tr.append(g);
    if (r && r.tops && r.tops[3].ready) tr.classList.add('top3');
    if (given.has(cls.name)) tr.classList.add('given');
    rows.push(tr);
  }
  $('classes').tBodies[0].replaceChildren(...rows);
  $('classes').hidden = false;
  $('tools').hidden = false;
}

// ------------------------------------------------------------ loading
async function loadCompetition() {
  const c = await api('/api/v1/competition');
  $('title').textContent = (c.name ? c.name + ': ' : '') + 'palkintojenjako';
  document.title = (c.name ? c.name + ' - ' : '') + 'palkintojenjako';
  relay = c.kind === 'relay';
  competitionId = [c.name || '', c.date || '', c.active_stage || 1].join('|');
  const parts = [];
  if (c.date) parts.push(c.date);
  parts.push(relay ? 'viesti' : 'henkilökilpailu');
  if (c.stages > 1) parts.push('vaihe ' + c.active_stage + ' / ' + c.stages);
  $('details').textContent = parts.join(DOT);
}

async function checkClass(cls) {
  const base = '/api/v1/classes/' + encodeURIComponent(cls.name) + '/standings';
  try {
    const finish = await api(base + '?point=finish&include=dnf,dsq,dns');
    const start = relay ? null : await api(base + '?point=start');
    info.set(cls.name, { checkedAt: Date.now(), result: judge(cls, finish, start) });
  } catch (e) {
    if (e.status === 401 || e.status === 403 || e.status === 429) throw e;
    info.set(cls.name, { checkedAt: Date.now(), result: { error: e.status === 404 ? 'Sarjaa ei löydy' : 'Ei saatu: ' + e.message } });
  }
}

// The classes to read now: not read yet, still changing (every POLL_MS) or
// everybody finished (every DONE_POLL_MS: a correction can still change it).
function due() {
  const now = Date.now();
  return classes.filter(c => {
    if (c.hidden_results || !c.entries) return false;
    const i = info.get(c.name);
    if (!i) return true;
    const wait = i.result && i.result.settled ? DONE_POLL_MS : POLL_MS;
    return now - i.checkedAt >= wait - 1000;
  });
}

let busy = false;

async function refresh() {
  if (busy) return;
  busy = true;
  try {
    await loadCompetition();
    classes = (await api('/api/v1/classes')).classes || [];
    const queue = due();
    render();
    const workers = [];
    for (let k = 0; k < PARALLEL; k++) {
      workers.push((async () => {
        while (queue.length) { await checkClass(queue.shift()); render(); }
      })());
    }
    await Promise.all(workers);
    render();
    message(classes.length ? '' : 'Kilpailussa ei ole sarjoja.');
    $('freshness').textContent = 'Päivitetty ' + deviceClock(new Date());
    $('forget').hidden = !key();
    schedule(POLL_MS);
  } catch (e) {
    if (e.status === 401) askKey(key() ? 'Avainta ei hyväksytty.' : 'Palvelin vaatii API-avaimen.');
    else if (e.status === 403) askKey('Tällä avaimella ei voi lukea tuloksia.');
    else if (e.status === 429) { message('Liian monta pyyntöä; odotetaan.'); schedule((e.retryAfter || 30) * 1000); }
    else if (e.status === 503) { message('Ajanotto-ohjelma ei ole valmis (' + (e.code || 'unavailable') + '). Yritetään uudelleen.'); schedule(POLL_MS); }
    else { message('Ei yhteyttä palvelimeen: ' + e.message + '. Yritetään uudelleen.'); schedule(POLL_MS); }
  } finally {
    busy = false;
  }
}

function schedule(ms) { stop(); timer = setTimeout(refresh, ms); }
function stop() { if (timer) clearTimeout(timer); timer = null; }

async function start() {
  try {
    const v = await api('/api/version');
    if (String(v.api_version || '').split('.')[0] !== API_MAJOR) {
      message('Tämä sovellus tukee rajapinnan versiota ' + API_MAJOR + ', palvelimella on ' + v.api_version + '.');
      return;
    }
  } catch (e) {
    if (e.status === 401) askKey(key() ? 'Avainta ei hyväksytty.' : 'Palvelin vaatii API-avaimen.');
    else if (e.status === 403) askKey('Tätä avainta ei voi käyttää tästä osoitteesta.');
    else if (e.status === 429) { message('Liian monta pyyntöä; odotetaan.'); timer = setTimeout(start, (e.retryAfter || 30) * 1000); }
    else { message('Ei yhteyttä palvelimeen: ' + e.message + '. Yritetään uudelleen.'); timer = setTimeout(start, POLL_MS); }
    return;
  }
  refresh();
}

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
  $('classes').hidden = true;
  $('tools').hidden = true;
  askKey('Avain poistettu.');
});

for (const id of ['only-ready', 'hide-done']) $(id).addEventListener('change', render);

document.addEventListener('visibilitychange', () => {
  if (document.visibilityState === 'visible' && $('keyform').hidden) refresh();
});

start();
