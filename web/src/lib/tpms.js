// Bluetooth tire sensor IDs, read the same way as the firmware (tpms.h):
// hex pairs, optionally separated by ":", "-" or spaces, 1 to 6 pairs.
export const TIRE_WHEELS = ['FL', 'FR', 'RL', 'RR'];

export function parseSensorId(text) {
  const t = String(text ?? '').trim();
  if (!t) return [];
  const bytes = [];
  let nibble = -1;
  for (const c of t) {
    if (c === ':' || c === '-' || c === ' ') { if (nibble >= 0) return null; continue; }
    const v = parseInt(c, 16);
    if (!/[0-9a-f]/i.test(c)) return null;
    if (nibble < 0) nibble = v;
    else { if (bytes.length >= 6) return null; bytes.push(nibble << 4 | v); nibble = -1; }
  }
  return nibble >= 0 ? null : bytes;
}

export const formatSensorId = bytes => bytes.map(b => b.toString(16).toUpperCase().padStart(2, '0')).join(':');

// Same prefix on two wheels means one sensor would feed both.
export function sameSensor(a, b) {
  const n = Math.min(a.length, b.length);
  return n > 0 && a.slice(0, n).every((v, i) => v === b[i]);
}

// Checks a draft {FL: text, ...}; returns an error message or ''.
export function checkSensorIds(draft, names) {
  const parsed = {};
  for (const w of TIRE_WHEELS) {
    const p = parseSensorId(draft[w]);
    if (!p) return names[w] + ': enter the sensor ID as the app shows it, for example AA:75:00';
    parsed[w] = p;
  }
  for (let a = 0; a < 4; a++) for (let b = a + 1; b < 4; b++)
    if (sameSensor(parsed[TIRE_WHEELS[a]], parsed[TIRE_WHEELS[b]])) return names[TIRE_WHEELS[a]] + ' and ' + names[TIRE_WHEELS[b]] + ' have the same sensor';
  return '';
}

export const TIRE_TONE = {ok: 'ok', watch: 'warn', low: 'bad', unknown: 'neutral'};
export const fmtPsi = w => !w?.heard ? '—' : !w.pressure ? '0 psi' : w.psi.toFixed(1) + ' psi';
export const fmtF = c => Number.isFinite(c) ? Math.round(c * 1.8 + 32) + ' °F' : '—';

// The tire furthest below the one across its axle, from /api/tpms.
export function tireHeadline(t) {
  const list = t?.wheels || [];
  let worst = null;
  for (const w of list) {
    if (w.level !== 'watch' && w.level !== 'low') continue;
    if (!worst || (w.level === 'low') > (worst.level === 'low')) worst = w;
  }
  if (!worst) return null;
  if (!worst.pressure) return {tone: 'bad', text: worst.name + ' tire reads 0 psi'};
  const other = list.find(o => o.id === worst.id[0] + (worst.id[1] === 'L' ? 'R' : 'L'));
  const gap = other?.pressure ? other.adjustedPsi - worst.adjustedPsi : NaN;
  return {tone: worst.level === 'low' ? 'bad' : 'warn',
    text: worst.name + ' tire is ' + (Number.isFinite(gap) ? gap.toFixed(1) + ' psi below ' + other.name.toLowerCase() : 'low') + ' (corrected to 68 °F)'};
}
