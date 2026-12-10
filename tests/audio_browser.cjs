'use strict';
// Real Chromium via its debugging pipes: every page request is fulfilled or
// blocked in-process. No HTTP server, network, scanner, audio device or firmware.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),os=require('node:os');
const {spawn,spawnSync}=require('node:child_process'),{gzipSync,gunzipSync}=require('node:zlib');
const {Script}=require('node:vm'),{createHash}=require('node:crypto');
const root=path.resolve(__dirname,'..'),work=path.join(root,'.workbench/web-audio-tests');fs.mkdirSync(work,{recursive:true});
const esbuild=require(require.resolve('esbuild',{paths:[path.join(root,'design/pi-health-preview')]}));
const folder=path.join(root,'firmware/sdcard'),nodePaths=[path.join(root,'design/pi-health-preview/node_modules')];
const read=name=>fs.readFileSync(path.join(folder,name));
const copy=v=>JSON.parse(JSON.stringify(v));
const sleep=ms=>new Promise(resolve=>setTimeout(resolve,ms));
const digest=body=>createHash('sha256').update(body).digest('hex');

// Capture one render atomically. A visible Reload button or a generic "failed"
// phase can belong to the previous action, before the next mocked GET/POST lands.
function captureAudioState(doc=document){
 const dialog=doc.querySelector('.audio-dialog'),status=doc.querySelector('#audio-status');
 const actions=dialog?.querySelector('.audio-actions')?.querySelectorAll('button')||[];
 return {open:!!dialog?.open,phase:status?.dataset.phase,message:status?.textContent,
  saveDisabled:actions[0]?.disabled,previewDisabled:actions[1]?.disabled,reloadHidden:actions[2]?.hidden,reloadDisabled:actions[2]?.disabled,
  tone:doc.querySelector('#audio-tone')?.value,volume:doc.querySelector('#audio-volume')?.value,
  enabled:doc.querySelector('#audio-enabled')?.checked,enabledDisabled:doc.querySelector('#audio-enabled')?.disabled,
  hardware:dialog?.querySelector('.audio-note')?.textContent};
}
function matchesAudioState(state,expected){
 return Object.entries(expected).every(([key,value])=>key.endsWith('Includes')?
  typeof state[key.slice(0,-8)]==='string'&&state[key.slice(0,-8)].includes(value):state[key]===value);
}
function audioCondition(expected){return `(${matchesAudioState}) ((${captureAudioState})(),${JSON.stringify(expected)})`;}

