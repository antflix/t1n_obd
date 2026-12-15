// Offline only: the real browser entry points talk to the portable firmware
// runner with a fake transport, never to a scanner, ECU, serial port or Pi.
'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),{spawn}=require('node:child_process'),readline=require('node:readline');
const engines=require(process.env.PLAYWRIGHT_MODULE||'/tmp/t1n-browser-check/node_modules/playwright-core');
const root=path.resolve(__dirname,'..'),catalog=require('../data/operator_tests.json').tests;
const fixture=spawn(process.env.OPERATOR_RUNNER_FIXTURE||'/tmp/operator_runner_fixture',['--server'],{stdio:['pipe','pipe','inherit']});let awaiting=[],queue=Promise.resolve(),posts=[],time=0,statusOverride=null;
readline.createInterface({input:fixture.stdout}).on('line',line=>{const resolve=awaiting.shift();if(resolve)resolve(JSON.parse(line));});
function command(line){const task=()=>new Promise(resolve=>{awaiting.push(resolve);fixture.stdin.write(line+'\n');});const result=queue.then(task);queue=result.catch(()=>{});return result;}
const timer=setInterval(()=>{time+=100;command('tick '+time);},100);
const pageSource=fs.readFileSync(path.join(root,'firmware/t1n_obd/50_scanner_ui.ino'),'utf8').match(/R"HTML\(([\s\S]*?)\)HTML";/)[1];
const handle=async(req,res)=>{
 try{const url=new URL(req.url,'http://fixture');if(require('./ui_assets.cjs')(url,res))return;
 let data={};if(url.pathname==='/api/tests/action'){
  let raw='';for await(const chunk of req)raw+=chunk;const a=new URLSearchParams(raw);posts.push(Object.fromEntries(a));const name=a.get('action'),job=Number(a.get('job'))||0;
  const arg=name==='start'?`${a.get('id')} ${a.get('confirmed')==='yes'?1:0} ${time}`:name==='next'?`${job} ${time}`:name==='recover'?`${job} ${a.get('confirmed')==='yes'?1:0}`:name==='observe'?`${job} ${a.get('observation')}`:`${job}`;
  data=await command(name+' '+arg);res.statusCode=data.ok?200:409;
 }else if(url.pathname==='/api/tests/status')data=statusOverride||await command('status');
 else if(url.pathname==='/api/status')data={firmware:'OFFLINE FIXTURE',uptimeMs:time,connected:0,moduleId:0,status:'DISCONNECTED',error:''};
 else if(url.pathname==='/api/sensors')data={moduleId:0,items:[]};
 else if(url.pathname==='/api/modules')data={modules:[{id:0,name:'Engine / CR2',obdPin:7},{id:3,name:'HVAC',obdPin:15},{id:4,name:'Shift lever',obdPin:9},{id:5,name:'Cluster',obdPin:15}]};
 else if(url.pathname==='/api/module/groups')data={groups:[]};
 else if(url.pathname==='/api/monitor/faults')data={schemaVersion:2,modules:[],events:[],notifications:[],clear:{available:false,reason:'Engine offline'}};
 else if(url.pathname==='/api/monitor/status')data={enabled:true,modules:[]};
 else if(url.pathname==='/api/history/status')data={available:false,clock:{valid:false},error:'Offline fixture'};
 else if(url.pathname==='/api/history/latest')data={ok:true,items:[],count:0,nextOffset:null};
 else if(url.pathname==='/api/alerts')data={alerts:[]};
 else if(!url.pathname.startsWith('/api/')){res.setHeader('Content-Type','text/html');res.end(url.pathname==='/pi'?fs.readFileSync(path.join(root,'firmware/sdcard/pi_bundle.html')):pageSource);return;}
 res.setHeader('Content-Type','application/json');res.end(JSON.stringify(data));
 }catch(e){res.statusCode=500;res.end(JSON.stringify({error:String(e)}));}
};
async function run(){const base='https://scanner.fixture';let browser;const report=[];try{browser=await engines[process.env.PLAYWRIGHT_ENGINE||'chromium'].launch({headless:true});for(const surface of [{name:'mobile',route:'/',size:{width:390,height:844},nav:'[data-v=tests]'},{name:'pi',route:'/pi',size:{width:800,height:480},nav:'[data-page=tests]'}]){
  await command('reset');posts=[];const page=await browser.newPage({viewport:surface.size,hasTouch:true}),errors=[];page.on('pageerror',e=>errors.push(e.message));
  await page.route('**/*',async route=>{const request=route.request(),headers={};let done;const completed=new Promise(r=>done=r);const req={url:request.url(),method:request.method(),async *[Symbol.asyncIterator](){yield request.postData()||'';}};const res={statusCode:200,setHeader(k,v){headers[k]=v;},end(body){route.fulfill({status:this.statusCode,headers,body}).then(done);}};await handle(req,res);await completed;});
  const enabled=catalog.filter(t=>t.enabled);assert.equal(enabled.length,18);
  await page.goto(base+surface.route);await page.locator(surface.nav).click();await page.locator('.ot-card').first().waitFor();assert.equal(await page.locator('.ot-card').count(),enabled.length);
  // Browse only enabled guides; the complete catalog is retained for status.
  for(const test of catalog){if(!test.enabled){assert.equal(await page.locator(`[data-guide="${test.id}"]`).count(),0);await page.evaluate(id=>{const b=document.createElement('button');b.dataset.guide=id;document.querySelector('.operator-tests').append(b);b.click();b.remove();},test.id);assert(await page.locator('.ot-detail').isHidden(),'Disabled direct pick ignored');continue;}await page.locator(`[data-guide="${test.id}"]`).click();assert.match(await page.locator('.ot-detail').innerText(),/Before you start[\s\S]*Run & observe[\s\S]*Result \/ what it means/);
   await page.locator('[data-back]').click();}
  assert.equal(posts.length,0);assert.deepEqual((await command('status')).writes,[]);
  await page.getByRole('searchbox').fill('CTM');assert.equal(await page.locator('.ot-card').count(),0);assert.match(await page.locator('.ot-empty').innerText(),/No runnable tests match/);
  for(const id of [13,999]){
   statusOverride={id,job:900+id,state:'stop unconfirmed',pending:true,active:false,message:'Anonymous pending recovery',command:'acknowledged',cleanup:'no response',startReply:'',stopReply:'',observation:0};
   await page.waitForFunction(id=>document.querySelector('.ot-heading')?.textContent.includes('#'+id),id);await page.waitForSelector('[data-action=stop]');assert(await page.locator('[data-action=recover]').isVisible());assert.equal(await page.locator('[data-action=start]').count(),0);assert.equal(posts.length,0);
  }
  statusOverride={id:30,job:903,state:'stopped',pending:false,active:false,message:'Anonymous read-only result',command:'acknowledged',cleanup:'not attempted',startReply:'',stopReply:'',observation:0};
  await page.waitForSelector('[data-current]');await page.locator('[data-current]').click();await page.waitForFunction(()=>document.querySelector('.ot-heading')?.textContent.includes('#30'));assert.match(await page.locator('.ot-result').innerText(),/Anonymous read-only result/);assert.equal(await page.locator('[data-action=start]').count(),0);assert.equal(posts.length,0);
  statusOverride=null;await page.locator('[data-back]').click();await page.getByRole('searchbox').fill('');await page.waitForFunction(()=>document.querySelector('.ot-current').hidden);
  await page.getByRole('searchbox').fill('recirc');assert.equal(await page.locator('.ot-card').count(),1);await page.getByRole('searchbox').fill('');
  await page.locator('[data-guide="1"]').click();await page.locator('[data-action=start]').click();assert.equal(posts.length,0);assert.match(await page.locator('.ot-notice').innerText(),/Complete Before/);
  await page.locator('[data-setup]').check();await page.locator('[data-action=start]').dblclick();await page.waitForFunction(()=>document.querySelector('.ot-state')?.textContent==='stopped',null,{timeout:7000});
  assert.equal(posts.filter(p=>p.action==='start').length,1);assert.deepEqual((await command('status')).writes,['30 10 07 FF 02','30 10 07 FF 00','30 10 00']);
  assert.match(await page.locator('.ot-result').innerText(),/Physical observation\s*Not checked/);await page.locator('[data-observe="2"]').click();await page.waitForFunction(()=>document.querySelector('.ot-result')?.textContent.includes('Not observed (your input)'));assert.match(await page.locator('.ot-result').innerText(),/low-speed resistor/);
  await page.locator('[data-back]').click();await page.locator('[data-guide="10"]').click();await command('mode stop_missing');await page.locator('[data-setup]').check();await page.locator('[data-action=start]').click();await page.waitForFunction(()=>document.querySelector('.ot-state')?.textContent==='running');
  const started=posts.filter(p=>p.action==='start').length;await page.reload();await page.locator(surface.nav).click();await page.waitForSelector('[data-action=stop]');assert.equal(posts.filter(p=>p.action==='start').length,started,'Reload must not repeat Start');
  await page.locator('[data-action=stop]').click();await page.waitForFunction(()=>document.querySelector('.ot-state')?.textContent==='stop unconfirmed');assert.match(await page.locator('.ot-result').innerText(),/73 23/);assert.match(await page.locator('.ot-result').innerText(),/Cleanup\s*no response/);
  await page.locator('[data-action=recover]').click();assert(!posts.at(-1).action.includes('recover'));await page.locator('[data-normal]').check();await page.locator('[data-action=recover]').click();await page.waitForFunction(()=>document.querySelector('.ot-state')?.textContent==='recovered');assert.match(await page.locator('.ot-result').innerText(),/You confirmed normal operation/);
  await command('mode normal');await page.locator('[data-back]').click();await page.locator('[data-guide="29"]').click();await page.locator('[data-setup]').check();await page.locator('[data-action=start]').click();await page.waitForSelector('.ot-reading');assert.match(await page.locator('.ot-reading').innerText(),/Raw selector 255/);
  await command('mode stale');await page.waitForSelector('.ot-stale');assert.match(await page.locator('.ot-reading').innerText(),/STALE/);await page.locator('[data-action=stop]').click();await page.waitForFunction(()=>document.querySelector('.ot-state')?.textContent==='stopped');
  await command('mode normal');await page.locator('[data-back]').click();await page.locator('[data-guide="28"]').click();await page.locator('[data-setup]').check();await page.locator('[data-action=start]').click();await page.waitForSelector('[data-action=next]');
  const before=(await command('status')).writes.filter(w=>w==='2F 00 04 01').length;assert.equal(before,0);await page.locator('[data-action=next]').click();await page.waitForFunction(()=>document.querySelector('.ot-state')?.textContent==='running');
  // Navigation cancellation goes through the same firmware cleanup; no repeat ON.
  await page.locator(surface.name==='mobile'?'[data-v=live]':'[data-page=health]').click();await page.waitForTimeout(1200);const ended=await command('status');assert.equal(ended.state,'stopped');assert.deepEqual(ended.writes.filter(w=>w.startsWith('2F 00 04')),['2F 00 04 01','2F 00 04 00']);
  await page.locator(surface.nav).click();await page.locator('[data-back]').click();await page.getByRole('searchbox').fill('CTM');
  assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),'No horizontal overflow');
  fs.mkdirSync(path.join(root,'docs/operator-tests/screenshots'),{recursive:true});await page.screenshot({path:path.join(root,'docs/operator-tests/screenshots',surface.name+'-catalog.png'),fullPage:true});
  assert.match(await page.locator('.ot-empty').innerText(),/No runnable tests match/);await page.getByRole('searchbox').fill('Cluster');await page.locator('[data-guide="10"]').click();await page.screenshot({path:path.join(root,'docs/operator-tests/screenshots',surface.name+'-guide.png'),fullPage:true});
  assert.deepEqual(errors,[]);report.push(surface.name+': 18 enabled guides, disabled picks absent, hidden/unknown recovery and retained results, setup, bounded output, no ACK-pass, Stop/recovery, refresh, stale data, guided ON, navigation cleanup, search and layout PASS');await page.close();
 }
 console.log(report.join('\n'));}finally{if(browser)await browser.close();clearInterval(timer);fixture.stdin.end();}}
run().catch(e=>{console.error(e);clearInterval(timer);fixture.kill();process.exitCode=1;});
