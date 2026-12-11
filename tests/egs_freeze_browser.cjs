'use strict';
// Offline CDP fixture using the actual dashboard and in-memory Pi bundle.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),os=require('node:os');
const {compileFunction}=require('node:vm'),{createRequire}=require('node:module');
const root=path.resolve(__dirname,'..'),work=path.join(root,'.workbench/rebuild-evidence/egs-web-display-20261211');fs.mkdirSync(work,{recursive:true});
const fixture=JSON.parse(require('node:child_process').execFileSync('python3',['-B',path.join(__dirname,'fault_api.py'),'--browser-fixtures'],{encoding:'utf8'}));
const helper=path.join(root,'tests/audio_browser.cjs'),src=fs.readFileSync(helper,'utf8'),location="work=path.join(root,'.workbench/web-audio-tests')";
assert.equal(src.split(location).length,2);const mod={exports:{}};
compileFunction(src.replace(location,'work='+JSON.stringify(work))+'\nmodule.exports.cdp={Browser,assets};',['require','module','exports','__filename','__dirname'])(createRequire(helper),mod,mod.exports,helper,path.dirname(helper));
const {Browser,assets}=mod.exports.cdp;
function body(name){const data=JSON.parse(JSON.stringify(fixture[name]));for(const m of data.modules)for(const row of m.codes)row.notificationId=0;return data;}
function model(bundle){
 const m={data:body('current'),posts:[],requests:[]};const json=(v,code=200)=>({body:JSON.stringify(v),code}),file=(v,t,g=false)=>({body:v,headers:{'Content-Type':t+'; charset=utf-8',...(g?{'Content-Encoding':'gzip'}:{})}});
 m.reply=r=>{const u=new URL(r.url);assert.equal(u.origin,'http://freeze.fixture.invalid');m.requests.push({method:r.method,path:u.pathname});if(r.method!=='GET'){m.posts.push({method:r.method,path:u.pathname});return json({error:'POST forbidden'},403);}
  const p=u.pathname;if(p==='/')return file(bundle.packaged['www/index.html'],'text/html');if(p==='/pi')return file(bundle.packaged['www/pi.html.gz'],'text/html',true);
  if(p==='/t1n-data.js')return file(fs.readFileSync(path.join(root,'firmware/sdcard/t1n-data.js')),'application/javascript');
  if(p==='/t1n-ui.js')return file(bundle.packaged['www/t1n-ui.js.gz'],'application/javascript',true);
  if(p==='/t1n-ui.css')return file(fs.readFileSync(path.join(root,'firmware/sdcard/t1n-ui.css')),'text/css');
  if(['/operator-tests.js','/operator-tests.css','/operator-tests.json'].includes(p))return file(bundle.packaged['www'+p],p.endsWith('.js')?'application/javascript':p.endsWith('.css')?'text/css':'application/json');
  if(p==='/api/monitor/faults')return json(m.data);if(p==='/api/status')return json({firmware:'OFFLINE',uptimeMs:5000,moduleId:0,module:'Engine',connected:0,polling:0,status:'DISCONNECTED',error:''});
  if(p==='/api/sensors')return json({moduleId:0,items:[]});if(p==='/api/modules')return json({modules:[{id:0,name:'Engine',obdPin:7},{id:2,name:'Transmission',obdPin:11}]});
  if(p==='/api/module/groups')return json({groups:[]});if(p==='/api/history/latest')return json({ok:true,schemaVersion:1,storage:'microSD',module:0,items:[],count:0,nextOffset:null});
  if(p==='/api/history/status')return json({available:false,storage:'microSD',clock:{valid:false},error:'No SD'});if(p==='/api/sd/status')return json({mounted:false});
  if(p==='/api/monitor/status')return json({enabled:true,modules:[]});if(p==='/api/alerts')return json({schemaVersion:1,uptimeMs:5000,rules:[]});if(p==='/api/relay/status')return json({channels:[]});
  if(p==='/api/activity-log'||p==='/log')return file('offline','text/plain');if(p==='/api/tests/status')return json({state:'idle',pending:false});
  if(p==='/api/sd/file')return json({error:'Offline reference unavailable'},404);if(p==='/favicon.ico')return {code:204};return null;};return m;
}
async function main(){
 const bundle=await assets(),binary=process.env.AUDIO_BROWSER_BIN||path.join(os.homedir(),'.cache/ms-playwright/chromium_headless_shell-1194/chrome-linux/headless_shell');
 const browser=new Browser(binary),complete=[];let error=null;
 try{for(const surface of [{name:'dashboard-mobile',entry:'/',nav:'[data-v=faults]',width:375,height:812},{name:'pi-mobile',entry:'/pi',nav:'[data-page=faults]',width:375,height:812}]){
  browser.surface=surface.name;const m=model(bundle);await browser.page(surface.width,surface.height,m.reply);await browser.call('Page.navigate',{url:'http://freeze.fixture.invalid'+surface.entry},browser.session);await browser.until(`!!document.querySelector('${surface.nav}')`);await browser.click(surface.nav);
  const advance=async name=>{const prior=m.requests.filter(r=>r.path==='/api/monitor/faults').length;m.data=body(name);await browser.evaluate('window.__clockOffset+=25000');for(let i=0;i<200&&m.requests.filter(r=>r.path==='/api/monitor/faults').length===prior;i++)await new Promise(resolve=>setTimeout(resolve,25));assert(m.requests.filter(r=>r.path==='/api/monitor/faults').length>prior,'New mocked Faults GET observed: '+name);};
  const pi=surface.entry==='/pi',card=code=>pi?`#faultList [data-fault="2:${code}"]`:`[data-fault-key="2:${code}"] summary`,frame=pi?'#faultFreeze':`[data-fault-key="2:9728"] .fault-freeze`;
  await browser.until(`!!document.querySelector(${JSON.stringify(card(9728))})`);await browser.click(card(9728));await browser.until(`document.querySelector(${JSON.stringify(frame)})?.textContent.includes('Shift abort')`);
  let text=await browser.evaluate(`document.querySelector(${JSON.stringify(frame)}).textContent`);for(const part of ['First occurrence','Last occurrence','0 mi','17.6 °F','0 rpm','Not available','Free','Shift abort','7,471.4 mi'])assert(text.includes(part),part+' '+text);
  assert(await browser.evaluate('document.documentElement.scrollWidth<=innerWidth'),'No horizontal overflow');
  await advance('newGenerationMissing');await browser.until(`document.querySelector(${JSON.stringify(frame)})?.textContent.includes('Snapshot unavailable')`);text=await browser.evaluate(`document.querySelector(${JSON.stringify(frame)}).textContent`);assert(!text.includes('Shift abort')&&!text.includes('7,471.4'));
  await advance('restoredAfterRestart');await browser.until(`document.querySelector(${JSON.stringify(frame)})?.textContent.includes('Snapshot unavailable')`);
  await advance('current');await browser.until(`document.querySelector(${JSON.stringify(frame)})?.textContent.includes('Shift abort')`);
  for(const [code,expected,excluded] of [[9729,'First occurrence','Last occurrence'],[9730,'Last occurrence availability unknown','7,471.4'],[9731,'Snapshot read failed','First occurrence'],[9732,'Snapshot unavailable','First occurrence']]){
   if(pi)await browser.click('#closeDetail');await browser.click(card(code));const selector=pi?'#faultFreeze':`[data-fault-key="2:${code}"] .fault-freeze`;await browser.until(`document.querySelector(${JSON.stringify(selector)})?.textContent.includes(${JSON.stringify(expected)})`);text=await browser.evaluate(`document.querySelector(${JSON.stringify(selector)}).textContent`);assert(!text.includes(excluded));
  }
  if(pi)await browser.click('#closeDetail');await advance('oldPayload');await browser.until(pi?"!document.querySelector('#faultList [data-fault^=\"2:\"]')":"!document.querySelector('[data-fault-key^=\"2:\"]')");
  assert.deepEqual(m.posts,[],'No synthetic POST actions');assert.deepEqual(browser.errors,[]);assert.deepEqual(browser.unexpected,[]);await browser.closePage();complete.push(surface.name);console.log('PASS '+surface.name+' first/last/unknown/failed/unavailable, zeros, refreshed removal, restored, reselect, old API, no POST');
 }}catch(e){error=e;throw e;}finally{await browser.close();console.log('Diagnostics:',browser.writeDiagnostics({passed:!error,complete,error:error?.stack||null}));}
}
main().catch(e=>{console.error(e);process.exitCode=1;});
