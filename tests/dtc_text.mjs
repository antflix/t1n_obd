// Layout of manual troubleshooting text (firmware/sdcard/dtc_text.js).
// Synthetic cases always run. With a private reference folder (argument or
// DTC_REFERENCE), every procedure is also checked: no words gained or lost,
// no block starting mid-sentence, a question on every decision step.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { formatter as T } from '../scripts/load_dtc_text.mjs';

const plain = s => s.replace(/[\u0002\u0003]/g, '');
const show = blocks => blocks.map(b => b.k + (b.l ? ':' + b.l : '') + ' ' + b.t.replace(/\u0002/g, '[').replace(/\u0003/g, ']'));

// Page wraps, split words and real compounds.
assert.deepEqual(T.reflow('Replace the Blower Motor in accordance with the Service Infor-\nmation.\nPerform BODY TEST.'),
  ['Replace the Blower Motor in accordance with the Service Information.', 'Perform BODY TEST.']);
assert.deepEqual(T.reflow('Inspect for HIGH-\nPRESSURE leaks and re-\ncheck the high-\npressure line.'), ['Inspect for HIGH-PRESSURE leaks and re-check the high-pressure line.']);
assert.deepEqual(T.reflow('Repair as necessary\nPerform NAG1 TRANSMISSION VERIFICATION TEST - VER 1.'),
  ['Repair as necessary', 'Perform NAG1 TRANSMISSION VERIFICATION TEST - VER 1.']);
assert.deepEqual(T.reflow('MAF Sensor harness connector\nDoes the test light illuminate brightly?'),
  ['MAF Sensor harness connector', 'Does the test light illuminate brightly?']);
assert.deepEqual(T.reflow('Measure the resistance between the CAN Bus (+) circuit and the CAN\nBus (-) circuit.'),
  ['Measure the resistance between the CAN Bus (+) circuit and the CAN Bus (-) circuit.']);
assert.deepEqual(T.reflow('With the DRBIIIt, read DTCs..\nGo To  2'), ['With the DRBIII, read DTCs.', 'Go To 2']);

// A step: callouts re-cased, numbered actions, emphasis, the question last.
const step = T.steps('Turn the ignition off.\nWARNING: FUEL UNDER THIS AMOUNT OF PRESSURE CAN PENE-\nTRATE SKIN. THE CAN BUS IS\nNOT AFFECTED. MAY BE AS HIGH AS 23,200 PSI (1600 BAR).\n' +
  'NOTE: NOTE: Check connectors - Clean/repair as\nnecessary.\nIs the DTC, CAN BUS CIRCUIT, present?');
assert.deepEqual(show(step), [
  'action Turn the ignition off.',
  'warning Fuel under this amount of pressure can penetrate skin. The CAN bus is not affected. May be as high as [23,200 PSI] ([1600 bar]).',
  'note Check connectors - Clean/repair as necessary.',
  'question Is the DTC, CAN BUS CIRCUIT, present?']);
// Results: verification, done, go to; capitalised names and measurements in bold.
assert.deepEqual(show(T.steps('Repair each circuit with voltage above 0.2 volts.\nPerform ROAD TEST VERIFICATION - VER-2.', { question: false })),
  ['action Repair each circuit with voltage above [0.2 volts].', 'verify Perform [ROAD TEST VERIFICATION - VER-2].']);
assert.deepEqual(show(T.steps('Perform BODY VERIFICATION TEST - VER 1.', { question: false })), ['verify Perform [BODY VERIFICATION TEST - VER 1].']);
assert.deepEqual(T.steps('Go To  14', { question: false }), [{ k: 'goto', n: 14, t: 'Go to step 14' }]);
assert.deepEqual(show(T.steps('Test Complete.', { question: false })), ['done Test complete.']);
assert.deepEqual(show(T.steps('With the DRBIIIt, read the ECM DTCs.\nIs the resistance 60 ohms, ± 3.0 ohms?')),
  ['action With the DRBIII, read the ECM DTCs.', 'question Is the resistance 60 ohms, ± 3.0 ohms?']);
assert.equal(T.steps('Read the voltage.\nSelect the appropriate voltage reading.').at(-1).k, 'question');
assert.equal(T.steps('Turn the ignition on.\nDETERMINE ACTIVE OR STORED DTC:\nNOTE: Wait.').find(b => b.k === 'question').t, 'Determine active or stored DTC:');
assert.equal(T.steps('Repair as necessary.', { question: false })[0].k, 'action');

// Names: code prefix, title case with acronyms kept, symptom marker dropped.
assert.equal(T.title('P1187-FUEL RAIL PRESSURE MALFUNCTION ACTUATOR STICKING'), 'P1187 • Fuel Rail Pressure Malfunction Actuator Sticking');
assert.equal(T.title('P1354-CMP/CKP POSITION SENSOR CIRCUIT - CMP/CKP SYNC FAILURE'), 'P1354 • CMP/CKP Position Sensor Circuit - CMP/CKP Sync Failure');
assert.equal(T.title('*NO RESPONSE FROM SHIFTER ASSEMBLY'), 'No Response from Shifter Assembly');
assert.equal(T.title('BLOWER STAGE 1 HIGH OR OPEN (ACTIVE)'), 'Blower Stage 1 High or Open (Active)');
assert.equal(T.title('P1611-SENSOR REFERENCE VOLTAGE A CKT VOLTAGE TOO HIGH'), 'P1611 • Sensor Reference Voltage A CKT Voltage Too High');
assert.equal(T.title('Named airbag reference'), 'Named airbag reference');
assert.equal(T.label('ACM - ACTIVE DTC'), 'ACM - Active DTC');
assert.equal(T.label('Yes'), 'Yes');

