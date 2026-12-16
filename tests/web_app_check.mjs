// Bundled and run by tests/web_app.py. Checks the AntLink web app's readers
// against the same synthetic fault pack the firmware resolver is tested with.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import {parsePack, describe, guidesFor, blocks} from '../web/src/lib/dtcpack.js';
import {parseDriveLog, stats, valueAt, parseIndex} from '../web/src/lib/drivelog.js';
import {plainExplanation} from '../web/src/lib/faults.js';
import {parseSensorId, formatSensorId, checkSensorIds, tireHeadline} from '../web/src/lib/tpms.js';

const buf = fs.readFileSync(process.argv[2]);
const pack = parsePack(buf.buffer.slice(buf.byteOffset, buf.byteOffset + buf.byteLength));
assert.equal(pack.families.length, 16);
assert.equal(pack.procedureCount, 3);
const mask = value => ({kind: 'cr2-mask', state: 'known', value});

// Mask 8: open circuit, one matching verified procedure (fault_reference.h).
let d = describe(pack, 'cr2', 'P1330', mask(8));
assert.equal(d.title, 'Starter relay / Starter relay output');
assert.deepEqual(d.details, ['Open circuit']);
let g = guidesFor(pack, 'cr2', 'P1330', mask(8));
assert.ok(g.matched);
assert.equal(g.entries.length, 1);
assert.equal(g.entries[0].variant, 'P1330 • Starter Relay Open');
// Mask 12 matches all three records and both procedures.
assert.equal(describe(pack, 'cr2', 'P1330', mask(12)).details.length, 3);
assert.equal(guidesFor(pack, 'cr2', 'P1330', mask(12)).entries.length, 2);
// Unknown sub-fault: every procedure, not matched.
g = guidesFor(pack, 'cr2', 'P1330', {kind: 'cr2-mask', state: 'failed'});
assert.ok(!g.matched);
assert.equal(g.entries.length, 2);
// No matching record: nothing offered, and the reader says so.
assert.ok(describe(pack, 'cr2', 'P1330', mask(2)).unmatched);
assert.equal(guidesFor(pack, 'cr2', 'P1330', mask(2)).entries.length, 0);
// A disputed definition withholds procedures.
assert.ok(describe(pack, 'cr2', 'P0100', mask(1)).conflict);
assert.equal(guidesFor(pack, 'cr2', 'P0100', mask(1)).entries.length, 0);
// EGS symptoms match by value; a CR2 mask is ignored for the transmission.
assert.deepEqual(describe(pack, 'egs', 'P2315', {kind: 'egs-symptom', state: 'known', value: 35}).details, ['Signal offline']);
assert.ok(!describe(pack, 'egs', 'P2315', mask(35)).subKnown);
assert.equal(describe(pack, 'cr2', 'P9999', mask(1)).known, false);
// Library and step text.
assert.equal(pack.family('egs').library[0].aliases[0], 'Solenoid Short');
const proc = pack.procedure(g.entries[0].procedure);
const s1 = proc.steps.get(proc.entryStep);
assert.equal(s1.choices.length, 2);
assert.equal(s1.choices[0].target, 2);
assert.deepEqual(blocks(s1.text).map(b => b.kind), ['action', 'note', 'warning', 'action', 'question']);
assert.deepEqual(blocks(proc.conditions)[0], {kind: 'field', label: 'When monitored', text: 'With the ignition on.'});
assert.ok(proc.steps.get(2).review && proc.steps.get(2).choices[0].unresolved);
// A damaged pack is refused.
const bad = new Uint8Array(buf); bad[bad.length - 1] ^= 1;
assert.throws(() => parsePack(bad.buffer));

