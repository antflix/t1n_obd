// Parser and analysis helpers for scanner drive logs (drive-NNNNN.csv).
// Format: comment header, then "elapsed_s,source,key,value,unit". One row per
// changed reading; a blank value means the reading was lost.
import labels from '../generated/labels.json';

const GEAR_KEYS = new Set(['gear', 'targetGear', 'recognizedGear', 'selector']);
const GEAR_ORDER = ['P', 'R', 'N', 'D', '1', '2', '3', '4', '5', 'Calculating', 'Implausible', 'Inactive'];
const TRUE_WORDS = new Set(['on', 'active', 'yes', 'closed', 'slipping', 'locked']);
const FALSE_WORDS = new Set(['off', 'inactive', 'no', 'open']);
export const SOURCE_LABELS = {ECU: 'Engine', TCM: 'Transmission', HVAC: 'Climate', ABS: 'ABS', KI: 'Cluster', EWM: 'Shift lever', TPMS: 'Tires', trip: 'Trip', calc: 'Calculated'};
// Tire sensor rows (39_tpms.ino): pressureFL, tempRR, ...
const TIRE_KEY = /^(pressure|temp)(FL|FR|RL|RR)$/;
const TIRE_NAME = {FL: 'Front left', FR: 'Front right', RL: 'Rear left', RR: 'Rear right'};

export function humanize(key) {
  const tire = TIRE_KEY.exec(key);
  if (tire) return TIRE_NAME[tire[2]] + ' tire ' + (tire[1] === 'pressure' ? 'pressure' : 'temperature');
  return labels[key] || key.replace(/([a-z])([A-Z0-9])/g, '$1 $2').replace(/^./, c => c.toUpperCase());
}

function splitCsv(line) {
  if (line.indexOf('"') < 0) return line.split(',');
  const out = [];
  let cur = '', quoted = false;
  for (let i = 0; i < line.length; i++) {
    const c = line[i];
    if (quoted) {
      if (c === '"') { if (line[i + 1] === '"') { cur += '"'; i++; } else quoted = false; }
      else cur += c;
    } else if (c === '"') quoted = true;
    else if (c === ',') { out.push(cur); cur = ''; }
    else cur += c;
  }
  out.push(cur);
  return out;
}

export function parseDriveLog(text, name = '') {
  const meta = {name, firmware: '', started: null, number: null};
  const raw = new Map();
  const events = [];
  let duration = 0;
  const lines = text.split(/\r?\n/);
  for (const line of lines) {
    if (!line) continue;
    if (line[0] === '#') {
      let m = line.match(/drive log (\d+), firmware (.+)$/i);
      if (m) { meta.number = Number(m[1]); meta.firmware = m[2].trim(); }
      m = line.match(/Started (\d{4}-\d\d-\d\d \d\d:\d\d:\d\d) UTC/);
      if (m) meta.started = new Date(m[1].replace(' ', 'T') + 'Z');
      continue;
    }
    if (line.startsWith('elapsed_s,')) continue;
    const f = splitCsv(line);
    if (f.length < 4) continue;
    const t = Number(f[0]);
    if (!Number.isFinite(t)) continue;
    if (t > duration) duration = t;
    const source = f[1], key = f[2], value = f[3].trim();
    let unit = (f[4] || '').trim();
    if (source === 'event') { events.push({t, text: f[3].trim()}); continue; }
    const id = source + '.' + key;
    // Older firmware logged air mass in g/s from one ECU group and kg/h from another.
    let text = value;
    if (id === 'ECU.maf' && unit === 'g/s') { text = value === '' ? '' : (Number(value) * 3.6).toFixed(1); unit = 'kg/h'; }
    let ch = raw.get(id);
    if (!ch) { ch = {id, source, key, unit, t: [], s: []}; raw.set(id, ch); }
    if (unit && !ch.unit) ch.unit = unit;
    ch.t.push(t); ch.s.push(text);
  }
  const channels = new Map();
  for (const ch of raw.values()) channels.set(ch.id, finish(ch));
  addDerived(channels);
  return {meta, channels, events, duration};
}

