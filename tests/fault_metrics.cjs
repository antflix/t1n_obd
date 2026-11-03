'use strict';
const assert=require('node:assert/strict'),D=require('../firmware/sdcard/t1n-data.js');
const metric=(id,role='primary',module=0)=>({module,id,label:id,role,evidence:[],concepts:[]});
const plan=(bit,metrics)=>({status:'associated',metrics,unavailable:[],selector:{verified:true,kind:'cr2-mask',values:[bit]}});
const fault={module:0,code:'P1187',subFault:{kind:'cr2-mask',value:2,state:'known'}};
const index={schemaVersion:1,family:'cr2',code:'P1187',variants:[plan(1,[metric('rail'),metric('railTarget')]),plan(2,[metric('rail'),metric('lowFuel')])],catalogConditions:[]};
let result=D.faultMetrics(fault,index);assert.equal(result.match,'sub-fault');assert.deepEqual(result.metrics.map(m=>m.id),['rail','lowFuel']);
result=D.faultMetrics({...fault,subFault:{...fault.subFault,value:3}},index);assert.deepEqual(result.metrics.map(m=>m.id),['rail','railTarget','lowFuel']);
result=D.faultMetrics({...fault,subFault:{...fault.subFault,value:10}},index);assert.equal(result.status,'partial');assert.equal(result.unmappedMask,8);
for(const subFault of [{state:'failed',value:null},{kind:'cr2-mask',value:128,state:'known'}]){
 result=D.faultMetrics({...fault,subFault},index);assert.equal(result.match,'general-code');assert.deepEqual(result.metrics.map(m=>m.id),['rail']);
}
for(const flag of ['referenceConflict','catalogError'])assert.equal(D.faultMetrics({...fault,[flag]:true},index).status,'review-required');
assert.throws(()=>D.faultMetrics({...fault,module:2},index),/module\/code/);
assert.throws(()=>D.faultMetrics(fault,{...index,variants:[plan(2,[metric('rail','primary',2)])]}),/sensor identity/);
result=D.faultMetrics(fault,{...index,variants:[{...plan(2,[metric('battery','context')]),status:'context-only',unavailable:['No channel-current measurement']}]});assert.equal(result.status,'context-only');assert.equal(result.unavailable.length,1);
result=D.faultMetrics(fault,{...index,variants:[plan(1,[metric('rail')]),{...plan(2,[]),status:'review-required'}]});assert.equal(result.status,'review-required');
const egs={module:2,code:'P2600',subFault:{kind:'egs-symptom',value:5,state:'known'}};
result=D.faultMetrics(egs,{schemaVersion:1,family:'egs',code:'P2600',variants:[],catalogConditions:[{...plan(1,[metric('battery','primary',2)]),selector:{verified:true,kind:'egs-symptom',values:[5]}}]});assert.equal(result.match,'sub-fault');assert.equal(result.metrics[0].module,2);
const many=Array.from({length:8},(_,i)=>metric('id'+i));result=D.faultMetrics({...fault,subFault:{...fault.subFault,value:3}},{...index,variants:[plan(1,many),plan(2,many.map(m=>({...m,id:'other'+m.id})))]});assert.equal(result.metrics.length,8);
const mixed={...index,variants:[plan(1,[metric('rail','context')]),plan(2,[metric('rail')])]};assert.equal(D.faultMetrics({...fault,subFault:{state:'failed'}},mixed).status,'context-only');
const before=JSON.stringify(index);D.faultMetrics(fault,index);assert.equal(JSON.stringify(index),before);
console.log('Shared metric resolver: exact subtype, multiple/unknown mask bits, common-only general view, EGS enum, module identity, source conflicts, context-only and eight-series bound PASS');
