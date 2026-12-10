'use strict';
// Executes the real browser editor with a minimal DOM and fake HTTP API. This
// covers behavior and focus/element retention, not browser rendering or layout.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),vm=require('node:vm'),{spawnSync}=require('node:child_process');
const {captureAudioState,audioCondition}=require('./audio_browser.cjs');
const root=path.resolve(__dirname,'..'),binary=path.join(root,'.workbench/web-audio-tests/audio-http');
assert(fs.existsSync(binary),'Run node tests/audio_controls.cjs first');
const esbuild=require(require.resolve('esbuild',{paths:[path.join(root,'design/pi-health-preview')]}));
const editor=esbuild.transformSync(fs.readFileSync(path.join(root,'firmware/sdcard/audible-alerts.js'),'utf8'),{format:'cjs',target:'node18'}).code;
const clone=v=>JSON.parse(JSON.stringify(v));
const status=()=>JSON.parse(spawnSync(binary,['--status'],{encoding:'utf8',timeout:5000}).stdout);
function fixture(template){
 const source=fs.readFileSync(path.join(root,template),'utf8');assert.match(source,/data-audio-controls/);
 const observers=[],timers=new Map();let timerId=0,now=100,document;
 function all(n){return [n,...n.children.flatMap(all)];}
 function matchToken(n,token){
  if(n.tagName==='#TEXT')return false;
  const tag=token.match(/^[a-z][a-z0-9-]*/i);if(tag&&n.tagName!==tag[0].toUpperCase())return false;
  const id=token.match(/#([\w-]+)/);if(id&&n.id!==id[1])return false;
  for(const c of token.matchAll(/\.([\w-]+)/g))if(!n.className.split(' ').includes(c[1]))return false;
  for(const a of token.matchAll(/\[([\w-]+)(?:="?([^\]"]+)"?)?\]/g))if(a[2]===undefined?!n.hasAttribute(a[1]):String(n.getAttribute(a[1]))!==a[2])return false;
  return true;
 }
 function matches(n,selector){
  const tokens=selector.split(' ');if(!matchToken(n,tokens.pop()))return false;
  while(tokens.length){const t=tokens.pop();n=n.parentElement;while(n&&!matchToken(n,t))n=n.parentElement;if(!n)return false;}return true;
 }
 class Node {
  constructor(tag,text=''){this.tagName=tag.toUpperCase();this.children=[];this.text=text;this.attrs={};this.dataset={};this.listeners={};this.id='';this.className='';this.type='';this._value='';this.checked=false;this.disabled=false;this.hidden=false;this.parentElement=null;this.open=false;}
  append(...nodes){for(let n of nodes){if(typeof n==='string')n=new Node('#text',n);n.parentElement=this;this.children.push(n);}}
  get firstChild(){return this.children[0]||null;}
  get textContent(){return this.text+this.children.map(n=>n.textContent).join('');}
  set textContent(value){this.text=String(value);this.children=[];if(this.tagName!=='#TEXT'&&value!==''){const t=new Node('#text',String(value));t.parentElement=this;this.children=[t];this.text='';}}
  get value(){return this._value;}set value(v){this._value=String(v);}
  setAttribute(k,v){this.attrs[k]=String(v);if(k==='open'){this.open=true;observers.forEach(f=>f());}}
  getAttribute(k){return k==='open'?(this.open?'':null):this.attrs[k]??null;}
  hasAttribute(k){return k==='open'?this.open:Object.hasOwn(this.attrs,k);}
  querySelectorAll(selector){return all(this).slice(1).filter(n=>matches(n,selector));}
  querySelector(selector){return this.querySelectorAll(selector)[0]||null;}
  closest(selector){let n=this;while(n){if(matches(n,selector))return n;n=n.parentElement;}return null;}
  addEventListener(k,fn){(this.listeners[k]||=[]).push(fn);}
  dispatchEvent(e){e.target||=this;for(const f of this.listeners[e.type]||[])f(e);this['on'+e.type]?.(e);if(e.bubbles)this.parentElement?.dispatchEvent(e);}
  isDisabled(){let n=this;while(n){if(n.disabled)return true;n=n.parentElement;}return false;}
  click(){
   if(this.isDisabled())return;
   if(this.type==='checkbox'){this.checked=!this.checked;this.dispatchEvent({type:'input'});this.dispatchEvent({type:'change'});}
   this.dispatchEvent({type:'click'});
   if(this.tagName==='BUTTON'&&this.type==='submit')this.closest('form').dispatchEvent({type:'submit',preventDefault(){}});
  }
  focus(){document.activeElement=this;}
  showModal(){this.open=true;observers.forEach(f=>f());}
  close(){this.open=false;observers.forEach(f=>f());this.dispatchEvent({type:'close'});}
  reportValidity(){return all(this).every(n=>{
   if(n.tagName!=='INPUT'||n.type!=='number'||n.isDisabled())return true;
   if(n.value==='')return !n.required;const v=Number(n.value);
   return Number.isFinite(v)&&(n.min===undefined||v>=Number(n.min))&&(n.max===undefined||v<=Number(n.max));
  });}
 }
 const body=new Node('body'),host=new Node('span');host.setAttribute('data-audio-controls','');body.append(host);
 document={body,activeElement:null,createElement:tag=>new Node(tag),querySelector:s=>body.querySelector(s),querySelectorAll:s=>body.querySelectorAll(s)};
 const f={view:status(),requests:[],postCode:0,offline:false,malformed:false,postNetworkError:false};
 const fetch=async(url,opts={})=>{
  f.requests.push({url,method:opts.method||'GET',body:opts.body?String(opts.body):undefined});assert.equal(url,'/api/audio');
  if(opts.method==='POST'){
   if(f.postNetworkError)throw Error('Connection lost after send');
   const fields=Object.fromEntries(new URLSearchParams(opts.body));f.queued=fields;
   if(f.holdPost)await new Promise(resolve=>f.releasePost=resolve);
   if(f.postCode)return {ok:false,status:f.postCode,json:async()=>({error:f.postCode===501?'Unsupported: speaker driver unavailable':f.postCode===409?'Controls busy; retry':'Invalid settings'})};
   const form={...fields};if(form.action==='save')form.revision='23';
   const r=spawnSync(binary,['--form'],{input:new URLSearchParams(form).toString()+'\n',encoding:'utf8',timeout:5000});assert.equal(r.status,0,r.stderr);assert.match(r.stdout,/^202\t/);
   return {ok:true,status:202,json:async()=>({queued:true})};
  }
  if(f.offline)throw Error('Scanner unreachable');
  return {ok:true,status:200,json:async()=>f.malformed?{schemaVersion:99}:clone(f.view)};
 };
 class Clock extends Date {static now(){return now;}}
 const context={module:{exports:{}},exports:{},document,fetch,Date:Clock,URLSearchParams,AbortController,
  MutationObserver:class{constructor(fn){this.fn=fn;}observe(){observers.push(this.fn);}},
  setTimeout(fn,ms){const id=++timerId;timers.set(id,{fn,ms});return id;},clearTimeout(id){timers.delete(id);}};
 vm.runInNewContext(editor,context);context.module.exports.startAudibleAlerts();context.module.exports.startAudibleAlerts();
 const get=id=>document.querySelector('#audio-'+id),dialog=document.querySelector('.audio-dialog'),launch=document.querySelector('.audio-launch');
 const action=name=>dialog.querySelectorAll('button').find(b=>b.textContent===name);
 const settle=async()=>{for(let i=0;i<10;i++)await new Promise(r=>setImmediate(r));};
 f.get=get;f.action=action;f.dialog=dialog;f.document=document;f.settle=settle;
 f.phase=()=>get('status').dataset.phase;f.message=()=>get('status').textContent;
 f.audioState=()=>captureAudioState(document);
 // Evaluate the identical predicate used by Chromium, against the real editor
 // with deterministic polling/response delivery. This does not render a page.
 f.matchesAudio=expected=>vm.runInNewContext(audioCondition(expected),{document});
 f.posts=()=>f.requests.filter(r=>r.method==='POST');
 f.change=(id,value)=>{const n=get(id);assert(!n.isDisabled(),id+' disabled');n.value=value;n.dispatchEvent({type:'input'});n.dispatchEvent({type:'change'});};
 f.poll=async()=>{now+=1500;const tasks=[...timers].filter(([,t])=>t.ms===1500);assert(tasks.length<=1,'Only one status poll may be scheduled');for(const [id,t]of tasks){timers.delete(id);await t.fn();}await settle();};
 f.open=async()=>{launch.click();await settle();};
 f.click=async name=>{const n=action(name);assert(n,name);assert(!n.isDisabled(),name+' disabled');n.click();await settle();};
 f.launch=launch;f.now=n=>now=n;
 f.critical=()=>{const d=new Node('dialog');d.className='critical-dialog';body.append(d);d.showModal();return d;};
 f.apply=()=>{
  const fields=f.queued;assert.equal(fields.action,'save');for(const k of ['enabled','customMute','volume','tone'])f.view[k]=Number(fields[k]);
  f.view.rules.forEach((r,i)=>['Enabled','Sensor','Direction','Threshold','Hysteresis','Debounce'].forEach(k=>r[k[0].toLowerCase()+k.slice(1)]=Number(fields['r'+i+k])));
  f.view.revision++;f.view.response++;f.view.saving=true;f.view.message='Settings applied. Saving in background.';
 };
 return f;
}
(async()=>{
 const phaseEvidence=[];
 for(const template of ['firmware/t1n_obd/50_scanner_ui.ino','firmware/t1n_obd/40_advanced_ui.ino','firmware/sdcard/pi.html']){
  const f=fixture(template);assert.equal(f.requests.length,0);assert.equal(f.document.querySelectorAll('.audio-launch').length,1,'Idempotent mount');
  const guard=(label,expected,accepted)=>{
   const actual=f.matchesAudio(expected),observed=f.audioState();
   phaseEvidence.push({template,label,expected,accepted,actual,observed});assert.equal(actual,accepted,label+' '+JSON.stringify(observed));
  };
  await f.open();assert(f.dialog.open);assert.equal(f.phase(),'persisted');assert.equal(f.get('volume').max,100);assert.equal(f.dialog.querySelectorAll('.audio-rule').length,4);
  assert(!f.action('Preview · up to 15 seconds').disabled,'Preview allowed when automatic sound is off');
  f.change('volume',100);f.change('tone',2);f.change('r3debounce',1234);const focused=f.get('r3debounce');focused.focus();
  await f.click('Save settings');assert.equal(f.phase(),'queued');assert.equal(f.posts().length,1);assert.equal(Object.keys(f.queued).length,30);assert.equal(f.queued.volume,'100');assert.equal(f.queued.r3Debounce,'1234');
  f.action('Save settings').click();assert.equal(f.posts().length,1,'Double Save cannot repeat a POST');
  f.view.response++;f.view.message='Test sound requested.';await f.poll();assert.equal(f.phase(),'queued','Unrelated response cannot confirm Save');
  f.apply();await f.poll();assert.equal(f.phase(),'applied');assert(f.action('Save settings').disabled);
  f.view.savedRevision=f.view.revision;f.view.saving=false;await f.poll();assert.equal(f.phase(),'persisted');
  f.change('volume',55);Object.assign(f.view.rules[0],{enabled:1,active:true,acknowledged:false,fresh:false,generation:7,value:240});await f.poll();
  assert.equal(f.get('volume').value,'55');assert.strictEqual(f.get('r3debounce'),focused);assert.strictEqual(f.document.activeElement,focused,'Live updates retain editor DOM and focus');
  assert.match(f.dialog.querySelector('.audio-episode').textContent,/ACTIVE.*NO FRESH DATA/);assert(f.dialog.querySelector('.audio-rule fieldset').disabled);
  await f.click('Acknowledge rule 1');assert.equal(f.phase(),'queued');assert.equal(f.queued.generation,'7');
  f.view.response++;f.view.rules[0].acknowledged=true;await f.poll();assert.equal(f.phase(),'acknowledged');assert(f.view.rules[0].active);assert.match(f.dialog.querySelector('.audio-episode').textContent,/ACKNOWLEDGED.*NO FRESH DATA/);
  Object.assign(f.view.rules[1],{enabled:1,active:true,acknowledged:false,fresh:true,generation:2,value:250});await f.poll();await f.click('Acknowledge rule 2');
  f.view.rules[1].generation=3;await f.poll();assert.equal(f.phase(),'unconfirmed');
  const conflict={phase:'conflict',saveDisabled:true,reloadHidden:false,reloadDisabled:false};
  assert(!f.action('Discard edits & load current').hidden,'Old reload-only wait already passes before the native change');
  guard('Previous unconfirmed ACK is not a revision conflict',conflict,false);
  f.view.revision++;f.view.volume=22;f.view.savedRevision=f.view.revision;
  guard('Do not consume a revision before its GET is observed',conflict,false);
  await f.poll();guard('Native conflict observed; Save locked with draft retained',conflict,true);assert(f.action('Save settings').disabled);assert.equal(f.get('volume').value,'55');
  await f.click('Discard edits & load current');assert.equal(f.get('volume').value,'22');
  f.change('volume',55);await f.click('Preview · up to 15 seconds');assert.equal(f.phase(),'queued');assert.deepEqual(f.queued,{action:'preview'});assert.equal(f.view.volume,22,'Preview uses saved settings');
  f.view.response++;f.view.message='Test sound requested.';await f.poll();assert.equal(f.phase(),'reported');assert.match(f.message(),/15 seconds.*unverified/);assert(f.action('Preview · up to 15 seconds').disabled);
  f.now(100000);await f.poll();assert(!f.action('Preview · up to 15 seconds').disabled);
  f.postCode=501;await f.click('Preview · up to 15 seconds');assert.equal(f.phase(),'failed');assert.match(f.message(),/driver unavailable/);
  for(const [code,message] of [[400,'Invalid settings'],[409,'Controls busy; retry']]){
   const failed={phase:'failed',messageIncludes:message,saveDisabled:false};
   assert.equal(f.phase(),'failed','Generic failed wait already passes for the previous request');
   guard('HTTP '+code+': previous error cannot satisfy the next response guard',failed,false);
   f.postCode=code;f.holdPost=true;const posts=f.posts().length;await f.click('Save settings');
   assert.equal(f.phase(),'sending');guard('HTTP '+code+': held POST cannot report a completed failure',failed,false);
   f.holdPost=false;f.releasePost();await f.settle();
   guard('HTTP '+code+': delivered rejection received with draft retained',failed,true);assert.equal(f.posts().length,posts+1);assert.equal(f.get('volume').value,'55');
  }
  f.postCode=0;f.offline=true;await f.poll();assert.equal(f.phase(),'offline');assert(f.action('Save settings').disabled);assert.match(f.dialog.querySelector('.audio-episode').textContent,/ACKNOWLEDGED/);
  f.offline=false;f.malformed=true;await f.poll();assert.match(f.message(),/Invalid audio status/);f.malformed=false;await f.poll();assert(!f.action('Save settings').disabled);assert.equal(f.get('volume').value,'55');
  f.postNetworkError=true;await f.click('Save settings');assert.equal(f.phase(),'offline');assert.match(f.message(),/outcome unconfirmed.*No automatic retry/);const count=f.posts().length;
  f.postNetworkError=false;await f.poll();assert.equal(f.posts().length,count);assert.equal(f.phase(),'unconfirmed');
  const failedSpeaker={...conflict,hardwareIncludes:'Speaker unavailable'};
  assert(!f.action('Discard edits & load current').hidden,'Draft leaves reload visible before hardware change');
  f.view.ready=false;f.view.hardware='Speaker unavailable: driver initialization or playback failed; amplifier disabled';f.view.enabled=1;f.view.revision++;f.view.savedRevision=f.view.revision;
  guard('Stale reload does not prove the hardware revision was observed',failedSpeaker,false);
  await f.poll();guard('Failed-speaker native conflict observed before reload',failedSpeaker,true);await f.click('Discard edits & load current');
  guard('Failed-speaker saved settings loaded; disabling sound remains available',{phase:'persisted',enabled:true,enabledDisabled:false,saveDisabled:true,previewDisabled:true,reloadHidden:true},true);
  assert(!f.get('enabled').disabled);assert(f.action('Save settings').disabled);f.get('enabled').click();assert(!f.action('Save settings').disabled);
  assert(f.action('Preview · up to 15 seconds').disabled);const beforeCritical=f.posts().length,critical=f.critical();
  assert(!f.dialog.open);assert(f.launch.disabled);assert.equal(f.posts().length,beforeCritical);critical.close();await f.open();assert(f.dialog.open);assert(!f.get('enabled').checked,'Critical takeover preserves draft');
  f.get('enabled').click();f.get('enabled').click();await f.click('Save settings');f.apply();f.view.saveFailed=true;f.view.saving=false;await f.poll();assert.equal(f.phase(),'failed');assert.match(f.message(),/applied.*saving failed/i);assert(!f.action('Save settings').disabled);
  await f.click('Close');const closed=f.requests.length;await f.poll();assert.equal(f.requests.length,closed,'Closing stops editor polling');assert.equal(f.posts().length,beforeCritical+1);
  console.log('PASS editor DOM '+template+': idempotent mount, 4 rules, complete Save, queued/applied/persisted, focus/draft retention, stale/changed ACK, saved preview, 400/409/501/offline, persistence failure, critical priority, no automatic actions; exact browser phase/control guards reject stale reload/errors and held responses');
 }
 fs.writeFileSync(path.join(root,'.workbench/web-audio-tests/phase-guard-report.json'),JSON.stringify({passed:true,mode:'Real editor in fake DOM; identical Chromium predicates; deterministic mocked polls and delayed POST; no Chromium/rendering/audio/network',checks:phaseEvidence},null,2)+'\n');
})().catch(e=>{console.error(e);process.exitCode=1;});