function finish(ch) {
  const n = ch.t.length;
  let numeric = 0, blank = 0;
  for (const s of ch.s) { if (s === '') blank++; else if (Number.isFinite(Number(s))) numeric++; }
  const t = Float64Array.from(ch.t);
  const out = {id: ch.id, source: ch.source, key: ch.key, unit: ch.unit, label: humanize(ch.key), t, count: n};
  const gearLike = GEAR_KEYS.has(ch.key);
  if (!gearLike && numeric === n - blank) {
    out.kind = 'numeric';
    out.v = Float64Array.from(ch.s, s => (s === '' ? NaN : Number(s)));
  } else {
    const words = [...new Set(ch.s.filter(s => s !== ''))];
    const binary = !gearLike && words.every(w => TRUE_WORDS.has(w.toLowerCase()) || FALSE_WORDS.has(w.toLowerCase()) || /->/.test(w));
    if (binary) {
      out.kind = 'state';
      out.categories = ['Off', 'On'];
      out.words = words;
      out.v = Float64Array.from(ch.s, s => {
        if (s === '') return NaN;
        const w = s.toLowerCase().split('->').pop().trim();
        return TRUE_WORDS.has(w) ? 1 : 0;
      });
    } else {
      out.kind = 'category';
      const cats = words.sort((a, b) => order(a) - order(b));
      out.categories = cats;
      const index = new Map(cats.map((c, i) => [c, i]));
      out.v = Float64Array.from(ch.s, s => (s === '' ? NaN : index.get(s)));
    }
    out.text = ch.s;
  }
  out.stats = stats(out);
  return out;
}

function order(word) {
  const i = GEAR_ORDER.indexOf(word);
  return i >= 0 ? i : 100 + word.charCodeAt(0);
}

export function stats(ch) {
  const v = ch.v;
  let min = Infinity, max = -Infinity, sum = 0, n = 0, weighted = 0, span = 0;
  for (let i = 0; i < v.length; i++) {
    const x = v[i];
    if (!Number.isFinite(x)) continue;
    if (x < min) min = x;
    if (x > max) max = x;
    sum += x; n++;
    const dt = i + 1 < v.length ? ch.t[i + 1] - ch.t[i] : 0;
    if (dt > 0 && dt < 120) { weighted += x * dt; span += dt; }
  }
  if (!n) return {n: 0, min: NaN, max: NaN, mean: NaN, avg: NaN, p95: NaN};
  const sorted = Array.from(v).filter(Number.isFinite).sort((a, b) => a - b);
  const p = q => sorted[Math.min(sorted.length - 1, Math.floor(q * sorted.length))];
  return {n, min, max, mean: sum / n, avg: span ? weighted / span : sum / n, p5: p(0.05), p50: p(0.5), p95: p(0.95)};
}

// Value held from the most recent sample at or before t (logs only record changes).
export function valueAt(ch, t) {
  if (!ch) return NaN;
  const ts = ch.t;
  let lo = 0, hi = ts.length - 1, best = -1;
  while (lo <= hi) { const mid = (lo + hi) >> 1; if (ts[mid] <= t) { best = mid; lo = mid + 1; } else hi = mid - 1; }
  return best < 0 ? NaN : ch.v[best];
}

function derive(channels, id, key, label, unit, a, b, fn) {
  const A = channels.get(a), B = channels.get(b);
  if (!A || !B || A.kind !== 'numeric' || B.kind !== 'numeric') return;
  const times = [...new Set([...A.t, ...B.t])].sort((x, y) => x - y);
  const t = Float64Array.from(times);
  const v = Float64Array.from(times, x => fn(valueAt(A, x), valueAt(B, x)));
  const ch = {id, source: 'calc', key, unit, label, kind: 'numeric', t, v, count: t.length, derived: true};
  ch.stats = stats(ch);
  channels.set(id, ch);
}

// Air-mass target as flow (kg/h), for logs recorded before the scanner logged it:
// mg per cylinder stroke x five cylinders, each drawing every second revolution.
export const airTargetKgh = (mgPerStroke, rpm) => mgPerStroke * rpm * 2.5 * 60 / 1e6;
function deriveAirTarget(channels) {
  const M = channels.get('ECU.airMassTarget'), R = channels.get('ECU.rpm');
  if (channels.has('ECU.mafTarget') || !M || !R || M.kind !== 'numeric' || R.kind !== 'numeric') return;
  const t = M.t;
  const v = Float64Array.from(t, (x, i) => { const rpm = valueAt(R, x); return rpm > 400 ? airTargetKgh(M.v[i], rpm) : NaN; });
  const ch = {id: 'ECU.mafTarget', source: 'ECU', key: 'mafTarget', unit: 'kg/h', label: humanize('mafTarget'), kind: 'numeric', t, v, count: t.length, derived: true};
  ch.stats = stats(ch);
  channels.set(ch.id, ch);
}

