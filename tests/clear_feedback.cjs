'use strict';
const assert=require('node:assert/strict'),T=require('../firmware/sdcard/t1n-data.js');
async function scenario({remaining=0,failReadback=false,failClear=false,timeout=false}={}){
 let sent=0,progress=[],reads=0;const originalNow=Date.now;
 const client=T.createClient({fetchImpl:async path=>{
  let ok=true,status=200,data;
  if(path.endsWith('/clear')){
   sent++;if(failClear){ok=false;status=409;data={error:'Engine running'};}else data={ok:true,message:'Clear accepted'};
   if(timeout){let tick=0;Date.now=()=>{tick+=40000;return tick;};}
  }else if(path.includes('dtc-catalog'))data={schemaVersion:1,family:'cr2',records:[]};
  else{
   reads++;if(sent&&failReadback){ok=false;status=503;data={error:'Scanner unavailable'};}
   else data={schemaVersion:2,events:[],notifications:[],modules:[{module:0,baseline:true,lastScanUptimeMs:sent&&!timeout?2000:1000,codes:Array.from({length:remaining},(_,i)=>({code:'P148'+i,rawCode:0x1480+i,subFault:{state:'unknown'}}))}]};
  }
  return {ok,status,json:async()=>data};
 }});
 try{
  if(failClear){await assert.rejects(client.clearEngineFaults(),/Engine running/);return;}
  const result=await client.clearEngineFaults({onProgress:m=>progress.push(m)});
  assert.equal(sent,1,'Never retry the destructive clear command');assert.equal(progress.length,1);
  if(timeout||failReadback){assert.equal(result.verified,false);assert.match(result.message,/Codes cleared/);assert.match(result.message,timeout?/still running/:/Read faults again/);}
  else{assert.equal(result.verified,true);assert.equal(result.remaining,remaining);assert.match(result.message,remaining?/2 engine codes are still reported/:/new engine scan reports no codes/);assert(reads>=2);}
 }finally{Date.now=originalNow;}
}
(async()=>{await scenario();await scenario({remaining:2});await scenario({failReadback:true});await scenario({failClear:true});await scenario({timeout:true});console.log('Clear feedback: one POST, ECU acknowledgment, fresh scan verification, remaining codes, rejection, readback loss and timeout PASS');})().catch(e=>{console.error(e);process.exitCode=1});
