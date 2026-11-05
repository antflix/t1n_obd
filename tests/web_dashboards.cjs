// NODE_PATH=<Playwright installation> node tests/web_dashboards.cjs
// Entirely local fixtures: never connects to a scanner or changes a diagnostic session.
'use strict';
const assert=require('node:assert/strict'),http=require('node:http'),fs=require('node:fs'),path=require('node:path');
const {chromium,webkit}=require('playwright');
const root=path.resolve(__dirname,'..');
let mode='normal',moduleId=0,connected=1,pending=0,writes=[],requests=[];
const t=1793300000;
const points=[{t:t-200,min:82,avg:85,max:88,count:3,tier:0},{t:t-20,min:89,avg:90,max:91,count:2,tier:0}];
const modules=[{id:0,name:'Engine CR2',address:'0x12',obdPin:7},{id:1,name:'ABS',address:'0x34',obdPin:9},{id:2,name:'EGS transmission',address:'0x20',obdPin:11},{id:3,name:'HVAC',address:'0x50',obdPin:15},{id:4,name:'EWM',address:'0x24',obdPin:9},{id:5,name:'Instrument cluster',address:'0x69',obdPin:15}];
const sensor=(id,value,unit='°C')=>({id,label:id,value:String(value),unit,valid:1,stale:mode==='stale'?1:0,ageMs:mode==='stale'?40000:100,sampleMs:1000,state:'neutral',expected:''});
function mobileHtml(){
 const src=fs.readFileSync(path.join(root,'firmware/t1n_obd/50_scanner_ui.ino'),'utf8');
 const match=src.match(/String scannerPage\(\)\{return R"HTML\(([\s\S]*?)\)HTML";\}/);
 assert(match,'scannerPage raw HTML asset missing');return match[1];
}
const server=http.createServer((req,res)=>{
 const u=new URL(req.url,'http://fixture');
 if(mode==='missingCharts'&&u.pathname==='/t1n-ui.js'){res.writeHead(503);res.end('/* Chart asset unavailable */');return;}
 if(require('./ui_assets.cjs')(u,res))return;requests.push(u.pathname+u.search);if(req.method!=='GET')writes.push(req.method+' '+req.url);
 if(!u.pathname.startsWith('/api/')){
  const asset=u.pathname==='/t1n-data.js'?'t1n-data.js':u.pathname==='/pi'?'pi.html':null;
  res.setHeader('Content-Type',asset==='t1n-data.js'?'application/javascript':'text/html; charset=utf-8');
  res.end(asset?fs.readFileSync(path.join(root,'firmware/sdcard',asset)):mobileHtml());return;
 }
 if(mode==='offline'){res.destroy();return;}
 let code=200,data={};
 if(u.pathname==='/api/status')data={moduleId,module:modules[moduleId].name,connected,polling:connected,firmware:'TEST-FIXTURE',uptimeMs:2000,status:'Read-only fixture',error:''};
 else if(u.pathname==='/api/sensors'){
  if(mode==='sensorError'){code=503;data={error:'Sensor response unavailable'};}
  else data={moduleId,module:modules[moduleId].name,items:moduleId===2?[sensor('temp',50)]:[sensor('rpm',812,'rpm'),sensor('coolant',85),sensor('battery',14,'V'),sensor('rail',300,'bar'),{...sensor('railTarget',302,'bar'),sampleMs:mode==='skewPending'?5000:1000},sensor('boost',1000,'hPa'),sensor('boostTarget',1002,'hPa'),sensor('speed',0,'km/h'),{...sensor('neverRead',0),valid:0,stale:1,sampleMs:0},sensor('g2164_b0',12,'')]};
 }
 else if(u.pathname==='/api/history/latest'){
  const module=Number(u.searchParams.get('module'));
  if(mode==='storageError'){code=503;data={error:'Card read failed',code:'HISTORY_READ_FAILED'};}
  else {const saved=module===2?[{id:'temp',label:'Transmission temperature',value:50,unit:'°C',unitKnown:true,source:'microSD',recordedEpoch:t-120}]:[];data={ok:true,schemaVersion:1,storage:'microSD',source:'persisted-record-cache',module,clockValid:true,now:t,items:saved,count:saved.length,nextOffset:null};}
 }
 else if(u.pathname==='/api/history/data'){
  if((mode==='pending'||mode==='skewPending')&&pending++<(mode==='skewPending'?6:2)){code=202;data={ok:false,loading:true,code:'HISTORY_LOADING',error:'SD query loading'};}
  else if(mode==='historyError'||mode==='storageError'){code=503;data={ok:false,code:'HISTORY_READ_FAILED',error:'Card read failed',points:[]};}
  else data={ok:true,schemaVersion:1,storage:'microSD',module:Number(u.searchParams.get('module')),id:u.searchParams.get('id'),range:u.searchParams.get('range'),points:mode==='empty'?[]:points,count:mode==='empty'?0:2,truncated:mode==='truncated',recording:{minimumChangeSeconds:10,heartbeatSeconds:1800}};
 }
 else if(u.pathname==='/api/history/status')data={storage:'microSD',available:mode!=='storageError',timeReady:true,successfulWrites:100,writeErrors:mode==='storageError'?1:0,error:mode==='storageError'?'Card read failed':'',clock:{valid:true,source:'fixture',jumps:0},tiers:[]};
 else if(u.pathname==='/api/sd/status')data={mounted:mode!=='storageError',capacityMiB:29808,usedMiB:100,error:mode==='storageError'?'Card read failed':''};
 else if(u.pathname==='/api/monitor/status')data={enabled:true,error:'',clock:{valid:true},modules:[{id:0,connects:1,failures:0,historyWrites:20,dtcSupported:true,dtcBaseline:false},{id:2,connects:1,failures:0,historyWrites:10,dtcSupported:true,dtcBaseline:false}]};
 else if(u.pathname==='/api/modules')data={modules};
 else if(u.pathname==='/api/module/groups')data={groups:[]};
 else if(u.pathname==='/api/dtc'){res.writeHead(200,{'Content-Type':'text/plain'});res.end('Not scanned');return;}
 else if(u.pathname==='/api/log'){res.writeHead(200,{'Content-Type':'text/plain'});res.end('Fixture');return;}
 res.writeHead(code,{'Content-Type':'application/json'});res.end(JSON.stringify(data));
});
let base;
async function screenshot(page,name){if(process.env.T1N_SCREENSHOT_DIR){fs.mkdirSync(process.env.T1N_SCREENSHOT_DIR,{recursive:true});await page.screenshot({path:path.join(process.env.T1N_SCREENSHOT_DIR,name+'.png')});}}
async function piTests(browser,name){await require('./pi_browser.cjs').testPi(browser,name);}
async function mobileTests(browser,name){
 // Implemented below against the canonical mobile page, not a second fixture UI.
 const page=await browser.newPage({viewport:{width:375,height:812},isMobile:true,hasTouch:true}),errors=[];page.on('pageerror',e=>errors.push(e.message));
 mode='normal';moduleId=0;connected=1;writes=[];
 try{
  await page.goto(base+'/');await page.waitForFunction(()=>document.querySelector('#allCards')?.textContent.includes('coolant'));
  await page.selectOption('#liveModuleSelect','2');
  await page.waitForFunction(()=>document.querySelector('#allCards').textContent.includes('122'));
  assert.equal(await page.evaluate(()=>S.moduleId),0,'Viewing saved EGS data must not switch the diagnostic session');
  assert.equal(await page.evaluate(()=>byId.temp.source),'microSD');
  assert.match(await page.locator('#allCards').textContent(),/Saved 2 min ago/);
  await page.reload();await page.waitForFunction(()=>document.querySelector('#liveModuleSelect option[value="2"]'));
  await page.selectOption('#liveModuleSelect','2');await page.waitForFunction(()=>document.querySelector('#allCards').textContent.includes('122'));
  assert.equal(await page.evaluate(()=>typeof liveSnapshots),'undefined','Remove browser-captured module cache');
  await page.selectOption('#liveModuleSelect','0');await page.waitForFunction(()=>document.querySelector('#allCards').textContent.includes('coolant'));
  assert.equal(await page.locator('#overview').count(),0);
  assert.equal(await page.locator('[data-v=modules]').count(),0);
  assert.equal(await page.locator('#live.on').count(),1);
  assert.equal(await page.locator('[data-metric-id=neverRead]').count(),0);
  assert.equal(await page.locator('#allCards [data-metric-id=speed]').count(),1,'Zero is a valid measurement');
  assert.equal(await page.locator('#allCards [data-metric-id=g2164_b0]').count(),0);
  assert.equal(await page.locator('#rawCards [data-metric-id=g2164_b0]').count(),1);
  assert.match(await page.locator('.sensorGroup h2').first().textContent(),/Actual & target/);
  assert.equal(await page.locator('#allCards [data-metric-id=railTarget]').count(),0,'Target is shown once in its paired card');
  await page.locator('#allCards [data-metric-id="coolant"]').click();
  await page.waitForFunction(()=>document.querySelector('#trendPlot svg'));
  assert.equal(await page.locator('body').evaluate(e=>getComputedStyle(e).getPropertyValue('--accent').trim()),'#83d5e8');
  const zoomBefore=await page.evaluate(()=>document.querySelector('#trendCanvas').clientWidth);
  await page.getByRole('button',{name:'Zoom in',exact:true}).click();
  assert.equal(await page.evaluate(()=>document.querySelector('#trendCanvas').clientWidth),zoomBefore);
  const svgDownload=page.waitForEvent('download');await page.getByRole('button',{name:'Export SVG',exact:true}).click();assert.match((await svgDownload).suggestedFilename(),/\.svg$/);
  // A live pair sampled 4 seconds apart must not prevent saved-chart loading.
  mode='skewPending';pending=0;await page.evaluate(()=>refresh());
  assert.match(await page.locator('#allCards [data-metric-id="rail"] .compare').textContent(),/Live Δ unavailable.*4.0 s apart/);
  await page.evaluate(()=>{client.invalidateHistory();showTrend('rail');});
  await page.waitForFunction(()=>document.querySelector('#trendPlot .historyLoading'));
  const loadingToken=await page.evaluate(()=>multiFetchToken);
  await page.evaluate(()=>{showTrend('rail');showTrend('rail');showTrend('rail');});
  assert.equal(await page.evaluate(()=>multiFetchToken),loadingToken,'Repeated taps must preserve the active load');
  assert.match(await page.locator('#trendPlot').textContent(),/chart appears automatically/);
  await page.waitForFunction(()=>document.querySelector('#trendPlot svg'));
  assert.equal(await page.evaluate(()=>multiData().length),2);
  assert.deepEqual(await page.evaluate(()=>multiData()[0].points),points);
  assert.equal(await page.locator('#trendPlot').getAttribute('aria-busy'),'false');
  assert.match(await page.locator('#allCards [data-metric-id="rail"] .compare').textContent(),/Live Δ unavailable/);
  mode='normal';await page.evaluate(()=>{showTrend('coolant');});
  await page.waitForFunction(()=>document.querySelector('#trendPlot svg'));
  // The metric picker has an explicit Done action outside its scrolling choices.
  await page.click('#multiPickerToggle');
  assert.equal(await page.locator('#multiPickerToggle').getAttribute('aria-expanded'),'true');
  await page.fill('#multiSearch','battery');
  assert.equal(await page.locator('#multiOptions input').count(),1);
  await page.locator('#multiOptions input').check();
  assert.deepEqual(await page.evaluate(()=>multiPicked),['coolant','battery']);
  await page.click('#multiPickerDone');
  assert.equal(await page.locator('#multiPickerToggle').getAttribute('aria-expanded'),'false');
  assert.equal(await page.locator('#multiPicker').isVisible(),false);
  assert.deepEqual(await page.evaluate(()=>multiPicked),['coolant','battery'],'Done preserves the selected chart measurements');
  await page.evaluate(()=>renderMultiPicker());
  assert.equal(await page.locator('#multiPicker').isVisible(),false,'Refreshing choices must not reopen the picker');
  await page.click('#multiPickerToggle');
  await page.fill('#multiSearch','');
  assert(await page.locator('#multiOptions input').count()>8,'Fixture exposes a long measurement list');
  await page.evaluate(()=>document.querySelector('#multiOptions').scrollTop=10000);
  const doneBox=await page.locator('#multiPickerDone').boundingBox(),optionBox=await page.locator('#multiOptions').boundingBox();
  assert(doneBox&&optionBox&&doneBox.y+doneBox.height<=optionBox.y,'Done remains outside the scrolling measurement list');
  await page.click('#multiPickerDone');
  await page.evaluate(()=>showTrend('rail'));
  await page.waitForFunction(()=>document.querySelector('#trendPlot svg'));
  const railCard=page.locator('#allCards [data-metric-id="rail"]');
  assert(await railCard.evaluate(el=>el.classList.contains('pairedCard')));
  // Use a real four-digit reading: it must fit as a whole, not 229 + 6.
  await page.evaluate(()=>{
    const number=document.querySelector('#allCards [data-metric-id="rail"] .metricNumber');
    number.textContent='2296';
  });
  assert(await railCard.locator('.metricNumber').first().evaluate(el=>{
    const style=getComputedStyle(el),box=el.getBoundingClientRect(),side=el.closest('.pairSide').getBoundingClientRect();
    return style.whiteSpace==='nowrap'&&box.height<parseFloat(style.fontSize)*1.5&&box.right<=side.right;
  }),'Paired four-digit readings fit on one line at 375px');
  await page.evaluate(()=>showTrend('coolant'));
  await page.waitForFunction(()=>document.querySelector('#trendPlot svg'));
  await screenshot(page,name+'-mobile-trends');
  await page.evaluate(()=>checkHistoryStorage());assert.match(await page.locator('#historyStorage').textContent(),/history ready/);
  assert.deepEqual(await page.evaluate(()=>multiData()[0].points),points);
  assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),'Mobile layout overflows at 375 pixels');
  await page.reload();await page.waitForFunction(()=>document.querySelector('#allCards')?.textContent.includes('coolant'));
  await page.click('[data-v="live"]');await page.locator('#allCards [data-metric-id="coolant"]').click();await page.waitForFunction(()=>document.querySelector('#trendPlot svg'));
  assert.deepEqual(await page.evaluate(()=>multiData()[0].points),points,'Mobile reload must re-read persisted records');
  connected=0;await page.evaluate(()=>refresh());await page.evaluate(()=>loadMultiHistory());assert.equal(await page.locator('#trendPlot svg').count(),1);
  moduleId=2;await page.evaluate(()=>refresh());assert.equal(await page.evaluate(()=>chartModule),0);
  mode='historyError';await page.evaluate(()=>setTrendRange('7d'));await page.waitForFunction(()=>document.querySelector('#trendFoot').textContent.includes('Card read failed'));assert.equal(await page.locator('#trendPlot svg').count(),0);
  mode='empty';await page.evaluate(()=>setTrendRange('1h'));await page.waitForFunction(()=>document.querySelector('#trendFoot').textContent.includes('0 saved'));
  mode='storageError';moduleId=0;connected=1;await page.evaluate(async()=>{await refresh();await checkHistoryStorage();});assert.match(await page.locator('#allCards').textContent(),/812/);assert.match(await page.locator('#historyStorage').textContent(),/Card read failed/);
  mode='sensorError';await page.evaluate(()=>refresh());assert.match(await page.locator('#linkState').textContent(),/Scanner online/);assert.doesNotMatch(await page.locator('#allCards').textContent(),/812/);
  mode='normal';moduleId=0;connected=1;await page.evaluate(()=>refresh());
  await page.evaluate(async()=>{selectModule(2);openModuleHistory();await historyLoadPromise;});assert.equal(await page.evaluate(()=>chartModule),2);assert.equal(await page.evaluate(()=>S.moduleId),0);
  mode='offline';await page.evaluate(()=>refresh());assert.match(await page.locator('#linkState').textContent(),/offline|unavailable/i);
  mode='normal';await page.evaluate(()=>refresh());
  mode='missingCharts';await page.reload();await page.waitForFunction(()=>document.querySelector('#allCards')?.textContent.includes('812'));
  await page.click('[data-v="live"]');await page.locator('#allCards [data-metric-id="coolant"]').click();
  await page.waitForFunction(()=>document.querySelector('#trendFoot').textContent.includes('Chart library unavailable'));
  assert.match(await page.locator('#allCards').textContent(),/812/);assert.equal(await page.locator('#trendPlot svg').count(),0);
  assert.equal(writes.length,0,'Mobile navigation and reconnect must never send diagnostic or clock POSTs');assert.deepEqual(errors,[],'Mobile page exceptions');
 }finally{await page.close();}
}
(async()=>{
 await new Promise(resolve=>server.listen(0,'127.0.0.1',resolve));base='http://127.0.0.1:'+server.address().port;
 try{for(const [engine,name] of [[chromium,'Chromium'],[webkit,'WebKit']]){const browser=await engine.launch({headless:true});try{if(!process.env.T1N_PI_ONLY)await mobileTests(browser,name);await piTests(browser,name);console.log(name+': SD history reload/errors/empty/limited, session independence, stale/offline/recovery, read-only navigation passed');}finally{await browser.close();}}}finally{server.close();}
})().catch(error=>{console.error(error);process.exitCode=1;});
