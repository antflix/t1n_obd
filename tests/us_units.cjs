'use strict';
const assert=require('node:assert/strict'),D=require('../firmware/sdcard/t1n-data.js');
function close(actual,expected,tolerance=1e-5){assert(Math.abs(actual-expected)<tolerance,`${actual} != ${expected}`);}
for(const [v,u,expected,unit] of [[0,'°C',32,'°F'],[-40,'°C',-40,'°F'],[115,'°C',239,'°F'],[130,'°C',266,'°F'],[1,'bar',14.503773773,'psi'],[1000,'hPa',14.503773773,'psi'],[1000,'mbar',14.503773773,'psi'],[1.609344,'km/h',1,'mph'],[1.609344,'km',1,'mi'],[25.4,'mm',1,'in'],[3.785411784,'L',1,'US gal'],[1,'Nm',.737562149277,'lb-ft'],[1,'kg/h',2.20462262185,'lb/hr'],[1,'g/s',7.93664143866,'lb/hr'],[1,'mg/stroke',.015432358353,'gr/stroke'],[16387.064,'mm³/stroke',1,'in³/stroke']]){
 const shown=D.displayMeasurement(v,u);close(shown.value,expected);assert.equal(shown.unit,unit);
}
assert.equal(D.displayMeasurement(5,'°C',{delta:true}).value,9,'A temperature difference must not add 32');
assert.equal(D.displayMeasurement(0,'bar').value,0,'Absolute pressure is converted, never changed to gauge pressure');
assert.equal(D.displayMeasurement(14,'V').value,14);assert.equal(D.displayMeasurement('Park','').value,'Park');
assert.equal(D.formatMeasurement(null,'°C').value,'—');assert.equal(D.formatMeasurement(1000,'bar').value,'14,503.8');
assert.equal(D.displayUnit('raw'),'raw');assert.equal(D.displayUnit('rpm'),'rpm');
assert.equal(D.displayExpected('Warm roughly 80–100 °C · investigate sustained >105 °C'),'Warm roughly 176–212 °F · investigate sustained >221 °F');
assert.equal(D.displayExpected('Sensor window 40–120 mm'),'Sensor window 1.57–4.72 in');
assert.equal(D.displayExpected('Idle typically ~2.0–2.5 bar'),'Idle typically ~29–36.3 psi');
const native=[{module:0,id:'coolant',label:'Coolant',unit:'°C',points:[{t:1770000000,min:80,avg:90,max:100,count:7,tier:1}]}],original=JSON.stringify(native);
const shown=D.displaySeries(native);assert.deepEqual(shown[0].points[0],{t:1770000000,min:176,avg:194,max:212,count:7,tier:1});
assert.equal(shown[0].unit,'°F');assert.equal(JSON.stringify(native),original);
assert.deepEqual(D.displaySeries(shown),shown,'Already converted units must not be converted again');
const csv=D.exportCsv(native);assert.match(csv,/"°F","194","176","212","7","15m"/);assert.equal(JSON.stringify(native),original);
console.log('US units: all native dimensions, Fahrenheit offsets vs differences, absolute pressure, ranges, history envelopes/CSV, immutable SD rows and no double conversion PASS');