// Drive log: numeric, on/off and gear channels, events, step-hold lookup.
const log = parseDriveLog([
  '# T1N drive log 7, firmware 1.2.3-test',
  '# Started 2026-12-01 10:00:00 UTC, scanner uptime 10 s',
  'elapsed_s,source,key,value,unit',
  '0.0,ECU,rpm,800,rpm', '1.0,ECU,rpm,1600,rpm', '2.0,ECU,rpm,,rpm', '3.0,ECU,rpm,2400,rpm',
  '0.5,TCM,gear,P,', '2.5,TCM,gear,D,', '0.5,HVAC,compressor,Off,', '1.5,HVAC,compressor,On,',
  '1.2,event,,"Connected to Transmission, polling",'
].join('\n'), 'drive-00007.csv');
assert.equal(log.meta.number, 7);
assert.equal(log.meta.firmware, '1.2.3-test');
assert.equal(log.meta.started.toISOString(), '2026-12-01T10:00:00.000Z');
assert.equal(log.duration, 3);
assert.equal(log.events.length, 1);
assert.match(log.events[0].text, /Connected to Transmission, polling/);
const rpm = log.channels.get('ECU.rpm');
assert.equal(rpm.kind, 'numeric');
assert.equal(valueAt(rpm, 1.5), 1600);
assert.equal(stats(rpm).max, 2400);
assert.equal(log.channels.get('HVAC.compressor').kind, 'state');
assert.equal(valueAt(log.channels.get('HVAC.compressor'), 2), 1);
const gear = log.channels.get('TCM.gear');
assert.equal(gear.kind, 'category');
assert.equal(gear.categories[valueAt(gear, 3)], 'D');
const index = parseIndex('file,started_utc_epoch,duration_s,miles,gallons_ecu,gallons_calibrated,mpg_calibrated,max_mph,rows,events,bytes\ndrive-00007.csv,1796120000,600,5.5,0.2,0.21,26.2,55,100,3,2048\n');
assert.equal(index[0].miles, 5.5);
// P1481: the failure bits name the cylinders; channel 6 is never a cylinder.
let plain = plainExplanation('cr2', 'P1481', mask(9));
assert.equal(plain.summary, 'Glow plugs on cylinders 1 and 4 reported faulty');
assert.deepEqual(plain.details, ['Cylinder 1 glow plug (R17)', 'Cylinder 4 glow plug (R14)']);
assert.equal(plainExplanation('cr2', 'P1481', mask(4)).summary, 'Glow plug on cylinder 3 reported faulty');
assert.equal(plainExplanation('cr2', 'P1481', mask(32)), null);
assert.equal(plainExplanation('cr2', 'P1481', {kind: 'cr2-mask', state: 'failed'}), null);
assert.equal(plainExplanation('cr2', 'P1330', mask(8)), null);
// Tire sensor IDs parse like tpms.h: hex pairs with optional separators.
assert.deepEqual(parseSensorId('AA:75:00'), [0xaa, 0x75, 0]);
assert.deepEqual(parseSensorId('fb-7b-00'), [0xfb, 0x7b, 0]);
assert.deepEqual(parseSensorId(' f07900 '), [0xf0, 0x79, 0]);
assert.deepEqual(parseSensorId(''), []);
for (const bad of ['AA:7', 'A:A75', 'GG:00:00', 'AA:75:00:02:FF:B2:01']) assert.equal(parseSensorId(bad), null, bad);
assert.equal(formatSensorId([0xaa, 0x75, 0]), 'AA:75:00');
const names = {FL: 'Front left', FR: 'Front right', RL: 'Rear left', RR: 'Rear right'};
assert.equal(checkSensorIds({FL: '96:79:00', FR: 'FB:7B:00', RL: '', RR: 'AA:75:00'}, names), '');
assert.equal(checkSensorIds({FL: '96:79:00', FR: '96:79', RL: '', RR: ''}, names), 'Front left and Front right have the same sensor');
assert.match(checkSensorIds({FL: 'x', FR: '', RL: '', RR: ''}, names), /^Front left: enter the sensor ID/);
const tire = (id, name, level, adjustedPsi, pressure = true) => ({id, name, level, adjustedPsi, pressure, heard: true});
assert.equal(tireHeadline({wheels: [tire('FL', 'Front left', 'ok', 43.5), tire('FR', 'Front right', 'low', 36.2)]}).text, 'Front right tire is 7.3 psi below front left (corrected to 68 °F)');
assert.equal(tireHeadline({wheels: [tire('RL', 'Rear left', 'low', 0, false), tire('RR', 'Rear right', 'ok', 42)]}).text, 'Rear left tire reads 0 psi');
assert.equal(tireHeadline({wheels: [tire('FL', 'Front left', 'ok', 40)]}), null);
console.log('AntLink web readers PASS (fault pack rules match firmware; drive log parsing; tire sensor IDs)');
