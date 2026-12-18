// Takes a screenshot of every tab of every role, on a desktop and a phone-sized window, for a design review.
//   CAMPUS_UNIVERSITY=demo CAMPUS_DB=/tmp/tour.db CAMPUS_PORT=8097 ./campus_server &   then   TOUR_URL=http://127.0.0.1:8097 TOUR_DIR=/tmp/tour node tests/automated/web/tour.js
const { spawn } = require('child_process');
const fs = require('fs');
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const base = process.env.TOUR_URL || 'http://127.0.0.1:8097';
const out = process.env.TOUR_DIR || '/tmp/tour';
const theme = process.env.TOUR_THEME || 'light';          // 'light' or 'dark'
const post = async (path, body, token) => (await fetch(base + path, { method: 'POST', headers: Object.assign({ 'Content-Type': 'application/json' }, token ? { Authorization: 'Bearer ' + token } : {}), body: JSON.stringify(body || {}) })).json();
const login = async (u, p) => (await post('/api/login', { username: u, password: p })).data.token;
(async () => {
  // some data to look at
  const reg = (u, name, id) => post('/api/register', { category: 'student', full_name: name, phone_number: '01000000001', username: u, password: u + '-pass1', university_id: id });
  await reg('sara', 'Sara Ahmed', '20240001'); await reg('youssef', 'Youssef Adel', '20240002');
  const admin = await login('admin01', 'admin-pass1'), guard = await login('guard01', 'guard-pass1');
  const sara = await login('sara', 'sara-pass1'), youssef = await login('youssef', 'youssef-pass1');
  await post('/api/permits/request', { duration: 'semester', plate: 'ABC-5678', license_proof: 'l.jpg' }, sara);
  await post('/api/permits/pay', { method: 'card' }, sara);
  await post('/api/admin/vehicles/decide', { username: 'sara', plate: 'ABC-5678', decision: 'accept' }, admin);
  await post('/api/permits/request', { duration: 'monthly', plate: 'XYZ-1234', license_proof: 'l.jpg' }, youssef);
  await post('/api/admin/zones', { name: 'Faculty of Engineering', capacity: 120 }, admin);
  await post('/api/admin/guests', { name: 'Omar Builder', nationalId: '29001010100011', reason: 'Construction work', vehicles: 2, plates: 'ABC 123, XYZ 789' }, admin);
  await post('/api/guard/violations', { plate: 'ABC-5678', description: 'Parked in a fire lane', proof: 'cam1.mp4' }, guard);
  const chrome = spawn('google-chrome', ['--headless=new', '--no-sandbox', '--disable-gpu', '--remote-debugging-port=9334', '--user-data-dir=/tmp/chr-tour', '--window-size=1100,760', 'about:blank'], { stdio: 'ignore' });
  let targets;
  for (let i = 0; i < 40; i++) { try { targets = await (await fetch('http://127.0.0.1:9334/json')).json(); if (targets.length) break; } catch (e) {} await sleep(250); }
  const ws = new WebSocket(targets.find((t) => t.type === 'page').webSocketDebuggerUrl);
  await new Promise((r) => (ws.onopen = r));
  let id = 0; const pending = new Map();
  ws.onmessage = (m) => { const msg = JSON.parse(m.data); if (msg.id && pending.has(msg.id)) { pending.get(msg.id)(msg); pending.delete(msg.id); } };
  const send = (method, params = {}) => new Promise((r) => { const i = ++id; pending.set(i, r); ws.send(JSON.stringify({ id: i, method, params })); });
  const ev = async (expression) => (await send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true })).result.result.value;
  await send('Page.enable'); await send('Runtime.enable');
  const size = async (w, h, mobile) => send('Emulation.setDeviceMetricsOverride', { width: w, height: h, deviceScaleFactor: 1, mobile });
  const shot = async (name, full) => {
    let params = { format: 'png' };
    if (full) { const h = await ev('Math.min(document.documentElement.scrollHeight, 2400)'); params = { format: 'png', captureBeyondViewport: true, clip: { x: 0, y: 0, width: Number(await ev('innerWidth')), height: h, scale: 1 } }; }
    fs.writeFileSync(`${out}/${name}.png`, Buffer.from((await send('Page.captureScreenshot', params)).result.data, 'base64'));
  };
  const open = async (token) => { await send('Page.navigate', { url: base + '/' }); await sleep(700); await ev(`sessionStorage.setItem('campusToken', '${token}'); localStorage.setItem('campusTheme', '${theme}')`); await send('Page.navigate', { url: base + '/' }); await sleep(1200); };
  const tour = async (label, token) => {
    for (const [tag, w, h, mobile] of [['d', 1100, 760, false], ['m', 390, 800, true]]) {
      await size(w, h, mobile); await open(token);
      const tabs = await ev(`[...document.querySelectorAll('#tabs button')].map(b => b.textContent)`);
      for (const t of tabs) {
        await ev(`[...document.querySelectorAll('#tabs button')].find(b => b.textContent === ${JSON.stringify(t)}).click()`); await sleep(900);
        await shot(`${label}-${t.replace(/\W+/g, '_')}-${tag}`, true);
      }
    }
  };
  await send('Page.navigate', { url: base + '/' }); await sleep(700); await ev(`localStorage.setItem('campusTheme', '${theme}')`);
  await size(1100, 760, false); await send('Page.navigate', { url: base + '/' }); await sleep(1200); await shot('welcome-d', true);
  await size(390, 800, true); await send('Page.navigate', { url: base + '/' }); await sleep(1200); await shot('welcome-m', true);
  await tour('driver', sara); await tour('driver2', youssef); await tour('admin', admin); await tour('guard', guard);
  chrome.kill(); process.exit(0);
})();
