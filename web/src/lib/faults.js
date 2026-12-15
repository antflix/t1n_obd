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

// Plain-language wording for codes whose reference text needs context to
// make sense. Built from the reported failure bits, so it doesn't depend on
// how the fault library words each bit.
const listNumbers = n => (n.length === 1 ? String(n[0]) : n.slice(0, -1).join(', ') + ' and ' + n[n.length - 1]);
export function plainExplanation(family, code, sub) {
  const known = sub && sub.state === 'known' && Number.isInteger(sub.value);
  if (family === 'cr2' && code === 'P1481' && known && sub.kind === 'cr2-mask') {
    // Bits 0-4 are glow channels 1-5. The CR2 definition has a sixth channel,
    // which is not a cylinder on the five-cylinder OM612 (docs/dtc_subtype_research).
    const channels = [1, 2, 3, 4, 5].filter(n => sub.value & (1 << (n - 1)));
    if (!channels.length) return null;
    const which = (channels.length === 1 ? 'channel ' : 'channels ') + listNumbers(channels);
    return {
      summary: 'Engine computer flagged glow-plug ' + which,
      details: ['The engine computer flagged glow-plug ' + which + '.'],
      meaning: 'The channel number only pins down the exact plug when the glow-plug controller checks each plug separately, and that has not been confirmed for this van. So treat ' + (channels.length === 1 ? 'it' : 'them') +
        ' as where to start, not as proof: check the resistance of every glow plug and its wiring, beginning with cylinder' + (channels.length === 1 ? ' ' : 's ') + listNumbers(channels) + '.'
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
    referenceText: plain ? info.details : [],
    details: plain ? plain.details : info?.details || [], notes: plain ? [] : info?.notes || [],
    known: !!info?.known, conflict: !!info?.conflict, unmatched: !!info?.unmatched,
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
