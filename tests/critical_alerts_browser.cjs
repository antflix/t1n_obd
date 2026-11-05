// Local fault fixtures only. Never creates a diagnostic session or contacts a van.
const assert=require('node:assert/strict'),fs=require('node:fs'),http=require('node:http'),path=require('node:path');
const {chromium,webkit}=require('playwright');
const root=path.resolve(__dirname,'..');
let active=false,acknowledged=false,fresh=true,offline=false,generation=1,posts=[];
const rule=()=>({id:'coolant',label:'Coolant temperature',unit:'°C',action:'Stop safely and turn the engine off.',active,acknowledged,fresh,value:120,ageMs:fresh?100:30000,generation});
const server=http.createServer((req,res)=>{
 const url=new URL(req.url,'http://fixture');if(require('./ui_assets.cjs')(url,res))return;
 if(!url.pathname.startsWith('/api/')){
  res.setHeader('Content-Type','text/html; charset=utf-8');
  const mobile=()=>fs.readFileSync(path.join(root,'firmware/t1n_obd/50_scanner_ui.ino'),'utf8').match(/String scannerPage\(\)\{return R"HTML\(([\s\S]*?)\)HTML";\}/)[1];
  res.end(url.pathname==='/pi'?fs.readFileSync(path.join(root,'firmware/sdcard/pi_bundle.html')):mobile());return;
 }
 if(offline){res.destroy();return;}
 let data={};
 if(req.method!=='GET')posts.push(url.pathname);
 if(url.pathname==='/api/alerts/ack'){acknowledged=true;data={ok:true};}
 else if(url.pathname==='/api/alerts')data={schemaVersion:1,uptimeMs:5000,rules:[rule()]};
 else if(url.pathname==='/api/status')data={firmware:'FIXTURE',uptimeMs:5000,moduleId:2,module:'EGS',connected:1,polling:1};
 else if(url.pathname==='/api/sensors')data={moduleId:2,items:[]};
 else if(url.pathname==='/api/modules')data={modules:[]};
 else if(url.pathname==='/api/history/latest')data={ok:true,schemaVersion:1,storage:'microSD',module:Number(url.searchParams.get('module')),items:[],count:0,nextOffset:null};
 else if(url.pathname==='/api/history/status')data={available:false,clock:{valid:true}};
 else if(url.pathname==='/api/monitor/faults')data={schemaVersion:2,modules:[],events:[]};
 else if(url.pathname==='/api/monitor/status')data={enabled:true,modules:[]};
 res.setHeader('Content-Type','application/json');res.end(JSON.stringify(data));
});
(async()=>{
 await new Promise(r=>server.listen(0,'127.0.0.1',r));
 try{for(const [engine,name]of [[chromium,'Chromium'],[webkit,'WebKit']]){
  const browser=await engine.launch({headless:true});
  try{for(const view of ['mobile','pi']){
   active=false;acknowledged=false;fresh=true;offline=false;generation=1;posts=[];
   const page=await browser.newPage({viewport:view==='pi'?{width:800,height:480}:{width:375,height:812},hasTouch:true,reducedMotion:'reduce'});
   // Speed up fixture polling; no production timings are changed.
   await page.addInitScript(()=>{const original=window.setTimeout;window.setTimeout=(fn,ms,...args)=>original(fn,ms===3000?100:ms,...args);});
   await page.goto('http://127.0.0.1:'+server.address().port+(view==='pi'?'/pi':'/'));
   await page.waitForSelector('.critical-dialog',{state:'attached'});assert(!await page.locator('.critical-dialog').isVisible());
   await page.evaluate(()=>{const d=document.createElement('dialog');d.id='guide-fixture';d.textContent='Troubleshooting';document.body.append(d);d.showModal();});
   active=true;
   await page.waitForSelector('.critical-dialog[open]');
   assert(await page.locator('.critical-dialog').evaluate(e=>{const b=e.getBoundingClientRect();return b.width>=innerWidth-1&&b.height>=innerHeight-1;}));
   assert(await page.locator('.critical-ack').evaluate(e=>{const b=e.getBoundingClientRect();return e.contains(document.elementFromPoint(b.x+b.width/2,b.y+b.height/2));}),'Alarm must be above troubleshooting modal');
   assert.match(await page.locator('.critical-dialog').innerText(),/248 °F/);
   await page.evaluate(()=>{const d=document.createElement('dialog');d.id='late-guide';document.body.append(d);d.showModal();});
   await page.waitForFunction(()=>document.querySelector('.critical-dialog').contains(document.elementFromPoint(16,16)));
   await page.evaluate(()=>document.querySelector('#late-guide').close());
   assert.equal(await page.locator('.critical-dialog').evaluate(e=>getComputedStyle(e).animationName),'none','Reduced motion must disable pulse');
   await page.emulateMedia({reducedMotion:'no-preference'});
   assert.equal(await page.locator('.critical-dialog').evaluate(e=>getComputedStyle(e).animationDuration),'1.6s');
   offline=true;await page.waitForFunction(()=>document.querySelector('.critical-connection').textContent.includes('connection lost'));
   assert(await page.locator('.critical-dialog').isVisible());
   offline=false;fresh=false;await page.waitForFunction(()=>document.querySelector('.critical-age').textContent.includes('unknown'));
   await page.locator('.critical-ack').click();await page.waitForFunction(()=>!document.querySelector('.critical-dialog').open);
   assert.equal(active,true,'Acknowledgment must not clear the condition');
   await page.evaluate(()=>document.querySelector('#guide-fixture').close());
   assert(await page.locator('.critical-strip').isVisible());
   await page.locator('.critical-strip').click();await page.waitForSelector('.critical-dialog[open]');await page.locator('.critical-ack').click();
   generation++;acknowledged=false;fresh=true;
   await page.waitForSelector('.critical-dialog[open]');assert(await page.locator('.critical-dialog').evaluate(e=>e.classList.contains('critical-pulsing')));
   active=false;await page.waitForFunction(()=>!document.querySelector('.critical-dialog').open&&document.querySelector('.critical-strip').hidden);
   assert(posts.every(p=>p==='/api/alerts/ack'),'Alarm UI must never send diagnostic commands');
   await page.close();console.log(name+' '+view+': critical overlay, top layer, pulse, reduced motion, ack, stale/offline latch, recovery, rearm PASS');
  }}finally{await browser.close();}
 }}finally{await new Promise(r=>server.close(r));}
})().catch(e=>{console.error(e);process.exitCode=1});
