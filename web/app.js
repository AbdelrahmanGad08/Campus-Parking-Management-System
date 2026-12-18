'use strict';
// The page talks to the backend only through /api/... and builds every piece of text with textContent,
// never innerHTML, so text typed by users cannot become markup.

const state = { token: sessionStorage.getItem('campusToken') || '', role: '', username: '', fullName: '' };
const $ = (selector) => document.querySelector(selector);

// ---------- small DOM helpers ----------
function el(tag, props, ...kids) {
  const node = document.createElement(tag);
  for (const [key, value] of Object.entries(props || {})) {
    if (key === 'class') node.className = value;
    else if (key === 'on') for (const [name, handler] of Object.entries(value)) node.addEventListener(name, handler);
    else if (value === true) node.setAttribute(key, '');
    else if (value !== false && value != null) node.setAttribute(key, value);
  }
  for (const kid of kids.flat(Infinity)) node.append(kid instanceof Node ? kid : document.createTextNode(String(kid)));
  return node;
}
// Small SVG builder (createElementNS only, no innerHTML): used for the parking scene on the welcome page.
function svg(tag, attrs, ...kids) {
  const node = document.createElementNS('http://www.w3.org/2000/svg', tag);
  for (const [key, value] of Object.entries(attrs || {})) node.setAttribute(key, value);
  for (const kid of kids) node.append(kid);
  return node;
}
function parkingScene() {
  const bay = (x) => svg('rect', { x, y: 32, width: 86, height: 66, rx: 4, class: 'bay' });
  const car = svg('g', { class: 'car' },
    svg('rect', { x: 137, y: 46, width: 76, height: 40, rx: 12, class: 'car-body' }),
    svg('rect', { x: 150, y: 52, width: 50, height: 16, rx: 6, class: 'car-glass' }),
    svg('circle', { cx: 154, cy: 87, r: 7, class: 'car-wheel' }),
    svg('circle', { cx: 196, cy: 87, r: 7, class: 'car-wheel' }),
    svg('path', { d: 'M154 82v10M149 87h10', class: 'car-spoke' }),      // spokes: they turn while the car moves, so you can see it driving
    svg('path', { d: 'M196 82v10M191 87h10', class: 'car-spoke car-spoke-2' }),
    svg('rect', { x: 205, y: 70, width: 8, height: 5, rx: 2, class: 'car-light' }));
  const free = svg('text', { x: 53, y: 76, class: 'bay-label', 'text-anchor': 'middle' }); free.textContent = 'P';
  const free2 = svg('text', { x: 297, y: 76, class: 'bay-label', 'text-anchor': 'middle' }); free2.textContent = 'P';
  const root = svg('svg', { viewBox: '0 0 350 112', class: 'scene', role: 'img', 'aria-label': 'A car pulling into a parking bay' },
    svg('rect', { x: 0, y: 24, width: 350, height: 82, rx: 10, class: 'asphalt' }),
    bay(10), bay(132), bay(254), free, free2, car);
  return root;
}
const clear = (node) => { while (node.firstChild) node.removeChild(node.firstChild); };

// Small line icons (24x24), drawn with createElementNS. They only decorate; the text next to them says the same thing.
const ICONS = {
  user: 'M12 12a4 4 0 1 0 0-8 4 4 0 0 0 0 8ZM5 20a7 7 0 0 1 14 0',
  permit: 'M6 3h9l4 4v14H6zM14 3v5h5M9 13h6M9 17h6',
  qr: 'M4 4h6v6H4zM14 4h6v6h-6zM4 14h6v6H4zM14 14h2v2h-2zM18 14h2v6h-4M14 18h2v2',
  parking: 'M7 21V4h6a4.5 4.5 0 0 1 0 9H7',
  receipt: 'M6 3h12v18l-3-2-3 2-3-2-3 2zM9 8h6M9 12h6',
  inbox: 'M4 13l2-8h12l2 8M4 13v6h16v-6M4 13h5l1 2h4l1-2h5',
  users: 'M9 11a3 3 0 1 0 0-6 3 3 0 0 0 0 6ZM3 20a6 6 0 0 1 12 0M16 5a3 3 0 0 1 0 6M18 20a6 6 0 0 0-3-5',
  pin: 'M12 21s-7-6-7-11a7 7 0 0 1 14 0c0 5-7 11-7 11ZM12 12a2 2 0 1 0 0-4 2 2 0 0 0 0 4Z',
  announce: 'M4 10v4h3l6 4V6L7 10zM16 9a4 4 0 0 1 0 6',
  shield: 'M12 3l7 3v5c0 5-3 8-7 10-4-2-7-5-7-10V6z',
  log: 'M5 4h14v16H5zM8 9h8M8 13h8M8 17h5',
  gate: 'M3 20V9l9-5 9 5v11M8 20v-7h8v7',
  visitors: 'M12 11a3 3 0 1 0 0-6 3 3 0 0 0 0 6ZM5 20a7 7 0 0 1 14 0M2 12h2M20 12h2',
  warn: 'M12 4l9 16H3zM12 10v4M12 17v.5',
  camera: 'M4 8h4l2-2h4l2 2h4v11H4zM12 17a3.5 3.5 0 1 0 0-7 3.5 3.5 0 0 0 0 7Z',
  check: 'M5 12.5l4.5 4.5L19 7.5',
  cross: 'M6 6l12 12M18 6L6 18',
  car: 'M4 16v-3l2-5h12l2 5v3zM4 16v3M20 16v3M7 13h.01M17 13h.01',
  clock: 'M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18ZM12 7v5l3 2',
  empty: 'M4 7h16v12H4zM4 7l3-3h10l3 3M9 12h6',
  sun: 'M12 16a4 4 0 1 0 0-8 4 4 0 0 0 0 8ZM12 2v2M12 20v2M4.9 4.9l1.4 1.4M17.7 17.7l1.4 1.4M2 12h2M20 12h2M4.9 19.1l1.4-1.4M17.7 6.3l1.4-1.4',
  moon: 'M20 14.5A8 8 0 0 1 9.5 4 8 8 0 1 0 20 14.5Z',
};
function icon(name, size) {
  const node = svg('svg', { viewBox: '0 0 24 24', width: size || 18, height: size || 18, fill: 'none', stroke: 'currentColor', 'stroke-width': 2, 'stroke-linecap': 'round', 'stroke-linejoin': 'round', 'aria-hidden': 'true', class: 'icon' },
    svg('path', { d: ICONS[name] || ICONS.empty }));
  return node;
}
const TAB_ICONS = { 'My account': 'user', Permit: 'permit', 'Gate QR': 'qr', Parking: 'parking', Fines: 'receipt', Pending: 'inbox', Drivers: 'users', Zones: 'pin',
  Announce: 'announce', Guests: 'shield', 'Audit log': 'log', Gate: 'gate', Visitors: 'visitors', Violations: 'warn', Cameras: 'camera' };

// Short pop-ups for what just happened; they hide by themselves. Nothing piles up on the page.
function log(text, kind) {
  const box = $('#toasts');
  for (const same of box.children) if (same.textContent === text) return;        // the same message twice in a row says nothing new
  const dismiss = () => { if (toast.parentNode) toast.parentNode.removeChild(toast); };
  const toast = el('p', { class: 'toast ' + (kind || ''), title: 'Click to hide', on: { click: dismiss } }, text);
  box.append(toast);
  while (box.children.length > 4) box.removeChild(box.firstChild);
  setTimeout(dismiss, Math.min(15000, 4000 + text.length * 50));      // longer text stays longer; a click hides it at once
}
const clearToasts = () => clear($('#toasts'));

