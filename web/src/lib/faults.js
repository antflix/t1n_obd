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

export function enrichFault(pack, module, fault) {
  const family = MODULE_FAMILY[module];
  const info = pack ? describe(pack, family, fault.code, fault.subFault) : null;
  const guides = pack ? guidesFor(pack, family, fault.code, fault.subFault) : {matched: false, entries: []};
  return {...fault, module, family, familyLabel: FAMILY_LABELS[family] || family,
    title: info?.known ? info.title : pack ? 'Not in the reference catalog' : '',
    details: info?.details || [], notes: info?.notes || [], known: !!info?.known, conflict: !!info?.conflict, unmatched: !!info?.unmatched,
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
