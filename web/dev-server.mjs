// Development server: serves dist/ and answers /api/* from captured scanner
// replies in .workbench/webui/api (GET only). With --scanner=http://ip it
// proxies GETs to a real scanner instead. POSTs are never forwarded.
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, '..');
const dist = path.join(here, 'dist');
const fixtures = path.join(root, '.workbench/webui/api');
const pack = path.join(root, '.workbench/dtc-pack/pack.bin');
const args = Object.fromEntries(process.argv.slice(2).map(a => a.replace(/^--/, '').split('=')));
const port = Number(args.port || 8088);
const scanner = args.scanner || '';
const TYPES = {'.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.webmanifest': 'application/manifest+json', '.png': 'image/png', '.json': 'application/json', '.csv': 'text/csv'};

const FIXTURE = {
  '/api/status': 'status.json', '/api/sensors': 'sensors.json', '/api/modules': 'modules.json', '/api/monitor/status': 'monitor_status.json',
  '/api/monitor/faults': 'monitor_faults.json', '/api/history/status': 'history_status.json', '/api/drives': 'drives.json', '/api/alerts': 'alerts.json',
  '/api/warnings': 'warnings.json', '/api/tests/status': 'tests_status.json', '/api/wifi': 'wifi.json', '/api/sd/status': 'sd_status.json',
  '/api/relay/status': 'relay_status.json', '/api/hardware/lines': 'hardware_lines.json', '/api/dtc-pack': 'dtc-pack.json', '/api/audio': 'audio.json',
  '/api/display/status': 'display_status.json', '/api/monitor/clock': 'monitor_clock.json'
};

function send(res, code, body, type = 'application/json') { res.writeHead(code, {'Content-Type': type, 'Cache-Control': 'no-store'}); res.end(body); }

function mockHistory(url, res) {
  const module = Number(url.searchParams.get('module')), id = url.searchParams.get('id'), range = url.searchParams.get('range');
  const span = {'1h': 3600, '24h': 86400, '7d': 604800, '30d': 2592000, all: 5184000}[range] || 86400;
  const step = span > 86400 ? 900 : 60, n = Math.min(200, Math.floor(span / step));
  const now = Math.floor(Date.now() / 1000), base = {coolant: 88, battery: 14.1, temp: 75, rpm: 900, oilTemp: 95}[id] ?? 50;
  // Target/actual pairs share one shape so they line up; the actual slowly
  // falls behind its target, like a developing boost leak.
  const PAIR = {boostTarget: [1500, 400, 0], boost: [1500, 400, 0.12], railTarget: [700, 250, 0], rail: [700, 250, 0.03],
    idleTarget: [760, 0, 0], lowFuelMin: [2.2, 0, 0], lowFuel: [3.3, 0.2, 0.05]}[id];
  const points = [];
  for (let i = 0; i < n; i++) {
    const t = now - (n - i) * step;
    const w = Math.sin(i / 9) * base * 0.06 + (Math.random() - 0.5) * base * 0.02;
    const avg = PAIR ? +((PAIR[0] + PAIR[1] * Math.sin(i / 9)) * (1 - PAIR[2] * i / n) + (PAIR[2] ? (Math.random() - 0.5) * PAIR[0] * 0.01 : 0)).toFixed(2) : +(base + w).toFixed(2);
    points.push({t, min: +(avg - base * 0.03).toFixed(2), avg, max: +(avg + base * 0.03).toFixed(2), count: 3 + (i % 7), tier: step === 900 ? 1 : 0});
  }
  send(res, 200, JSON.stringify({ok: true, schemaVersion: 1, storage: 'microSD', module, id, range, recording: {minimumChangeSeconds: 10, heartbeatSeconds: 1800}, count: points.length, truncated: span / step > 200, points}));
}