// ---- QR encoder begin ----
// A small QR Code generator (byte mode, error correction M, versions 1 to 5, so up to 84 characters).
// It follows ISO/IEC 18004 and returns the modules as an array of rows of true/false.
// tests/automated/web/qr_check.sh decodes what it draws with OpenCV to prove the codes can be scanned.
function qrMatrix(text) {
  const bytes = [...new TextEncoder().encode(text)];
  // per version: [data codewords, EC codewords per block, blocks, alignment centre (0 = none)]
  const SPEC = [null, [16, 10, 1, 0], [28, 16, 1, 18], [44, 26, 1, 22], [64, 18, 2, 26], [86, 24, 2, 30]];
  let version = 1;
  while (version < 5 && bytes.length > SPEC[version][0] - 2) version += 1;
  if (bytes.length > SPEC[version][0] - 2) throw new Error('text too long for this QR encoder');
  const [dataWords, ecWords, blocks, align] = SPEC[version];
  const size = 17 + 4 * version;

  // 1. the bit stream: mode 0100 (bytes), length, data, terminator, padding
  const bits = [];
  const put = (value, count) => { for (let i = count - 1; i >= 0; i--) bits.push((value >>> i) & 1); };
  put(4, 4); put(bytes.length, 8); bytes.forEach((b) => put(b, 8));
  put(0, Math.min(4, dataWords * 8 - bits.length));
  while (bits.length % 8) bits.push(0);
  const data = [];
  for (let i = 0; i < bits.length; i += 8) data.push(parseInt(bits.slice(i, i + 8).join(''), 2));
  for (let pad = 0xec; data.length < dataWords; pad ^= 0xec ^ 0x11) data.push(pad);

  // 2. Reed-Solomon error correction over GF(256)
  const exp = new Array(512), log = new Array(256);
  for (let i = 0, x = 1; i < 255; i++) { exp[i] = x; log[x] = i; x <<= 1; if (x & 256) x ^= 0x11d; }
  for (let i = 255; i < 512; i++) exp[i] = exp[i - 255];
  const mul = (a, b) => (a && b ? exp[log[a] + log[b]] : 0);
  let gen = [1];
  for (let i = 0; i < ecWords; i++) {
    const next = new Array(gen.length + 1).fill(0);
    gen.forEach((c, j) => { next[j] ^= c; next[j + 1] ^= mul(c, exp[i]); });
    gen = next;
  }
  const perBlock = dataWords / blocks, dataBlocks = [], ecBlocks = [];
  for (let b = 0; b < blocks; b++) {
    const chunk = data.slice(b * perBlock, (b + 1) * perBlock), rest = chunk.concat(new Array(ecWords).fill(0));
    for (let i = 0; i < chunk.length; i++) { const f = rest[i]; if (f) gen.forEach((c, j) => { rest[i + j] ^= mul(c, f); }); }
    dataBlocks.push(chunk); ecBlocks.push(rest.slice(chunk.length));
  }
  const codewords = [];
  for (let i = 0; i < perBlock; i++) dataBlocks.forEach((blk) => codewords.push(blk[i]));
  for (let i = 0; i < ecWords; i++) ecBlocks.forEach((blk) => codewords.push(blk[i]));

  // 3. the fixed parts of the picture: three finder squares, timing lines, one alignment square
  const grid = Array.from({ length: size }, () => new Array(size).fill(false));
  const fixed = Array.from({ length: size }, () => new Array(size).fill(false));
  const set = (x, y, dark) => { if (x >= 0 && y >= 0 && x < size && y < size) { grid[y][x] = dark; fixed[y][x] = true; } };
  for (const [cx, cy] of [[3, 3], [size - 4, 3], [3, size - 4]])
    for (let dy = -4; dy <= 4; dy++) for (let dx = -4; dx <= 4; dx++) { const d = Math.max(Math.abs(dx), Math.abs(dy)); set(cx + dx, cy + dy, d !== 2 && d !== 4); }
  for (let i = 8; i < size - 8; i++) { set(i, 6, i % 2 === 0); set(6, i, i % 2 === 0); }
  if (align) for (let dy = -2; dy <= 2; dy++) for (let dx = -2; dx <= 2; dx++) set(align + dx, align + dy, Math.max(Math.abs(dx), Math.abs(dy)) !== 1);
  const formatBits = (mask) => {            // level M is 00, then the mask number, then 10 BCH check bits
    let rem = mask;
    for (let i = 0; i < 10; i++) rem = (rem << 1) ^ ((rem >>> 9) * 0x537);
    return ((mask << 10) | rem) ^ 0x5412;
  };
  const drawFormat = (mask) => {
    const f = formatBits(mask), bit = (i) => ((f >>> i) & 1) === 1;
    for (let i = 0; i <= 5; i++) set(8, i, bit(i));
    set(8, 7, bit(6)); set(8, 8, bit(7)); set(7, 8, bit(8));
    for (let i = 9; i < 15; i++) set(14 - i, 8, bit(i));
    for (let i = 0; i < 8; i++) set(size - 1 - i, 8, bit(i));
    for (let i = 8; i < 15; i++) set(8, size - 15 + i, bit(i));
    set(8, size - 8, true);
  };
  drawFormat(0);                             // marks the format areas as fixed

  // 4. the data, in a zigzag from the bottom right, two columns at a time
  let n = 0;
  for (let right = size - 1; right >= 1; right -= 2) {
    if (right === 6) right = 5;
    for (let vert = 0; vert < size; vert++) for (let j = 0; j < 2; j++) {
      const x = right - j, y = ((right + 1) & 2) === 0 ? size - 1 - vert : vert;
      if (!fixed[y][x] && n < codewords.length * 8) { grid[y][x] = ((codewords[n >> 3] >>> (7 - (n & 7))) & 1) === 1; n += 1; }
    }
  }

  // 5. try the 8 masks, keep the one with the lowest penalty
  const masks = [(x, y) => (x + y) % 2 === 0, (x, y) => y % 2 === 0, (x) => x % 3 === 0, (x, y) => (x + y) % 3 === 0,
    (x, y) => (Math.floor(x / 3) + Math.floor(y / 2)) % 2 === 0, (x, y) => ((x * y) % 2) + ((x * y) % 3) === 0,
    (x, y) => (((x * y) % 2) + ((x * y) % 3)) % 2 === 0, (x, y) => ((((x + y) % 2) + ((x * y) % 3)) % 2) === 0];
  const penalty = (m) => {
    let score = 0, dark = 0;
    const lines = [];
    for (let a = 0; a < size; a++) { lines.push(m[a]); lines.push(m.map((row) => row[a])); }
    for (const line of lines) {
      let run = 1;
      for (let i = 1; i <= size; i++) {
        if (i < size && line[i] === line[i - 1]) run += 1; else { if (run >= 5) score += run - 2; run = 1; }
      }
      const s = line.map((v) => (v ? '1' : '0')).join('');
      for (const pattern of ['10111010000', '00001011101']) for (let at = s.indexOf(pattern); at >= 0; at = s.indexOf(pattern, at + 1)) score += 40;
    }
    for (let y = 0; y < size - 1; y++) for (let x = 0; x < size - 1; x++) if (m[y][x] === m[y][x + 1] && m[y][x] === m[y + 1][x] && m[y][x] === m[y + 1][x + 1]) score += 3;
    for (const row of m) for (const v of row) if (v) dark += 1;
    return score + 10 * Math.floor(Math.abs(dark * 20 - size * size * 10) / (size * size));
  };
  let best = null, bestScore = Infinity, bestMask = 0;
  masks.forEach((test, mask) => {
    const m = grid.map((row, y) => row.map((v, x) => (fixed[y][x] ? v : v !== test(x, y))));
    const s = penalty(m);
    if (s < bestScore) { best = m; bestScore = s; bestMask = mask; }
  });
  for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) grid[y][x] = best[y][x];
  drawFormat(bestMask);
  return grid;
}
// ---- QR encoder end ----

// ---------- the API ----------
let busy = 0;                                                       // requests in flight: a thin bar at the top shows that something is loading
const busyChange = (by) => { busy += by; document.body.classList.toggle('busy', busy > 0); };
async function api(method, path, body, quiet) {
  busyChange(1);
  try { return await apiCall(method, path, body, quiet); } finally { busyChange(-1); }
}
async function apiCall(method, path, body, quiet) {
  const headers = {};
  if (state.token) headers.Authorization = 'Bearer ' + state.token;
  if (body !== undefined) headers['Content-Type'] = 'application/json';
  let response;
  try {
    response = await fetch(path, { method, headers, body: body === undefined ? undefined : JSON.stringify(body) });
  } catch (error) {
    log('Cannot reach the server.', 'err');
    return { ok: false, data: null, errors: ['Cannot reach the server. Is it running?'] };
  }
  let json = {};
  try { json = await response.json(); } catch (error) { json = { ok: false, error: 'The server sent something unreadable.' }; }
  if (response.status === 401 && state.token) { endSession('Your session ended. Please log in again.'); return { ok: false, data: null, errors: [] }; }
  const lines = (json.messages || []).filter((line) => !line.startsWith('==') && line !== 'none');
  const problems = [...(json.errors || []), ...(json.error ? [json.error] : []), ...(json.warning ? [json.warning] : [])];
  if (!quiet) {
    if (lines.length) log(lines.join('\n'));
    if (problems.length) log(problems.join('\n'), 'err');
    if (json.ok && !lines.length && method !== 'GET') log('Done.', 'ok');
  }
  return { ok: json.ok === true, data: json.data, errors: problems };
}

