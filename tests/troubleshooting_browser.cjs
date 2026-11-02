'use strict';
const assert=require('node:assert/strict'),http=require('node:http'),fs=require('node:fs'),path=require('node:path');
const root=path.resolve(__dirname,'..');
const file='dtc-0123456789abcdef.json';
const variants={schemaVersion:3,family:'cr2',code:'P0100',sourceSha256:'a'.repeat(64),variants:[{variant:'P0100-LOW SIGNAL',selector:{verified:true,kind:'cr2-mask',values:[1]},sourceId:'PROC_001',file,stepCount:2,issues:['Association needs source review']},{variant:'P0100-HIGH SIGNAL',selector:{verified:true,kind:'cr2-mask',values:[2]},sourceId:'PROC_001',file,stepCount:2,issues:[]}]};
const procedure={schemaVersion:3,family:'cr2',sourceId:'PROC_001',verified:false,possibleCauses:['Fixture source cause'],steps:[{number:1,text:'Inspect wiring. Is the connector intact?',sourceText:'Original <source> instructions.\nYes → Go To 2',choices:[{label:'Yes',target:2,text:'Go To 2'},{label:'No',text:'Test Complete.'}]},{number:2,text:'Check the source terminal.',sourceText:'Second original step',choices:[{label:'Yes',text:'Repair per original source.'},{label:'No',text:'Go To 99',unresolved:true}]}]};
const libraryEntry={variant:'Named airbag reference',aliases:['Diagnostic symptom'],sourceId:'AIRBAG_001',file,stepCount:2,issues:[]};
const libraryProcedure={schemaVersion:3,family:'airbag',sourceId:'AIRBAG_001',verified:false,possibleCauses:[],entryStep:1,source:{file:'body.pdf',pages:[24,25]},steps:[{number:1,text:'Choose the measured condition.',sourceText:'Exact original four choices',sourcePages:[24],choices:[{label:'Voltage is above 5.5 volts.',target:2,text:'Go To 2'},{label:'Voltage is between 4.7 and 5.4 volts.',text:'Source result'},{label:'Voltage is below 4.7 volts.',text:'Other source result'},{label:'Unresolved source instruction',text:'Review page',unresolved:true}]},{number:2,kind:'terminal_action',text:'Source terminal action.',sourceText:'Original terminal action',sourcePages:[25],choices:[]}]};

