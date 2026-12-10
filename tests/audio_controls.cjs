'use strict';
// Pure browser/controller and real portable HTTP-handler contract; no networking.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),vm=require('node:vm'),{spawnSync}=require('node:child_process');
const root=path.resolve(__dirname,'..'),work=path.join(root,'.workbench/web-audio-tests');fs.mkdirSync(work,{recursive:true});
const esbuild=require(require.resolve('esbuild',{paths:[path.join(root,'design/pi-health-preview')]}));
const source=fs.readFileSync(path.join(root,'firmware/sdcard/audible-alerts.js'),'utf8');
const code=esbuild.transformSync(source,{format:'cjs',target:'node18'}).code;
const context={module:{exports:{}},exports:{},URLSearchParams,AbortController,setTimeout,clearTimeout};vm.runInNewContext(code,context);
const {audioSettings,audioSaveFields,validateAudioStatus,AudioOperation,requestAudio}=context.module.exports;
const binary=path.join(work,'audio-http');
const compile=spawnSync('g++',['-std=c++17','-Wall','-Wextra','-Ifirmware/t1n_obd','tests/audible_http.cpp','-o',binary],{cwd:root,encoding:'utf8'});
fs.writeFileSync(path.join(work,'http-compile.log'),compile.stderr||'');
assert.equal(compile.status,0,compile.stderr);
function run(args=[],input){const r=spawnSync(binary,args,{input,encoding:'utf8',timeout:5000});assert.equal(r.status,0,(r.error?.message||r.stderr)+' '+args.join(' '));return r.stdout;}
console.log(run().trim());
const base=JSON.parse(run(['--status']));validateAudioStatus(base);
const routes=fs.readFileSync(path.join(root,'firmware/t1n_obd/90_setup.ino'),'utf8');
assert.match(routes,/web\.on\("\/api\/audio",HTTP_GET,audibleStatus\)/);
assert.match(routes,/web\.on\("\/api\/audio",HTTP_POST,audibleAction\)/);
const contract=fs.readFileSync(path.join(root,'firmware/t1n_obd/audible_alerts.h'),'utf8');
assert.match(contract,/MaxVolume\s*=\s*100/);assert.match(contract,/AlertMs\s*=\s*15000/);
const clone=v=>JSON.parse(JSON.stringify(v));
function draft(){const d=audioSettings(base);d.enabled=1;d.customMute=1;d.volume=100;d.tone=2;d.rules[3].debounce=1234;return d;}
function applied(d,extra={}){return {...clone(base),...clone(d),revision:24,response:1,saving:true,savedRevision:23,...extra,rules:base.rules.map((r,i)=>({...r,...d.rules[i]}))};}
function post(fields){const out=run(['--form'],new URLSearchParams(fields).toString()+'\n'),tab=out.indexOf('\t');return {status:Number(out.slice(0,tab)),data:JSON.parse(out.slice(tab+1))};}
const f=audioSaveFields(draft());assert.equal(Object.keys(f).length,30);assert.equal(f.r3Debounce,'1234');assert.equal(post(f).status,202);
assert.equal(post({...f,volume:'0'}).status,202);assert.equal(post({...f,volume:'101'}).status,400);
assert.equal(post({...f,revision:'22'}).status,409);assert.equal(post({...f,r0Threshold:'1e2'}).status,400);
assert.equal(post({...f,r0Hysteresis:'0'}).status,400);assert.equal(post({...f,r0Debounce:'999'}).status,400);
const incomplete={...f};delete incomplete.r3Sensor;assert.equal(post(incomplete).status,400);
assert.equal(post({action:'preview'}).status,202);assert.equal(post({action:'preview',duration:'15000'}).status,400);
assert.equal(post({action:'ack',id:'custom4',generation:'5'}).status,202);assert.equal(post({action:'ack',id:'coolant',generation:'5'}).status,400);
assert.equal(post({action:'ack',id:'custom1',generation:'0'}).status,400);
const d=draft(),op=new AudioOperation(base,'save',d,0);
op.observe(applied(d),1);assert.equal(op.phase,'sending','GET cannot prove receipt before POST returns');
op.queued();op.observe(base,100);assert.equal(op.phase,'queued');assert(!op.applied);
op.observe({...clone(base),response:1,message:'Acknowledged.'},150);assert.equal(op.phase,'queued','Global response alone is insufficient');
op.observe(applied(d),200);assert.equal(op.phase,'applied');assert(op.applied&&!op.done);
op.observe(applied(d,{saving:false,savedRevision:24}),300);assert.equal(op.phase,'persisted');assert(op.done);
const failed=new AudioOperation(base,'save',d,0);failed.queued();failed.observe(applied(d,{saving:false,saveFailed:true}),1);assert.equal(failed.phase,'failed');assert(failed.applied);assert.match(failed.message,/saving failed/);
const rejected=new AudioOperation(base,'save',d,0);rejected.queued();rejected.observe({...base,response:1,message:'An active custom rule cannot be edited or disabled until its reading recovers.'},1);assert.equal(rejected.phase,'failed');assert(!rejected.applied);
const conflict=new AudioOperation(base,'save',d,0);conflict.queued();conflict.observe(applied({...d,volume:22}),1);assert.equal(conflict.phase,'conflict');assert(!conflict.applied);
const jumped=new AudioOperation(base,'save',d,0);jumped.queued();jumped.observe(applied(d,{revision:25}),1);assert.equal(jumped.phase,'conflict');
const timeout=new AudioOperation(base,'save',d,0);timeout.queued();timeout.observe(null,15000);assert.equal(timeout.phase,'unconfirmed');
const storageTimeout=new AudioOperation(base,'save',d,0);storageTimeout.queued();storageTimeout.observe(applied(d),1);storageTimeout.observe(null,20001);assert.equal(storageTimeout.phase,'unconfirmed');assert(storageTimeout.applied);
const reset=new AudioOperation(base,'save',d,0);reset.queued();reset.observe({...base,revision:1},1);assert.equal(reset.phase,'unconfirmed');
const episode=clone(base);Object.assign(episode.rules[0],{active:true,fresh:false,generation:7,value:239});
const ack=new AudioOperation(episode,'ack',{id:'custom1',generation:'7'},0);ack.queued();ack.observe({...clone(episode),response:1},1);assert.equal(ack.phase,'queued');
const acknowledged=clone(episode);acknowledged.response=2;acknowledged.rules[0].acknowledged=true;ack.observe(acknowledged,2);assert.equal(ack.phase,'acknowledged');assert(acknowledged.rules[0].active&&!acknowledged.rules[0].fresh);
const staleAck=new AudioOperation(episode,'ack',{id:'custom1',generation:'7'},0);staleAck.queued();const changed=clone(episode);changed.rules[0].generation=8;staleAck.observe(changed,1);assert.equal(staleAck.phase,'unconfirmed');
for(const [message,phase] of [['Test sound requested.','reported'],['Test Sound unavailable: speaker disabled or an alert has priority.','failed']]){
 const preview=new AudioOperation(base,'preview',{},0);preview.queued();preview.observe({...base,response:1,message},1);assert.equal(preview.phase,phase);if(phase==='reported')assert.match(preview.message,/15 seconds.*unverified/);
}
for(const mutate of [v=>v.rules.pop(),v=>v.volume=101,v=>v.rules[0].value='bad',v=>v.sensors[0].max=NaN]){const bad=clone(base);mutate(bad);assert.throws(()=>validateAudioStatus(bad));}
(async()=>{
 let captured;await requestAudio(async(url,opts)=>{captured={url,opts};return {ok:true,status:202,json:async()=>({queued:true})};},{action:'preview'});
 assert.equal(captured.url,'/api/audio');assert.equal(captured.opts.method,'POST');assert.equal(captured.opts.headers['Content-Type'],'application/x-www-form-urlencoded');assert.equal(String(captured.opts.body),'action=preview');
 await assert.rejects(()=>requestAudio(async()=>({ok:true,status:200,json:async()=>({queued:true})}),{action:'preview'}),/unconfirmed/);
 await assert.rejects(()=>requestAudio(async()=>({ok:false,status:501,json:async()=>({error:'Speaker unavailable'})}),{action:'preview'}),/Speaker unavailable/);
 await assert.rejects(()=>requestAudio(async()=>({ok:false,status:404,json:async()=>{throw Error('HTML');}})),/unavailable on this firmware/);
 await assert.rejects(()=>requestAudio(async()=>{throw Error('offline');},{action:'preview'}),/offline/);
 console.log('PASS Web audio: exact 30-field browser form through actual C++ handler; 0/100 boundaries, malformed/stale forms, queued/applied/persisted/failure/timeout/conflict, episode ACK, preview and HTTP error contracts');
})().catch(e=>{console.error(e);process.exitCode=1;});
