'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm');
const shared=require('../firmware/sdcard/t1n-data.js');
const html=fs.readFileSync('firmware/sdcard/pi.html','utf8'),source=fs.readFileSync('firmware/sdcard/pi_live.js','utf8');
assert.match(html,/<script src="\/t1n-data\.js"><\/script>/);
assert.doesNotMatch(source,/\bfetch\s*\(|localStorage|indexedDB|sessionStorage|historyFixture|example|P0XXX|method\s*:\s*['"]POST|api\/module\/connect/);
const nodes=new Map();function node(id){if(!nodes.has(id))nodes.set(id,{innerHTML:'',textContent:'',classList:{add(){}},style:{},disabled:false,hidden:false,addEventListener(){},setAttribute(){}});return nodes.get(id);}
let response={points:[{t:1760000000,min:100,max:120,avg:110,count:2,tier:0}],truncated:false},error=null,calls=[],options={},cleared=0;
const api={history:async query=>{calls.push(query);if(error)throw error;return response;},request:async()=>({}),historyStatus:async()=>({})};
function F7(){this.popup={create:()=>({open(){},close(){}})};this.tab={show(){}};}F7.use=()=>{};
const context=vm.createContext({window:{createOperatorTests:()=>({setVisible(){}}),T1NData:{...shared,createClient:()=>api},T1NCharts:require('./chart_fixture.cjs').create({setOption:v=>{options=v;},clear:()=>{cleared++;options={};}})},document:{getElementById:node},createTroubleshooter:()=>({open(){}}),Framework7:F7,Tabs:{},Popup:{},echarts:{use(){},init:()=>({clear(){cleared++;options={};},setOption(v){options=v;},resize(){}})},LineChart:{},CustomChart:{},GridComponent:{},TooltipComponent:{},LegendComponent:{},DataZoomComponent:{},SVGRenderer:{},Date,Number,String,Math,Map,Set,Blob,URL,setTimeout(){},setInterval(){}});
vm.runInContext(source.replace(/^import .*;\n/gm,'').replace(/initialize\(\);\s*$/,''),context);const run=s=>vm.runInContext(s,context);
(async()=>{
 run("state.online=true;state.snapshot={status:{connected:0},sensors:{moduleId:0,items:[]}};");await run('loadHistory()');assert.equal(calls.length,2);assert.equal(calls[0].id,'rail');assert.equal(run('state.series[0].points[0].t'),1760000000);assert.equal(node('exportCsv').disabled,false);
 assert.equal(options.yAxis.length,1);assert(options.yAxis[0].min<1450.378&&options.yAxis[0].max>1740.452,'Saved envelope must fit within the axis');assert(options.series.some(s=>s.type==='custom'));
 error=Error('Card read failed');await run('loadHistory()');assert.equal(run('state.series.length'),0);assert.equal(node('exportCsv').disabled,true);assert.match(node('chartUnavailable').textContent,/Card read failed/);assert(cleared>0);
 error=null;response={points:[],truncated:false};await run('loadHistory()');assert.match(node('chartUnavailable').textContent,/No saved records/);
 run("state.latest.set('0:coolant',{sensor:{id:'coolant',label:'Coolant',value:'84.4',unit:'°C',valid:true,stale:false,ageMs:10,sampleMs:500,state:'neutral'},received:Date.now()});renderLive()");assert.match(node('healthGrid').innerHTML,/183.9/);assert.doesNotMatch(node('healthGrid').innerHTML,/RPM|Vehicle speed/);
 run("state.latest.get('0:coolant').received=Date.now()-25000;renderLive()");assert.match(node('healthGrid').innerHTML,/25s old/);assert(run('issues().some(i=>i.id===\'fresh\')'));
 run("state.online=false;renderLive()");assert.doesNotMatch(node('healthGrid').innerHTML,/183.9/);assert.match(node('faultList').innerHTML,/unavailable/);
 run("state.online=true;state.faults={eventHistoryAvailable:true,modules:[{module:0,baseline:true,codes:[{rawCode:8192,code:'P2000',rawStatus:'E0',description:''}]}],events:[{module:0,type:'BASELINE',fault:{rawCode:8192}}]};renderLive()");assert.equal(run('newFaults().length'),0);
 run("state.faults.notifications=[{id:1,module:0,fault:{rawCode:8192,code:'P2000'}}];renderLive()");assert.equal(run('newFaults().length'),1);assert.match(node('alertList').innerHTML,/NEW DTC/);
 run("state.faults.events.push({module:0,type:'STATUS_CHANGED',fault:{rawCode:8192}})");assert.equal(run('newFaults().length'),1);run('state.faults.modules[0].codes=[]');assert.equal(run('newFaults().length'),1);run('state.faults.notifications=[]');assert.equal(run('newFaults().length'),0);
 const before=calls.length;run("navigate('system')");assert.equal(calls.length,before);
 console.log('Pi production view: real SD records/envelopes, failed/empty history, no RPM/speed, honest freshness, baseline/new/status transitions, offline and read-only navigation PASS');
})().catch(e=>{console.error(e);process.exitCode=1});
