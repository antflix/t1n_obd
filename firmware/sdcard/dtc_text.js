// Readable layout for troubleshooting text extracted from the service manuals.
//
// The extracted text keeps the printed page's line wraps ("in accordance with
// the Service Infor-\nmation."), writes warnings in capitals and runs notes,
// actions and the question together. This module rebuilds sentences and labels
// each piece so the web viewer and the touchscreen can lay it out. It never
// changes the instruction itself: only line wraps, word splits, letter case of
// all-capital passages, spacing and a few extraction artifacts.
//
// Used by troubleshooting.js in the browser, and by scripts/build_dtc_pack.py
// (through scripts/dtc_text_cli.mjs) for the touchscreen's fault-reference pack.
//
// A block is {k, t} with k one of:
//   warning, caution, note  callouts
//   action                  an instruction (numbered in a step)
//   question                the step's yes/no question
//   verify                  "Perform ... VERIFICATION TEST" after a repair
//   goto                    "Go To 4" (n holds the step)
//   done                    "Test complete."
//   field                   labelled value (label in l): When monitored, Set condition
//   heading                 the condition name at the top of a conditions block
//   para                    any other text
// Inside t, BOLD and END mark emphasis: measurements ("5.0 ohms") and names the
// manual prints in capitals ("ROAD TEST VERIFICATION - VER-2").

export const BOLD = '\u0002', END = '\u0003';

// Abbreviations kept in capitals when an all-capital passage is converted.
// Words with a digit (B101, NAG1, C2, VER-2) always keep their capitals.
const ACRONYMS = new Set(('A/C ABS AC ACM ADR AECM APP ASD ASR ATC ATF AUX CAB CD CDI CHM CKP CKT CMP CTM CTRL DC DLC DRB DRBIII ' +
  'DTC DTCS ECM ECT ECU EDW EEPROM EGR EGS EIS EMI ESP ETR EVAP EWM HBM HVAC HZR IAT IC ID III KOEO KOER LED LIN MAF MAP MIL ' +
  'NAG NTC OBD ORC PCM PDC PEP PSI PWM RF RFH RKE RPM SBT SKIM SKREEM SLA SRS SSM TCC TCM TPS TSB VER VSS WSP ZHE ZUH ' +
  'A/D CMP/CKP CKP/CMP OK RKE/SKREEM').split(' '));
// CAN is the bus only before one of these; otherwise it is the verb.
const CAN_BUS = /^(BUS|C|B|MESSAGE|MESSAGES|COMMUNICATION|CIRCUIT|CIRCUITS|ID|LINE|LINES|DATA|NETWORK|HIGH|LOW|\(\+\)|\(-\))$/;
// Words the manuals hyphenate on purpose; a line-end split of these keeps its hyphen.
const COMPOUNDS = new Set(['pre-test', 'high-pressure', 'low-pressure', 'high-side', 'low-side', 'run-down', 'under-voltage',
  'over-voltage', 'start-up', 'run-start', 'after-run', 're-check', 'can-id', 'low-idle', 'non-powered', 'limp-in', 'a-pillar',
  'b-pillar', 'c-pillar', 'on-off', 'k-line', 'k-abs']);
// The step's closing prompt: a question, or a pick-the-reading instruction.
const QUESTION = /\?$|^(?:Is|Are|Does|Do|Did|Was|Were|Has|Have|Can|Could|Will|Select|Choose|Pick)\b/;
const SMALL = new Set(['a', 'an', 'and', 'as', 'at', 'by', 'for', 'from', 'in', 'into', 'of', 'on', 'or', 'per', 'the', 'to', 'vs', 'with']);
// A line this long that ends without punctuation was wrapped by the page.
const WRAP_WIDTH = 50;
const JOINERS = /(?:,|\b(?:a|an|and|or|the|to|of|with|in|into|on|at|by|for|from|between|than|is|are|while|if|then|that|which|any))$/i;
const UNIT = /(?:\+\/-\s*|±\s*)?\b(?:\d{1,3}(?:,\d{3})+|\d+)(?:\.\d+)?(?:\s*(?:-|to)\s*\d+(?:\.\d+)?)?\s*(?:ohms?|Ω|volts?|mV|amps?|mA|psi|PSI|bar|kPa|°\s?[CF]|%|rpm|RPM|ms|milliseconds?|seconds?|minutes?|inches|Hz|kHz|V|A)(?![A-Za-z])/g;

