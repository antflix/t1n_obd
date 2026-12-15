import {D} from './api.js';
import {pref} from './idb.js';

// Display units: US (default, matches the scanner's screens) or the ECU's metric units.
export const usingUs = () => pref('units', 'us') === 'us';
const EXTRA_US = {'hPa': ['psi', 0.014503773773, 0, 1]};

export function unitLabel(unit) {
  if (!unit) return '';
  if (unit === 'mm³/stroke') return 'mm³/stk';
  return usingUs() ? D.displayUnit(unit) : unit;
}

export function convert(value, unit, {delta = false} = {}) {
  const n = Number(value);
  if (!Number.isFinite(n)) return NaN;
  if (!usingUs()) return n;
  const r = D.displayMeasurement(n, unit, {delta});
  if (typeof r.value === 'number') return r.value;
  const e = EXTRA_US[unit];
  return e ? n * e[1] + (delta ? 0 : e[2]) : n;
}

// Useful precision per unit after conversion.
export function digitsFor(unit, value) {
  const u = unitLabel(unit);
  if (/rpm|Nm|lb-ft|hPa|\/255|raw/.test(u)) return 0;
  if (/psi/.test(u)) return Math.abs(value) >= 100 ? 0 : 1;
  if (/°F|°C|mph|km\/h|%/.test(u)) return Math.abs(value) >= 100 ? 0 : 1;
  if (/^V$|bar|gal|mi|mpg|L\/h|g\/s/.test(u)) return Math.abs(value) >= 100 ? 1 : 2;
  return Math.abs(value) >= 1000 ? 0 : Math.abs(value) >= 10 ? 1 : 2;
}

export function fmtNumber(value, digits = 1) {
  if (!Number.isFinite(value)) return '—';
  return value.toLocaleString('en-US', {maximumFractionDigits: digits, minimumFractionDigits: 0});
}

export function fmtValue(value, unit, opts = {}) {
  const n = Number(value);
  if (value === null || value === undefined || String(value).trim() === '' || !Number.isFinite(n)) return {value: (typeof value === 'number' ? '' : String(value ?? '').trim()) || '—', unit: unitLabel(unit), numeric: false};
  const v = convert(n, unit, opts);
  return {value: fmtNumber(v, opts.digits ?? digitsFor(unit, v)), unit: unitLabel(unit), numeric: true, raw: v};
}

export function convertText(text) { return usingUs() ? D.displayExpected(text) : String(text || ''); }

export function fmtDuration(seconds) {
  if (!Number.isFinite(seconds)) return '—';
  const s = Math.round(seconds), h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60), r = s % 60;
  if (h) return h + 'h ' + String(m).padStart(2, '0') + 'm';
  if (m) return m + 'm ' + String(r).padStart(2, '0') + 's';
  return r + 's';
}

export function fmtClock(seconds) {
  const s = Math.max(0, Math.floor(seconds)), h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60), r = s % 60;
  return (h ? h + ':' + String(m).padStart(2, '0') : String(m)) + ':' + String(r).padStart(2, '0');
}

export function fmtDate(date, {time = true, year = false} = {}) {
  if (!(date instanceof Date) || Number.isNaN(date.getTime())) return '—';
  return date.toLocaleString(undefined, {month: 'short', day: 'numeric', ...(year ? {year: 'numeric'} : {}), ...(time ? {hour: 'numeric', minute: '2-digit'} : {})});
}

export function fmtAgo(ms) {
  if (!Number.isFinite(ms) || ms < 0) return '—';
  const s = ms / 1000;
  if (s < 5) return 'just now';
  if (s < 60) return Math.round(s) + 's ago';
  if (s < 3600) return Math.round(s / 60) + ' min ago';
  if (s < 86400) return Math.round(s / 3600) + ' h ago';
  return Math.round(s / 86400) + ' d ago';
}

export function fmtBytes(bytes) {
  if (!Number.isFinite(bytes)) return '—';
  if (bytes >= 1048576) return (bytes / 1048576).toFixed(1) + ' MB';
  if (bytes >= 1024) return Math.round(bytes / 1024) + ' KB';
  return bytes + ' B';
}

export const esc = v => String(v ?? '').replace(/[&<>"']/g, c => ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'}[c]));

export function saveFile(name, content, type = 'text/plain') {
  const blob = content instanceof Blob ? content : new Blob([content], {type});
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url; a.download = name; document.body.appendChild(a); a.click(); a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 2000);
}