// Keeps a part of the page current without a refresh: runs `refresh` every few seconds while `node` is still on the page.
// It skips a round while the previous one is running or the browser tab is hidden, and stops by itself when the node is gone.
function live(node, refresh, ms = 3000) {
  let running = false;
  const timer = setInterval(async () => {
    if (!node.isConnected) { clearInterval(timer); return; }
    if (running || document.hidden || !state.token) return;
    running = true;
    try { await refresh(); } finally { running = false; }
  }, ms);
}

// A form built from a list of fields; the button is disabled while the request runs.
function form(fields, label, onSubmit) {
  const inputs = {};
  const rows = fields.map((field) => {
    const control = field.options
      ? el('select', { name: field.name, id: 'f-' + field.name }, field.options.map((o) => el('option', { value: o }, o)))
      : el('input', { name: field.name, id: 'f-' + field.name, type: field.type || 'text', autocomplete: field.type === 'password' ? 'current-password' : 'off', required: field.required !== false, placeholder: field.hint || '' });
    if (field.value) control.value = field.value;
    inputs[field.name] = control;
    return el('label', { for: 'f-' + field.name }, field.label, control);
  });
  const button = el('button', { type: 'submit' }, label);
  const note = el('p', { class: 'form-note', role: 'alert', hidden: true });
  const node = el('form', { on: { submit: async (event) => {
    event.preventDefault();
    node.say('');
    const values = {};
    for (const field of fields) {
      const raw = inputs[field.name].value;
      values[field.name] = field.number ? (raw === '' ? 0 : Number(raw)) : raw;
    }
    button.disabled = true;
    try { await onSubmit(values, node); } finally { button.disabled = false; }
  } } }, rows, note, button);
  node.say = (text) => { note.textContent = text; note.hidden = !text; };   // a message shown right in the form
  return node;
}

function card(title, ...content) { return el('section', { class: 'card' }, el('h2', {}, title), content); }
function badge(status) { return el('span', { class: 'badge ' + status }, status); }
// Important words (a status, an amount, a date) are set in bold so they are found first.
const key = (text) => el('strong', { class: 'key' }, text);
function empty(text, hint) {
  return el('div', { class: 'empty' }, icon('empty', 28), el('p', { class: 'empty-title' }, text || 'Nothing here yet.'), hint ? el('p', { class: 'muted' }, hint) : '');
}
// A table scrolls sideways inside its card on a narrow screen instead of pushing the whole page wider.
function table(headers, rows, emptyText, emptyHint) {
  if (!rows.length) return empty(emptyText, emptyHint);
  // On a phone a table with column names turns into a stack of small cards: each cell shows its column name (from data-label).
  return el('div', { class: 'table-wrap' }, el('table', { class: headers.some(Boolean) ? 'stack' : '' }, el('thead', {}, el('tr', {}, headers.map((h) => el('th', {}, h)))),
    el('tbody', {}, rows.map((row) => el('tr', {}, row.map((cell, i) => el('td', { 'data-label': headers[i] || false }, cell)))))));
}
// A row of big numbers at the top of a page: what needs attention first.
function stats(items) {
  return el('div', { class: 'stats' }, items.map(([label, value, tone, iconName]) => el('div', { class: 'stat ' + (tone || '') },
    el('span', { class: 'stat-icon' }, icon(iconName || 'check', 20)), el('span', { class: 'stat-value' }, String(value)), el('span', { class: 'stat-label' }, label))));
}
// A coloured answer at the top of a guard result: clear at a glance, before the details are read.
function verdict(ok, title, detail) {
  return el('div', { class: 'verdict ' + (ok ? 'ok' : 'bad'), role: 'status' }, icon(ok ? 'check' : 'cross', 22), el('div', {}, el('strong', {}, title), detail ? el('span', {}, detail) : ''));
}
function action(label, handler) { return el('button', { class: 'small', type: 'button', on: { click: handler } }, label); }

// ---------- session ----------
function endSession(message) {
  state.token = ''; state.role = ''; permitMode = null;
  sessionStorage.removeItem('campusToken');
  authView = 'welcome';
  authNotice = message || '';
  clearToasts();
  stopBell();
  renderShell();
}

async function logout() {
  await api('POST', '/api/logout');
  endSession('You are logged out.');
}

async function refreshCampusBar() {
  const result = await apiCall('GET', '/api/campus', undefined, true);
  const bar = $('#campusBar');
  if (!result.ok) { clear(bar); return; }
  bar.hidden = false;
  bar.replaceChildren(el('span', {}, 'Free slots on campus: ', el('strong', {}, `${result.data.freeSlots} of ${result.data.capacity}`)),
    ...result.data.zones.map((zone) => el('span', {}, `${zone.name} (${zone.category.toLowerCase()}): ${zone.free}/${zone.capacity} free`)));
}

// ---------- notifications: a bell with a red number, for every role ----------
const bell = { timer: null, barTimer: null, open: false };
function setBadge(count) {
  const badgeNode = $('#bellBadge');
  badgeNode.textContent = count > 99 ? '99+' : String(count);
  badgeNode.hidden = count === 0;
  $('#bellButton').setAttribute('aria-label', count ? `Notifications, ${count} new` : 'Notifications');
}
function closeBell() {
  bell.open = false;
  $('#notifyPanel').hidden = true;
  $('#bellButton').setAttribute('aria-expanded', 'false');
}
// Reads the list; when the panel is open the new items are shown and marked as read at once.
async function loadBell() {
  if (!state.token) return;
  const result = await api('GET', '/api/notifications', undefined, true);
  if (!result.ok || !result.data) return;
  const { unread, notifications } = result.data;
  if (!bell.open) { setBadge(unread); return; }
  const list = $('#notifyList');
  clear(list);
  if (!notifications.length) list.append(el('li', { class: 'muted' }, 'No notifications yet.'));
  for (const n of notifications) list.append(el('li', { class: n.read ? '' : 'unread' }, el('span', { class: 'when' }, n.sentAt), n.message));
  if (unread > 0) { await api('POST', '/api/notifications/read', undefined, true); }
  setBadge(0);
}
async function toggleBell() {
  if (bell.open) { closeBell(); return; }
  bell.open = true;
  $('#notifyPanel').hidden = false;
  $('#bellButton').setAttribute('aria-expanded', 'true');
  await loadBell();
}
function startBell() {
  if (bell.timer) return;
  loadBell();
  bell.timer = setInterval(loadBell, 4000);          // new messages from other people appear within a few seconds
  bell.barTimer = setInterval(() => { if (!document.hidden) refreshCampusBar(); }, 3000);          // the free-slot numbers in the bar follow the cameras
}
function stopBell() {
  if (bell.timer) clearInterval(bell.timer);
  if (bell.barTimer) clearInterval(bell.barTimer);
  bell.timer = null;
  bell.barTimer = null;
  closeBell();
  setBadge(0);
}

// ---------- screens ----------
function renderShell() {
  const signedIn = Boolean(state.token);
  $('#who').hidden = !signedIn;
  $('#tabs').hidden = !signedIn;
  $('#campusBar').hidden = !signedIn;
  clear($('#main'));
  clear($('#tabs'));
  if (!signedIn) { stopBell(); renderLogin(); return; }
  startBell();
  $('#whoText').textContent = `${state.fullName} (${state.role})`;
  $('#avatar').textContent = state.fullName.split(/\s+/).filter(Boolean).slice(0, 2).map((w) => w[0].toUpperCase()).join('') || '?';
  const tabs = tabsFor(state.role);
  const names = Object.keys(tabs);
  for (const name of names) {
    $('#tabs').append(el('button', { type: 'button', on: { click: () => openTab(tabs, name) } }, icon(TAB_ICONS[name] || 'empty', 17), name));
  }
  openTab(tabs, names[0]);
}