export function clean(raw) {
  return String(raw ?? '').replace(/\r/g, '').replace(/\t/g, ' ')
    .replace(/[‘’]/g, "'").replace(/[“”]/g, '"')
    .replace(/DRB\s?III[t®]/g, 'DRBIII').replace(/\bDRB IIIt\b/g, 'DRBIII')
    .replace(/\b(DTC|ECU|TSB)'[sS]\b/g, '$1s').replace(/\bDTCS\b/g, 'DTCs')
    .replace(/(^|[^.])\.\.(?!\.)/g, '$1.');
}

// Physical lines -> logical lines (sentences and keyword lines). '' marks a blank line.
export function reflow(raw) {
  const out = [];
  let cur = '', last = 0;
  const flush = () => { if (cur) out.push(cur.replace(/\s{2,}/g, ' ').trim()); cur = ''; last = 0; };
  for (const physical of clean(raw).split('\n')) {
    const line = physical.trim();
    if (!line) { flush(); if (out.length && out[out.length - 1] !== '') out.push(''); continue; }
    if (!cur) { cur = line; last = line.length; continue; }
    if (/^(?:NOTE|Note|WARNING|Warning|CAUTION|Caution)\s*:|^Perform\b|^Go\s+To\s+\d|^(?:When Monitored|Set Condition)s?\s*:/.test(line)) {
      flush(); cur = line; last = line.length; continue;
    }
    const split = /([A-Za-z]+)-$/.exec(cur), head = /^[A-Za-z]+/.exec(line);
    if (split && head) {
      const word = (split[1] + '-' + head[0]).toLowerCase();
      cur = COMPOUNDS.has(word) ? cur + line : cur.slice(0, -1) + line;
    } else if (/^[a-z0-9(]/.test(line) || (!/[.?!:]$/.test(cur) && (last >= WRAP_WIDTH || JOINERS.test(cur)))) {
      cur += ' ' + line;
    } else { flush(); cur = line; }
    last = line.length;
  }
  flush();
  while (out.length && out[out.length - 1] === '') out.pop();
  return out;
}

const letters = s => s.replace(/[^A-Za-z]/g, '');
export function shouting(s) { const l = letters(s.replace(/\b(DTC|ECU|TSB)s\b/g, '$1S')); return l.length >= 4 && l === l.toUpperCase(); }

function keepCaps(word, next) {
  const core = word.replace(/^[^A-Za-z0-9/]+|[^A-Za-z0-9/]+$/g, '');
  if (!core) return false;
  if (/\d/.test(core) && /[A-Za-z]/.test(core)) return true;
  if (core === 'CAN') return CAN_BUS.test(String(next || '').replace(/[,.:;?]+$/, ''));
  return ACRONYMS.has(core.toUpperCase()) || core.split('/').every(p => ACRONYMS.has(p.toUpperCase()));
}

// "TURN THE IGNITION OFF. WAIT TWO MINUTES" -> "Turn the ignition off. Wait two minutes"
export function sentenceCase(s) {
  const words = s.split(/(\s+)/);
  let start = true;
  return words.map((w, i) => {
    if (/^\s+$/.test(w) || !w) return w;
    const next = words[i + 2];
    let out = keepCaps(w, next) ? w : w.toLowerCase();
    if (start) out = out.replace(/[a-z]/, c => c.toUpperCase());
    if (/[a-z]/i.test(w)) start = /[.?!:]["')]*$/.test(w);
    return out;
  }).join('');
}

// "P1187-FUEL RAIL PRESSURE MALFUNCTION" -> "P1187 • Fuel Rail Pressure Malfunction"
export function title(raw) {
  let s = clean(raw).replace(/\s+/g, ' ').trim().replace(/^\*+\s*/, '');
  let code = '';
  const m = /^([PCBU][0-9A-F]{4})\s*-\s*/.exec(s);
  if (m) { code = m[1]; s = s.slice(m[0].length); }
  if (shouting(s)) {
    const words = s.split(' ');
    s = words.map((w, i) => {
      if (keepCaps(w, words[i + 1]) || /^[A-Z]$/.test(w)) return w;
      return w.toLowerCase().split(/([/-])/).map((part, j) => {
        if (j % 2 || !part) return part;
        if (i > 0 && j === 0 && SMALL.has(part)) return part;
        return part.replace(/[a-z]/, c => c.toUpperCase());
      }).join('');
    }).join(' ');
  }
  return code ? code + ' • ' + s : s;
}

function words(text) {
  const out = [];
  const re = /\S+/g;
  let m;
  while ((m = re.exec(text))) out.push({ w: m[0], at: m.index, end: m.index + m[0].length });
  return out;
}

// Emphasis ranges: measurements, and capitalised names inside normal sentences.
function emphasis(text) {
  const ranges = [];
  for (const m of text.matchAll(UNIT)) ranges.push([m.index, m.index + m[0].length]);
  if (/[a-z]{3}/.test(text)) {
    const ws = words(text);
    const isCaps = (w, inside) => { const core = w.replace(/^[("']+|[)"',.;:?!]+$/g, ''); return core === '-' || (inside && /^#?\d+$/.test(core)) || (/[A-Z]/.test(core) && core === core.toUpperCase() && !/[a-z]/.test(core)); };
    for (let i = 0; i < ws.length;) {
      if (!isCaps(ws[i].w) || ws[i].w === '-') { i++; continue; }
      let j = i;
      while (j + 1 < ws.length && isCaps(ws[j + 1].w, true) && !/[,.;:?!]$/.test(ws[j].w)) j++;
      while (j > i && ws[j].w === '-') j--;
      const run = ws.slice(i, j + 1);
      const named = run.some(x => letters(x.w).length >= 4 && !keepCaps(x.w, ''));
      if (named) {
        const start = run[0].at + (/^[("']+/.exec(run[0].w)?.[0].length || 0);
        const last = run[run.length - 1];
        const end = last.end - (/[)"',.;:?!]+$/.exec(last.w)?.[0].length || 0);
        if (end > start) ranges.push([start, end]);
      }
      i = j + 1;
    }
  }
  ranges.sort((a, b) => a[0] - b[0]);
  let out = '', at = 0;
  for (const [s, e] of ranges) {
    if (s < at) continue;
    out += text.slice(at, s) + BOLD + text.slice(s, e) + END;
    at = e;
  }
  return out + text.slice(at);
}

function callout(line) {
  const m = /^(?:(NOTE|WARNING|CAUTION)\s*:\s*)+/i.exec(line);
  if (!m) return null;
  let t = line.slice(m[0].length).trim();
  if (shouting(t)) t = sentenceCase(t);
  return { k: m[1].toLowerCase(), t: emphasis(t) };
}

// Step text or a result: callouts, actions, the question, verification and goto.
export function steps(raw, { question = true } = {}) {
  const lines = reflow(raw).filter(Boolean);
  const out = lines.map((line, i) => {
    const c = callout(line);
    if (c) return c;
    const g = /^Go\s+To\s+(\d+)\.?$/i.exec(line);
    if (g) return { k: 'goto', n: Number(g[1]), t: 'Go to step ' + g[1] };
    if (/^Test complete\.?$/i.test(line)) return { k: 'done', t: 'Test complete.' };
    const t = shouting(line) ? sentenceCase(line) : line;
    if (/^Perform\b/.test(line) && /\bVER(?:IFICATION)?\b|\bVER-?\d/.test(line)) return { k: 'verify', t: emphasis(t) };
    if (question && i === lines.length - 1 && QUESTION.test(line)) return { k: 'question', t };
    return { k: 'action', t: emphasis(t) };
  });
  // Some steps end with a heading-style prompt ("DETERMINE ACTIVE OR STORED DTC:").
  if (question && !out.some(b => b.k === 'question')) {
    for (let i = out.length - 1; i >= 0; i--) {
      if (out[i].k === 'action' && /:$/.test(out[i].t)) { out[i] = { k: 'question', t: out[i].t.replace(/[\u0002\u0003]/g, '') }; break; }
    }
  }
  return out;
}

// An answer button's label ("ACM - ACTIVE DTC" -> "ACM - Active DTC").
export function label(raw) { return title(raw); }

// A procedure's "When monitored / Set condition" block.
export function conditions(raw, name = '') {
  const out = [];
  for (const line of reflow(raw)) {
    if (!line) continue;
    const f = /^(When Monitored|Set Condition)s?\s*:\s*/.exec(line);
    if (f) { out.push({ k: 'field', l: f[1][0] + f[1].slice(1).toLowerCase(), t: emphasis(line.slice(f[0].length)) }); continue; }
    if (shouting(line)) {
      const bare = x => title(x).replace(/^[PCBU][0-9A-F]{4} \u2022 /, '').toLowerCase();
      if (out.length || bare(line) !== bare(name)) out.push({ k: 'heading', t: title(line) });
      continue;
    }
    out.push(callout(line) || { k: 'para', t: emphasis(shouting(line) ? sentenceCase(line) : line) });
  }
  return out;
}

// Possible causes: sentence case, duplicates removed, order kept.
export function causes(list) {
  const seen = new Set(), out = [];
  for (const raw of list || []) {
    let t = clean(raw).replace(/\s+/g, ' ').trim();
    if (!t) continue;
    if (shouting(t)) t = sentenceCase(t);
    const key = t.toLowerCase();
    if (!seen.has(key)) { seen.add(key); out.push(t); }
  }
  return out;
}

// ---------------------------------------------------------------------------
// HTML for the web viewer.
const escapeHtml = s => String(s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
export function inlineHtml(t) {
  return escapeHtml(t).replace(/\u0002/g, '<strong>').replace(/\u0003/g, '</strong>');
}
const LABEL = { warning: 'Warning', caution: 'Caution', note: 'Note' };
export function blocksHtml(blocks, { numbered = true } = {}) {
  let html = '', list = '', n = 0;
  const close = () => { if (list) { html += '<ol class="dtc-actions">' + list + '</ol>'; list = ''; } };
  for (const b of blocks) {
    if (b.k === 'action' && numbered) { list += `<li value="${++n}">${inlineHtml(b.t)}</li>`; continue; }
    close();
    if (LABEL[b.k]) html += `<aside class="dtc-callout dtc-${b.k}"><strong class="dtc-callout-label">${LABEL[b.k]}</strong><p>${inlineHtml(b.t)}</p></aside>`;
    else if (b.k === 'question') html += `<p class="dtc-question">${inlineHtml(b.t)}</p>`;
    else if (b.k === 'verify') html += `<p class="dtc-verify"><span>After the repair</span>${inlineHtml(b.t)}</p>`;
    else if (b.k === 'done') html += `<p class="dtc-done">${inlineHtml(b.t)}</p>`;
    else if (b.k === 'goto') html += `<p class="dtc-goto">${inlineHtml(b.t)}</p>`;
    else if (b.k === 'field') html += `<p class="dtc-field"><strong>${inlineHtml(b.l)}</strong>${inlineHtml(b.t)}</p>`;
    else if (b.k === 'heading') html += `<h3 class="dtc-heading">${inlineHtml(b.t)}</h3>`;
    else html += `<p>${inlineHtml(b.t)}</p>`;
  }
  close();
  return html;
}

// ---------------------------------------------------------------------------
// Compact form for the touchscreen pack: one block per line, the first
// character is the kind; a field holds "label\x1ftext".
const CODE = { warning: 'W', caution: 'C', note: 'N', action: 'A', question: 'Q', verify: 'V', goto: 'G', done: 'D', field: 'L', heading: 'H', para: 'P' };
export function packBlocks(blocks) {
  return blocks.map(b => CODE[b.k] + (b.k === 'field' ? b.l + '\u001f' : '') + b.t.replace(/\n/g, ' ')).join('\n');
}
