// Developer guide: lists the REST operations and WebSocket messages of the
// running program from its own descriptions (V-PRX-19 c). No libraries.
'use strict';

const KEY = 'tulospalvelu.key';   // same sessionStorage key as the applications

function el(tag, attrs, ...children) {
  const e = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs || {})) {
    if (k === 'class') e.className = v; else e.setAttribute(k, v);
  }
  for (const c of children) e.append(c instanceof Node ? c : document.createTextNode(String(c)));
  return e;
}

async function getJson(path) {
  const headers = {};
  const key = sessionStorage.getItem(KEY);
  if (key) headers['Authorization'] = 'Bearer ' + key;
  const res = await fetch(path, { headers });
  if (!res.ok) {
    let msg = res.status + ' ' + res.statusText;
    try { const b = await res.json(); if (b.message) msg += ': ' + b.message; } catch (e) { /* not JSON */ }
    const err = new Error(msg);
    err.status = res.status;
    throw err;
  }
  return res.json();
}

function deref(doc, node) {
  for (let i = 0; node && node.$ref && i < 10; i++) {
    node = node.$ref.slice(2).split('/').reduce((n, p) => n && n[p.replace(/~1/g, '/').replace(/~0/g, '~')], doc);
  }
  return node || {};
}

function rolesText(roles) {
  return roles && roles.length ? roles.join(', ') : 'open (no key needed)';
}

function keyForm(target, reason) {
  const input = el('input', { type: 'password', autocomplete: 'off', placeholder: 'API key' });
  const form = el('form', { class: 'keyform' },
    el('p', {}, reason + ' The descriptions need an API key on this server (docs.public = no).'),
    input, el('button', { type: 'submit' }, 'Use key'));
  form.addEventListener('submit', ev => {
    ev.preventDefault();
    if (input.value) sessionStorage.setItem(KEY, input.value.trim());
    location.reload();
  });
  target.replaceChildren(form);
}

function showError(target, err) {
  if (err.status === 401 || err.status === 403) keyForm(target, err.message + '.');
  else target.replaceChildren(el('p', { class: 'warn' }, 'Not available: ' + err.message));
}

function renderRest(doc) {
  const target = document.getElementById('rest-list');
  const tags = new Map((doc.tags || []).map(t => [t.name, t.description || '']));
  const groups = new Map();
  for (const [path, item] of Object.entries(doc.paths || {})) {
    for (const [method, op] of Object.entries(item)) {
      if (!['get', 'put', 'post', 'delete', 'patch'].includes(method)) continue;
      const tag = (op.tags && op.tags[0]) || 'other';
      if (!groups.has(tag)) groups.set(tag, []);
      groups.get(tag).push({ path, method, op });
    }
  }
  const out = [];
  for (const [tag, ops] of groups) {
    out.push(el('h3', {}, tag));
    if (tags.get(tag)) out.push(el('p', { class: 'muted' }, tags.get(tag)));
    const body = el('tbody');
    for (const { path, method, op } of ops) {
      const params = (op.parameters || []).map(p => deref(doc, p))
        .filter(p => p.in === 'query').map(p => p.name);
      const desc = el('td', {}, op.summary || '');
      if (op.description) desc.append(el('div', { class: 'muted' }, op.description));
      if (params.length) desc.append(el('div', { class: 'muted' }, 'Query: ' + params.join(', ')));
      const errors = Object.keys(op.responses || {}).filter(c => /^[45]/.test(c));
      if (errors.length) desc.append(el('div', { class: 'muted' }, 'Errors: ' + errors.join(', ')));
      body.append(el('tr', {},
        el('td', {}, el('code', {}, method.toUpperCase())),
        el('td', {}, el('code', {}, path)),
        desc,
        el('td', {}, rolesText(op['x-roles']) + (op['x-feature'] ? ` (feature ${op['x-feature']})` : ''))));
    }
    out.push(el('table', { class: 'ops' },
      el('thead', {}, el('tr', {}, el('th', {}, 'Method'), el('th', {}, 'Path'), el('th', {}, 'Description'), el('th', {}, 'Roles'))),
      body));
  }
  target.replaceChildren(...out);
}

function renderWs(doc) {
  const target = document.getElementById('ws-list');
  const out = [];
  for (const ch of Object.values(doc.channels || {})) {
    out.push(el('p', {}, 'Address: ', el('code', {}, ch.address || '')));
    if (ch.description) out.push(el('p', { class: 'muted' }, ch.description));
  }
  const body = el('tbody');
  for (const [id, op] of Object.entries(doc.operations || {})) {
    const dir = op.action === 'send' ? 'server to client' : 'client to server';
    for (const ref of op.messages || []) {
      const msg = deref(doc, ref);
      const name = (ref.$ref || '').split('/').pop();
      body.append(el('tr', {},
        el('td', {}, el('code', {}, name)),
        el('td', {}, dir),
        el('td', {}, msg.summary || msg.description || ''),
        el('td', {}, id)));
    }
  }
  out.push(el('table', { class: 'ops' },
    el('thead', {}, el('tr', {}, el('th', {}, 'Message'), el('th', {}, 'Direction'), el('th', {}, 'Description'), el('th', {}, 'Operation'))),
    body));
  target.replaceChildren(...out);
}

async function main() {
  const inst = document.getElementById('instance');
  try {
    const v = await getJson('/api/version');
    inst.textContent = `Running: ${v.application} ${v.app_version} (${v.domain}), API ${v.api_version}` +
      `, WebSocket ${v.features && v.features.websocket ? 'enabled' : 'not enabled'}` +
      `, data entry ${v.features && v.features.entry ? 'enabled' : 'not enabled'}.`;
  } catch (e) {
    inst.textContent = 'The program does not answer at /api/version (' + e.message + '). The guide below still applies.';
    inst.className = 'warn';
  }
  try { renderRest(await getJson('/api/v1/openapi.json')); }
  catch (e) { showError(document.getElementById('rest-list'), e); }
  try { renderWs(await getJson('/api/v1/asyncapi.json')); }
  catch (e) { showError(document.getElementById('ws-list'), e); }
}

main();