async function test(engine,name){
 let mode='ok';const requests=[],posts=[],errors=[];
 const server=http.createServer((req,res)=>{const url=new URL(req.url,'http://fixture');requests.push(url.pathname+url.search);if(req.method!=='GET')posts.push(req.url);
  if(url.pathname==='/t1n-data.js'){res.setHeader('Content-Type','application/javascript');res.end(fs.readFileSync(path.join(root,'firmware/sdcard/t1n-data.js')));return;}
  if(url.pathname==='/pi'){res.setHeader('Content-Type','text/html');res.end(fs.readFileSync(path.join(root,'firmware/sdcard/pi_bundle.html')));return;}
  if(url.pathname==='/api/sd/file'){
   const asset=url.searchParams.get('name');
   if(asset==='troubleshoot.html.gz'){res.setHeader('Content-Type','text/html');res.end(fs.readFileSync(path.join(root,'firmware/sdcard/troubleshoot_bundle.html')));return;}
   res.setHeader('Content-Type','application/json');
   if(mode==='unavailable'){res.statusCode=503;res.end(JSON.stringify({code:'STORAGE_UNAVAILABLE',error:'Card unavailable'}));return;}
   if(asset==='dtc-library.json'){res.end(JSON.stringify({schemaVersion:3,modules:[{family:'airbag',procedures:1}]}));return;}
   if(asset==='dtc-library-airbag.json'){res.end(JSON.stringify({schemaVersion:3,family:'airbag',sourceSha256:'b'.repeat(64),variants:[libraryEntry]}));return;}
   if(asset==='dtc-catalog-cr2.json'){res.end(JSON.stringify({schemaVersion:1,family:'cr2',records:[{code:'P0100',subFault:1,label:'Airflow sensor',meaning:'Low signal'},{code:'P0100',subFault:2,label:'Airflow sensor',meaning:'High signal'}]}));return;}
   res.end(JSON.stringify(asset.startsWith('dtc-guide-')?variants:mode==='corrupt'?{...procedure,steps:[{...procedure.steps[0],choices:[{label:'Yes',target:99,text:'Go To 99'}]}]}:mode==='library'?libraryProcedure:procedure));return;
  }
  const data=url.pathname==='/api/status'?{moduleId:0,connected:0}:url.pathname==='/api/sensors'?{moduleId:0,items:[]}:url.pathname==='/api/history/status'?{available:true,clock:{valid:true}}:url.pathname==='/api/monitor/status'?{enabled:true}:url.pathname==='/api/monitor/faults'?{schemaVersion:2,modules:[{module:0,baseline:true,codes:[{subFault:mode==='known'?{kind:'cr2-mask',value:1,state:'known'}:mode==='noMatch'?{kind:'cr2-mask',value:128,state:'known'}:{kind:'unknown',value:null,state:'failed'},code:'P0100',rawCode:256,rawStatus:'E0',description:'Fixture fault'}]}],events:[],eventHistoryAvailable:true}:{};
  res.setHeader('Content-Type','application/json');res.end(JSON.stringify(data));
 });
 await new Promise(r=>server.listen(0,'127.0.0.1',r));const base='http://127.0.0.1:'+server.address().port;
 const browser=await engine.launch({headless:true}),page=await browser.newPage({viewport:{width:800,height:480},hasTouch:true});page.on('pageerror',e=>errors.push(e.message));
 const guideUrl=base+'/api/sd/file?name=troubleshoot.html.gz&module=0&code=P0100';
 try{
  await page.goto(guideUrl);await page.waitForSelector('[data-guide-variant]');assert.equal(await page.locator('[data-guide-variant]').count(),2);
  assert(!requests.some(p=>p.includes(file)),'Do not load a procedure before explicit variant choice');
  await page.locator('[data-guide-variant="0"]').tap();await page.waitForSelector('[data-guide=start]');assert((await page.locator('#guide').innerText()).includes('Association needs source review'));
  await page.locator('[data-guide=start]').tap();assert((await page.locator('.guide-step-text').innerText()).includes('Inspect wiring'));
  await page.locator('[data-guide-choice="0"]').tap();assert((await page.locator('.guide-step-text').innerText()).includes('source terminal'));assert(await page.locator('[data-guide-choice="1"]').isDisabled());
  assert(await page.locator('.guide-actions').evaluate(e=>e.getBoundingClientRect().bottom<=480));
  await page.reload();await page.locator('[data-guide-variant="0"]').tap();await Promise.all([page.waitForURL(base+'/'),page.locator('[data-guide=exit]').tap()]);await page.goto(guideUrl);await page.locator('[data-guide-variant="0"]').tap();await page.locator('[data-guide=resume]').tap();assert((await page.locator('.guide-step-text').innerText()).includes('source terminal'));
  await page.locator('[data-guide=back]').tap();await page.locator('[data-guide-choice="1"]').tap();assert.equal(await page.locator('.guide-step-text').innerText(),'Test Complete.');
  await page.locator('[data-guide=full]').tap();assert((await page.locator('.guide-full').innerText()).includes('Original <source> instructions'));assert.equal(await page.locator('.guide-full source').count(),0);
  await page.setViewportSize({width:375,height:812});assert(await page.evaluate(()=>document.documentElement.scrollWidth<=375));
  mode='unavailable';await page.reload();await page.waitForFunction(()=>document.body.textContent.includes('Card unavailable'));assert.equal(await page.locator('[data-guide=start]').count(),0);
  mode='corrupt';await page.reload();await page.locator('[data-guide-variant="0"]').tap();await page.waitForFunction(()=>document.body.textContent.includes('Invalid procedure'));
  mode='known';await page.goto(guideUrl);await page.waitForSelector('[data-guide=start]');assert.equal(await page.locator('[data-guide-variant]').count(),0);assert((await page.locator('#guide').innerText()).includes('LOW SIGNAL'));
  mode='noMatch';await page.goto(guideUrl);await page.waitForFunction(()=>document.body.textContent.includes('No verified troubleshooting procedure matches'));assert.equal(await page.locator('[data-guide=start]').count(),0);
  mode='ok';await page.goto(guideUrl.replace('module=0','module=2'));await page.waitForFunction(()=>document.body.textContent.includes('Invalid troubleshooting index'));
  await page.setViewportSize({width:800,height:480});await page.goto(base+'/pi');await page.locator('[data-page=faults]').tap();await page.locator('[data-fault]').first().tap();await page.locator('[data-guide-code]').tap();await page.waitForSelector('#guide [data-guide-variant]');await page.locator('[data-guide-variant="0"]').tap();await page.waitForSelector('[data-guide=start]');await page.locator('[data-guide=start]').tap();assert(await page.locator('.guide-heading button').evaluate(e=>e.getBoundingClientRect().width<200),'Save/exit must keep its intrinsic width');assert(await page.locator('.guide-step-footer').evaluate(e=>e.getBoundingClientRect().bottom<405),'Guide controls must fit above persistent navigation');
  if(process.env.T1N_SCREENSHOT_DIR){fs.mkdirSync(process.env.T1N_SCREENSHOT_DIR,{recursive:true});await page.screenshot({path:path.join(process.env.T1N_SCREENSHOT_DIR,name+'-troubleshooting.png')});}
  mode='library';await page.goto(base+'/api/sd/file?name=troubleshoot.html.gz&library=1');await page.locator('[data-guide-family=airbag]').tap();await page.locator('[data-guide-search]').fill('no-match');assert.equal(await page.locator('[data-guide-variant]:visible').count(),0);await page.locator('[data-guide-search]').fill('symptom');await page.locator('[data-guide-variant="0"]').tap();await page.locator('[data-guide=start]').tap();assert.equal(await page.locator('[data-guide-choice]').count(),4);assert((await page.locator('[data-guide-choice="1"]').innerText()).includes('between 4.7 and 5.4'));assert(await page.locator('[data-guide-choice="3"]').isDisabled());assert((await page.locator('.guide-provenance').innerText()).includes('body.pdf'));assert(await page.locator('.guide-actions').evaluate(e=>e.getBoundingClientRect().bottom<=480));await page.locator('[data-guide-choice="0"]').tap();assert.equal(await page.locator('[data-guide-choice]').count(),0);assert.equal(await page.locator('.guide-actions [data-guide=exit]').innerText(),'Finish');await page.setViewportSize({width:375,height:812});assert(await page.evaluate(()=>document.documentElement.scrollWidth<=375));
  assert.deepEqual(posts,[]);assert.deepEqual(errors,[]);console.log(name+': variant choice, source review, branching/results/back/resume, unresolved/corrupt data, SD failure, module gate, Pi and 375px mobile layout, no POSTs PASS');
 }finally{await browser.close();await new Promise(r=>server.close(r));}
}
if(require.main===module)(async()=>{const{chromium,webkit}=require('playwright');for(const [engine,name] of [[chromium,'Chromium'],[webkit,'WebKit']])await test(engine,name);})().catch(e=>{console.error(e);process.exitCode=1});
