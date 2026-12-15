// One drive log reduced to the numbers worth comparing between drives and
// printing in the health report. All values stay in the logged (metric)
// units; pages convert for display.
import {valueAt} from './drivelog.js';
import {PAIRS, alignPair, pairSummary} from './pairs.js';
import {WHEELS, wheelSession} from './wheels.js';

// Time-weighted share of the drive where test(t) holds, sampled on a channel's own records.
function timeShare(ch, test, end) {
  if (!ch) return NaN;
  let yes = 0, all = 0;
  for (let i = 0; i < ch.t.length; i++) {
    const dt = Math.min((i + 1 < ch.t.length ? ch.t[i + 1] : end) - ch.t[i], 30);
    if (!(dt > 0)) continue;
    all += dt;
    if (test(ch.v[i], ch.t[i])) yes += dt;
  }
  return all ? yes / all : NaN;
}

// Time-weighted mean of a channel over the records where keep(v, t) holds.
function meanWhere(ch, keep, end) {
  if (!ch || ch.kind !== 'numeric') return NaN;
  let sum = 0, span = 0;
  for (let i = 0; i < ch.t.length; i++) {
    const v = ch.v[i];
    const dt = Math.min((i + 1 < ch.t.length ? ch.t[i + 1] : end) - ch.t[i], 30);
    if (!(dt > 0) || !Number.isFinite(v) || !keep(v, ch.t[i])) continue;
    sum += v * dt; span += dt;
  }
  return span ? sum / span : NaN;
}

const points = ch => Array.from(ch.t, (t, i) => [t, ch.v[i]]);

export function pairOnTarget(log, pair) {
  const a = log.channels.get(pair.log + '.' + pair.actual), t = log.channels.get(pair.log + '.' + pair.target);
  if (!a || !t || a.kind !== 'numeric' || t.kind !== 'numeric') return null;
  return pairSummary(alignPair(pair, points(a), points(t), 10));
}

export function wheelAverages(log) {
  const ch = WHEELS.map(id => log.channels.get('TCM.wheel' + id));
  if (ch.some(c => !c || c.kind !== 'numeric')) return null;
  const rows = [];
  for (const t of ch[0].t) {
    const s = ch.map(c => valueAt(c, t));
    if (s.every(Number.isFinite)) rows.push(s);
  }
  return wheelSession(rows, 100);
}

export function driveSummary(log) {
  const c = id => log.channels.get(id);
  const end = log.duration;
  const speed = c('ECU.speed') || c('TCM.speed'), rpm = c('ECU.rpm');
  const miles = c('trip.miles')?.stats.max, gallons = c('trip.gallons')?.stats.max;
  const running = rpm ? timeShare(rpm, v => v > 400, end) : NaN;
  const idle = speed && rpm ? timeShare(rpm, (v, t) => v > 400 && valueAt(speed, t) < 3, end) : NaN;
  const pairs = PAIRS.filter(p => p.mode !== 'gear').map(p => ({pair: p, summary: pairOnTarget(log, p)})).filter(x => x.summary && x.summary.total >= 10);
  const wheels = wheelAverages(log);
  let worstWheel = -1;
  if (wheels?.ready) for (let w = 0; w < 4; w++) if (worstWheel < 0 || Math.abs(wheels.average[w]) > Math.abs(wheels.average[worstWheel])) worstWheel = w;
  return {
    name: log.meta.name, number: log.meta.number, started: log.meta.started, duration: end,
    miles, gallons, mpg: gallons > 0.02 ? miles / gallons : NaN,
    avgMovingSpeed: meanWhere(speed, v => v > 3, end), maxSpeed: speed?.stats.max,
    avgRpm: meanWhere(rpm, v => v > 400, end), maxRpm: rpm?.stats.max,
    idleShare: running > 0 ? idle / running : NaN,
    avgLoad: meanWhere(c('ECU.load'), v => v >= 0, end), avgPedal: meanWhere(c('ECU.pedal1'), v => v >= 0, end),
    maxCoolant: c('ECU.coolant')?.stats.max, maxOil: c('ECU.oilTemp')?.stats.max, maxTrans: c('TCM.temp')?.stats.max,
    maxBoost: c('ECU.boost')?.stats.max, minBattery: c('ECU.battery')?.stats.min,
    pairs, wheels, worstWheel
  };
}

// Rows for a side-by-side table: [label, unit, key, digits, better] where
// better is 'high', 'low' or '' (no judgement) for colouring the change.
export const SUMMARY_ROWS = [
  ['Distance', 'mi', 'miles', 1, ''],
  ['Driving time', 's', 'duration', 0, ''],
  ['Fuel economy', 'mpg', 'mpg', 1, 'high'],
  ['Average moving speed', 'km/h', 'avgMovingSpeed', 1, ''],
  ['Top speed', 'km/h', 'maxSpeed', 0, ''],
  ['Time idling', '%', 'idleShare', 0, 'low'],
  ['Average engine speed', 'rpm', 'avgRpm', 0, ''],
  ['Average engine load', '%', 'avgLoad', 0, ''],
  ['Average pedal', '%', 'avgPedal', 0, ''],
  ['Highest coolant', '°C', 'maxCoolant', 0, 'low'],
  ['Highest engine oil', '°C', 'maxOil', 0, 'low'],
  ['Highest transmission', '°C', 'maxTrans', 0, 'low'],
  ['Highest boost', 'hPa', 'maxBoost', 0, ''],
  ['Lowest battery', 'V', 'minBattery', 2, 'high']
];