// Conditions: fields, the name dropped when it repeats the title, other names kept.
assert.deepEqual(show(T.conditions('SOLENOID SUPPLY VOLTAGE\n\nWhen Monitored:  When the solenoid  is active or not active and no under-voltage\ncondition exists.\n\nSet Condition:   If the supply differs by 3.6 volts.', 'SOLENOID SUPPLY VOLTAGE')),
  ['field:When monitored When the solenoid is active or not active and no under-voltage condition exists.', 'field:Set condition If the supply differs by [3.6 volts].']);
assert.deepEqual(show(T.conditions('P1470-BOOST PLAUSIBILITY\n\nSet Condition: A.\n\nP1470-BOOST NEGATIVE DEVIATION\n\nSet Condition: B.', 'P1470-BOOST PLAUSIBILITY')),
  ['field:Set condition A.', 'heading P1470 • Boost Negative Deviation', 'field:Set condition B.']);
assert.deepEqual(T.causes(['FUEL PUMP', 'CHECKING FOR OTHER DTC’S', 'FUEL PUMP', 'SOLENOID DTCs PRESENT', 'TCM - ENGINE TEMP MESSAGE']),
  ['Fuel pump', 'Checking for other DTCs', 'Solenoid DTCs present', 'TCM - engine temp message']);

// HTML: escaped, numbered, labelled; the touchscreen form.
const html = T.blocksHtml(T.steps('Inspect the <source> wiring.\nWARNING: HOT SURFACE <X>.\nCheck 5.0 ohms.\nIs it <ok>?'));
assert.equal(html, '<ol class="dtc-actions"><li value="1">Inspect the &lt;source&gt; wiring.</li></ol>' +
  '<aside class="dtc-callout dtc-warning"><strong class="dtc-callout-label">Warning</strong><p>Hot surface &lt;x&gt;.</p></aside>' +
  '<ol class="dtc-actions"><li value="2">Check <strong>5.0 ohms</strong>.</li></ol><p class="dtc-question">Is it &lt;ok&gt;?</p>');
assert.equal(T.packBlocks(T.conditions('When Monitored: Always.')), 'LWhen monitored\u001fAlways.');
assert.equal(T.packBlocks(T.steps('Turn the key.\nNOTE: Wait 2 seconds.\nIs it on?')), 'ATurn the key.\nNWait \u00022 seconds\u0003.\nQIs it on?');
console.log('dtc text: reflow, word splits, callouts, case, emphasis, questions, names, conditions, causes, HTML and pack form PASS');

// Whole reference, when available (private; never committed).
const folder = process.argv[2] || process.env.DTC_REFERENCE;
if (folder && fs.existsSync(folder)) {
  const letters = s => s.toLowerCase().replace(/[^a-z]/g, '');
  const source = raw => letters(T.clean(raw).replace(/\b(?:NOTE|WARNING|CAUTION)\s*:\s*(?=(?:NOTE|WARNING|CAUTION)\s*:)/gi, ''));
  const rebuilt = blocks => letters(blocks.map(b => ({ warning: 'warning ', caution: 'caution ', note: 'note ' }[b.k] || '') +
    (b.k === 'field' ? b.l + ' ' : '') + (b.k === 'goto' ? 'go to ' + b.n : plain(b.t))).join(' '));
  let procedures = 0, blocks = 0, missingQuestion = 0;
  for (const name of fs.readdirSync(folder).filter(f => /^dtc-[0-9a-f]{16}\.json$/.test(f))) {
    const p = JSON.parse(fs.readFileSync(path.join(folder, name), 'utf8'));
    procedures++;
    const check = (raw, out, what) => {
      assert.equal(rebuilt(out), source(raw), `${p.sourceId} ${what}: words changed`);
      for (const b of out) { blocks++; assert(!/^[a-z]/.test(plain(b.t)), `${p.sourceId} ${what}: starts mid-sentence: ${b.t}`); }
    };
    for (const s of p.steps) {
      const out = T.steps(s.text);
      check(s.text, out, 'step ' + s.number);
      if (s.kind !== 'terminal_action' && s.choices.length > 1 && !out.some(b => b.k === 'question')) missingQuestion++;
      for (const c of s.choices) check(c.text || '', T.steps(c.text || '', { question: false }), 'step ' + s.number + ' ' + c.label);
    }
    if (p.conditions) {
      const out = T.conditions(p.conditions, p.title);
      // A heading that repeats the title is dropped on purpose; compare against the rest.
      const kept = T.reflow(p.conditions).filter(l => l && !(T.shouting(l) && !out.some(b => b.k === 'heading' && letters(b.t) === letters(T.title(l)))));
      assert.equal(rebuilt(out.filter(b => b.k !== 'heading')), source(kept.filter(l => !T.shouting(l)).join('\n')), p.sourceId + ' conditions: words changed');
    }
  }
  // One heater step ends with its verification test instead of a question.
  assert(procedures > 200 && missingQuestion <= 1, `procedures ${procedures}, decision steps without a question ${missingQuestion}`);
  console.log(`dtc text: ${procedures} reference procedures, ${blocks} blocks, words unchanged PASS`);
}