function mockLatest(url, res) {
  const module = Number(url.searchParams.get('module'));
  const now = Math.floor(Date.now() / 1000);
  const cat = {0: [['coolant', 'Coolant temperature', '°C', 88], ['oilTemp', 'Engine oil temperature', '°C', 96], ['battery', 'Battery voltage', 'V', 14.1], ['rpm', 'Engine RPM', 'rpm', 780], ['boost', 'Boost / MAP actual', 'hPa', 1010], ['rail', 'Rail pressure actual', 'bar', 290], ['speed', 'Vehicle speed', 'km/h', 0]],
    2: [['temp', 'Transmission temperature', '°C', 71], ['battery', 'TCM battery voltage', 'V', 14]]}[module] || [];
  const items = cat.map(([id, label, unit, value]) => ({id, label, unit, value, recordedEpoch: now - 600, source: 'microSD'}));
  send(res, 200, JSON.stringify({ok: true, schemaVersion: 1, storage: 'microSD', source: 'persisted-record-cache', module, clockValid: true, now, count: items.length, items, nextOffset: null}));
}

// --simulate also reports two unread fault notifications: one current code
// (P1481) and one (P2009) that the latest scan no longer shows. Acks remove them.
let simInbox = [
  {id: 7, module: 0, epoch: Math.floor(Date.now() / 1000) - 3600, fault: {rawCode: 8201, code: 'P2009', rawStatus: '20', subFault: {kind: 'cr2-mask', state: 'known', value: 128, nrc: null}}},
  {id: 8, module: 0, epoch: Math.floor(Date.now() / 1000) - 600, fault: {rawCode: 5249, code: 'P1481', rawStatus: '60', subFault: {kind: 'cr2-mask', state: 'known', value: 9, nrc: null}}}
];

