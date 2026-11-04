'use strict';
const assert=require('node:assert/strict'),http=require('node:http'),fs=require('node:fs');
const {chromium,webkit}=require('playwright');
const fault=(rawCode,id=0)=>({rawCode,code:'P'+rawCode.toString(16).toUpperCase(),rawStatus:'20',notificationId:id,subFault:{kind:'cr2-mask',value:1,state:'known'}});
async function test(engine,name){
 let unread=[{id:1,module:0,epoch:1793490000,fault:fault(0x1481,1)},{id:2,module:0,epoch:1793490010,fault:fault(0x1482,2)}],failAck=false,clears=0,posts=[],clearBlocked='';
 const server=http.createServer(async(req,res)=>{
  const u=new URL(req.url,'http://fixture');if(require('./ui_assets.cjs')(u,res))return;let body='';for await(const chunk of req)body+=chunk;
  const fields=new URLSearchParams(body);if(req.method==='POST')posts.push(u.pathname);
  res.setHeader('Content-Type','application/json');let data={};
  if(u.pathname==='/pi'||u.pathname==='/'){
   res.setHeader('Content-Type','text/html');res.end(u.pathname==='/pi'?fs.readFileSync('firmware/sdcard/pi_bundle.html'):fs.readFileSync('firmware/t1n_obd/50_scanner_ui.ino','utf8').match(/R"HTML\(([\s\S]*?)\)HTML/)[1]);return;
  }
  if(u.pathname==='/t1n-data.js'){res.setHeader('Content-Type','application/javascript');res.end(fs.readFileSync('firmware/sdcard/t1n-data.js'));return;}
  if(u.pathname==='/api/status')data={firmware:'fixture',moduleId:0,connected:1,uptimeMs:1000};
  if(u.pathname==='/api/sensors')data={moduleId:0,items:[]};
  if(u.pathname==='/api/history/status')data={available:true,clock:{valid:true}};
  if(u.pathname==='/api/monitor/status')data={enabled:true};
  if(u.pathname==='/api/monitor/faults')data={schemaVersion:2,clear:{available:!clearBlocked,module:0,reason:clearBlocked},notifications:unread,events:[],modules:[{module:0,baseline:true,lastScanEpoch:1793490010,lastScanUptimeMs:1000+clears,codes:[fault(0x1481,unread.some(n=>n.id===1)?1:0)]}]};
  if(u.pathname==='/api/sd/file'&&u.searchParams.get('name')?.startsWith('dtc-guide-')){res.end(JSON.stringify({schemaVersion:3,family:'cr2',code:'P1481',variants:[{stepCount:6,selector:{verified:true,kind:'cr2-mask',values:[1]}}]}));return;}
  if(u.pathname==='/api/sd/file')data={schemaVersion:1,family:'cr2',records:[{code:'P1481',subFault:1,label:'Glow plug',meaning:'Channel 1'},{code:'P1482',subFault:1,label:'Glow module',meaning:'Signal'}]};
  if(u.pathname==='/api/monitor/faults/ack'){
   if(failAck){res.statusCode=503;data={error:'Cannot save acknowledgment'};}
   else{unread=unread.filter(n=>String(n.id)!==fields.get('id'));data={ok:true};}
  }
  if(u.pathname==='/api/monitor/faults/clear'){assert.equal(fields.get('confirm'),'parked-engine-off');clears++;await new Promise(r=>setTimeout(r,250));data={ok:true,message:'Clear accepted. Refreshing ECU fault results.'};}
  res.end(JSON.stringify(data));
 });
 await new Promise(r=>server.listen(0,'127.0.0.1',r));const base='http://127.0.0.1:'+server.address().port;
 const browser=await engine.launch(),page=await browser.newPage({viewport:{width:800,height:480},hasTouch:true}),errors=[];page.on('pageerror',e=>errors.push(e.message));
 try{
  await page.goto(base+'/pi');await page.locator('[data-page=faults]').tap();await page.waitForSelector('[data-fault]');
  assert.equal(await page.locator('[data-fault]').count(),1);assert.equal(await page.locator('#faultList .event-tag').textContent(),'NEW');assert.equal(await page.locator('.fault-history').count(),0);assert.deepEqual(posts,[]);
  await page.locator('[data-fault]').tap();await page.locator('[data-guide-code]').waitFor();assert.match(await page.locator('.dtcSearch').getAttribute('href'),/google.com/);await page.waitForFunction(()=>!document.querySelector('#faultList .event-tag'));assert.equal(unread.length,1);await page.locator('#closeDetail').tap();
  await page.reload();await page.locator('[data-page=faults]').tap();await page.waitForSelector('[data-fault]');assert.equal(await page.locator('#faultList .event-tag').count(),0);
  await page.locator('[data-page=alerts]').tap();await page.waitForSelector('[data-issue]');assert((await page.locator('#alertList').innerText()).includes('P1482'),'A disappeared but unread code remains an alert');
  failAck=true;await page.getByRole('button',{name:/New fault: P1482/}).tap();await page.waitForFunction(()=>document.querySelector('#faultAckStatus')?.textContent.includes('Cannot save'));assert.equal(unread.length,1);await page.locator('#closeDetail').tap();
  failAck=false;await page.getByRole('button',{name:/New fault: P1482/}).tap();await page.waitForFunction(()=>!document.querySelector('#alertList').textContent.includes('P1482'));assert.equal(unread.length,0);await page.locator('#closeDetail').tap();
  await page.locator('[data-page=faults]').tap();await page.locator('#clearFaults').tap();assert.equal(clears,0);await page.locator('#closeDetail').tap();assert.equal(clears,0);
  await page.locator('#clearFaults').tap();await page.locator('#confirmClearFaults').tap();assert.match(await page.locator('#clearFaultResult').textContent(),/Waiting for the ECU/);assert(await page.locator('#confirmClearFaults').isDisabled());await page.waitForFunction(()=>document.querySelector('#clearFaultResult')?.textContent.includes('Clear accepted'));assert.equal(clears,1);assert.match(await page.locator('#clearFaultResult').textContent(),/verified.*1 engine code/);assert.equal(await page.locator('[data-fault]').count(),1,'Verified remaining faults are retained');
  unread=[{id:3,module:0,epoch:1793490020,fault:fault(0x1481,3)}];await page.goto(base+'/');await page.waitForSelector('#faultAlerts button');await page.locator('#faultAlerts button').tap();await page.waitForFunction(()=>document.querySelector('#faultAlerts').hidden);assert.equal(unread.length,0);assert.equal(await page.locator('[data-fault-key]').count(),1);
  await page.reload();await page.waitForFunction(()=>document.querySelector('#faultText details'));assert.equal(await page.locator('#faultAlerts button').count(),0);
  await page.locator('[data-v=faults]').tap();await page.locator('.faultGuide a').waitFor();assert.match(await page.locator('.faultActions .dtcSearch').getAttribute('href'),/P1481/);page.once('dialog',d=>d.dismiss());await page.locator('#clearFaults').tap();assert.equal(clears,1);assert.match(await page.locator('#faultActionMessage').textContent(),/Canceled.*No clear command/);
  page.once('dialog',d=>d.accept());await page.locator('#clearFaults').tap();assert.match(await page.locator('#faultActionMessage').textContent(),/Waiting for the ECU/);assert(await page.locator('#clearFaults').isDisabled());await page.waitForFunction(()=>document.querySelector('#faultActionMessage').textContent.includes('Clear accepted'));assert.equal(clears,2);
  assert.match(await page.locator('#faultActionMessage').textContent(),/verified.*1 engine code/);
  clearBlocked='Park the van and stop the engine; leave ignition on';await page.evaluate(async()=>renderFaults(await client.faults()));
  assert(await page.locator('#clearFaults').isDisabled());assert.match(await page.locator('#faultClearReason').textContent(),/Disabled: Park the van/);assert.match(await page.locator('.faultClearHint').textContent(),/engine OFF/);
  clearBlocked='';await page.evaluate(async()=>renderFaults(await client.faults()));
  await page.route('**/api/monitor/faults/clear',r=>r.fulfill({status:409,contentType:'application/json',body:JSON.stringify({error:'Fixture ECU rejected clear'})}));
  page.once('dialog',d=>d.accept());await page.locator('#clearFaults').tap();await page.waitForFunction(()=>document.querySelector('#faultActionMessage').dataset.state==='error');assert.match(await page.locator('#faultActionMessage').textContent(),/Clearing not confirmed: Fixture ECU rejected clear/);assert.equal(clears,2);
  assert(posts.every(p=>['/api/monitor/faults/ack','/api/monitor/faults/clear'].includes(p)));assert.deepEqual(errors,[]);
  console.log(name+': single current fault list, unread NEW tags, shared server acknowledgment, reload, disappeared unread alerts, failed acknowledgment, explicit/canceled clearing and retained ECU results PASS');
 }finally{await browser.close();await new Promise(r=>server.close(r));}
}
(async()=>{for(const [engine,name]of [[chromium,'Chromium'],[webkit,'WebKit']])await test(engine,name);})().catch(e=>{console.error(e);process.exitCode=1});