async function openTab(tabs, name) {
  for (const button of $('#tabs').children) {
    const on = button.textContent === name;
    button.setAttribute('aria-current', String(on));
    if (on && button.scrollIntoView) button.scrollIntoView({ block: 'nearest', inline: 'center' });       // a long row of tabs scrolls to the open one
  }
  const main = $('#main');
  clear(main);
  refreshCampusBar();
  await tabs[name](main);
}

const showTab = (name) => openTab(tabsFor(state.role), name);          // reload one tab after an action

// ---------- signed-out screens: welcome -> log in, or create account -> what you need -> form ----------
let authView = 'welcome';          // 'welcome' | 'login' | 'need' | 'register'
let authNotice = '';               // one line shown once on the next signed-out screen
function showAuth(view, notice) { authView = view; authNotice = notice || ''; renderShell(); }
function takeNotice() { const text = authNotice; authNotice = ''; return text ? [el('p', { class: 'notice' }, text)] : []; }

function backButton(target) {
  return el('button', { type: 'button', class: 'link', on: { click: () => showAuth(target) } }, 'Back');
}

function renderLogin() {
  const main = $('#main');
  if (authView === 'login') return main.append(el('div', { class: 'auth' }, backButton('welcome'), loginCard()));
  if (authView === 'need') return main.append(el('div', { class: 'auth' }, backButton('welcome'), requirementsCard()));
  if (authView === 'register') return main.append(el('div', { class: 'auth' }, backButton('need'), registerCard()));
  main.append(el('div', { class: 'logo-row' }, el('img', { src: 'logo.png', alt: 'Cairo University', class: 'uni-logo' })), welcomeCard());
}

function welcomeCard() {
  return el('section', { class: 'card welcome' },
    takeNotice(),
    parkingScene(),
    el('h2', {}, 'Hello, welcome to Cairo University Campus Parking'),
    el('p', { class: 'muted' }, 'Park on campus with your university account.'),
    el('div', { class: 'choices' },
      el('button', { type: 'button', on: { click: () => showAuth('login') } }, 'Log in'),
      el('button', { type: 'button', class: 'ghost', on: { click: () => showAuth('need') } }, 'Create account')));
}

function loginCard() {
  return card('Log in', takeNotice(),
    form([{ name: 'username', label: 'Username' }, { name: 'password', label: 'Password', type: 'password' }], 'Log in', async (v, node) => {
      const result = await api('POST', '/api/login', v, true);
      if (!result.ok || !result.data || !result.data.token) { node.say(result.errors.join(' ') || 'Wrong username or password.'); return; }
      clearToasts();
      Object.assign(state, { token: result.data.token, role: result.data.role, username: result.data.username, fullName: result.data.fullName });
      sessionStorage.setItem('campusToken', state.token);
      authView = 'welcome';
      renderShell();
    }),
    el('p', { class: 'muted' }, 'Staff accounts are created by the system. New driver? ',
      el('button', { type: 'button', class: 'link', on: { click: () => showAuth('need') } }, 'Create an account')));
}

function requirementsCard() {
  const need = [
    'Your university ID, and your name exactly as it is on the university list',
    'Your phone number',
    'Professors also need their national ID and department',
  ];
  return card('Before you apply',
    el('p', { class: 'muted' }, 'Have these ready. Applying takes about a minute.'),
    el('ul', { class: 'checklist' }, need.map((item) => el('li', {}, item))),
    el('p', { class: 'muted' }, 'You add your car later, when you ask for a permit. An admin approves it first.'),
    el('div', { class: 'choices' }, el('button', { type: 'button', on: { click: () => showAuth('register') } }, 'Continue')));
}

function registerCard() {
  const registerForm = form([
    { name: 'category', label: 'I am a', options: ['student', 'professor'] },
    { name: 'full_name', label: 'Full name (as in the university list)' },
    { name: 'phone_number', label: 'Phone number' },
    { name: 'username', label: 'Username' },
    { name: 'password', label: 'Password (8+ characters, letters and digits)', type: 'password' },
    { name: 'university_id', label: 'University ID' },
    { name: 'national_id', label: 'National ID (professors only)', required: false },
    { name: 'department', label: 'Department (professors only)', required: false },
  ], 'Create account', async (v, node) => {
    const result = await api('POST', '/api/register', v, true);
    if (result.ok) showAuth('login', 'Account created successfully. Please log in.');    // account made: go straight to logging in
    else node.say(result.errors.join(' ') || 'The account could not be created.');
  });
  // professors-only fields are shown only to professors
  const professorRows = ['national_id', 'department'].map((name) => registerForm.querySelector(`[name="${name}"]`).closest('label'));
  const category = registerForm.querySelector('[name="category"]');
  const syncCategory = () => {
    const isProfessor = category.value === 'professor';
    for (const row of professorRows) {
      row.hidden = !isProfessor;
      if (!isProfessor) row.querySelector('input').value = '';
    }
  };
  category.addEventListener('change', syncCategory);
  syncCategory();
  return card('Create a driver account', registerForm,
    el('p', { class: 'muted' }, 'Only people in the university list can register.'),
    el('p', { class: 'muted' }, 'Already have an account? ',
      el('button', { type: 'button', class: 'link', on: { click: () => showAuth('login') } }, 'Log in')));
}

function tabsFor(role) {
  if (role === 'admin') return { Pending: adminPending, Drivers: adminDrivers, Zones: adminZones, Announce: adminAnnounce, Guests: adminGuests, 'Audit log': adminAudit };
  if (role === 'guard') return { Gate: guardGate, Visitors: guardVisitors, Violations: guardViolations, Cameras: guardCameras };
  return { 'My account': driverAccount, Permit: driverPermit, 'Gate QR': driverQr, Parking: driverParking, Fines: driverFines };
}

// ---------- driver ----------
async function driverAccount(main) {
  const result = await api('GET', '/api/me');
  if (!result.ok) return;
  const me = result.data;
  const lastPermit = me.permits[me.permits.length - 1];
  const toPay = me.violations.filter((v) => v.status === 'APPROVED').length;
  main.append(stats([
    ['Permit', lastPermit ? lastPermit.status[0] + lastPermit.status.slice(1).toLowerCase() : 'None', !lastPermit ? 'warn' : lastPermit.status === 'ACTIVE' ? 'ok' : 'bad', 'permit'],
    ['Approved cars', `${me.vehicles.filter((v) => v.status === 'APPROVED').length} of ${me.vehicles.length}`, '', 'car'],
    ['Fines to pay', toPay, toPay ? 'bad' : 'ok', 'receipt'],
    ['Inside campus', me.inside ? 'Yes' : 'No', '', 'gate'],
  ]));
  main.append(card('Profile', table(['Name', 'Category', 'University ID', 'Phone'], [[me.fullName, me.category, me.universityId, me.phone]])));
  const live = me.vehicles.filter((v) => v.status !== 'REJECTED');
  const hasPermit = me.permits.some((p) => ['ACTIVE', 'PENDING', 'SUSPENDED'].includes(p.status));
  main.append(card('Cars', table(['Plate', 'Status'], me.vehicles.map((v) => [v.plate, badge(v.status)]), 'No car yet', 'Add your car when you apply for a permit.'),
    hasPermit && live.length < 2 && live.every((v) => v.status === 'APPROVED')
      ? form([{ name: 'plate', label: 'Add a second car: license plate' }, { name: 'license_proof', label: 'Licence proof (file name)', value: 'licence-2.jpg' }], 'Request second car',
          async (v) => { const r = await api('POST', '/api/vehicles/second', v); if (r.ok) showTab('My account'); })
      : ''));
  main.append(card('Permits', table(['Permit', 'Status', 'Issued', 'Expires', 'Fee (EGP)'], me.permits.map((p) => [p.id, badge(p.status), p.issued, p.expires, p.fee]), 'No permit yet', 'Open the Permit tab to apply.')));
}

