import {D} from './api.js';
import {describe, guidesFor, MODULE_FAMILY, FAMILY_LABELS} from './dtcpack.js';
import rules from '../../../data/dtc_metric_rules.json';

export const MODULE_NAMES = ['Engine', 'ABS', 'Transmission', 'Climate', 'Shift lever', 'Instrument cluster'];
export const MODULE_DETAIL = ['CR2 / EDC15C6', 'ABSBR901', 'EGS52', 'HZR / KL', 'EWM', 'KI'];
export const EVENT_LABELS = {BASELINE: 'Present at first scan', NEW: 'Newly set', STATUS_CHANGED: 'Status changed', NOT_REPORTED: 'No longer reported', SUBFAULT_CHANGED: 'Failure type changed'};
export const EVENT_TONE = {BASELINE: 'info', NEW: 'bad', STATUS_CHANGED: 'warn', NOT_REPORTED: 'ok', SUBFAULT_CHANGED: 'warn'};

// Engine status byte bits 5-6: 3 = present now, otherwise stored (touchscreen rule).
export function faultState(module, rawStatus) {
  const status = parseInt(rawStatus, 16);
  if (module !== 0 || !Number.isFinite(status)) return null;
  return ((status >> 5) & 3) === 3 ? {label: 'Active', tone: 'bad', detail: 'Reported as present during the last scan'} : {label: 'Stored', tone: 'warn', detail: 'Stored in memory, not present during the last scan'};
}

// Plain-language wording for codes that report several conditions at once.
// Built from the reported failure bits, so it reads the same whichever
// version of the fault library the scanner has loaded.
const listNumbers = n => (n.length === 1 ? String(n[0]) : n.slice(0, -1).join(', ') + ' and ' + n[n.length - 1]);
const GLOW_PLUG_REF = {1: 'R17', 2: 'R16', 3: 'R15', 4: 'R14', 5: 'R13'};
export function plainExplanation(family, code, sub) {
  const known = sub && sub.state === 'known' && Number.isInteger(sub.value);
  if (family === 'cr2' && code === 'P1481' && known && sub.kind === 'cr2-mask') {
    // Bits 1, 2, 4, 8 and 16 are the glow plugs on cylinders 1-5, as in the
    // Sprinter code guide and the per-cylinder factory procedures. The CR2
    // definition also has a sixth channel, which is not a cylinder on the OM612.
    const cylinders = [1, 2, 3, 4, 5].filter(n => sub.value & (1 << (n - 1)));
    if (!cylinders.length) return null;
    const one = cylinders.length === 1;
    return {
      summary: 'Glow plug' + (one ? ' on cylinder ' : 's on cylinders ') + listNumbers(cylinders) + ' reported faulty',
      details: cylinders.map(n => 'Cylinder ' + n + ' glow plug (' + GLOW_PLUG_REF[n] + ')'),
      meaning: 'The glow-plug controller checks each plug and reported ' + (one ? 'this one' : 'these') + '. A burned-out plug is the most common cause, ' +
        'but a broken wire or loose connector on that plug sets the same code, so measure the plug before buying parts. ' +
        'Start troubleshooting walks through the factory glow-plug test.'
    };
  }
  return null;
}

export function enrichFault(pack, module, fault) {
  const family = MODULE_FAMILY[module];
  const info = pack ? describe(pack, family, fault.code, fault.subFault) : null;
  const guides = pack ? guidesFor(pack, family, fault.code, fault.subFault) : {matched: false, entries: []};
  const plain = info?.known ? plainExplanation(family, fault.code, fault.subFault) : null;
  return {...fault, module, family, familyLabel: FAMILY_LABELS[family] || family,
    title: info?.known ? info.title : pack ? 'Not in the reference catalog' : '',
    summary: plain?.summary || info?.details?.[0] || '', meaning: plain?.meaning || '',
    details: plain ? plain.details : info?.details || [], notes: plain ? [] : info?.notes || [],
    libraryLoaded: !!pack, known: !!info?.known, conflict: !!info?.conflict, unmatched: !!info?.unmatched,
    guides, state: faultState(module, fault.rawStatus), subLabel: D.subFaultLabel({...fault, module})};
}

// Related readings from the reviewed metric rules: match the fault text against aliases.
export function relatedMetrics(family, ...texts) {
  const hay = texts.join(' ').toLowerCase();
  const out = new Map();
  for (const rule of rules.rules || []) {
    if ((rule.excludeAliases || []).some(a => hay.includes(a))) continue;
    if (!(rule.aliases || []).some(a => hay.includes(a))) continue;
    for (const [role, list] of [['primary', rule.metrics], ['supporting', rule.supporting], ['context', rule.context]]) {
      for (const id of list?.[family] || []) if (!out.has(id)) out.set(id, role);
    }
  }
  return [...out].map(([id, role]) => ({id, role})).slice(0, 8);
}

export function searchUrl(fault) {
  return 'https://www.google.com/search?q=' + encodeURIComponent([fault.code, 'Sprinter T1N', FAMILY_LABELS[fault.family] || ''].filter(Boolean).join(' '));
}