function prepareFetchReply(reply,request){
 // Models return production HTTP wire bytes, including gzip. Ralph's Chromium
 // run parsed those bytes verbatim when given to synthetic Fetch fulfillment,
 // despite its Content-Encoding header. Adapt to the decoded response body at
 // this CDP boundary only; the production route and package remain compressed.
 const wire=Buffer.from(reply.body||''),headers=Object.entries(reply.headers||{'Content-Type':'application/json'});
 const encodings=headers.filter(([name])=>name.toLowerCase()==='content-encoding');
 const encoding=(encodings[0]?.[1]||'identity').trim().toLowerCase();
 const type=headers.find(([name])=>name.toLowerCase()==='content-type')?.[1]||'';
 const diagnostic={url:request.url,method:request.method,status:reply.code||200,contentType:type,wireEncoding:encoding,
  wireHeaders:headers.filter(([name])=>['content-type','content-encoding','content-length','transfer-encoding'].includes(name.toLowerCase())),
  wireBytes:wire.length,wireFirstHex:wire.subarray(0,12).toString('hex'),wireSha256:digest(wire)};
 try{
  assert(encodings.length<=1,'Duplicate Content-Encoding headers');
  let body;
  if(encoding==='gzip')body=gunzipSync(wire);
  else if(encoding==='identity'){
   assert(!(wire[0]===0x1f&&wire[1]===0x8b),'Gzip bytes have no gzip Content-Encoding header');body=wire;
  }else throw Error('Unsupported fixture Content-Encoding '+encoding);
  Object.assign(diagnostic,{rendererBytes:body.length,rendererFirstHex:body.subarray(0,12).toString('hex'),rendererSha256:digest(body),
   cdpEncoding:'identity',adaptation:encoding==='gzip'?'gunzip at CDP fulfillment boundary':'identity passthrough'});
  if(/(?:java|ecma)script/i.test(type)){
   new Script(body.toString('utf8'),{filename:request.url}); // Syntax only; never executes sound or browser code.
   diagnostic.javascriptSyntax='PASS';
  }
  const responseHeaders=headers.filter(([name])=>!['content-encoding','content-length','transfer-encoding'].includes(name.toLowerCase())).map(([name,value])=>({name,value:String(value)}));
  if(diagnostic.status!==204&&diagnostic.status!==304)responseHeaders.push({name:'Content-Length',value:String(body.length)});
  else assert.equal(body.length,0,'No-content response has a body');
  diagnostic.cdpHeaders=responseHeaders;
  return {params:{responseCode:diagnostic.status,responseHeaders,body:body.toString('base64')},diagnostic};
 }catch(error){
  const failure=Error('Fetch fixture response '+request.method+' '+request.url+': '+error.message+'; wire encoding='+encoding+', bytes='+wire.length+', firstHex='+diagnostic.wireFirstHex);
  failure.transport=diagnostic;throw failure;
 }
}
function fixtureStatus(){
 const binary=path.join(work,'audio-http');assert(fs.existsSync(binary),'Run node tests/audio_controls.cjs first');
 const r=spawnSync(binary,['--status'],{encoding:'utf8',timeout:5000});assert.equal(r.status,0,r.stderr);return JSON.parse(r.stdout);
}
async function assets(){
 const shared=await esbuild.build({entryPoints:[path.join(folder,'t1n-ui.js')],nodePaths,bundle:true,minify:true,write:false,format:'iife',target:['chrome100','safari15'],legalComments:'inline'});
 const overrides={'t1n-ui.bundle.js':Buffer.from(shared.outputFiles[0].text)};
 for(const [entry,template,output] of [['pi_live.js','pi.html','pi_bundle.html'],['troubleshooting_entry.js','troubleshoot.html','troubleshoot_bundle.html']]){
  const result=await esbuild.build({entryPoints:[path.join(folder,entry)],nodePaths,bundle:true,minify:true,write:false,outdir:path.join(work,'unused'),format:'iife',target:'chrome100',legalComments:'inline'});
  overrides[output]=Buffer.from(read(template).toString().replace('/* BUNDLED_CSS */',()=>result.outputFiles.find(f=>f.path.endsWith('.css')).text).replace('/* BUNDLED_JS */',()=>result.outputFiles.find(f=>f.path.endsWith('.js')).text.replaceAll('</script','<\\/script')));
 }
 const r=spawnSync('python3',['-B','tests/audio_package.py'],{cwd:root,input:JSON.stringify(Object.fromEntries(Object.entries(overrides).map(([k,v])=>[k,v.toString('base64')])))+'\n',encoding:'utf8',maxBuffer:15*1024*1024,timeout:15000});
 assert.equal(r.status,0,r.error?.message||r.stderr);const packaged=Object.fromEntries(Object.entries(JSON.parse(r.stdout)).map(([k,v])=>[k,Buffer.from(v,'base64')]));
 assert.deepEqual(gunzipSync(packaged['www/t1n-ui.js.gz']),overrides['t1n-ui.bundle.js']);
 assert.deepEqual(gunzipSync(packaged['www/pi.html.gz']),overrides['pi_bundle.html']);
 const fallback={};for(const [file,fn,url] of [['50_scanner_ui.ino','scannerPage','/'],['40_advanced_ui.ino','advancedPage','/advanced']]){
  const source=fs.readFileSync(path.join(root,'firmware/t1n_obd',file),'utf8');
  const html=source.match(new RegExp('String '+fn+'\\(\\)\\{return R"HTML\\(([\\s\\S]*?)\\)HTML";\\}'))[1];
  assert.equal(html,packaged['www/'+(url==='/'?'index.html':'advanced.html')].toString());fallback[url]=gzipSync(html);
 }
 return {packaged,fallback};
}

