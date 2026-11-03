'use strict';
const assert=require('node:assert/strict'),T=require('../firmware/sdcard/t1n-data.js');
const cr2={schemaVersion:1,family:'cr2',records:[
 {code:'P1481',subFault:1,label:'Glow-plug failure',meaning:'Channel 1'},
 {code:'P1481',subFault:4,label:'Glow-plug failure',meaning:'Channel 3'}]};
const egs={schemaVersion:1,family:'egs',records:[{code:'P1481',subFault:5,label:'Transmission-specific description',meaning:'Symptom five'}]};
const fault={code:'P1481',rawCode:0x1481,rawStatus:'20',subFault:{kind:'cr2-mask',value:5,state:'known',nrc:null}};
const resolved=T.resolveFault(fault,0,cr2);
assert.deepEqual(resolved.subFaultDescriptions,['Channel 1','Channel 3']);
assert.match(T.subFaultLabel(resolved),/5.*0x05/);
assert.equal(T.resolveFault(fault,2,egs).subFaultDescriptions.length,0);
assert.equal(T.resolveFault({...fault,subFault:{state:'failed',value:null}},0,cr2).subFaultDescriptions.length,0);
const entries=[{selector:{verified:true,kind:'cr2-mask',values:[1]}},{selector:{verified:true,kind:'cr2-mask',values:[2]}},{selector:{verified:true,kind:'cr2-mask',values:[4]}},{selector:{verified:false,kind:'cr2-mask',values:[1]}},{selector:{verified:true,kind:'egs-symptom',values:[5]}}];
assert.deepEqual(T.matchingGuideIndexes(resolved,entries),[0,2]);
assert.deepEqual(T.matchingGuideIndexes({...resolved,subFault:{...fault.subFault,value:128}},entries),[]);
assert.equal(T.matchingGuideIndexes({...resolved,subFault:{state:'failed',value:5}},entries),null);
assert.deepEqual(T.matchingGuideIndexes({...resolved,module:2,subFault:{kind:'egs-symptom',value:5,state:'known'}},entries),[4]);
(async()=>{
 const requests=[];let down=false;
 const client=T.createClient({fetchImpl:async path=>{
  requests.push(path);
  const data=path==='/api/monitor/faults'?{schemaVersion:2,modules:[{module:0,codes:[fault]},{module:2,codes:[]}],events:[{id:1,module:0,type:'BASELINE',fault:{...fault,subFault:{...fault.subFault,value:1}}}]}:down?{error:'Card read failed'}:cr2;
  return {ok:!down||path==='/api/monitor/faults',status:down?503:200,json:async()=>data};
 }});
 let data=await client.faults();
 assert.deepEqual(data.modules[0].codes[0].subFaultDescriptions,['Channel 1','Channel 3']);
 assert.deepEqual(data.events[0].fault.subFaultDescriptions,['Channel 1']);
 await client.faults();assert.equal(requests.filter(p=>p.includes('dtc-catalog')).length,1);
 down=true;
 const bad=T.createClient({fetchImpl:async path=>({ok:path==='/api/monitor/faults',status:503,json:async()=>path==='/api/monitor/faults'?{schemaVersion:2,modules:[{module:0,codes:[fault]}],events:[]}:{error:'Card read failed'}})});
 data=await bad.faults();assert.equal(data.modules[0].codes[0].subFault.value,5);assert.match(data.modules[0].codes[0].catalogError,/Card read failed/);
 assert.equal(data.modules[0].codes[0].description,'Description unavailable');
 let guideReads=0,guideDown=false;
 const guides=T.createClient({fetchImpl:async path=>{
   guideReads++;
   const missing=path.includes('P9999'),unavailable=guideDown;
   return {ok:!missing&&!unavailable,status:missing?404:unavailable?503:200,json:async()=>missing?{code:'ASSET_NOT_FOUND',error:'No asset'}:unavailable?{code:'STORAGE_UNAVAILABLE',error:'Storage offline'}:{schemaVersion:3,family:'cr2',code:'P1481',variants:[{stepCount:6,selector:{verified:true,kind:'cr2-mask',values:[1]}}]}};
 }});
 assert.equal((await guides.guideAvailability(resolved)).available,true);
 assert.equal((await guides.guideAvailability({...resolved,subFault:{...resolved.subFault,value:2}})).available,false,'A different fault condition must not get a procedure link');
 assert.equal(guideReads,1,'Reuse the SD procedure index, not repeated requests');
 assert.match((await guides.guideAvailability({...resolved,code:'P9999'})).reason,/No troubleshooting steps/);
 await guides.guideAvailability({...resolved,code:'P9999'});assert.equal(guideReads,2,'Confirmed missing steps are cached');
 guideDown=true;await assert.rejects(guides.guideAvailability({...resolved,code:'P8888'}),/Storage offline/);
 guideDown=false;await assert.rejects(guides.guideAvailability({...resolved,code:'P8888'}),/Invalid troubleshooting index/);
 const lookup=new URL(T.faultSearchUrl(resolved));assert.equal(lookup.hostname,'www.google.com');assert.match(lookup.searchParams.get('q'),/P1481.*T1N OM612/);
 assert.equal(T.sensorCategory(0,{id:'rail',label:'Rail',unit:'bar'}),'Fuel & injection');
 assert.equal(T.sensorCategory(0,{id:'g2164_b0',label:'Byte',unit:''}),'Raw readings');
 console.log('Fault client: module identity, mask vs symptom, multiple flags, failed/unknown/no-match, historical subtype, cached SD metadata and storage errors PASS');
})().catch(e=>{console.error(e);process.exitCode=1});
