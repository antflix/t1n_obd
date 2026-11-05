'use strict';
const assert=require('node:assert/strict'),http=require('node:http'),fs=require('node:fs'),path=require('node:path'),zlib=require('node:zlib');
const root=path.resolve(__dirname,'..');
async function testPi(browser,name='Chromium'){
 let mode='normal',posts=[],historyQueries=[];
 const point={t:1793490000,min:920,avg:950,max:970,count:3,tier:0};
 const server=http.createServer((req,res)=>{
  const url=new URL(req.url,'http://fixture');if(require('./ui_assets.cjs')(url,res))return;if(req.method!=='GET')posts.push(req.url);
  if(!url.pathname.startsWith('/api/')){const file=url.pathname==='/t1n-data.js'?'t1n-data.js':'pi_bundle.html';res.setHeader('Content-Type',file.endsWith('.js')?'application/javascript':'text/html');const body=fs.readFileSync(path.join(root,'firmware/sdcard',file));if(file.endsWith('.html')){res.setHeader('Content-Encoding','gzip');res.end(zlib.gzipSync(body));}else res.end(body);return;}
  if(mode==='offline'){res.destroy();return;}
  const sensor=(id,value,unit='°C',state='neutral')=>({id,label:id,value:String(value),unit,valid:1,stale:mode==='stale'?1:0,ageMs:mode==='stale'?40000:10,sampleMs:5000,state});
  let data={},code=200;
  if(url.pathname==='/api/status')data={firmware:'FIXTURE',uptimeMs:6000,connected:mode!=='ecuOffline',moduleId:0,status:'CONNECTED',error:''};
  else if(url.pathname==='/api/sensors')data={moduleId:0,module:'Engine / CR2',items:[sensor('coolant',84.4),sensor('oilTemp',116,'°C','warn'),sensor('battery',13.8,'V'),sensor('rail',954,'bar'),sensor('railTarget',962,'bar'),sensor('boost',1634,'hPa'),sensor('boostTarget',1638,'hPa')]};
  else if(url.pathname==='/api/history/latest'){
   const module=Number(url.searchParams.get('module')),saved=module===2?[{id:'temp',label:'Transmission temperature',value:61.5,unit:'°C',unitKnown:true,source:'microSD',recordedEpoch:1793490000}]:[];
   if(mode==='storageError'){code=503;data={error:'Card read failed',code:'HISTORY_READ_FAILED'};}
   else data={ok:true,schemaVersion:1,storage:'microSD',source:'persisted-record-cache',module,clockValid:true,now:1793490120,items:saved,count:saved.length,nextOffset:null};
  }
  else if(url.pathname==='/api/history/status')data={available:mode!=='storageError',storage:'microSD',successfulWrites:100,writeErrors:0,error:mode==='storageError'?'Card read failed':'',clock:{valid:true}};
  else if(url.pathname==='/api/monitor/status')data={enabled:true,modules:[],error:''};
  else if(url.pathname==='/api/monitor/faults')data={schemaVersion:2,eventHistoryAvailable:true,truncated:false,modules:[{module:0,baseline:true,codes:Array.from({length:13},(_,i)=>({rawCode:8215+i,code:'P'+(0x2017+i).toString(16).toUpperCase(),rawStatus:'E0',description:'Verified fixture definition'}))},{module:2,baseline:false,codes:[]}],events:Array.from({length:12},(_,i)=>({id:i+1,module:0,type:'BASELINE',epoch:1793490000+i,fault:{rawCode:8215,code:'P2017',rawStatus:'E0',description:'Verified fixture definition'}}))};
  else if(url.pathname==='/api/sd/file')data={schemaVersion:1,family:'cr2',records:[{code:'P2017',subFault:null,label:'Verified fixture definition',meaning:''}]};
  else if(url.pathname==='/api/history/data'){
   historyQueries.push(url.searchParams.toString());
   if(mode==='historyError'){code=503;data={error:'Card read failed',code:'HISTORY_READ_FAILED'};}
   else data={ok:true,schemaVersion:1,storage:'microSD',module:Number(url.searchParams.get('module')),id:url.searchParams.get('id'),range:url.searchParams.get('range'),points:mode==='empty'?[]:[point,{...point,t:point.t+4000}],count:mode==='empty'?0:2,recording:{minimumChangeSeconds:10,heartbeatSeconds:1800},truncated:false};
  }
  res.writeHead(code,{'Content-Type':'application/json'});res.end(JSON.stringify(data));
 });
 await new Promise(r=>server.listen(0,'127.0.0.1',r));
 const page=await browser.newPage({viewport:{width:800,height:480},hasTouch:true}),errors=[];page.on('pageerror',e=>{errors.push(e.message);console.error('Pi browser error:',e.message);});
 try{
  await page.goto('http://127.0.0.1:'+server.address().port+'/pi');
  await page.waitForFunction(()=>document.querySelector('#healthGrid')?.textContent.includes('183.9'),{},{timeout:7000});
  assert(await page.locator('#health').evaluate(e=>e.scrollHeight<=e.clientHeight));
  assert(!/RPM|Vehicle speed|PREVIEW|P0XXX/.test(await page.locator('#app').innerText()));
  assert.equal(await page.locator('#healthGrid .health-card').count(),6);
  assert.doesNotMatch(await page.locator('#healthGrid').innerText(),/°C|\bbar\b|\bhPa\b/);assert.match(await page.locator('#healthGrid').innerText(),/psi/);
  await page.waitForFunction(()=>document.querySelector('#healthGrid').textContent.includes('142.7'));assert.match(await page.locator('#healthGrid').textContent(),/Saved on SD/);
  await page.locator('[data-page=faults]').tap();await page.waitForSelector('#faultList [data-fault]');assert.equal(await page.locator('#faultList [data-fault]').count(),13);assert.equal(await page.locator('.fault-history').count(),0);assert(!(await page.locator('#faultList').innerText()).includes('BASELINE'));
  // Stable lists must retain their touch targets across the one-second render tick.
  const original=await page.locator('#faultList [data-fault]').first().elementHandle();
  await page.waitForTimeout(1200);assert(await original.evaluate(e=>e.isConnected));
  const touch=name==='Chromium'?await page.context().newCDPSession(page):null;
  async function swipe(selector){
   if(!touch)return;
   const box=await page.locator(selector).boundingBox(),x=box.x+box.width*.55,y=box.y+box.height-20;
   const before=await page.locator(selector).evaluate(e=>e.scrollTop);
   await touch.send('Input.dispatchTouchEvent',{type:'touchStart',touchPoints:[{x,y}]});
   // Deliberately span a refresh tick and begin on a list item, not its scrollbar.
   for(let i=1;i<=10;i++){await page.waitForTimeout(120);await touch.send('Input.dispatchTouchEvent',{type:'touchMove',touchPoints:[{x,y:y-i*12}]});}
   await touch.send('Input.dispatchTouchEvent',{type:'touchEnd',touchPoints:[]});
   await page.waitForTimeout(250);assert(await page.locator(selector).evaluate(e=>e.scrollTop)>before,selector+' finger swipe must scroll');
  }
  await swipe('#faultList');assert(!(await page.locator('#detail').isVisible()),'Swiping faults must not open a code');
  await page.waitForTimeout(1100);assert(await page.locator('#faultList').evaluate(e=>e.scrollTop)>0||!touch);
  await page.locator('#faultList').evaluate(e=>e.scrollTop=0);
  await page.locator('#faultList [data-fault]').first().tap();assert((await page.locator('#detailBody').innerText()).includes('Verified fixture definition'));await page.locator('#closeDetail').tap();
  await page.locator('[data-page=health]').tap();await page.locator('[data-metric=rail]').tap();await page.waitForFunction(()=>!document.querySelector('#exportCsv').disabled);
  assert(historyQueries.some(q=>q.includes('id=rail&')));assert(historyQueries.some(q=>q.includes('id=railTarget&')));
  assert(await page.locator('#chart svg').count()>0);await page.locator('#chooseMetric').tap();await page.waitForSelector('#detail.modal-in');const selected=await page.locator('.metric-options input:checked').count();await swipe('.picker-layout .metric-options');assert.equal(await page.locator('.metric-options input:checked').count(),selected,'Swiping labels must not change selection');await page.locator('#pickerDone').tap();
  assert(!(await page.locator('#detail').isVisible()));
  await page.locator('#rangeButton').tap();await page.locator('[data-range="7d"]').tap();await page.waitForFunction(()=>!document.querySelector('#exportCsv').disabled);
  assert(historyQueries.some(q=>q.includes('range=7d')));
  mode='historyError';await page.locator('#refreshHistory').tap();await page.waitForFunction(()=>document.querySelector('#chartUnavailable').textContent.includes('Card read failed'));assert(await page.locator('#exportCsv').isDisabled());assert.equal(await page.locator('#chart svg path[data-zr-dom-id]').count(),0);
  mode='empty';await page.locator('#refreshHistory').tap();await page.waitForFunction(()=>document.querySelector('#chartUnavailable').textContent.includes('No saved records'));
  mode='stale';await page.locator('[data-page=health]').tap();await page.waitForFunction(()=>document.querySelector('#connection').textContent.includes('unavailable'));assert((await page.locator('#healthGrid').innerText()).includes('old'));
  mode='offline';await page.waitForFunction(()=>document.querySelector('#connection').textContent.includes('offline'));assert(!(await page.locator('#healthGrid').innerText()).includes('183.9'));
  mode='ecuOffline';await page.waitForFunction(()=>document.querySelector('#connection').textContent.includes('fresh'));await page.locator('[data-metric=rail]').tap();await page.waitForFunction(()=>!document.querySelector('#exportCsv').disabled);
  assert.deepEqual(posts,[]);assert.deepEqual(errors,[]);
  if(process.env.T1N_SCREENSHOT_DIR){fs.mkdirSync(process.env.T1N_SCREENSHOT_DIR,{recursive:true});await page.screenshot({path:path.join(process.env.T1N_SCREENSHOT_DIR,name+'-pi-live-trends.png')});await page.locator('[data-page=health]').tap();await page.screenshot({path:path.join(process.env.T1N_SCREENSHOT_DIR,name+'-pi-live-health.png')});}
  console.log(name+': live 800x480 UI, actual SD series/ranges, baseline details, picker, errors/empty/offline/recovery, no demo values or diagnostic POSTs PASS');
 }finally{await page.close();await new Promise(r=>server.close(r));}
}
module.exports={testPi};
if(require.main===module){(async()=>{const {chromium,webkit}=require('playwright');for(const [engine,name] of [[chromium,'Chromium'],[webkit,'WebKit']]){const browser=await engine.launch({headless:true});try{await testPi(browser,name);}finally{await browser.close();}}})().catch(e=>{console.error(e);process.exitCode=1});}