class Browser {
 constructor(binary){
  this.pending=new Map();this.serial=0;this.bytes='';this.errors=[];this.unexpected=[];this.responses=[];this.console=[];this.audioWaits=[];this.surface='startup';
  this.runDir=fs.mkdtempSync(path.join(work,'browser-run-'));
  this.proc=spawn(binary,['--headless','--no-sandbox','--no-zygote','--single-process','--disable-gpu','--disable-dev-shm-usage','--disable-background-networking','--disable-component-update','--disable-sync','--disable-breakpad','--no-first-run','--no-default-browser-check','--host-resolver-rules=MAP * ~NOTFOUND','--disable-features=MediaRouter,OptimizationHints','--remote-debugging-pipe','--user-data-dir='+path.join(this.runDir,'profile')],{stdio:['ignore','ignore','pipe','pipe','pipe']});
  this.stderr='';this.proc.stderr.on('data',b=>this.stderr+=b.toString());
  for(const pipe of [this.proc.stdio[3],this.proc.stdio[4]])pipe.on('error',()=>{});
  this.proc.stdio[4].setEncoding('utf8');this.proc.stdio[4].on('data',b=>{this.bytes+=b;let end;while((end=this.bytes.indexOf('\0'))>=0){const raw=this.bytes.slice(0,end);this.bytes=this.bytes.slice(end+1);if(raw)this.receive(JSON.parse(raw));}});
  this.proc.on('exit',(code,signal)=>{fs.writeFileSync(path.join(this.runDir,'chromium-stderr.log'),this.stderr);for(const p of this.pending.values()){clearTimeout(p.timer);p.reject(Error('Chromium exited '+(signal||code)+' '+this.stderr.slice(-2000)));}this.pending.clear();});
 }
 async receive(m){
  if(m.id){const p=this.pending.get(m.id);if(p){this.pending.delete(m.id);clearTimeout(p.timer);m.error?p.reject(Error(JSON.stringify(m.error))):p.resolve(m.result);}return;}
  if(m.method==='Runtime.exceptionThrown'){
   const d=m.params.exceptionDetails;
   this.errors.push({surface:this.surface,message:d.exception?.description||d.text,url:d.url||d.stackTrace?.callFrames[0]?.url||'',line:d.lineNumber+1,column:d.columnNumber+1,stack:d.stackTrace});
  }
  if(m.method==='Runtime.consoleAPICalled')this.console.push({surface:this.surface,type:m.params.type,text:m.params.args.map(a=>a.value??a.description??'').join(' ').slice(0,2000),stack:m.params.stackTrace});
  if(m.method==='Log.entryAdded')this.console.push({surface:this.surface,...m.params.entry});
  if(m.method==='Fetch.requestPaused'){
   const {requestId,request}=m.params;
   try{
    const reply=this.reply(request);if(!reply)throw Error('Unexpected request '+request.method+' '+request.url);
    if(reply.fail){this.responses.push({surface:this.surface,url:request.url,method:request.method,fixtureFailure:true});await this.call('Fetch.failRequest',{requestId,errorReason:'Failed'},m.sessionId);}
    else{
     const prepared=prepareFetchReply(reply,request);this.responses.push({surface:this.surface,...prepared.diagnostic});
     await this.call('Fetch.fulfillRequest',{requestId,...prepared.params},m.sessionId);
    }
   }catch(e){if(e.transport)this.responses.push({surface:this.surface,...e.transport,error:e.message});this.unexpected.push(String(e));await this.call('Fetch.failRequest',{requestId,errorReason:'BlockedByClient'},m.sessionId).catch(()=>{});}
  }
 }
 call(method,params={},sessionId){
  const id=++this.serial;return new Promise((resolve,reject)=>{
   const timer=setTimeout(()=>{this.pending.delete(id);reject(Error('CDP timeout: '+method+' '+this.stderr.slice(-500)));},10000);
   this.pending.set(id,{resolve,reject,timer});this.proc.stdio[3].write(JSON.stringify({id,method,params,...(sessionId?{sessionId}: {})})+'\0');
  });
 }
 async page(width,height,reply){
  this.reply=reply;const {targetId}=await this.call('Target.createTarget',{url:'about:blank'});this.target=targetId;
  const {sessionId}=await this.call('Target.attachToTarget',{targetId,flatten:true});this.session=sessionId;
  for(const method of ['Page.enable','Runtime.enable','Log.enable'])await this.call(method,{},sessionId);
  await this.call('Emulation.setDeviceMetricsOverride',{width,height,deviceScaleFactor:1,mobile:false},sessionId);
  await this.call('Fetch.enable',{patterns:[{urlPattern:'*',requestStage:'Request'}]},sessionId);
  await this.call('Page.addScriptToEvaluateOnNewDocument',{source:`
   window.__clockOffset=0;const now=Date.now;Date.now=()=>now()+window.__clockOffset;
   const timeout=window.setTimeout;window.setTimeout=(fn,ms,...args)=>timeout(fn,ms===1500||ms===3000?35:ms,...args);
   for(const key of ['Audio','AudioContext','webkitAudioContext','WebSocket'])window[key]=function(){throw Error('Forbidden hardware/network API: '+key);};
  `},sessionId);
 }
 async evaluate(expression){const r=await this.call('Runtime.evaluate',{expression,awaitPromise:true,returnByValue:true},this.session);if(r.exceptionDetails)throw Error(r.exceptionDetails.exception?.description||r.exceptionDetails.text);return r.result.value;}
 async snapshot(){
  try{return await this.evaluate(`({url:location.href,readyState:document.readyState,status:document.querySelector('#audio-status')?.textContent,audio:(${captureAudioState})(),scripts:[...document.scripts].map(s=>s.src||'[inline]'),charts:typeof window.T1NCharts,audioLaunches:document.querySelectorAll('.audio-launch').length})`);}
  catch(error){return {error:error.message};}
 }
 writeDiagnostics(result){
  const filename=path.join(this.runDir,'diagnostics.json');
  fs.writeFileSync(filename,JSON.stringify({...result,fixtureSha256:digest(fs.readFileSync(__filename)),surface:this.surface,audioWaits:this.audioWaits,exceptions:this.errors,console:this.console,unexpectedRequests:this.unexpected,responses:this.responses,stderrTail:this.stderr.slice(-5000)},null,2)+'\n');
  fs.writeFileSync(path.join(this.runDir,'chromium-stderr.log'),this.stderr);
  fs.writeFileSync(path.join(work,'browser-latest.json'),JSON.stringify({passed:result.passed,diagnostics:filename,stderr:path.join(this.runDir,'chromium-stderr.log')},null,2)+'\n');return filename;
 }
 async until(expression,label=expression){
  for(let i=0;i<160;i++){if(await this.evaluate(expression))return;await sleep(25);}
  const page=await this.snapshot(),diagnostics=this.writeDiagnostics({passed:false,condition:label,page});
  const scripts=this.responses.filter(r=>r.surface===this.surface&&/t1n-ui\.js$/.test(r.url));
  throw Error('Browser condition failed ['+this.surface+']: '+label+'; page='+JSON.stringify(page)+'; exceptions='+JSON.stringify(this.errors)+'; shared runtime responses='+JSON.stringify(scripts)+'; diagnostics='+diagnostics);
 }
 async untilAudio(expected,label){
  const wait={surface:this.surface,label:label||'Audio state',expected,passed:false};this.audioWaits.push(wait);
  await this.until(audioCondition(expected),wait.label+' '+JSON.stringify(expected));
  wait.passed=true;wait.observed=await this.evaluate(`(${captureAudioState})()`);
 }
 async click(selector){
  const p=await this.evaluate(`(()=>{const e=document.querySelector(${JSON.stringify(selector)});if(!e||e.disabled)throw Error('Missing/disabled control '+${JSON.stringify(selector)});e.scrollIntoView({block:'center'});const b=e.getBoundingClientRect();return {x:b.x+b.width/2,y:b.y+b.height/2};})()`);
  for(const type of ['mousePressed','mouseReleased'])await this.call('Input.dispatchMouseEvent',{type,...p,button:'left',clickCount:1},this.session);
 }
 async change(selector,value){await this.evaluate(`(()=>{const e=document.querySelector(${JSON.stringify(selector)});if(e.disabled||e.closest('fieldset:disabled'))throw Error('Disabled editor');e.value=${JSON.stringify(String(value))};e.dispatchEvent(new Event('input',{bubbles:true}));e.dispatchEvent(new Event('change',{bubbles:true}));})()`);}
 async screenshot(name){const {data}=await this.call('Page.captureScreenshot',{format:'png'},this.session);fs.writeFileSync(path.join(work,name+'.png'),Buffer.from(data,'base64'));}
 async closePage(){await this.call('Target.closeTarget',{targetId:this.target});}
 async close(){if(this.proc.exitCode!==null||this.proc.signalCode!==null)return;try{await this.call('Browser.close');}catch{}this.proc.kill();}
}
function model(bundle,entry,fallback){
 const m={view:fixtureStatus(),posts:[],audioGets:0,failAudio:false,badStatus:false,reject:0,critical:false,criticalAck:false};
 const json=(data,code=200)=>({body:JSON.stringify(data),code});
 const file=(body,type,gzip=false)=>({body,headers:{'Content-Type':type,...(gzip?{'Content-Encoding':'gzip'}:{})}});
 m.reply=request=>{
  const url=new URL(request.url);assert.equal(url.origin,'http://audio.fixture.invalid');const p=url.pathname;
  if(request.method==='POST'){
   m.posts.push({path:p,body:request.postData,headers:request.headers});assert.equal(p,'/api/audio','Only explicit audio actions are allowed in this fixture');
   const fields=Object.fromEntries(new URLSearchParams(request.postData));
   if(m.reject)return json({error:m.reject===501?'Unsupported: speaker driver unavailable':m.reject===409?'Settings changed; refresh':'Invalid settings'},m.reject);
   if(fields.action==='save'&&Number(fields.revision)!==m.view.revision)return json({error:'Settings changed; refresh'},409);
   const contract={...fields};if(fields.action==='save')contract.revision='23';
   const r=spawnSync(path.join(work,'audio-http'),['--form'],{input:new URLSearchParams(contract).toString()+'\n',encoding:'utf8',timeout:5000});assert.equal(r.status,0,r.stderr);const tab=r.stdout.indexOf('\t');
   assert.equal(Number(r.stdout.slice(0,tab)),202,r.stdout);m.queued=fields;return json({queued:true},202);
  }
  assert.equal(request.method,'GET');
  if(p==='/')return fallback?file(bundle.fallback['/'],'text/html',true):file(bundle.packaged['www/index.html'],'text/html');
  if(p==='/advanced')return fallback?file(bundle.fallback['/advanced'],'text/html',true):file(bundle.packaged['www/advanced.html'],'text/html');
  if(p==='/pi')return file(bundle.packaged['www/pi.html.gz'],'text/html',true);
  if(p==='/t1n-ui.js')return file(bundle.packaged['www/t1n-ui.js.gz'],'application/javascript',true);
  if(p==='/t1n-data.js')return file(read('t1n-data.js'),'application/javascript');
  if(p==='/t1n-ui.css')return file(read('t1n-ui.css'),'text/css');
  if(['/operator-tests.js','/operator-tests.css','/operator-tests.json'].includes(p))return file(bundle.packaged['www'+p],p.endsWith('.js')?'application/javascript':p.endsWith('.css')?'text/css':'application/json');
  if(p==='/favicon.ico')return {code:204};
  if(p==='/api/audio'){m.audioGets++;if(m.failAudio)return {fail:true};return json(m.badStatus?{schemaVersion:99}:m.view);}
  if(p==='/api/alerts')return json({schemaVersion:1,uptimeMs:5000,rules:[{id:'coolant',label:'Coolant temperature',unit:'°C',action:'Stop safely.',active:m.critical,acknowledged:m.criticalAck,fresh:true,value:120,ageMs:100,generation:1}]});
  if(p==='/api/status')return json({firmware:'OFFLINE-WEB-AUDIO',uptimeMs:5000,moduleId:0,module:'Engine / CR2',connected:0,polling:0,status:'DISCONNECTED',error:''});
  if(p==='/api/sensors')return json({moduleId:0,items:[]});
  if(p==='/api/modules')return json({modules:[{id:0,name:'Engine / CR2',obdPin:7}]});
  if(p==='/api/module/groups')return json({groups:[]});
  if(p==='/api/history/latest')return json({ok:true,schemaVersion:1,storage:'microSD',module:0,items:[],count:0,nextOffset:null});
  if(p==='/api/history/status')return json({available:false,storage:'microSD',clock:{valid:false},error:'No SD · offline fixture'});
  if(p==='/api/sd/status')return json({mounted:false,error:'No SD · offline fixture'});
  if(p==='/api/monitor/faults')return json({schemaVersion:2,modules:[],events:[],notifications:[],clear:{available:false,reason:'Offline fixture'}});
  if(p==='/api/monitor/status')return json({enabled:true,modules:[]});
  if(p==='/api/relay/status')return json({channels:[]});
  if(p==='/api/tests/status')return json({schemaVersion:1,state:'idle',active:false});
  if(p==='/api/activity-log'||p==='/log')return file('Offline fixture','text/plain');
  if(p==='/api/sd/file'&&url.searchParams.get('name')?.startsWith('dtc-'))return json({error:'Reference unavailable in offline fixture'},404);
  return null;
 };
 m.apply=()=>{const f=m.queued;assert.equal(f.action,'save');for(const k of ['enabled','customMute','volume','tone'])m.view[k]=Number(f[k]);
  m.view.rules.forEach((r,i)=>['Enabled','Sensor','Direction','Threshold','Hysteresis','Debounce'].forEach(k=>r[k[0].toLowerCase()+k.slice(1)]=Number(f['r'+i+k])));
  m.view.revision++;m.view.response++;m.view.saving=true;m.view.saveFailed=false;m.view.message='Settings applied. Saving in background.';
 };
 m.persist=()=>{m.view.saving=false;m.view.savedRevision=m.view.revision;};return m;
}
async function verifyFetchTransport(bundle){
 const routes=fs.readFileSync(path.join(root,'firmware/t1n_obd/90_setup.ino'),'utf8');
 const runtimeRoute=routes.slice(routes.indexOf('web.on("/t1n-ui.js"'),routes.indexOf('web.on("/pi"'));
 assert.match(runtimeRoute,/sendHeader\("Content-Encoding","gzip"\)/);
 assert.match(runtimeRoute,/send_P\(200,"application\/javascript; charset=utf-8",\(const char\*\)T1N_CHART_GZIP,T1N_CHART_GZIP_LEN\)/);
 const raw=bundle.packaged['www/t1n-ui.js.gz'];
 assert.equal(raw.subarray(0,2).toString('hex'),'1f8b');
 let oldParseFailure;
 try{new Script(raw.toString('utf8'));assert.fail('Raw gzip unexpectedly parsed as JavaScript');}
 catch(error){assert(error instanceof SyntaxError);oldParseFailure=error.message;}
 const cases=[];
 for(const fallback of [false,true]){
  const m=model(bundle,'/',fallback);
  for(const pathname of ['/','/advanced','/pi','/t1n-ui.js','/t1n-data.js','/t1n-ui.css','/operator-tests.js']){
   const request={url:'http://audio.fixture.invalid'+pathname,method:'GET'},reply=m.reply(request),original=Buffer.from(reply.body),calls=[];
   const fake={surface:fallback?'embedded':'SD',responses:[],unexpected:[],reply:()=>reply,call:async(method,params,sessionId)=>{calls.push({method,params,sessionId});}};
   // Exercise the exact receive -> Fetch.fulfillRequest path used by Chromium,
   // with only its debugging pipe replaced by a capture function.
   await Browser.prototype.receive.call(fake,{method:'Fetch.requestPaused',sessionId:'offline-session',params:{requestId:'offline-request',request}});
   assert.deepEqual(fake.unexpected,[]);assert.equal(calls.length,1);
   const sent=calls[0];assert.equal(sent.method,'Fetch.fulfillRequest');assert.equal(sent.params.requestId,'offline-request');assert.equal(sent.sessionId,'offline-session');
   const gzip=reply.headers['Content-Encoding']==='gzip',decoded=Buffer.from(sent.params.body,'base64'),expected=gzip?gunzipSync(original):original;
   assert.deepEqual(decoded,expected);assert.deepEqual(reply.body,original,'Wire/package buffers must remain unchanged');
   assert(sent.params.responseHeaders.every(h=>!['content-encoding','transfer-encoding'].includes(h.name.toLowerCase())));
   assert.equal(sent.params.responseHeaders.find(h=>h.name==='Content-Length').value,String(expected.length));
   if(pathname==='/t1n-ui.js'){
    assert(gzip,'Production shared runtime remains gzip on the wire');
    assert.equal(original.subarray(0,2).toString('hex'),'1f8b');
    assert.notEqual(decoded.subarray(0,2).toString('hex'),'1f8b');new Script(decoded.toString('utf8'));
   }
   cases.push({...fake.responses[0],sourceVariant:fallback?'embedded fallback':'SD package'});
  }
 }
 const request={url:'http://audio.fixture.invalid/transport-unit',method:'GET'};
 const unicode=Buffer.from('plain UTF-8: °F · ✓'),gz=gzipSync(unicode);
 const mixed=prepareFetchReply({body:gz,headers:{'Content-Type':'text/plain','cOnTeNt-EnCoDiNg':'GZIP','CONTENT-LENGTH':String(gz.length),'Transfer-Encoding':'chunked'}},request);
 assert.deepEqual(Buffer.from(mixed.params.body,'base64'),unicode);
 assert.equal(mixed.params.responseHeaders.find(h=>h.name==='Content-Length').value,String(unicode.length));
 assert(mixed.params.responseHeaders.every(h=>!['content-encoding','transfer-encoding'].includes(h.name.toLowerCase())));
 assert.throws(()=>prepareFetchReply({body:Buffer.from('broken gzip'),headers:{'Content-Encoding':'gzip'}},request),/transport-unit.*wire encoding=gzip.*firstHex=/);
 assert.throws(()=>prepareFetchReply({body:gz},request),/Gzip bytes have no gzip Content-Encoding/);
 assert.throws(()=>prepareFetchReply({body:gz,headers:{'Content-Encoding':'br'}},request),/Unsupported fixture Content-Encoding br/);
 assert.throws(()=>prepareFetchReply({body:'not valid JavaScript ???',headers:{'Content-Type':'application/javascript'}},request),/Fetch fixture response.*transport-unit/);
 for(const code of [200,202,400,409,501]){
  const reply=prepareFetchReply({code,body:JSON.stringify({code})},request);assert.equal(reply.params.responseCode,code);assert.deepEqual(JSON.parse(Buffer.from(reply.params.body,'base64')),{code});
 }
 fs.writeFileSync(path.join(work,'fetch-transport-report.json'),JSON.stringify({passed:true,mode:'offline CDP-call capture; no Chromium launched',fixtureSha256:digest(fs.readFileSync(__filename)),oldRawGzipParseFailure:oldParseFailure,adaptation:'Decode HTTP wire gzip at the CDP synthetic fulfillment boundary only; production routes and packages stay gzip',cases},null,2)+'\n');
 console.log('PASS Fetch transport regression: raw gzip reproduces SyntaxError; actual CDP fulfill path supplies decoded JS/HTML, matching headers/lengths, unchanged gzip assets; 14 route/variant cases plus malformed encoding and error-status guards');
}
async function smoke(browser,bundle,{name,entry,width,height,fallback=false},full=false){
 const m=model(bundle,entry,fallback);await browser.page(width,height,m.reply);const startErrors=browser.errors.length;
 await browser.call('Page.navigate',{url:'http://audio.fixture.invalid'+entry},browser.session);
 await browser.until("document.querySelectorAll('.audio-launch').length===1");
 assert.equal(m.posts.length,0);assert.equal(m.audioGets,0,'No audio polling until the editor is opened');
 if(entry==='/pi')await browser.click('[data-page=alerts]');
 await browser.click('.audio-launch');await browser.until("document.querySelector('#audio-status')?.dataset.phase==='persisted'");
 assert.equal(await browser.evaluate("document.querySelectorAll('.audio-rule').length"),4);
 assert.equal(await browser.evaluate("document.querySelector('#audio-volume').max"),'100');
 assert(await browser.evaluate("document.querySelector('.audio-dialog').textContent.includes('15 seconds')"));
 assert(await browser.evaluate("!document.querySelector('#audio-enabled').checked"));
 assert(await browser.evaluate("!document.querySelector('.audio-actions button:nth-child(2)').disabled"),'Preview works with automatic sound off');
 assert(await browser.evaluate("document.documentElement.scrollWidth<=innerWidth"),'No page overflow');
 assert(await browser.evaluate("document.querySelector('.audio-dialog').scrollWidth<=document.querySelector('.audio-dialog').clientWidth"),'No modal horizontal overflow');
 await browser.screenshot(name+'-editor');
 await browser.change('#audio-volume','100');await browser.change('#audio-tone','2');
 await browser.evaluate("document.querySelectorAll('.audio-rule')[3].open=true");await browser.change('#audio-r3debounce','1234');
 await browser.click('.audio-primary');await browser.until("document.querySelector('#audio-status').dataset.phase==='queued'");
 assert.equal(m.posts.length,1);assert.equal(Object.keys(m.queued).length,30);assert.equal(m.queued.volume,'100');assert.equal(m.queued.r3Debounce,'1234');
 m.view.response++;m.view.message='Acknowledged. Alert stays visible until the reading recovers.';
 await sleep(100);assert.equal(await browser.evaluate("document.querySelector('#audio-status').dataset.phase"),'queued');
 m.apply();await browser.until("document.querySelector('#audio-status').dataset.phase==='applied'");assert(await browser.evaluate("document.querySelector('.audio-primary').disabled"));
 m.persist();await browser.until("document.querySelector('#audio-status').dataset.phase==='persisted'");
 if(full)await edgeCases(browser,m);
 const postCount=m.posts.length;await browser.click('.audio-dialog header button');
 await browser.call('Page.reload',{},browser.session);await browser.until("document.querySelectorAll('.audio-launch').length===1");
 await sleep(100);assert.equal(m.posts.length,postCount,'Reload/navigation/close must not send any action');
 assert.deepEqual(browser.errors.slice(startErrors),[]);assert.deepEqual(browser.unexpected,[]);
 await browser.closePage();console.log('PASS '+name+': packaged entry, 4 rules, complete form, queued/applied/persisted, 0 auto POSTs, layout, reload'+(full?', conflict/ACK/preview/failure/critical cases':''));
}
async function edgeCases(browser,m){
 await browser.change('#audio-tone','0');
 Object.assign(m.view.rules[0],{enabled:1,active:true,acknowledged:false,fresh:false,generation:7,value:240});
 await browser.until("document.querySelector('.audio-episode').textContent.includes('NO FRESH DATA')");
 assert.equal(await browser.evaluate("document.querySelector('#audio-tone').value"),'0','Polling must preserve drafts');
 assert(await browser.evaluate("document.querySelector('.audio-rule fieldset').disabled"),'Active rule editing is locked');
 await browser.click('.audio-episode button');await browser.until("document.querySelector('#audio-status').dataset.phase==='queued'");
 assert.equal(m.queued.id,'custom1');assert.equal(m.queued.generation,'7');
 m.view.response++;m.view.rules[0].acknowledged=true;
 await browser.until("document.querySelector('#audio-status').dataset.phase==='acknowledged'");
 assert(m.view.rules[0].active&&!m.view.rules[0].fresh);
 Object.assign(m.view.rules[1],{enabled:1,active:true,acknowledged:false,fresh:true,generation:2,value:240});
 await browser.until("!document.querySelectorAll('.audio-episode button')[1].hidden");await browser.click('.audio-episode:nth-child(3) button');
 await browser.until("document.querySelector('#audio-status').dataset.phase==='queued'");m.view.rules[1].generation=3;
 await browser.until("document.querySelector('#audio-status').dataset.phase==='unconfirmed'");
 m.view.revision++;m.view.volume=22;m.view.saving=false;m.view.savedRevision=m.view.revision;
 await browser.untilAudio({phase:'conflict',saveDisabled:true,reloadHidden:false,reloadDisabled:false},'Native revision conflict observed; Save locked and current settings available');
 assert.equal(await browser.evaluate("document.querySelector('#audio-tone').value"),'0');assert(await browser.evaluate("document.querySelector('.audio-primary').disabled"));
 await browser.click('.audio-actions button:nth-child(3)');await browser.untilAudio({phase:'persisted',saveDisabled:false,reloadHidden:true,volume:'22'},'Conflict discarded; current saved settings loaded');assert.equal(await browser.evaluate("document.querySelector('#audio-tone').value"),'2');
 await browser.change('#audio-volume','55');await browser.click('.audio-actions button:nth-child(2)');
 await browser.until("document.querySelector('#audio-status').dataset.phase==='queued'");assert.deepEqual(m.queued,{action:'preview'});
 m.view.response++;m.view.message='Test sound requested.';await browser.until("document.querySelector('#audio-status').dataset.phase==='reported'");
 assert.match(await browser.evaluate("document.querySelector('#audio-status').textContent"),/saved volume.*15 seconds.*unverified/);
 assert.equal(await browser.evaluate("document.querySelector('#audio-volume').value"),'55');
 assert(await browser.evaluate("document.querySelector('.audio-actions button:nth-child(2)').disabled"));
 await browser.evaluate('window.__clockOffset+=16000');await browser.untilAudio({phase:'reported',previewDisabled:false},'Saved preview reported; cooldown expired');
 m.reject=501;await browser.click('.audio-actions button:nth-child(2)');await browser.untilAudio({phase:'failed',messageIncludes:'driver unavailable',saveDisabled:false,previewDisabled:true},'Preview 501 received; Save still available');
 for(const [code,message] of [[400,'Invalid settings'],[409,'Settings changed; refresh']]){
  m.reject=code;const posts=m.posts.length;await browser.click('.audio-primary');
  await browser.untilAudio({phase:'failed',messageIncludes:message,saveDisabled:false},'Save HTTP '+code+' received; draft retained');
  assert.equal(m.posts.length,posts+1,'Each rejection belongs to a new explicit Save');assert.equal(await browser.evaluate("document.querySelector('#audio-volume').value"),'55');
 }
 m.reject=0;m.failAudio=true;await browser.until("document.querySelector('#audio-status').dataset.phase==='offline'");
 assert(await browser.evaluate("document.querySelector('.audio-primary').disabled"));assert.match(await browser.evaluate("document.querySelector('.audio-episode').textContent"),/ACTIVE|ACKNOWLEDGED/);
 m.failAudio=false;m.badStatus=true;await browser.untilAudio({phase:'offline',messageIncludes:'Invalid audio status',saveDisabled:true},'Malformed GET disables controls');m.badStatus=false;
 await browser.untilAudio({phase:'failed',messageIncludes:'Settings changed; refresh',saveDisabled:false},'Valid GET restores controls and prior Save outcome');assert.equal(await browser.evaluate("document.querySelector('#audio-volume').value"),'55');
 m.view.enabled=1;m.view.ready=false;m.view.hardware='Speaker unavailable: driver initialization or playback failed; amplifier disabled';m.view.revision++;m.view.savedRevision=m.view.revision;
 await browser.untilAudio({phase:'conflict',saveDisabled:true,reloadHidden:false,reloadDisabled:false,hardwareIncludes:'Speaker unavailable'},'Native speaker-failure revision observed before reload');await browser.click('.audio-actions button:nth-child(3)');
 await browser.untilAudio({phase:'persisted',enabled:true,enabledDisabled:false,saveDisabled:true,previewDisabled:true,reloadHidden:true},'Failed-speaker saved settings loaded; disabling sound remains available');
 assert(!await browser.evaluate("document.querySelector('#audio-enabled').disabled"),'A failed speaker must still permit turning enabled sound off');
 assert(await browser.evaluate("document.querySelector('.audio-primary').disabled"));await browser.click('#audio-enabled');await browser.untilAudio({phase:'draft',enabled:false,saveDisabled:false,previewDisabled:true},'Disable-sound draft can be saved despite speaker failure');assert(!await browser.evaluate("document.querySelector('.audio-primary').disabled"));
 const count=m.posts.length;m.critical=true;await browser.until("document.querySelector('.critical-dialog[open]')&&!document.querySelector('.audio-dialog').open");
 assert.equal(m.posts.length,count,'Critical takeover must not save/ack/preview');assert(await browser.evaluate("document.querySelector('.audio-launch').disabled"));
 m.criticalAck=true;await browser.until("!document.querySelector('.critical-dialog').open");
 await browser.click('.audio-launch');await browser.until("document.querySelector('.audio-dialog').open");
 assert.equal(m.posts.length,count);assert(!await browser.evaluate("document.querySelector('#audio-enabled').checked"),'Critical takeover retains draft');
 await browser.screenshot('mobile-recovery');
}
async function main(){
 const binary=process.env.AUDIO_BROWSER_BIN||path.join(os.homedir(),'.cache/ms-playwright/chromium_headless_shell-1194/chrome-linux/headless_shell');
 assert(fs.existsSync(binary),'Installed Chromium unavailable; set AUDIO_BROWSER_BIN (no downloads)');
 const bundle=await assets();
 for(const name of ['www/index.html','www/advanced.html']){
  assert.match(bundle.packaged[name].toString(),/data-audio-controls/);
  assert.match(bundle.packaged[name].toString(),/<script src="\/t1n-data.js"><\/script>[\s\S]*<script src="\/t1n-ui.js"><\/script>/);
 }
 assert.match(gunzipSync(bundle.packaged['www/pi.html.gz']).toString(),/data-audio-controls/);
 const runtime=gunzipSync(bundle.packaged['www/t1n-ui.js.gz']).toString();
 assert(runtime.includes('/api/audio')&&!runtime.includes('/api/audio/action'));
 assert(runtime.includes('up to 15 seconds'));
 console.log('PASS in-memory production package: canonical dashboard/Advanced/Pi mounts, matching shared gzip runtime, manifest hashes, gzip HTML fallback parity; no generated release files');
 await verifyFetchTransport(bundle);
 if(process.argv.includes('--package-only'))return;
 const browser=new Browser(binary);
 let failure=null;const completed=[];
 try{
  const cases=[{name:'mobile',entry:'/',width:375,height:812},{name:'narrow-mobile',entry:'/',width:320,height:640},{name:'advanced-mobile',entry:'/advanced',width:390,height:844},{name:'pi',entry:'/pi',width:800,height:480},{name:'embedded-dashboard',entry:'/',width:1024,height:600,fallback:true},{name:'embedded-advanced',entry:'/advanced',width:1024,height:600,fallback:true}];
  for(let i=0;i<cases.length;i++){browser.surface=cases[i].name;await smoke(browser,bundle,cases[i],i===0);completed.push(cases[i].name);}
  fs.writeFileSync(path.join(work,'browser-report.json'),JSON.stringify({source:'canonical checkout, uncommitted Web slice',surfaces:cases.map(c=>c.name),exceptions:browser.errors,unexpectedRequests:browser.unexpected,network:'All page requests intercepted over debugging pipes; no HTTP server',audio:'No Web Audio or sound device; API responses only'},null,2)+'\n');
 }catch(error){failure=error;throw error;}
 finally{
  const page=failure&&browser.proc.exitCode===null&&browser.proc.signalCode===null?await browser.snapshot():null;
  await browser.close();const diagnostics=browser.writeDiagnostics({passed:!failure,completedSurfaces:completed,error:failure?.stack||null,page});console.log('Browser diagnostics: '+diagnostics);
 }
}
module.exports={captureAudioState,matchesAudioState,audioCondition};
if(require.main===module)main().catch(e=>{console.error(e);process.exitCode=1;});
