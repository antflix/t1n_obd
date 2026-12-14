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
  const points = [];
  for (let i = 0; i < n; i++) {
    const t = now - (n - i) * step;
    const w = Math.sin(i / 9) * base * 0.06 + (Math.random() - 0.5) * base * 0.02;
    const avg = +(base + w).toFixed(2);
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
    if (p === '/api/audio') return send(res, 202, JSON.stringify({queued: true}));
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
  if (FIXTURE[p]) return send(res, 200, fs.readFileSync(path.join(fixtures, FIXTURE[p])));
  if (isApi) return send(res, 404, '{"error":"No fixture"}');
  let file = path.join(dist, p === '/' ? 'index.html' : p);
  if (!file.startsWith(dist) || !fs.existsSync(file) || fs.statSync(file).isDirectory()) file = path.join(dist, 'index.html');
  send(res, 200, fs.readFileSync(file), TYPES[path.extname(file)] || 'application/octet-stream');
}).listen(port, () => console.log(`AntLink dev server on http://localhost:${port}` + (scanner ? ' (proxying GETs to ' + scanner + ')' : ' (fixtures)')));
