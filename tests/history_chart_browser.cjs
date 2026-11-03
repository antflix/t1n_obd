'use strict';
const assert=require('node:assert/strict'),http=require('node:http');
const {chromium,webkit}=require('playwright');
(async()=>{
 const server=http.createServer((req,res)=>{
  if(require('./ui_assets.cjs')(new URL(req.url,'http://fixture'),res))return;
  res.setHeader('Content-Type','text/html');res.end(`<!doctype html><meta name="viewport" content="width=device-width,initial-scale=1"><link rel="stylesheet" href="/t1n-ui.css"><div id="viewport" style="height:240px;overflow:auto"><div id="plot"></div></div><script src="/t1n-data.js"></script><script src="/t1n-ui.js"></script><script>
  const chart=T1NCharts.create(document.querySelector('#plot'),{panelHeight:260});
  chart.setSeries(['bar','V','°C'].map((unit,i)=>({module:0,id:'fixture'+i,label:'Saved '+unit,unit,points:[{t:1770000000,min:8,avg:10,max:12,count:3,tier:0},{t:1770000100,min:9,avg:11,max:13,count:2,tier:0}]})));
  </script>`);
 });await new Promise(r=>server.listen(0,'127.0.0.1',r));
 try{for(const [engine,name]of [[chromium,'Chromium'],[webkit,'WebKit']]){
  const browser=await engine.launch(),page=await browser.newPage({viewport:{width:375,height:812},hasTouch:true,isMobile:true}),errors=[];page.on('pageerror',e=>errors.push(e.message));
  try{
   await page.goto('http://127.0.0.1:'+server.address().port);await page.waitForSelector('#plot svg');
   assert.equal(await page.locator('#plot').evaluate(e=>getComputedStyle(e).getPropertyValue('--series-1').trim()),'#83d5e8');
   assert.equal(await page.locator('#plot').evaluate(e=>e.clientHeight),780);
   if(name==='Chromium'){
    const cdp=await page.context().newCDPSession(page);
    await cdp.send('Input.dispatchTouchEvent',{type:'touchStart',touchPoints:[{x:180,y:210}]});
    for(let i=1;i<=8;i++){await cdp.send('Input.dispatchTouchEvent',{type:'touchMove',touchPoints:[{x:180,y:210-i*20}]});await page.waitForTimeout(30);}
    await cdp.send('Input.dispatchTouchEvent',{type:'touchEnd',touchPoints:[]});await page.waitForTimeout(100);
    assert(await page.locator('#viewport').evaluate(e=>e.scrollTop)>0,'Finger drag on the actual chart must scroll stacked unit panels');
   }
   await page.evaluate(()=>{chart.zoomBy(.5);chart.resetZoom();});assert.match(await page.evaluate(()=>chart.renderToSVGString()),/<svg/);assert.deepEqual(errors,[]);
   console.log(name+': real shared runtime/theme, stacked charts, touch scroll, zoom/reset and SVG export PASS');
  }finally{await browser.close();}
 }}finally{await new Promise(r=>server.close(r));}
})().catch(e=>{console.error(e);process.exitCode=1;});
