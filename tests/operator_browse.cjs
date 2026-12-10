'use strict';
// Anonymous in-process HTTP + minimal DOM only. No runner executable, browser,
// network, vehicle, build, generated asset write or diagnostic byte sequence.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const {spawnSync}=require('node:child_process'),{createHash}=require('node:crypto');
const root=path.resolve(__dirname,'..'),read=name=>fs.readFileSync(path.join(root,name),'utf8');
const catalog=JSON.parse(read('data/operator_tests.json')),enabled=catalog.tests.filter(t=>t.enabled),disabled=catalog.tests.filter(t=>!t.enabled);
const clone=value=>JSON.parse(JSON.stringify(value));
const idle=()=>({id:0,job:100,state:'idle',pending:false,active:false,message:'',command:'not sent',cleanup:'not attempted',observation:0});
const record=(id,extra={})=>({...idle(),id,job:1234,state:'stop unconfirmed',pending:true,message:'Anonymous recovery required',command:'acknowledged',cleanup:'no response',startReply:'anonymous start evidence',stopReply:'anonymous cleanup evidence',...extra});
function node(){
 let html='';const children=new Map();return {hidden:false,textContent:'',checked:false,scrollTop:0,classList:{add(){}},
  set innerHTML(value){html=value;children.clear();},get innerHTML(){return html;},
  querySelector(selector){
   const attr=selector.match(/^\[([\w-]+)\]$/)?.[1];if(!attr||!new RegExp('\\b'+attr+'(?:[\\s=>])').test(html))return null;
   if(!children.has(selector)){const child=node();child.checked=new RegExp(attr+'[^>]*checked').test(html);children.set(selector,child);}return children.get(selector);
  }};
}
function fixture(source,{status=idle(),catalogFailure=false}={}){
 const nodes=new Map(),handlers={},timers=[];const host=node();
 host.querySelector=selector=>{assert(['.ot-list','.ot-detail','.ot-notice','.ot-current','.ot-toolbar'].includes(selector),selector);if(!nodes.has(selector))nodes.set(selector,node());return nodes.get(selector);};
 host.addEventListener=(type,fn)=>handlers[type]=fn;
 const f={status:clone(status),requests:[],catalogFailure,offline:false};
 const fetch=async(url,options={})=>{
  const method=options.method||'GET';f.requests.push({url,method,...(options.body?{body:Object.fromEntries(options.body)}:{})});
  assert(['/operator-tests.json','/api/tests/status','/api/tests/action'].includes(url),'Unexpected fixture path');
  if(method==='POST'){assert.equal(url,'/api/tests/action');return {ok:true,json:async()=>clone(f.actionResult||f.status)};}
  assert.equal(method,'GET');if(f.offline&&url==='/api/tests/status')throw Error('Anonymous connection failure');
  return {ok:!(url==='/operator-tests.json'&&f.catalogFailure),json:async()=>clone(url==='/operator-tests.json'?catalog:f.status)};
 };
 const context=vm.createContext({window:{addEventListener(){},removeEventListener(){}},fetch,AbortController,URLSearchParams,
  setTimeout,clearTimeout,setInterval(fn){timers.push(fn);return timers.length;},clearInterval(){},
  navigator:{sendBeacon(url,body){f.requests.push({url,method:'BEACON',body:Object.fromEntries(body)});}}});
 vm.runInContext(source,context,{filename:'packaged/operator-tests.js'});f.component=context.window.createOperatorTests(host);
 f.get=selector=>host.querySelector(selector);f.posts=()=>f.requests.filter(r=>r.method!=='GET');
 f.settle=async()=>{for(let i=0;i<5;i++)await new Promise(resolve=>setImmediate(resolve));};
 f.click=async(dataset={},attribute)=>{handlers.click({target:{closest:()=>({dataset,hasAttribute:name=>name===attribute})}});await f.settle();};
 f.search=query=>handlers.input({target:{type:'search',value:query}});
 f.refresh=async()=>{await timers[0]();await f.settle();};
 f.ids=()=>[...f.get('.ot-list').innerHTML.matchAll(/data-guide="(\d+)"/g)].map(m=>Number(m[1]));
 return f;
}
function packaged(){
 // Import only the pure assets() reader, never generate(), main(), bundlers or
 // build scripts. Existing output data is inspected in memory, not regenerated.
 const py=`import importlib.util,json,gzip\nfrom pathlib import Path\nr=Path.cwd()\ns=importlib.util.spec_from_file_location('offline_package',r/'scripts/package_web.py')\nm=importlib.util.module_from_spec(s);s.loader.exec_module(m)\na=m.assets('ANONYMOUS-OFFLINE-BROWSE')\nprint(json.dumps({k:(gzip.decompress(v) if k.endswith('.gz') else v).decode() for k,v in a.items() if k in ['www/index.html','www/advanced.html','www/pi.html.gz','www/operator-tests.js','www/operator-tests.json']}))`;
 const result=spawnSync('python3',['-B','-c',py],{cwd:root,encoding:'utf8',maxBuffer:10*1024*1024});assert.equal(result.status,0,result.stderr);return JSON.parse(result.stdout);
}
async function main(){
 const assets=packaged(),source=assets['www/operator-tests.js'];
 assert.equal(source,read('firmware/sdcard/operator-tests.js'));
 assert.deepEqual(JSON.parse(assets['www/operator-tests.json']),catalog,'Production artifact retains complete catalog');
 const embedded=read('firmware/t1n_obd/operator_assets_generated.h').match(/OP_CATALOG\[\].*?R"OPTASSET\(([\s\S]*?)\)OPTASSET";/)[1];
 assert.deepEqual(JSON.parse(embedded),catalog,'Existing embedded catalog also retains complete reference data');
 assert.equal(catalog.tests.length,30);assert.equal(enabled.length,18);assert.equal(disabled.length,12);
 const native=read('firmware/t1n_obd/p4_operator_tests.h');
 assert.match(native,/return g&&g->enabled&&\(!strcmp\(g->kind,"Output test"\)\|\|p4TestReadGuide\(g\)\);/);
 assert.match(native,/g->id==29/);assert.match(native,/if\(!p4TestRunnable\(&g\)\)continue;/);
 assert.deepEqual(catalog.tests.filter(t=>t.enabled&&(t.kind==='Output test'||t.id===29&&t.kind==='Read only')).map(t=>t.id),enabled.map(t=>t.id),'Enabled browser set equals current LVGL picker set');
 assert.match(assets['www/index.html'],/<script src="\/operator-tests.js"><\/script>/);
 assert.match(assets['www/index.html'],/createOperatorTests\(\$\('operatorTests'\)\)/);
 assert.match(assets['www/pi.html.gz'],/id="operatorTests"/);
 assert.match(read('firmware/sdcard/pi_live.js'),/import '\.\/operator-tests.js'/);
 assert.match(read('firmware/sdcard/pi_live.js'),/createOperatorTests\(\$\('operatorTests'\)\)/);
 assert(!assets['www/advanced.html'].includes('createOperatorTests'),'Advanced has no Tests mount; do not add one');
 const evidence=[];
 for(const surface of ['packaged dashboard','Pi shared source mount']){
  const f=fixture(source);await f.component.ready;
  assert.deepEqual(f.ids(),enabled.map(t=>t.id));assert.equal(f.posts().length,0);
  for(const t of catalog.tests){
   await f.click({guide:t.id});
   if(!t.enabled){assert(f.get('.ot-detail').hidden,'Disabled manual pick '+t.id+' ignored');continue;}
   const html=f.get('.ot-detail').innerHTML;assert(!f.get('.ot-detail').hidden);assert(html.includes(t.title));
   for(const section of ['Before you start','Run &amp; observe','Result / what it means'])assert(html.includes(section));
   await f.click({},'data-back');
  }
  await f.click({guide:999});assert(f.get('.ot-detail').hidden,'Unknown direct pick ignored');
  for(const query of ['CTM','Transmission','Fuel Rail Pressure Sensor','zz-no-match','13','31']){f.search(query);assert.deepEqual(f.ids(),[]);assert.match(f.get('.ot-list').innerHTML,/ot-empty.*No runnable tests match/);}
  f.search(' ClUsTeR ');assert.deepEqual(f.ids(),enabled.filter(t=>t.module==='Cluster').map(t=>t.id));f.search('');assert.equal(f.ids().length,18);
  assert.equal(f.posts().length,0,'All browse/search/direct-pick operations are read only');
  // An external job must replace another guide even with an empty search.
  await f.click({guide:1});f.search('zz-no-match');
  for(const t of disabled){
   f.status=record(t.id);await f.refresh();const html=f.get('.ot-detail').innerHTML;
   assert(!f.get('.ot-detail').hidden);assert(html.includes(t.title),'Full hidden guide restored from status');assert(html.includes(t.reason));
   assert(html.includes('data-action="stop"'));assert(html.includes('data-action="recover"'));assert(!html.includes('data-action="start"'));
   await f.click({},'data-back');assert(!f.get('.ot-detail').hidden,'Pending recovery cannot be dismissed into filtered list');
   await f.click({guide:1});assert(f.get('.ot-detail').innerHTML.includes(t.title),'Manual enabled pick cannot hide pending job');
   evidence.push({surface,id:t.id,state:'stop unconfirmed',guideRetained:true,stop:true,recovery:true,posts:f.posts().length});
  }
  for(const id of [999,0]){
   f.status=record(id);await f.refresh();const html=f.get('.ot-detail').innerHTML;
   assert(!f.get('.ot-detail').hidden);assert.match(html,/Current job/);assert.match(html,/not in the matching browser catalog/);
   for(const action of ['stop','recover'])assert(html.includes(`data-action="${action}"`));
   assert(!html.includes('data-action="start"'));assert(!html.includes('data-action="next"'));
   assert(html.includes('anonymous cleanup evidence'));assert(html.includes('data-normal'));
   evidence.push({surface,id,state:'stop unconfirmed',unknownFallback:true,stop:true,recovery:true,posts:f.posts().length});
  }
  for(const [id,extra] of [[13,{state:'running',active:true}],[13,{state:'ready'}],[999,{state:'ready'}],[999,{state:'stop unconfirmed',pending:false}]]){
   f.status=record(id,extra);await f.refresh();const html=f.get('.ot-detail').innerHTML;
   assert(!f.get('.ot-detail').hidden);assert(html.includes('data-action="stop"'));assert(!html.includes('data-action="start"'));assert(!html.includes('data-action="next"'),'Unlisted route cannot invent an output continuation');
   assert.equal(html.includes('data-action="recover"'),f.status.state==='stop unconfirmed');
   evidence.push({surface,id,state:f.status.state,pending:f.status.pending,stop:true,noNewOutput:true,posts:f.posts().length});
  }
  f.component.setVisible(false);f.component.setVisible(true);await f.settle();assert(f.get('.ot-detail').innerHTML.includes('data-action="recover"'));assert.equal(f.posts().length,0,'Returning to Tests only refreshes status');
  f.offline=true;await f.refresh();assert.match(f.get('.ot-notice').textContent,/Stop may be unconfirmed/);assert(f.get('.ot-detail').innerHTML.includes('data-action="recover"'));f.offline=false;
  assert.equal(f.posts().length,0,'Status restore, failed GET and recovery routing never send commands');
  f.status=record(999,{active:true,state:'running'});await f.refresh();assert(f.get('.ot-detail').innerHTML.includes('data-action="stop"'));assert(!f.get('.ot-detail').innerHTML.includes('data-action="recover"'));
  // Unknown -> hidden terminal read result must clear stale controls and retain
  // an unfiltered route to the new result, including the raw read-only sample.
  f.status=record(30,{pending:false,active:false,state:'stopped',message:'Anonymous read-only result',hasSample:true,fresh:false,sample:{supplyV:12.3,selectorRaw:255,actualLamp:false,guidedLampCommand:false,plus:false,minus:false}});
  await f.refresh();assert(!f.get('.ot-current').hidden);assert(f.get('.ot-detail').hidden);await f.click({},'data-current');
  assert.match(f.get('.ot-detail').innerHTML,/Read Coding/);assert.match(f.get('.ot-detail').innerHTML,/Anonymous read-only result/);assert.match(f.get('.ot-detail').innerHTML,/STALE \/ last reply/);assert(!f.get('.ot-detail').innerHTML.includes('data-action="start"'));
  await f.click({},'data-back');f.search('CTM');assert.deepEqual(f.ids(),[]);assert(!f.get('.ot-current').hidden,'Search must not hide retained result route');await f.click({},'data-current');
  f.status=record(999,{pending:false,active:false,state:'failed',message:'Anonymous exceptional result <unsafe>'});await f.refresh();await f.click({},'data-current');
  assert.match(f.get('.ot-detail').innerHTML,/Anonymous exceptional result &lt;unsafe&gt;/);assert(!f.get('.ot-detail').innerHTML.includes('data-action="start"'));
  f.status=record(29,{state:'running',pending:true,active:true,hasSample:true,fresh:true,sample:{supplyV:12.3,selectorRaw:255,actualLamp:false,guidedLampCommand:false,plus:false,minus:false}});await f.refresh();assert.match(f.get('.ot-detail').innerHTML,/Stop read \/ Back/);assert.match(f.get('.ot-detail').innerHTML,/Fresh/);
  f.status=record(999);await f.refresh();const before=f.posts().length;await f.click({action:'recover'});assert.equal(f.posts().length,before,'Existing physical confirmation still required');
  await f.click({action:'stop'});assert.equal(f.posts().length,before+1);assert.equal(f.posts().at(-1).body.job,'1234');assert.equal(f.posts().at(-1).body.action,'stop');
  f.get('.ot-detail').querySelector('[data-normal]').checked=true;await f.click({action:'recover'});assert.equal(f.posts().at(-1).body.action,'recover');assert.equal(f.posts().at(-1).body.confirmed,'yes');
  // A new mount is a reload: GETs only, same pending recovery still visible.
  const reloaded=fixture(source,{status:record(999)});await reloaded.component.ready;assert(reloaded.get('.ot-detail').innerHTML.includes('data-action="recover"'));assert.equal(reloaded.posts().length,0);reloaded.component.destroy();
  const failedCatalog=fixture(source,{status:record(999),catalogFailure:true});await failedCatalog.component.ready;assert(failedCatalog.get('.ot-detail').innerHTML.includes('data-action="recover"'));assert.equal(failedCatalog.posts().length,0);failedCatalog.component.destroy();
  f.component.destroy();console.log('PASS '+surface+': 18 enabled cards/picks, 12 disabled picks rejected, empty search, all hidden guides and unknown jobs recoverable, retained read-only/exception results, no browse/reload POST or beacon; explicit recovery still gated');
 }
 const output=path.join(root,'.workbench/web-tests-browse-0df221e');fs.mkdirSync(output,{recursive:true});
 fs.writeFileSync(path.join(output,'fixture-report.json'),JSON.stringify({passed:true,mode:'Anonymous mocked HTTP + minimal DOM; not rendered Chromium',catalogCount:30,enabledCount:18,enabledIds:enabled.map(t=>t.id),disabledIds:disabled.map(t=>t.id),LVGLSetMatches:true,productionPackageJSMatches:true,fullCatalogInPackageAndEmbeddedData:true,advanced:'No existing Tests mount; unchanged',pi:'Source mount uses shared JS; existing generated Pi bundle not rebuilt or claimed current',sourceSha256:createHash('sha256').update(source).digest('hex'),statusCases:evidence},null,2)+'\n');
 console.log('PASS artifact data: full 30-entry source/SD/embedded catalog, enabled set equals LVGL; packaged dashboard shared JS matches; Pi import/mount verified; Advanced has no Tests surface. Generated bundles left for Ralph.');
}
main().catch(error=>{console.error(error);process.exitCode=1;});