// Wheel speeds with the rear right tyre running 6% fast (low pressure or the
// wrong size), and a start-up check that ticks through its items.
const mockStart = Date.now();
function mockWheels() {
  const s = Date.now() / 1000, kmh = 40 + 50 * Math.max(0, Math.sin(s / 20)), n = () => 1 + (Math.random() - 0.5) * 0.004;
  const f = [n(), n(), n(), 1.06 * n()], rear = (f[2] + f[3]) / 2, rpm = kmh * 7.4;
  const share = [0, 0, 0, 0.058], level = ['ok', 'ok', 'ok', 'off'];
  return {source: 'transmission', unit: 'rpm', fresh: true, ageMs: 600, moving: true, turning: false, overall: 'off', samples: 240, averageReady: true,
    wheels: ['FL', 'FR', 'RL', 'RR'].map((id, i) => ({id, value: +(rpm * f[i]).toFixed(1), kmh: +(kmh * f[i] / rear).toFixed(1), share: share[i], level: level[i], dead: false, average: i === 3 ? 0.061 : 0.001 * i}))};
}
// Tire sensors: the front right one 7 psi down, the rear left not heard,
// and one stranger's sensor nearby. Saved IDs are kept for the session.
let mockTireIds = {FL: '96:79:00', FR: 'FB:7B:00', RL: 'F0:79:00', RR: ''};
// Sound settings: saves apply like the scanner (revision check, response counter).
let mockAudio = null;
const audioState = () => mockAudio || (mockAudio = JSON.parse(fs.readFileSync(path.join(fixtures, 'audio.json'))));
function mockAudioPost(f) {
  const a = audioState(); a.response++;
  const action = f.get('action');
  if (action === 'preview') a.message = 'Test sound requested.';
  else if (action === 'ack') { const r = a.rules.find(r => r.id === f.get('id')); if (r) r.acknowledged = true; a.message = 'Acknowledged.'; }
  else if (Number(f.get('revision')) !== a.revision) return false;
  else {
    for (const k of ['enabled', 'customMute', 'volume', 'tone']) a[k] = Number(f.get(k));
    a.rules.forEach((r, i) => { for (const [k, n] of [['enabled', 'Enabled'], ['sensor', 'Sensor'], ['direction', 'Direction'], ['threshold', 'Threshold'], ['hysteresis', 'Hysteresis'], ['debounce', 'Debounce']]) r[k] = Number(f.get('r' + i + n)); });
    a.revision++; a.savedRevision = a.revision; a.message = 'Settings saved.';
  }
  return true;
}
let mockTireAlert = {enabled: true, sound: true, frontMin: 0, rearMin: 0, diff: 6};
function mockTpms() {
  const s = Date.now() / 1000;
  const heard = {'96:79:00': [43.8, 18, 2.88, 4000], 'FB:7B:00': [36.4, 19, 2.89, 21000], 'AA:75:00': [42.9 + Math.sin(s / 30) * 0.2, 20, 2.95, 9000], 'C1:22:00': [33.1, 16, 3.01, 64000]};
  const adjusted = (psi, t) => (psi + 14.7) * 293.15 / (t + 273.15) - 14.7;
  const wheels = ['FL', 'FR', 'RL', 'RR'].map((id, i) => {
    const sensor = mockTireIds[id], h = sensor && heard[sensor];
    const base = {id, name: ['Front left', 'Front right', 'Rear left', 'Rear right'][i], sensor, heard: !!h};
    return h ? {...base, ageMs: h[3], rssi: -71, pressure: true, psi: +h[0].toFixed(1), adjustedPsi: +adjusted(h[0], h[1]).toFixed(1), tempC: h[1], volts: h[2]} : base;
  });
  for (const w of wheels) {
    const o = wheels.find(x => x.id === w.id[0] + (w.id[1] === 'L' ? 'R' : 'L'));
    const below = w.heard && o.heard ? o.adjustedPsi - w.adjustedPsi : 0;
    const min = w.id[0] === 'F' ? mockTireAlert.frontMin : mockTireAlert.rearMin;
    w.level = !w.heard ? 'unknown' : below >= mockTireAlert.diff || (min > 0 && w.adjustedPsi < min) ? 'low' : below >= mockTireAlert.diff / 2 ? 'watch' : 'ok';
  }
  const low = wheels.filter(w => w.level === 'low');
  const nearby = Object.entries(heard).sort((a, b) => a[1][3] - b[1][3])
    .map(([id, h]) => ({id, wheel: Object.keys(mockTireIds).find(w => mockTireIds[w] === id) || null, pressure: true, psi: +h[0].toFixed(1), ageMs: h[3], rssi: -70 - h[3] % 17, trend: id === 'C1:22:00' ? 'falling' : 'steady'}));
  return {started: true, failed: false, radio: true, packets: 412, adverts: 9630, rounds: 31, wheels, nearby, alert: mockTireAlert,
    low: {active: mockTireAlert.enabled && low.length > 0, generation: low.length ? 1 : 0, wheels: low.map(w => w.id), text: low.length ? low[0].name + ' tire ' + low[0].adjustedPsi + ' psi' : ''}};
}
function mockStartup() {
  const age = Date.now() - mockStart, done = Math.min(9, Math.floor(age / 1500));
  const checks = [['idle', 'Idle speed', 'pass', 772, 760], ['rail', 'Rail pressure', 'pass', 281, 280], ['boostSensor', 'Boost sensor', 'pass', 1012, 1009],
    ['air', 'Air mass (EGR)', 'pass', 47, 44], ['fuelSupply', 'Fuel supply pressure', 'warn', 2.45, 2.2, 'low'], ['charging', 'Charging voltage', 'pass', 14.1, null],
    ['sensorSupply', 'Sensor 5 V supply', 'pass', 5.02, 5], ['transmission', 'Transmission', 'pass', 0, null], ['faults', 'Fault codes', 'pass', 2, null, 'storedCodes']]
    .map(([id, title, state, value, reference, note], i) => ({id, title, state: i < done ? state : 'waiting', value, reference, ...(note && i < done ? {note} : {})}));
  return {active: true, generation: 1, startedAgoMs: age, finished: done >= 9, overall: done >= 9 ? 'warn' : 'waiting', startedEpoch: Math.floor(mockStart / 1000), checks};
}