// The whole permit process on one page: apply (duration + car) or renew -> admin review -> pay -> active.
var permitMode = null;                                              // 'apply' | 'renew' (the two options)
async function driverPermit(main) {
  const result = await api('GET', '/api/me');
  if (!result.ok) return;
  const me = result.data;
  const reload = () => showTab('Permit');
  const isStudent = me.category === 'STUDENT';
  const permit = [...me.permits].reverse().find((p) => ['ACTIVE', 'PENDING', 'SUSPENDED'].includes(p.status));
  const unpaid = Boolean(permit) && isStudent && !permit.paid;
  const waiting = me.request.waiting;
  // Apply, then pay (students), then the admin checks the information and the payment, then the permit is active.
  const names = isStudent ? ['Apply', 'Pay', 'Admin approval', 'Active'] : ['Apply', 'Admin approval', 'Active'];
  const last = names.length - 1;
  let stage = 0;
  if (waiting) stage = isStudent ? (me.request.paid ? 2 : 1) : 1;
  else if (unpaid) stage = 1;
  else if (permit) stage = last;
  const steps = el('ol', { class: 'steps' }, names.map((name, i) => el('li', { class: i < stage ? 'done' : i === stage ? 'current' : '' }, el('span', { class: 'dot' }, i < stage ? '\u2713' : String(i + 1)), name)));
  const payForm = (text) => [el('p', { class: 'lead' }, text),
    form([{ name: 'method', label: 'Payment method', options: ['card', 'wallet', 'fawry'] }], 'Pay now',
      async (v) => { const r = await api('POST', '/api/permits/pay', v); if (r.ok) reload(); })];
  const body = [];
  if (waiting && isStudent && !me.request.paid) {
    const plate = me.request.plate || '';
    body.push(...payForm([`Your ${me.request.duration.toLowerCase()} permit request${plate ? ' for ' : ''}`, plate ? key(plate) : '', ' is saved. Pay ', key(`${me.request.fee} EGP`), ' now so the admin can approve it.']),
      el('p', { class: 'muted' }, 'The money is only taken when the admin approves. If the request is declined, you are not charged.'));
  } else if (waiting) {
    const plate = me.request.plate || '';
    body.push(el('p', { class: 'lead' }, `Your ${me.request.duration.toLowerCase()} permit request${plate ? ' for ' : ''}`, plate ? key(plate) : '', ' is ', key('with the admin'), isStudent ? `, and your payment (${me.request.method.toLowerCase()}) is recorded` : '', '.'),
      el('p', { class: 'muted' }, 'The admin checks your information and the payment. You will get a notification when it is answered. If it is declined you are not charged and can apply again with new details.'));
  } else if (unpaid) {
    body.push(...payForm(['Permit ', key(permit.id), ' (', key(`${permit.fee} EGP`), ') is active as soon as you pay.']));
  } else {
    if (permit) body.push(el('p', { class: 'lead' }, 'Permit ', key(permit.id), ' is ', key(permit.status.toLowerCase()), '. Valid until ', key(permit.expires), '.'));
    // two options: apply for a permit, or (once you have one) renew it
    const mode = permitMode || (permit ? 'renew' : 'apply');
    const pick = (m) => el('button', { type: 'button', class: 'seg' + (m === mode ? ' on' : ''), 'aria-pressed': String(m === mode), on: { click: () => { permitMode = m; reload(); } } }, m === 'apply' ? 'Apply for a permit' : 'Renew my permit');
    body.push(el('div', { class: 'segmented', role: 'group', 'aria-label': 'Permit options' }, pick('apply'), pick('renew')));
    if (mode === 'apply') {
      if (permit) body.push(el('p', { class: 'muted' }, 'You already have a permit. Choose "Renew my permit" to extend it.'));
      else {
        if (me.vehicles.some((c) => c.status === 'REJECTED')) body.push(el('p', { class: 'form-note' }, 'Your last request was declined. Fill in the form again with the new details.'));
        body.push(el('p', { class: 'muted' }, 'Choose how long you need the permit, then give your car\'s details. Students pay next; then the admin checks the information and the payment.'),
          form([{ name: 'duration', label: 'Duration', options: ['monthly', 'semester', 'annual'] },
                { name: 'plate', label: 'License plate' },
                { name: 'license_proof', label: 'Licence proof (file name)', value: 'licence.jpg' }], 'Submit to admin',
            async (v) => { const r = await api('POST', '/api/permits/request', v); if (r.ok) { permitMode = null; reload(); } }));
      }
    } else if (!permit || permit.status !== 'ACTIVE') {
      body.push(el('p', { class: 'muted' }, 'You can renew once you have an active permit. Use "Apply for a permit" first.'));
    } else {
      body.push(el('p', { class: 'muted' }, 'Renewing extends your current permit. Students pay right after applying, then the admin approves.'),
        form([{ name: 'duration', label: 'Extend by', options: ['monthly', 'semester', 'annual'] }], 'Submit renewal to admin',
          async (v) => { const r = await api('POST', '/api/permits/renew', v); if (r.ok) { permitMode = null; reload(); } }));
    }
  }
  main.append(card('Permit', steps, ...body));
}

// The QR code appears by itself (FR10): the page finds the driver's distance to the gate and asks for a code.
// The gate position below is an approximation of the Cairo University main gate: set it to the real one.
const GATE = { lat: 30.0262, lng: 31.2087 };
const metresBetween = (lat1, lng1, lat2, lng2) => {
  const rad = Math.PI / 180, dLat = (lat2 - lat1) * rad, dLng = (lng2 - lng1) * rad;
  const h = Math.sin(dLat / 2) ** 2 + Math.cos(lat1 * rad) * Math.cos(lat2 * rad) * Math.sin(dLng / 2) ** 2;
  return Math.round(12742000 * Math.asin(Math.sqrt(h)));
};
const whereAmI = () => new Promise((resolve, reject) => {
  if (!navigator.geolocation) { reject(new Error('no location')); return; }
  navigator.geolocation.getCurrentPosition(resolve, reject, { timeout: 5000, maximumAge: 30000 });
});

// A red line inside the page when the driver's permit is not active (and why), or null when it is.
async function permitProblem() {
  const result = await api('GET', '/api/me', undefined, true);
  if (!result.ok || !result.data) return null;
  const permits = result.data.permits;
  if (permits.some((p) => p.status === 'ACTIVE')) return null;
  const last = permits[permits.length - 1];
  const why = !last ? 'You have no permit yet. Apply on the Permit tab.'
    : last.status === 'PENDING' ? 'Your permit is waiting for payment. Pay it on the Permit tab.'
    : last.status === 'SUSPENDED' ? 'Your permit is suspended.'
    : last.status === 'EXPIRED' ? 'Your permit has expired. Renew it on the Permit tab.'
    : 'Your permit is ' + last.status.toLowerCase() + '.';
  return el('p', { class: 'form-note' }, el('strong', {}, 'Your permit is not active.'), ' ' + why);
}

// The code as a picture the guard's scanner can read. Drawn as one SVG path, with the quiet border a scanner needs.
// Copy a code to the clipboard. The clipboard API needs HTTPS or localhost, so a phone on plain http falls back to a hidden text box.
async function copyText(text) {
  try { await navigator.clipboard.writeText(text); return true; } catch (error) { /* fall through */ }
  const box = el('textarea', { readonly: '', 'aria-hidden': 'true' });
  box.value = text; box.style.position = 'fixed'; box.style.opacity = '0';
  document.body.append(box); box.select();
  let done = false;
  try { done = document.execCommand('copy'); } catch (error) { done = false; }
  box.remove();
  return done;
}
function copyButton(text) {
  const label = el('span', {}, 'Copy code');
  const button = el('button', { type: 'button', class: 'ghost copy-code', 'aria-live': 'polite', on: { click: async () => {
    const ok = await copyText(text);
    label.textContent = ok ? 'Copied' : 'Press and hold the code to copy';
    button.classList.toggle('done', ok);
    setTimeout(() => { label.textContent = 'Copy code'; button.classList.remove('done'); }, 2200);
  } } }, icon('receipt', 18), label);
  return button;
}
function qrImage(text) {
  const m = qrMatrix(text), quiet = 4, side = m.length + 2 * quiet;
  let d = '';
  m.forEach((row, y) => row.forEach((dark, x) => { if (dark) d += `M${x + quiet} ${y + quiet}h1v1h-1z`; }));
  return svg('svg', { viewBox: `0 0 ${side} ${side}`, class: 'qr-image', role: 'img', 'aria-label': 'QR code ' + text, 'shape-rendering': 'crispEdges' },
    svg('rect', { width: side, height: side, fill: '#fff' }), svg('path', { d, fill: '#000' }));
}

