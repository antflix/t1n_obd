// Readings the engine and transmission computers report as a requested
// (target) value next to what they measure (actual). Charting the two
// together, with the gap between them, shows when a system falls behind
// what the computer asks for: a boost leak, a weak fuel pump, a slipping
// converter or a sticking pressure regulator.
//
// Tolerances are in the ECU's own (metric) units and only colour the chart:
// a gap is "close" within warn, "off" past bad. The band is a percentage of
// the target with an absolute floor, so small targets don't flag noise.

export const PAIRS = [
  {key: 'boost', module: 0, log: 'ECU', actual: 'boost', target: 'boostTarget', title: 'Boost pressure', pct: [0.10, 0.20], abs: [50, 100]},
  {key: 'rail', module: 0, log: 'ECU', actual: 'rail', target: 'railTarget', title: 'Rail pressure', pct: [0.10, 0.20], abs: [30, 60]},
  // The ECU's air-mass target is per cylinder stroke; the scanner reports it as
  // flow (kg/h) at the current engine speed so it compares with measured air.
  {key: 'air', module: 0, log: 'ECU', actual: 'maf', target: 'mafTarget', title: 'Air mass (EGR control)', pct: [0.20, 0.35], abs: [10, 20]},
  {key: 'idle', module: 0, log: 'ECU', actual: 'rpm', target: 'idleTarget', title: 'Idle speed', targetLabel: 'Idle target', abs: [40, 100],
    // The idle target only applies at idle; above it the engine is under pedal control.
    applies: (a, t) => a < t + 300},
  {key: 'lowFuel', module: 0, log: 'ECU', actual: 'lowFuel', target: 'lowFuelMin', title: 'Low-side fuel pressure', targetLabel: 'ECU minimum', mode: 'min', pct: [0.15, 0]},
  {key: 'gear', module: 2, log: 'TCM', actual: 'gear', target: 'targetGear', title: 'Gear', targetLabel: 'Target gear', mode: 'gear'},
  {key: 'slip', module: 2, log: 'TCM', actual: 'converterSlip', target: 'converterTargetSlip', title: 'Converter slip', abs: [30, 80]},
  {key: 'shiftCurrent', module: 2, log: 'TCM', actual: 'shiftCurrentActual', target: 'shiftCurrentTarget', title: 'Shift regulator current', pct: [0.10, 0.20], abs: [20, 50]},
  {key: 'modCurrent', module: 2, log: 'TCM', actual: 'modCurrentActual', target: 'modCurrentTarget', title: 'Modulating regulator current', pct: [0.10, 0.20], abs: [20, 50]}
];

export const pairByKey = key => PAIRS.find(p => p.key === key);
export const pairsFor = module => PAIRS.filter(p => p.module === module);

// Drive-log channel ids: 'ECU.boost' -> its target 'ECU.boostTarget'.
export const LOG_TARGETS = new Map(PAIRS.map(p => [p.log + '.' + p.actual, {target: p.log + '.' + p.target, pair: p}]));

// 'ok' | 'warn' | 'bad', or null when the target does not apply.
export function pairStatus(pair, a, t) {
  if (!Number.isFinite(a) || !Number.isFinite(t)) return null;
  if (pair.applies && !pair.applies(a, t)) return null;
  if (pair.mode === 'gear') return a === t ? 'ok' : 'warn';
  if (pair.mode === 'min') return a < t ? 'bad' : a < t * (1 + pair.pct[0]) ? 'warn' : 'ok';
  const gap = Math.abs(a - t), ref = Math.abs(t);
  const limit = i => Math.max((pair.pct?.[i] || 0) * ref, pair.abs?.[i] || 0);
  return gap > limit(1) ? 'bad' : gap > limit(0) ? 'warn' : 'ok';
}

// Join two series of [t, value] (sorted by t) on the actual's timestamps,
// holding the last target seen within maxGap. Rows: {t, a, t2, dev, status}.
export function alignPair(pair, actual, target, maxGap) {
  const rows = [];
  let j = -1;
  for (const [t, a] of actual) {
    while (j + 1 < target.length && target[j + 1][0] <= t) j++;
    const tv = j >= 0 && t - target[j][0] <= maxGap ? target[j][1] : NaN;
    const ok = Number.isFinite(a) && Number.isFinite(tv);
    rows.push({t, a, target: tv, dev: ok ? a - tv : NaN, status: ok ? pairStatus(pair, a, tv) : null});
  }
  return rows;
}

// Share of rows inside, near and outside the band, for the summary line.
export function pairSummary(rows) {
  const n = {ok: 0, warn: 0, bad: 0};
  for (const r of rows) if (r.status) n[r.status]++;
  const total = n.ok + n.warn + n.bad;
  return total ? {total, ok: n.ok / total, warn: n.warn / total, bad: n.bad / total} : null;
}