// --simulate: an engine that accelerates and lifts every ~2 min, with boost
// lagging and short of its target, so the live charts have something to show.
function simulate(data) {
  const s = Date.now() / 1000, up = Math.max(0, Math.sin(s / 20)), lag = Math.max(0, Math.sin((s - 2.5) / 20)), n = () => Math.random() - 0.5;
  const v = {rpm: 760 + 1500 * up + n() * 15, idleTarget: 760, boostTarget: 1010 + 1000 * up, boost: 1010 + 1000 * lag * 0.86 + n() * 12,
    railTarget: 280 + 1000 * up, rail: 280 + 1000 * lag * 0.98 + n() * 8, lowFuel: 3.3 - 0.4 * up + n() * 0.05, lowFuelMin: 2.2,
    speed: 40 + 50 * lag, load: 20 + 70 * up, coolant: 88, battery: 14.1, mafTarget: 45 + 420 * up, maf: 48 + 400 * lag + n() * 4};
  const UNITS = {rpm: 'rpm', idleTarget: 'rpm', boost: 'hPa', boostTarget: 'hPa', rail: 'bar', railTarget: 'bar', lowFuel: 'bar', lowFuelMin: 'bar', speed: 'km/h', load: '%', coolant: '°C', battery: 'V', maf: 'kg/h', mafTarget: 'kg/h'};
  const uptime = Math.round(performance.now());
  return {...data, uptimeMs: uptime, items: data.items.map(i => (i.id in v ? {...i, value: +v[i.id].toFixed(i.id === 'lowFuel' || i.id === 'lowFuelMin' ? 2 : 0), unit: UNITS[i.id], valid: 1, stale: 0, state: 'ok', ageMs: 40, sampleMs: uptime} : i))};
}

async function proxy(req, res) {
  try {
    const r = await fetch(scanner + req.url, {signal: AbortSignal.timeout(30000)});
    const buf = Buffer.from(await r.arrayBuffer());
    res.writeHead(r.status, {'Content-Type': r.headers.get('content-type') || 'application/octet-stream', 'Cache-Control': 'no-store'});
    res.end(buf);
  } catch (e) { send(res, 502, JSON.stringify({error: 'Proxy: ' + e.message})); }
}

