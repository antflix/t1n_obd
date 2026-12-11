'use strict';
// Shared formatter against the published endpoint bodies; no device I/O.
const assert=require('node:assert/strict'),data=require('../firmware/sdcard/t1n-data.js');
const fixtures=JSON.parse(require('node:child_process').execFileSync('python3',['-B',require('node:path').join(__dirname,'fault_api.py'),'--browser-fixtures'],{encoding:'utf8'}));
const rows=name=>fixtures[name].modules.find(m=>m.module===2).codes.map(f=>({...f,module:2}));
const current=rows('current');let html=data.freezeFrameHtml(current[0]);
for(const value of ['First occurrence','Last occurrence','0 mi','17.6 °F','0 rpm','Not available','Free','Shift abort','7,471.4 mi'])assert(html.includes(value),value);
assert(!data.freezeFrameHtml(current[1]).includes('Last occurrence'));
assert(data.freezeFrameHtml(current[2]).includes('Last occurrence availability unknown'));
assert(!data.freezeFrameHtml(current[2]).includes('7,471.4 mi'));
assert(data.freezeFrameHtml(current[3]).includes('Snapshot read failed'));
assert(data.freezeFrameHtml(current[4]).includes('Snapshot unavailable'));
for(const name of ['newGenerationMissing','restoredAfterRestart']){
 html=data.freezeFrameHtml(rows(name)[0]);assert(html.includes('Snapshot unavailable'));assert(!html.includes('Shift abort'));
}
assert(data.freezeFrameHtml({...current[0],freezeFrame:undefined}).includes('Snapshot unavailable'));
assert.equal(data.freezeFrameHtml({module:0,freezeFrame:current[0].freezeFrame}),'');
const unsafe=JSON.parse(JSON.stringify(current[0]));unsafe.freezeFrame.first.actualGear='<script>';assert(data.freezeFrameHtml(unsafe).includes('&lt;script&gt;'));
const unknown=JSON.parse(JSON.stringify(current[0]));unknown.freezeFrame.history='future-value';assert(data.freezeFrameHtml(unknown).includes('availability unknown'));assert(!data.freezeFrameHtml(unknown).includes('7,471.4 mi'));
for(const payload of Object.values(fixtures))for(const e of [...payload.events,...payload.notifications])assert(!Object.hasOwn(e.fault,'freezeFrame'));
console.log('PASS fixture formatting: zeros/null, US units, first/last/unknown, failed/unavailable, stale removal, old API, escaping and history isolation');