async function driverQr(main) {
  const out = el('div', {});
  const where = el('p', { class: 'muted' });
  const test = el('input', { type: 'number', min: '0', value: '50', 'aria-label': 'Test distance in metres' });
  let source = 'test';
  const generate = async () => {
    const problem = await permitProblem();
    if (problem) { clear(out); out.append(problem); where.textContent = ''; return; }
    let distance = Number(test.value) || 0;
    source = 'test';
    try {
      const here = await whereAmI();
      distance = metresBetween(here.coords.latitude, here.coords.longitude, GATE.lat, GATE.lng);
      source = 'gps';
    } catch (error) { /* no location on this device: the test distance below is used */ }
    where.textContent = source === 'gps' ? `Your location says you are ${distance} m from the gate.` : `Location is not available here, so the test distance (${distance} m) is used.`;
    const result = await api('POST', '/api/qr', { distance }, true);
    clear(out);
    if (result.ok && result.data) out.append(el('p', { class: 'qr-kind ' + (result.data.type === 'EXIT' ? 'exit' : 'entry') }, icon('gate', 18), result.data.type === 'EXIT' ? 'Exit code (you are inside the campus)' : 'Entry code'),
      el('div', { class: 'qr-box' }, qrImage(result.data.code)), el('div', { class: 'qr' }, result.data.code), copyButton(result.data.code),
      el('p', { class: 'muted' }, 'Show this code to the guard. It works once, for 10 minutes, then a new one appears here.'));
    else out.append(el('p', { class: 'form-note' }, result.errors.join(' ') || 'No code yet.'));
  };
  main.append(card('Gate QR code',
    el('p', { class: 'muted' }, 'Your code appears by itself when you are within 200 m of the gate.'),
    where, out,
    el('div', { class: 'qr-tools' }, el('button', { type: 'button', class: 'ghost small', on: { click: generate } }, 'New code'),
      el('label', {}, 'Test distance (m), used only when your device cannot give a location', test))));
  generate();
  // A fresh code before the old one expires, and a new one (entry or exit) as soon as the guard has let the driver in or out.
  let lastInside = null, ticks = 0;
  api('GET', '/api/me', undefined, true).then((me) => { if (lastInside === null && me.ok && me.data) lastInside = me.data.inside; });
  const timer = setInterval(async () => {
    if (!out.isConnected) { clearInterval(timer); return; }
    ticks += 1;
    const me = await api('GET', '/api/me', undefined, true);
    const inside = me.ok && me.data ? me.data.inside : lastInside;
    const changed = lastInside !== null && inside !== lastInside;
    lastInside = inside;
    if (changed || ticks >= 135) { ticks = 0; generate(); }          // 135 ticks of 4 s = 9 minutes
  }, 4000);
}

async function driverParking(main) {
  const problem = await permitProblem();
  const list = el('div', {});
  const closest = el('div', {});
  // The free slots are shown as soon as the tab opens and follow the cameras by themselves.
  const paint = async () => {
    const result = await apiCall('GET', '/api/slots', undefined, true);
    if (!result.ok) { list.replaceChildren(el('p', { class: 'form-note' }, result.errors.join(' '))); return; }
    list.replaceChildren(table(['Slot'], result.data.slots.map((s) => [s.location]), 'No free slots right now', 'This list updates by itself.'));
  };
  main.append(card('Free slots for me', problem || '', list));
  if (!problem) { await paint(); live(list, paint); }
  main.append(card('Closest slot', problem ? problem.cloneNode(true) : '', form([{ name: 'building', label: 'Building I am going to' }], 'Find', async (v) => {
    const result = await api('POST', '/api/slots/closest', v, true);
    clear(closest);
    if (!result.ok) closest.append(el('p', { class: 'form-note' }, result.errors.join(' ')));
    else if (result.data) closest.append(el('p', { class: 'notice' }, 'Closest free slot: ' + result.data.location));
  }), closest));
}

async function driverFines(main) {
  const result = await api('GET', '/api/me');
  if (!result.ok) return;
  main.append(card('My fines', table(['#', 'Plate', 'Reason', 'Date', 'Fine (EGP)', 'Status'],
    result.data.violations.map((v) => [v.id, v.plate, v.description, v.date, v.fine, badge(v.status)]), 'No fines', 'Nothing to pay. Keep it up.')));
  main.append(card('Pay a fine', form([{ name: 'method', label: 'Payment method', options: ['card', 'wallet', 'fawry', 'cash'] }], 'Pay the approved fine',
    async (v) => { await api('POST', '/api/violations/pay', v); openTab(tabsFor('driver'), 'Fines'); })));
}

// ---------- administrator ----------
async function adminPending(main) {
  const result = await api('GET', '/api/admin/pending');
  if (!result.ok) return;
  const refresh = () => openTab(tabsFor('admin'), 'Pending');
  const p = result.data;
  // A permit application and the car it was asked with are one request: one row, one decision.
  const rows = [];
  const carsLeft = p.vehicles.slice();
  for (const a of p.applications) {
    const at = carsLeft.findIndex((v) => v.username === a.username && v.permit);
    rows.push({ username: a.username, name: a.fullName, plate: at >= 0 ? carsLeft[at].plate : '-', what: a.type, duration: a.duration, submitted: a.submitted, payment: a.payment, car: at >= 0 ? carsLeft[at] : null, application: a });
    if (at >= 0) carsLeft.splice(at, 1);
  }
  for (const v of carsLeft) rows.push({ username: v.username, name: '', plate: v.plate, what: v.permit ? 'permit and car' : 'second car', duration: v.permit || '-', submitted: '', payment: '-', car: v, application: null });
  main.append(stats([
    ['Permit and car requests', rows.length, rows.length ? 'warn' : 'ok', 'permit'],
    ['Violations to review', p.violations.length, p.violations.length ? 'warn' : 'ok', 'warn'],
  ]));
  const unpaid = (r) => r.payment === 'not paid yet';
  main.append(card('Permit and car requests', el('p', { class: 'muted' }, 'Check the driver, the car and the payment, then approve. A student is charged only when you approve, so the request waits until it is paid.'),
    table(['Driver', 'Plate', 'Request', 'Duration', 'Submitted', 'Payment', ''],
      rows.map((r) => [r.username, r.plate, r.what, r.duration, r.submitted || '-', r.payment,
        el('span', {},
          unpaid(r) ? el('span', { class: 'badge PENDING' }, 'Waiting for payment')
            : action('Approve', async () => {
              if (r.car) await api('POST', '/api/admin/vehicles/decide', { username: r.username, plate: r.car.plate, decision: 'accept' });
              else await api('POST', '/api/admin/permits/review', { username: r.username });
              refresh();
            }),
          r.car ? ' ' : '', r.car ? action('Decline', async () => { await api('POST', '/api/admin/vehicles/decide', { username: r.username, plate: r.car.plate, decision: 'decline' }); refresh(); }) : '')]),
      'No requests waiting', 'New permit applications and car requests from drivers show up here.')));
  // Each reported violation gets its own fine, typed on its own row.
  main.append(card('Violations to review', el('p', { class: 'muted' }, 'Type the fine for each violation, then approve it.'), table(['#', 'Plate', 'Reason', 'Date', 'Fine (EGP)', ''],
    p.violations.map((v) => {
      const fine = el('input', { type: 'number', min: '0', max: '100000', value: '200', 'aria-label': 'Fine in EGP for violation ' + v.id });
      return [v.id, v.plate, v.description, v.date, fine, el('span', {},
        action('Approve', async () => { await api('POST', '/api/admin/violations/review', { id: v.id, decision: 'approve', fineEgp: Number(fine.value) }); refresh(); }), ' ',
        action('Decline', async () => { await api('POST', '/api/admin/violations/review', { id: v.id, decision: 'decline' }); refresh(); }))];
    }), 'No violations to review', 'Reports from the guards show up here.')));
}

async function adminDrivers(main) {
  const result = await api('GET', '/api/admin/drivers');
  if (!result.ok) return;
  main.append(card('Drivers', table(['Username', 'Name', 'Category', 'Cars', 'Permit', ''],
    result.data.drivers.map((d) => [d.username, d.fullName, d.category, d.vehicles.map((v) => v.plate).join(', '),
      d.permits.length ? badge(d.permits[d.permits.length - 1].status) : '-',
      d.permits.length ? action('Suspend permit', async () => { await api('POST', '/api/admin/permits/suspend', { username: d.username }); openTab(tabsFor('admin'), 'Drivers'); }) : '']), 'No drivers yet', 'Drivers appear here after they create an account.')));
}

