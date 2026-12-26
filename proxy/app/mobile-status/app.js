// mobile-status: competition basics and open / finished results per class
// (requirements V-PRX-24). Example application: plain JavaScript, relative
// API paths, key only in sessionStorage, version check, polling with
// freshness and Retry-After. See /developer/#apps.
'use strict';

const KEY = 'tulospalvelu.key';   // shared by the applications of this server
const API_MAJOR = '1';            // app.json "api": "v1"
const POLL_MS = 15000;
const DOT = ' ' + String.fromCharCode(183) + ' ';    // middle dot
const DASH = ' ' + String.fromCharCode(8211) + ' ';  // en dash

const $ = id => document.getElementById(id);
let timer = null;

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

// Clock time of an API time stamp as the competition shows it. The API writes
// local competition time with its offset (V-API-5), so the digits are taken
// from the string; converting to the browser's time zone would show another
// time on a device set to another zone (review of #126).
function apiClock(iso, withSeconds = true, sep = '.') {
  const m = /T(\d{2}):(\d{2})(?::(\d{2}))?/.exec(iso || '');
  if (!m) return '';
  return m[1] + sep + m[2] + (withSeconds ? sep + (m[3] || '00') : '');
}

function clockTime(iso) { return apiClock(iso, true, ':'); }

function showCompetition(c) {
  $('title').textContent = c.name || 'Competition status';
  document.title = (c.name ? c.name + ' - ' : '') + 'status';
  const parts = [];
  if (c.date) parts.push(c.date);
  if (c.sport) parts.push(c.sport.replace(/_/g, ' '));
  parts.push(c.kind === 'relay' ? 'relay' : 'individual');
  if (c.stages > 1) parts.push('stage ' + c.active_stage + ' / ' + c.stages);
  if (c.server_time) parts.push('server time ' + clockTime(c.server_time));
  $('details').textContent = parts.join(DOT);
}

function showStatus(s) {
  const tbody = $('classes').tBodies[0];
  const rows = [];
  // Rows without "leg": the class (in a relay, the teams).
  for (const r of s.by_class.filter(r => !r.leg)) {
    const finished = r.results + r.dnf + r.dsq;
    const tr = document.createElement('tr');
    for (const [text, cls] of [[r.class, ''], [r.open, 'num'], [finished, 'num']]) {
      const td = document.createElement('td');
      td.textContent = text;
      if (cls) td.className = cls;
      tr.append(td);
    }
    if (r.open === 0 && finished > 0) tr.className = 'done';
    rows.push(tr);
  }
  tbody.replaceChildren(...rows);
  $('total-open').textContent = s.totals.open;
  $('total-finished').textContent = s.totals.results + s.totals.dnf + s.totals.dsq;
  $('classes').hidden = false;
  const age = s.source && s.source.last_update_age_s;
  $('freshness').textContent = 'Updated ' + clockTime(s.generated) +
    (age != null && age > 60 ? DASH + 'data are ' + Math.round(age / 60) + ' min old' : '');
}

// The competition basics need the public role. An operations-only key may
// not read them (403); the counts are still shown without the basics.
async function loadCompetition() {
  try {
    showCompetition(await api('/api/v1/competition'));
  } catch (e) {
    if (e.status !== 403) throw e;
    $('title').textContent = 'Competition status';
    $('details').textContent = '';
  }
}

async function refresh() {
  try {
    await loadCompetition();
    showStatus(await api('/api/v1/status'));
    message('');
    $('forget').hidden = !key();
    schedule(POLL_MS);
  } catch (e) {
    if (e.status === 401) askKey(key() ? 'The key was not accepted.' : 'Enter an API key to see the counts.');
    else if (e.status === 403) askKey('This key may not read the status. A commentator or operations key is needed.');
    else if (e.status === 429) { message('Too many requests; waiting.'); schedule((e.retryAfter || 30) * 1000); }
    else if (e.status === 503) { message('The timing program is not ready (' + (e.code || 'unavailable') + '). Retrying.'); schedule(POLL_MS); }
    else { message('No connection to the server: ' + e.message + '. Retrying.'); schedule(POLL_MS); }
  }
}

function schedule(ms) { stop(); timer = setTimeout(refresh, ms); }
function stop() { if (timer) clearTimeout(timer); timer = null; }

async function start() {
  try {
    const v = await api('/api/version');
    if (String(v.api_version || '').split('.')[0] !== API_MAJOR) {
      message('This application supports API v' + API_MAJOR + ', the server has ' + v.api_version + '.');
      return;
    }
  } catch (e) {
    // docs.public = "no": even the version needs a valid key.
    if (e.status === 401) askKey(key() ? 'The key was not accepted.' : 'Enter an API key to use this application.');
    else if (e.status === 403) askKey('This key may not be used from this address.');
    else if (e.status === 429) { message('Too many requests; waiting.'); timer = setTimeout(start, (e.retryAfter || 30) * 1000); }
    else { message('No connection to the server: ' + e.message + '. Retrying.'); timer = setTimeout(start, POLL_MS); }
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
  askKey('Key removed.');
});

document.addEventListener('visibilitychange', () => {
  // Back on the screen: refresh at once, unless waiting for a key.
  if (document.visibilityState === 'visible' && $('keyform').hidden) refresh();
});

start();