http.createServer(async (req, res) => {
  const url = new URL(req.url, 'http://x');
  const p = url.pathname;
  if (req.method !== 'GET' && req.method !== 'HEAD') {
    // Never forward writes. Acknowledge harmlessly so flows can be exercised.
    let body = ''; req.on('data', c => (body += c)); await new Promise(r => req.on('end', r));
    console.log('POST (not forwarded)', p, body.slice(0, 200));
    if (p === '/api/monitor/faults/ack' && args.simulate) { const id = Number(new URLSearchParams(body).get('id')); simInbox = simInbox.filter(n => n.id !== id); return send(res, 200, '{"ok":true}'); }
    if (p === '/api/audio') return scanner ? send(res, 202, JSON.stringify({queued: true})) : mockAudioPost(new URLSearchParams(body)) ? send(res, 202, JSON.stringify({queued: true})) : send(res, 409, '{"error":"Settings changed; refresh"}');
    if (p === '/api/tpms/alert' && !scanner) {
      const f = new URLSearchParams(body);
      mockTireAlert = {enabled: f.get('enabled') === '1', sound: f.get('sound') === '1', frontMin: Number(f.get('frontMin')), rearMin: Number(f.get('rearMin')), diff: Number(f.get('diff'))};
      return send(res, 200, JSON.stringify(mockTpms()));
    }
    if (p === '/api/tpms/config' && !scanner) {
      const f = new URLSearchParams(body);
      mockTireIds = {FL: f.get('fl') || '', FR: f.get('fr') || '', RL: f.get('rl') || '', RR: f.get('rr') || ''};
      return send(res, 200, JSON.stringify(mockTpms()));
    }
    if (p === '/api/tests/action') return send(res, 409, JSON.stringify({error: 'Dev server: tests are never run from here', state: 'idle', id: 0, job: 0}));
    return send(res, 200, JSON.stringify({ok: true, message: 'Dev server: not sent'}));
  }
  const isApi = p.startsWith('/api/') || p === '/log' || p === '/operator-tests.json';
  if (isApi && scanner && p !== '/api/dtc-pack/file') return proxy(req, res);
  if (p === '/api/dtc-pack/file') {
    if (scanner) return proxy(req, res);
    return fs.existsSync(pack) ? send(res, 200, fs.readFileSync(pack), 'application/octet-stream') : send(res, 404, '{"error":"no local pack"}');
  }
  if (p === '/api/history/data') return mockHistory(url, res);
  if (p === '/api/history/latest') return mockLatest(url, res);
  if (p === '/api/drives/file') {
    const name = path.basename(url.searchParams.get('name') || '');
    const f = path.join(fixtures, name);
    return fs.existsSync(f) ? send(res, 200, fs.readFileSync(f), 'text/csv') : send(res, 404, '{"error":"Drive log not found"}');
  }
  if (p === '/operator-tests.json') return send(res, 200, fs.readFileSync(path.join(root, 'firmware/sdcard/operator-tests.json')));
  if (p === '/api/activity-log' || p === '/log') return send(res, 200, `[00:00:01] Scanner started\n[00:00:04] Wi-Fi connected 192.168.8.233\n[00:00:09] Engine / CR2: no StartCommunication response, retrying\n`, 'text/plain');
  if (p === '/api/wifi/scan') return send(res, 200, JSON.stringify({networks: [{ssid: 'AntNet', rssi: -41, channel: 6}, {ssid: 'Neighbor', rssi: -78, channel: 11}]}));
  if (p === '/api/monitor/faults' && args.simulate) {
    const d = JSON.parse(fs.readFileSync(path.join(fixtures, FIXTURE[p])));
    const ids = new Map(simInbox.map(n => [n.module + ':' + n.fault.code, n.id]));
    d.modules = (d.modules || []).map(m => ({...m, codes: m.codes.map(c => ({...c, notificationId: ids.get(m.module + ':' + c.code) || 0}))}));
    return send(res, 200, JSON.stringify({...d, notifications: simInbox}));
  }
  if (p === '/api/sensors' && args.simulate) return send(res, 200, JSON.stringify(simulate(JSON.parse(fs.readFileSync(path.join(fixtures, FIXTURE[p]))))));
  if (p === '/api/status' && args.simulate) return send(res, 200, JSON.stringify({...JSON.parse(fs.readFileSync(path.join(fixtures, FIXTURE[p]))), connected: true, polling: true, moduleId: 0, module: 'Engine / CR2'}));
  if (p === '/api/wheels') return send(res, 200, JSON.stringify(mockWheels()));
  if (p === '/api/startup-check') return send(res, 200, JSON.stringify(mockStartup()));
  if (p === '/api/tpms') return send(res, 200, JSON.stringify(mockTpms()));
  if (p === '/api/audio' && !scanner) return send(res, 200, JSON.stringify(audioState()));
  if (FIXTURE[p]) return send(res, 200, fs.readFileSync(path.join(fixtures, FIXTURE[p])));
  if (isApi) return send(res, 404, '{"error":"No fixture"}');
  let file = path.join(dist, p === '/' ? 'index.html' : p);
  if (!file.startsWith(dist) || !fs.existsSync(file) || fs.statSync(file).isDirectory()) file = path.join(dist, 'index.html');
  send(res, 200, fs.readFileSync(file), TYPES[path.extname(file)] || 'application/octet-stream');
}).listen(port, () => console.log(`AntLink dev server on http://localhost:${port}` + (scanner ? ' (proxying GETs to ' + scanner + ')' : ' (fixtures)')));