async function adminZones(main) {
  const box = el('div', {});
  const paint = (data) => {
    const zones = data.zones;
    box.replaceChildren(el('p', { class: 'muted' }, `${data.freeSlots} of ${data.capacity} slots are free on campus.`),
      zones.length ? el('div', { class: 'zones' }, zones.map((z) => {
        const used = z.capacity - z.free, share = z.capacity ? Math.round((used / z.capacity) * 100) : 0;
        const meter = el('div', { class: 'meter ' + (share >= 90 ? 'bad' : share >= 70 ? 'warn' : 'ok'), role: 'img', 'aria-label': `${share}% full` }, el('span', {}));
        meter.firstChild.style.width = share + '%';              // set from script: allowed by the page policy, unlike a style attribute in markup
        return el('div', { class: 'zone' }, el('div', { class: 'zone-head' }, el('strong', {}, z.name), badge(z.category), el('span', { class: 'muted' }, `${z.free}/${z.capacity} free`)), meter);
      })) : empty('No zones added yet', 'Each zone you add below shows its free slots here.'));
  };
  const campus = await apiCall('GET', '/api/campus', undefined, true);
  if (campus.ok && campus.data) {
    paint(campus.data);
    main.append(card('Zones now', box));
    live(box, async () => { const r = await apiCall('GET', '/api/campus', undefined, true); if (r.ok && r.data) paint(r.data); });
  }
  main.append(card('Add a parking zone', form([
    { name: 'name', label: 'Zone name' }, { name: 'capacity', label: 'Number of slots', type: 'number', number: true, value: '10' },
    { name: 'category', label: 'Reserved for', options: ['general', 'student', 'professor'] },
    { name: 'building', label: 'Nearby building', required: false }], 'Create zone', async (v) => { await api('POST', '/api/admin/zones', v); refreshCampusBar(); })));
}

async function adminAnnounce(main) {
  main.append(card('Announcement to all drivers', form([{ name: 'message', label: 'Message' }], 'Send', (v) => api('POST', '/api/admin/announce', v))));
}

async function adminGuests(main) {
  const listBox = el('div', {});
  const reload = async () => {
    const result = await api('GET', '/api/admin/guests', undefined, true);
    clear(listBox);
    if (result.ok) listBox.append(table(['Name', 'National ID', 'Permit number', 'Plates', 'Until', 'Status'],
      result.data.guests.map((g) => [g.name, g.nationalId, key(g.permitId), g.plates.join(', '), g.expires, badge(g.status)]),
      'No guests yet', 'Guests you authorize show up here with their permit number.'));
  };
  main.append(card('Authorized guest (for example a contractor)', form([
    { name: 'name', label: 'Full name' }, { name: 'nationalId', label: 'National ID' }, { name: 'reason', label: 'Reason' },
    { name: 'vehicles', label: 'Cars allowed (1 or 2)', type: 'number', number: true, value: '1' },
    { name: 'plates', label: 'Car plate(s), separated by commas. Only you can change them; the guard cannot.', hint: 'ABC 1234' }],
    'Issue permit and send to the guard', async (v, node) => {
      const result = await api('POST', '/api/admin/guests', v);
      if (result.ok && result.data) {
        node.say('');
        log(`Guest permit ${result.data.permitId} issued. Tell the guest to show this number to the guard.`, 'ok');
        await reload();
      }
    })), card('Issued guest permits', listBox));
  await reload();
}

async function adminAudit(main) {
  const result = await api('GET', '/api/admin/audit');
  if (!result.ok) return;
  main.append(card('Audit log (newest first)', table(['Time', 'User', 'Action'], result.data.entries.map((e) => [e.time, e.user, e.action]), 'The log is empty')));
}

// ---------- security guard ----------
// The guard types (or scans) what he is given and reads the answer: who it is, and whether the permit is active.
function lookupCard(title, hint, label, path, field, render) {
  const out = el('div', { class: 'lookup' });
  const input = el('input', { type: 'text', 'aria-label': label, placeholder: hint, autocomplete: 'off' });
  const run = async () => {
    clear(out);
    const value = input.value.trim();
    if (!value) { out.append(el('p', { class: 'form-note' }, 'Type or scan it first.')); return; }
    const result = await api('POST', path, { [field]: value }, true);
    if (!result.ok || !result.data) { out.append(el('p', { class: 'form-note' }, result.errors.join(' ') || 'Not found.')); return; }
    out.append(render(result.data, () => { input.value = ''; clear(out); input.focus(); }, value));
  };
  input.addEventListener('keydown', (event) => { if (event.key === 'Enter') { event.preventDefault(); run(); } });
  return card(title, el('label', {}, label, input), el('button', { type: 'button', on: { click: run } }, 'Check'), out);
}
const permitBadge = (active) => badge(active ? 'ACTIVE' : 'INACTIVE');

// Scanner broken: username + university ID must match one driver; then the guard lets the car in or out, or declines.
function manualCard() {
  const out = el('div', { class: 'lookup' });
  const user = el('input', { type: 'text', 'aria-label': 'Driver username or full name', autocomplete: 'off' });
  const uid = el('input', { type: 'text', 'aria-label': 'University ID', autocomplete: 'off' });
  const direction = el('select', { 'aria-label': 'Direction' }, el('option', { value: 'entry' }, 'entry'), el('option', { value: 'exit' }, 'exit'));
  const run = async () => {
    clear(out);
    if (!user.value.trim() || !uid.value.trim()) { out.append(el('p', { class: 'form-note' }, 'Type the username (or full name) and the university ID.')); return; }
    const result = await api('POST', '/api/guard/manual-lookup', { username: user.value.trim(), university_id: uid.value.trim() }, true);
    if (!result.ok || !result.data) { out.append(el('p', { class: 'form-note' }, result.errors.join(' ') || 'Not found.')); return; }
    const d = result.data;
    const finish = () => { user.value = ''; uid.value = ''; clear(out); user.focus(); };
    const acceptButton = el('button', { type: 'button', on: { click: async () => { await api('POST', '/api/guard/manual-entry', { username: d.username, university_id: d.universityId, direction: direction.value }); finish(); } } }, 'Accept ' + direction.value);
    direction.onchange = () => { acceptButton.textContent = 'Accept ' + direction.value; };     // the label follows the choice: entry or exit
    out.append(el('div', {},
      verdict(d.permitActive, d.permitActive ? 'Match, permit is active' : 'Match, but the permit is not active', 'The username and the ID belong to the same driver.'),
      el('p', { class: 'badge-line' }, badge('MATCH')),
      table(['', ''], [['Name', d.name], ['University ID', d.universityId], ['Category', d.category.toLowerCase()], ['Approved car(s)', d.plates.join(', ') || '-'],
        ['Permit', el('span', {}, permitBadge(d.permitActive), d.permitActive ? ` ${d.permitId}, until ${d.expires}` : ' no active permit')]]),
      el('div', { class: 'row' },
        acceptButton,
        el('button', { type: 'button', class: 'ghost dark', on: { click: finish } }, 'Decline'))));
  };
  return card('Manual entry or exit (scanner broken)', el('label', {}, 'Driver username or full name', user), el('label', {}, 'University ID', uid), el('label', {}, 'Direction', direction),
    el('button', { type: 'button', on: { click: run } }, 'Check'), out);
}

