'use strict';
const assert=require('node:assert/strict'),T=require('../firmware/sdcard/t1n-data.js');
(async()=>{
 let mode='normal',reads=0;
 const client=T.createClient({fetchImpl:async path=>{
  reads++;const q=new URL(path,'http://scanner').searchParams,offset=Number(q.get('offset'));
  const size=offset===0?32:8;
  const data={ok:true,schemaVersion:1,storage:'microSD',source:'persisted-record-cache',module:2,clockValid:mode!=='clockUnknown',now:1793300000,items:Array.from({length:size},(_,i)=>({id:'sensor'+(offset+i),label:'Saved sensor',unit:'°C',unitKnown:true,value:61.5,source:'microSD',recordedEpoch:1793299880})),count:size,nextOffset:offset===0?32:null};
  if(mode==='duplicate'&&offset)data.items[0].id='sensor0';
  if(mode==='badPage')data.nextOffset=offset;
  if(mode==='tooMany')data.items.push(data.items[0]);
  return {ok:mode!=='error',status:mode==='error'?503:200,json:async()=>mode==='error'?{code:'HISTORY_READ_FAILED',error:'SD failed'}:data};
 }});
 let result=await client.latest(2);assert.equal(result.items.length,40);assert.equal(reads,2);assert.equal(result.items[0].ageMs,120000);assert.equal(result.items[0].sampleMs,null);assert.equal(T.sensorFresh(result.items[0],Date.now()),false);
 mode='error';await assert.rejects(client.latest(2),/SD failed/); // No browser-cache fallback.
 mode='duplicate';await assert.rejects(client.latest(2),/Invalid saved measurement/);
 mode='badPage';await assert.rejects(client.latest(2),/pagination/);
 mode='tooMany';await assert.rejects(client.latest(2),/response/);
 mode='clockUnknown';result=await client.latest(2);assert.equal(result.items[0].ageMs,Infinity);assert.equal(T.sensorFresh(result.items[0],Date.now()),false);
 console.log('Saved client: bounded paging, module identity, SD errors without fallback, duplicate/oversized/invalid pages, source age and unknown clock PASS');
})().catch(e=>{console.error(e);process.exitCode=1});
