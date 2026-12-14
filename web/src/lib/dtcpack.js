// Reader for the scanner's fault-reference pack (/dtc/pack.bin), the same file
// the touchscreen uses. Layout: scripts/build_dtc_pack.py. The browser downloads
// it once per pack version and keeps it in IndexedDB.
import {download, getJson} from './api.js';
import {idb} from './idb.js';

const MAGIC = 'T1NDTCP1';
export const FAMILY_LABELS = {
  cr2: 'Engine (CR2)', cr3: 'Engine (CR3)', egs: 'Transmission (EGS)', ewm: 'Shift lever (EWM)', abs: 'ABS brakes',
  esp: 'Stability (ESP)', airbag: 'Airbag / SRS', alarm: 'Alarm (SSM)', ki: 'Instrument cluster', radio: 'Radio',
  park: 'Park assist', wsp: 'Immobilizer', zv: 'Central locking', hzr: 'Heating & A/C', zhe: 'Cabin heater', zuh: 'Heater booster'
};
// Scanner module id -> pack family.
export const MODULE_FAMILY = ['cr2', 'abs', 'egs', 'hzr', 'ewm', 'ki'];

function fnv1a(bytes, from) {
  let h = 0x811c9dc5;
  for (let i = from; i < bytes.length; i++) { h ^= bytes[i]; h = Math.imul(h, 16777619) >>> 0; }
  return h >>> 0;
}

export function parsePack(buffer) {
  const bytes = new Uint8Array(buffer), view = new DataView(buffer);
  const ascii = (at, n) => { let s = ''; for (let i = 0; i < n && bytes[at + i]; i++) s += String.fromCharCode(bytes[at + i]); return s; };
  if (bytes.length < 52 || ascii(0, 8) !== MAGIC) throw new Error('Not a fault-reference pack');
  const u32 = at => view.getUint32(at, true), u16 = at => view.getUint16(at, true);
  const header = {version: u32(8), size: u32(12), checksum: u32(16), strAt: u32(20), strSize: u32(24), famAt: u32(28), famCount: u32(32), procAt: u32(36), procCount: u32(40), source: u32(44)};
  if (header.size !== bytes.length) throw new Error('Fault library is incomplete');
  if (fnv1a(bytes, 52) !== header.checksum) throw new Error('Fault library checksum failed');
  const decoder = new TextDecoder('utf-8');
  const strCache = new Map();
  const str = off => {
    if (!off) return '';
    let s = strCache.get(off);
    if (s !== undefined) return s;
    const start = header.strAt + off;
    let end = start;
    while (end < bytes.length && bytes[end]) end++;
    s = decoder.decode(bytes.subarray(start, end));
    strCache.set(off, s);
    return s;
  };
  const families = [];
  for (let i = 0; i < header.famCount; i++) {
    const at = header.famAt + i * 32;
    const f = {id: ascii(at, 8), label: str(u32(at + 8)), recordsAt: u32(at + 12), recordCount: u16(at + 16), guideCount: u16(at + 18), guidesAt: u32(at + 20), libraryCount: u16(at + 24), libraryAt: u32(at + 28)};
    f.records = Array.from({length: f.recordCount}, (_, k) => {
      const r = f.recordsAt + k * 28;
      return {code: ascii(r, 8), subFault: bytes[r + 9] & 1 ? bytes[r + 8] : null, page: u16(r + 10),
        get label() { return str(u32(r + 12)); }, get meaning() { return str(u32(r + 16)); },
        get definition() { return str(u32(r + 20)); }, get notes() { return str(u32(r + 24)); }};
    });
    f.guides = Array.from({length: f.guideCount}, (_, k) => {
      const g = f.guidesAt + k * 28, count = bytes[g + 10];
      return {code: ascii(g, 8), kind: bytes[g + 8], flags: bytes[g + 9], values: Array.from(bytes.subarray(g + 12, g + 12 + count)),
        procedure: u16(g + 20), get variant() { return str(u32(g + 24)); }};
    });
    f.library = Array.from({length: f.libraryCount}, (_, k) => {
      const l = f.libraryAt + k * 12;
      return {get variant() { return str(u32(l)); }, get aliases() { return str(u32(l + 4)).split('\n').filter(Boolean); }, procedure: u16(l + 8), flags: bytes[l + 10]};
    });
    families.push(f);
  }
  const procCache = new Map();
  function procedure(index) {
    if (procCache.has(index)) return procCache.get(index);
    if (!(index >= 0 && index < header.procCount)) return null;
    const at = header.procAt + index * 32;
    const p = {index, title: str(u32(at)), conditions: str(u32(at + 4)), causes: str(u32(at + 8)), sourceFile: str(u32(at + 12)),
      sourceId: str(u32(at + 16)), pages: str(u32(at + 20)), entryStep: u16(at + 24), stepCount: u16(at + 26), steps: new Map()};
    const stepsAt = u32(at + 28);
    for (let k = 0; k < p.stepCount; k++) {
      const s = stepsAt + k * 28, choiceCount = bytes[s + 20], choicesAt = u32(s + 24);
      const step = {number: u16(s), terminal: bytes[s + 2] === 1, review: bytes[s + 3] === 1, text: str(u32(s + 4)),
        reviewReason: str(u32(s + 12)), pages: str(u32(s + 16)), choices: []};
      for (let c = 0; c < choiceCount; c++) {
        const ch = choicesAt + c * 12;
        step.choices.push({label: str(u32(ch)), text: str(u32(ch + 4)), target: u16(ch + 8), unresolved: bytes[ch + 10] === 1});
      }
      p.steps.set(step.number, step);
    }
    procCache.set(index, p);
    return p;
  }
  const byId = new Map(families.map(f => [f.id, f]));
  return {header, source: str(header.source), families, family: id => byId.get(id), procedure, procedureCount: header.procCount};
}