async function guardGate(main) {
  main.append(el('div', { class: 'grid2' },
    lookupCard('Driver QR code', 'Scan or type the code', 'QR code', '/api/guard/lookup', 'code', (d, done, value) => {
      const leaving = d.codeType === 'EXIT';
      const usable = d.codeState === 'valid';
      const act = (decision) => async () => { await api('POST', '/api/guard/scan', { username: d.username, code: value, decision }); done(); };
      return el('div', {},
        usable && d.permitActive ? verdict(true, 'Code is valid, permit is active', `Code for ${leaving ? 'exit' : 'entry'}`)
          : verdict(false, !usable ? (d.codeState === 'already used' ? 'Code already used' : 'Code expired') : 'Permit is not active', d.name),
        table(['', ''], [['Name', d.name], ['University ID', d.universityId], ['Category', d.category.toLowerCase()], ['Approved car(s)', d.plates.join(', ') || '-'],
          ['Permit', el('span', {}, permitBadge(d.permitActive), d.permitActive ? ` ${d.permitId}, until ${d.expires}` : ' no active permit')],
          ['Code', `${d.codeState}, for ${leaving ? 'exit' : 'entry'}`]]),
        usable ? el('p', { class: 'muted' }, 'Check the photo and the plate, then decide.')
               : el('p', { class: 'form-note' }, d.codeState === 'already used' ? 'This code was already used. The driver must open a new code on the Gate QR page.' : 'This code has expired. The driver must open a new code.'),
        el('div', { class: 'row' },
          usable ? el('button', { type: 'button', on: { click: act('ok') } }, 'Accept') : '',
          el('button', { type: 'button', class: 'ghost dark', on: { click: usable ? act('decline') : done } }, 'Decline')));
    }),
    lookupCard('Authorized guest', 'Permit number or national ID', 'Guest permit number', '/api/guard/guest-lookup', 'permit', (d, done) => {
      const plate = el('select', { 'aria-label': 'Car plate' }, (d.plates || []).map((p) => el('option', { value: p }, p)));   // only plates the admin registered
      const direction = el('select', { 'aria-label': 'Direction' }, el('option', { value: 'enter' }, 'entry'), el('option', { value: 'exit' }, 'exit'));
      const decide = async () => {
        if (!plate.value) { log('The admin has not registered a car plate for this guest.', 'bad'); return; }
        await api('POST', '/api/guard/guests/' + direction.value, { nationalId: d.nationalId, plate: plate.value.trim() });
        done();
      };
      return el('div', {},
        d.permitActive ? verdict(true, 'Guest permit is active', d.name) : verdict(false, 'Guest permit is not active', d.name),
        table(['', ''], [['Name', d.name], ['National ID', d.nationalId], ['Visit reason', d.reason || '-'], ['Cars allowed', String(d.vehicleLimit)], ['Registered plates', (d.plates || []).join(', ') || '-'],
          ['Permit', el('span', {}, permitBadge(d.permitActive), d.permitId ? ` ${d.permitId}, until ${d.expires}` : ' none')]]),
        d.permitActive ? el('div', { class: 'guest-actions' },
          (d.plates || []).length > 1 ? el('label', {}, 'Car plate', plate) : '',        // one registered car: it is used automatically, nothing to pick
          el('label', {}, 'Direction', direction),
          el('div', { class: 'row' },
            el('button', { type: 'button', on: { click: decide } }, 'Accept'),
            el('button', { type: 'button', class: 'ghost dark', on: { click: done } }, 'Decline')))
          : el('p', { class: 'form-note' }, 'This guest has no active permit.'));
    })));
  main.append(manualCard());
}

async function guardVisitors(main) {
  const list = el('div', {});
  const reload = async () => {
    const result = await apiCall('GET', '/api/guard/visitors', undefined, true);
    if (result.ok) list.replaceChildren(table(['#', 'ID', 'Plate', 'Status', 'Minutes', 'Fee now (EGP)'], result.data.sessions.map((s) => [s.session, s.identity, s.plate, badge(s.status), s.minutes, s.feeNow]), 'No visitors inside', 'Visitors admitted at the gate show up here.'));
  };
  // Entering: the form is always there. Leaving: look the visitor up, see the fee, take the payment, then accept the exit.
  main.append(card('Visitor enters', form([{ name: 'identity', label: 'National ID or licence ID' }, { name: 'plate', label: 'Car plate' },
      { name: 'passengers', label: 'Passenger IDs (comma separated)', required: false }], 'Accept entry',
    async (v, node) => {
      const r = await api('POST', '/api/guard/visitors/enter', { identity: v.identity, plate: v.plate, passengers: v.passengers.split(',').map((x) => x.trim()).filter(Boolean) });
      if (r.ok) { node.reset(); reload(); }
    })));
  main.append(lookupCard('Visitor leaves', 'ID, plate or visit number', 'Visitor ID, plate or visit number', '/api/guard/visitor-lookup', 'key', (d, done, typed) => {
    if (!d.inside) return el('div', {}, verdict(false, 'Nobody with this ID or plate is inside', 'Check the number, or use the list below.'));
    const method = el('select', { 'aria-label': 'Payment' }, ['cash', 'card', 'wallet', 'fawry'].map((m) => el('option', { value: m }, m)));
    const minutes = el('span', {}, d.minutes + ' min'), fee = key(d.feeNow + ' EGP');
    const wrap = el('div', {},
      verdict(true, 'Visitor is inside', d.identity),
      table(['', ''], [['Visit', '#' + d.session], ['ID', d.identity], ['Plate', d.plate], ['Time inside', minutes], ['Fee to pay now', el('span', {}, fee)]]),
      el('div', { class: 'guest-actions' },
        el('label', {}, 'Payment', method),
        el('div', { class: 'row' },
          el('button', { type: 'button', on: { click: async () => { const r = await api('POST', '/api/guard/visitors/leave', { session: d.session, method: method.value }); if (r.ok) { done(); reload(); } } } }, 'Take payment and accept exit'),
          el('button', { type: 'button', class: 'ghost dark', on: { click: done } }, 'Decline'))));
    // The time and the fee keep counting while the guard has this result open, so the amount taken is always the current one.
    live(wrap, async () => {
      const r = await apiCall('POST', '/api/guard/visitor-lookup', { key: typed }, true);
      if (r.ok && r.data && r.data.inside) { minutes.textContent = r.data.minutes + ' min'; fee.textContent = r.data.feeNow + ' EGP'; }
    });
    return wrap;
  }));
  main.append(card('Visitors inside and visits so far', list));
  await reload();
  live(list, reload);          // minutes and fee keep counting without a refresh
}

async function guardViolations(main) {
  main.append(card('Report a violation', form([{ name: 'plate', label: 'License plate' }, { name: 'description', label: 'What happened' }, { name: 'proof', label: 'Camera proof (clip name)', hint: 'cam1.mp4' }], 'Report',
    (v) => api('POST', '/api/guard/violations', v))));
}

async function guardCameras(main) {
  main.append(card('Camera update', form([{ name: 'slotId', label: 'Slot number', type: 'number', number: true, value: '1' }, { name: 'occupied', label: 'The camera sees', options: ['a car', 'an empty slot'] }], 'Send',
    async (v) => { await api('POST', '/api/guard/camera', { slotId: v.slotId, occupied: v.occupied === 'a car' }); refreshCampusBar(); })));
}

// ---------- dark mode: follows the device until the person picks one; the choice is remembered ----------
function paintThemeButton() {
  const dark = document.documentElement.dataset.theme === 'dark';
  const button = $('#themeButton');
  clear(button);
  button.append(icon(dark ? 'sun' : 'moon', 20));
  button.setAttribute('aria-label', dark ? 'Switch to light mode' : 'Switch to dark mode');
  button.setAttribute('aria-pressed', String(dark));
  const bar = document.querySelector('meta[name="theme-color"]');
  if (bar) bar.setAttribute('content', dark ? '#0b1424' : '#14305c');
}
$('#themeButton').addEventListener('click', () => {
  const next = document.documentElement.dataset.theme === 'dark' ? 'light' : 'dark';
  document.documentElement.dataset.theme = next;
  try { localStorage.setItem('campusTheme', next); } catch (error) { /* storage blocked: the choice lasts until the page closes */ }
  paintThemeButton();
});
if (window.matchMedia) window.matchMedia('(prefers-color-scheme: dark)').addEventListener('change', (event) => {
  let saved = '';
  try { saved = localStorage.getItem('campusTheme') || ''; } catch (error) { /* ignore */ }
  if (!saved) { document.documentElement.dataset.theme = event.matches ? 'dark' : 'light'; paintThemeButton(); }
});
paintThemeButton();

// ---------- installable app: the service worker keeps the page files so the app opens even offline ----------
if ('serviceWorker' in navigator) window.addEventListener('load', () => { navigator.serviceWorker.register('/sw.js').catch(() => { /* plain http on a phone: no install, the site still works */ }); });

// ---------- start ----------
$('#logoutButton').addEventListener('click', logout);
$('#bellButton').addEventListener('click', toggleBell);
document.addEventListener('keydown', (event) => { if (event.key === 'Escape') closeBell(); });
(async function start() {
  if (state.token) {
    const result = await api('GET', '/api/me');
    if (result.ok) {
      state.role = result.data.role === 'driver' ? 'driver' : (result.data.role === 'Administrator' ? 'admin' : 'guard');
      state.fullName = result.data.fullName; state.username = result.data.username;
    } else { state.token = ''; sessionStorage.removeItem('campusToken'); }
  }
  renderShell();
})();