function addDerived(channels) {
  deriveAirTarget(channels);
  derive(channels, 'calc.boostError', 'boostError', 'Boost error (actual − target)', 'hPa', 'ECU.boost', 'ECU.boostTarget', (a, b) => a - b);
  derive(channels, 'calc.railError', 'railError', 'Rail pressure error (actual − target)', 'bar', 'ECU.rail', 'ECU.railTarget', (a, b) => a - b);
  derive(channels, 'calc.slipError', 'slipError', 'Converter slip error (actual − target)', 'rpm', 'TCM.converterSlip', 'TCM.converterTargetSlip', (a, b) => a - b);
  derive(channels, 'calc.mpg', 'mpg', 'Trip fuel economy (running)', 'mpg', 'trip.miles', 'trip.gallons', (m, g) => (g > 0.02 ? m / g : NaN));
}

// Ready-made views for common questions.
export const PRESETS = [
  {id: 'overview', label: 'Drive overview', icon: 'gauge', channels: ['ECU.speed', 'ECU.rpm', 'ECU.pedal1', 'ECU.load', 'TCM.gear']},
  {id: 'temps', label: 'Temperatures', icon: 'thermo', channels: ['ECU.coolant', 'ECU.oilTemp', 'TCM.temp', 'ECU.intake', 'ECU.fuelTemp']},
  {id: 'boost', label: 'Boost & air', icon: 'wind', channels: ['ECU.boost', 'ECU.boostTarget', 'calc.boostError', 'ECU.maf', 'ECU.mafTarget', 'ECU.rpm']},
  {id: 'fuel', label: 'Fuel system', icon: 'fuel', channels: ['ECU.rail', 'ECU.railTarget', 'calc.railError', 'ECU.lowFuel', 'ECU.fuelQty', 'ECU.fuelRate']},
  {id: 'shifts', label: 'Shift quality', icon: 'gear', channels: ['TCM.gear', 'TCM.targetGear', 'TCM.turbineRpm', 'TCM.outputRpm', 'TCM.converterSlip', 'TCM.converterTargetSlip']},
  {id: 'solenoids', label: 'Solenoids & TCC', icon: 'chip', channels: ['TCM.sol1245Feedback', 'TCM.sol23Feedback', 'TCM.sol34Feedback', 'TCM.tccActive', 'TCM.upshift', 'TCM.downshift', 'TCM.tccDuty']},
  {id: 'electrical', label: 'Electrical', icon: 'bolt', channels: ['TCM.battery', 'TCM.valveSupply', 'TCM.sensorSupply', 'ECU.battery']},
  {id: 'wheels', label: 'Wheel speeds', icon: 'wheel', channels: ['TCM.wheelFL', 'TCM.wheelFR', 'TCM.wheelRL', 'TCM.wheelRR', 'TCM.speed']},
  {id: 'economy', label: 'Fuel economy', icon: 'leaf', channels: ['calc.mpg', 'trip.miles', 'trip.gallons', 'ECU.speed', 'ECU.fuelRate']}
];

// Index rows (index.csv) -> drive summaries.
export function parseIndex(text) {
  const lines = text.trim().split(/\r?\n/);
  const head = splitCsv(lines.shift() || '');
  return lines.map(line => {
    const f = splitCsv(line), r = Object.fromEntries(head.map((h, i) => [h, f[i]]));
    const num = k => (r[k] === undefined || r[k] === '' ? null : Number(r[k]));
    const epoch = num('started_utc_epoch');
    return {name: r.file, started: epoch ? new Date(epoch * 1000) : null, duration: num('duration_s'), miles: num('miles'),
      gallons: num('gallons_calibrated') ?? num('gallons_ecu'), mpg: num('mpg_calibrated'), maxMph: num('max_mph'),
      rows: num('rows'), events: num('events'), bytes: num('bytes')};
  }).filter(r => r.name);
}