// Code descriptions and troubleshooting entries, by the firmware's rules
// (fault_reference.h resolve / dtc_pack.h findGuides): a sub-fault counts only
// for its own module kind (engine CR2 mask, transmission EGS symptom); a CR2
// record matches when every bit of its mask is set, an EGS record by value; a
// disputed definition shows no procedures; entries are one per procedure.
const SUB_KIND = {cr2: 'cr2-mask', egs: 'egs-symptom'};
function usableSub(family, sub) {
  return !!(sub && sub.state === 'known' && Number.isInteger(sub.value) && SUB_KIND[family] === sub.kind);
}
function recordMatches(kind, value, r) {
  if (r.subFault === null) return false;
  return kind === 'cr2-mask' ? r.subFault > 0 && (value & r.subFault) === r.subFault : r.subFault === value;
}
export function describe(pack, family, code, sub) {
  const f = pack?.family(family);
  if (!f) return null;
  const records = f.records.filter(r => r.code === code);
  if (!records.length) return {known: false, title: '', details: [], notes: [], page: 0, conflict: false, subKnown: false};
  const titles = [...new Set(records.map(r => r.label).filter(Boolean))];
  const subKnown = usableSub(family, sub);
  const selected = subKnown ? records.filter(r => recordMatches(sub.kind, sub.value, r)) : [];
  const conflict = selected.some(r => r.definition && r.meaning && r.definition !== r.meaning && r.notes && /differs|guide says/i.test(r.notes));
  return {known: true, title: titles.join(' / '), subKnown, conflict, unmatched: subKnown && !selected.length,
    details: [...new Set(selected.map(r => r.definition || r.meaning || r.label).filter(Boolean))],
    notes: [...new Set(selected.map(r => r.notes).filter(Boolean))],
    page: records.find(r => r.page)?.page || 0, records};
}

export function guidesFor(pack, family, code, sub) {
  const f = pack?.family(family);
  if (!f) return {matched: false, entries: [], all: []};
  const known = usableSub(family, sub);
  const kind = sub?.kind === 'cr2-mask' ? 1 : 2;
  const all = onePerProcedure(f.guides.filter(g => g.code === code));
  if (known && describe(pack, family, code, sub)?.conflict) return {matched: true, conflict: true, entries: [], all};
  if (!known) return {matched: false, entries: all, all};
  const entries = all.filter(g => (g.flags & 1) && g.kind === kind && g.values.some(v => kind === 1 ? v && !(v & (v - 1)) && (sub.value & v) === v : v === sub.value));
  return {matched: true, entries, all};
}
function onePerProcedure(list) {
  const seen = new Set(), out = [];
  for (const g of list) if (!seen.has(g.procedure) && out.length < 16) { seen.add(g.procedure); out.push(g); }
  return out;
}

// Manual text arrives as one block per line: first character is the kind.
export const BLOCK_KINDS = {W: 'warning', C: 'caution', N: 'note', A: 'action', Q: 'question', V: 'verify', G: 'goto', D: 'done', L: 'field', H: 'heading', P: 'para', B: 'cause'};
export function blocks(text) {
  return String(text || '').split('\n').filter(Boolean).map(line => {
    const kind = BLOCK_KINDS[line[0]] || 'para';
    let body = BLOCK_KINDS[line[0]] ? line.slice(1) : line, label = '';
    if (kind === 'field') { const i = body.indexOf('\x1f'); if (i >= 0) { label = body.slice(0, i); body = body.slice(i + 1); } }
    return {kind, label, text: body};
  });
}

// ---- loading ---------------------------------------------------------------
let loaded = null, loading = null;
export function packState() { return loaded; }

export function loadPack({onProgress, force = false} = {}) {
  if (loaded && !force) return Promise.resolve(loaded);
  if (loading && !force) return loading;
  loading = (async () => {
    let status = null;
    try { status = await getJson('/api/dtc-pack'); } catch { /* offline: try the cache */ }
    const key = status?.sha256 ? 'dtcpack:' + status.sha256 : null;
    let buffer = key ? await idb.get(key) : null;
    if (!buffer && !status) {
      const last = await idb.get('dtcpack:last');
      buffer = last ? await idb.get(last) : null;
      if (!buffer) throw new Error('Fault library unavailable: scanner offline and nothing saved on this device');
    }
    if (!buffer) {
      if (!status.loaded) throw new Error(status.error || 'The scanner has no fault library installed');
      buffer = await download('/api/dtc-pack/file', {type: 'buffer', onProgress});
      parsePack(buffer); // validate before caching
      for (const old of await idb.keys()) if (String(old).startsWith('dtcpack:') && old !== key && old !== 'dtcpack:last') idb.del(old);
      await idb.set(key, buffer); await idb.set('dtcpack:last', key);
    }
    loaded = parsePack(buffer);
    loaded.status = status;
    return loaded;
  })().finally(() => { loading = null; });
  return loading;
}
