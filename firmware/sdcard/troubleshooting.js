import './troubleshooting.css';

// Shared Pi/mobile document viewer. This sends GETs only; procedure text is never executed.
export function createTroubleshooter(host,{request,onClose=()=>{},storage}={}){
 const esc=value=>String(value??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
 if(storage===undefined){try{storage=window.localStorage;}catch{storage=null;}}
 const key='t1n-guide-progress-v1';let token=0,fault,catalog,entry,procedure,trail=[],saved=false,matching=null;
 function heading(){return `<header class="guide-heading"><div><span class="guide-eyebrow">${esc(fault.family.toUpperCase())} · ${esc(fault.code)}</span><h1>Troubleshooting</h1></div><button data-guide="exit" class="guide-secondary">Save & exit</button></header>`;}
 function show(html){host.innerHTML=heading()+html;}
 function message(text){show(`<div class="guide-message">${esc(text)}</div>`);}
 function progressId(){return catalog.sourceSha256+':'+fault.family+':'+(fault.subFault?.kind||'unknown')+':'+(fault.subFault?.value??'unknown')+':'+fault.code+':'+entry.variant+':'+entry.file;}
 function readProgress(){try{const data=JSON.parse(storage.getItem(key)||'[]');return Array.isArray(data)?data.filter(item=>item&&typeof item.id==='string'&&Array.isArray(item.trail)).slice(-8):[];}catch{return [];}}
 function store(){
  if(!entry||!procedure||!trail.length)return;
  try{const data=readProgress().filter(item=>item.id!==progressId());data.push({id:progressId(),trail:trail.slice(-64)});storage.setItem(key,JSON.stringify(data.slice(-8)));saved=true;}catch{saved=false;}
 }
 function stepBy(number){return procedure.steps.find(step=>step.number===number);}
 function savedTrail(){const previous=readProgress().find(item=>item.id===progressId());return Array.isArray(previous?.trail)&&previous.trail.length>0&&previous.trail.length<=64&&previous.trail.every(node=>stepBy(node.step)&&(!node.answer||['yes','no'].includes(node.answer)&&stepBy(node.step)[node.answer]&&!stepBy(node.step)[node.answer].target&&!stepBy(node.step)[node.answer].unresolved))?previous.trail:null;}
 function notice(){return '<div class="guide-notice">Imported reference · ECU applicability and procedure have not been verified. Instructions do not operate the scanner.</div>';}
 function renderVariants(){
  const indexes=matching===null?catalog.variants.map((_,i)=>i):matching;
  show(`<div class="guide-variants guide-scroll">${notice()}${(fault.referenceNotes||[]).map(note=>'<p>'+esc(note)+'</p>').join('')}<p>${esc(window.T1NData.subFaultLabel(fault))}. ${matching===null?'No ECU-identified failure type is available. Select only a variant independently confirmed against your service information.':indexes.length?'Only procedures with a reviewed match to the recorded ECU sub-fault are shown.':'No verified troubleshooting procedure matches this ECU sub-fault. Other variants have not been substituted.'}</p>${indexes.map(i=>{const v=catalog.variants[i];return `<button class="guide-variant" data-guide-variant="${i}"><strong>${esc(v.variant)}</strong><span>${esc(v.sourceId)} · ${v.stepCount} steps${v.issues.length?' · Needs review':''} <b>›</b></span></button>`;}).join('')}</div>`);
 }
 function sidebar(){return `<aside class="guide-context"><h2>${esc(fault.code)}</h2><p>${esc(entry.variant.replace(new RegExp('^'+fault.code+'[- ]*'),''))}</p><small>${esc(entry.sourceId)}</small><button class="guide-secondary" data-guide="variants">Choose variant</button><button class="guide-secondary" data-guide="full">Full procedure</button></aside>`;}
 function renderReview(){
  const previous=savedTrail();
  show(`<div class="guide-layout">${sidebar()}<div class="guide-panel"><div class="guide-scroll guide-instructions">${notice()}<h2>Review this reference</h2>${entry.issues.length?'<ul>'+entry.issues.map(issue=>`<li>${esc(issue)}</li>`).join('')+'</ul>':'<p>Structural checks passed. Source and vehicle applicability still require verification.</p>'}<p>Confirm the code, failure variant and ECU against the original service information before following these instructions.</p></div><div class="guide-actions">${previous?'<button class="guide-primary" data-guide="resume">Resume</button>':''}<button class="${previous?'guide-secondary':'guide-primary'}" data-guide="start">Open from step 1</button></div></div></div>`);
 }
 function renderStep(){
  const node=trail.at(-1),step=stepBy(node.step),outcome=node.answer?step[node.answer]:null;
  const answer=(id,label)=>{const branch=step[id];return branch?`<button class="${id==='yes'?'guide-primary':'guide-secondary'}" data-guide-answer="${id}" ${branch.unresolved?'disabled':''}>${label}${branch.target?' → Step '+branch.target:' → Result'}</button>`:'';};
  show(`<div class="guide-layout">${sidebar()}<div class="guide-panel"><div class="guide-scroll guide-instructions">${notice()}<span class="guide-eyebrow">STEP ${String(step.number).padStart(2,'0')} · ${procedure.steps.length}-STEP PROCEDURE${outcome?' · '+node.answer.toUpperCase()+' RESULT':''}</span><div class="guide-step-text">${esc(outcome?outcome.text:step.text)}</div>${!outcome&&[step.yes,step.no].some(branch=>branch?.unresolved)?'<p class="guide-error">A branch could not be resolved. Check the full original procedure; no destination has been guessed.</p>':''}${!outcome&&!step.yes&&!step.no?'<p>End of extracted instructions. Check the source for completion requirements.</p>':''}</div><div class="guide-actions">${outcome?'':answer('yes','Yes')+answer('no','No')}</div><footer class="guide-step-footer"><button class="guide-secondary" data-guide="back" ${trail.length<2?'disabled':''}>← Back</button><small>${saved?'Progress saved on this display':'Progress is not saved on this display'}</small></footer></div></div>`);
 }
 function renderFull(){
  show(`<div class="guide-full"><div class="guide-scroll guide-instructions">${notice()}<h2>${esc(entry.variant)}</h2>${entry.issues.length?'<p class="guide-error">Review required: '+esc(entry.issues.join(' · '))+'</p>':''}<h3>Possible causes (source extraction)</h3><ul>${procedure.possibleCauses.map(cause=>`<li>${esc(cause)}</li>`).join('')}</ul>${procedure.steps.map(step=>`<section><h3>Step ${step.number}</h3><pre>${esc(step.sourceText)}</pre></section>`).join('')}</div><div class="guide-actions"><button class="guide-secondary" data-guide="return">← Return</button></div></div>`);
 }
 async function choose(index){
  const current=++token;entry=catalog.variants[index];procedure=null;trail=[];saved=false;
  if(!entry||(matching!==null&&!matching.includes(index)))return;message('Loading procedure from microSD…');
  try{
   if(!/^dtc-[a-f0-9]{16}\.json$/.test(entry.file))throw Error('Invalid procedure filename');
   const result=await request('/api/sd/file?name='+entry.file);if(current!==token)return;
   if(result.schemaVersion!==2||result.family!==fault.family||result.sourceId!==entry.sourceId||!Array.isArray(result.steps)||!result.steps.length||result.steps.length>64||!Array.isArray(result.possibleCauses))throw Error('Invalid procedure data');
   const numbers=new Set(result.steps.map(s=>s.number));
   if(numbers.size!==result.steps.length||result.steps.some(s=>!Number.isInteger(s.number)||typeof s.text!=='string'||typeof s.sourceText!=='string'||['yes','no'].some(k=>s[k]&&(typeof s[k].text!=='string'||s[k].target!==undefined&&!numbers.has(s[k].target)))))throw Error('Invalid procedure steps or branch destinations');
   procedure=result;renderReview();
  }catch(error){if(current===token)message('Troubleshooting unavailable: '+error.message);}
 }
 host.addEventListener('click',event=>{
  const button=event.target.closest('button');if(!button||button.disabled)return;
  if(button.dataset.guideVariant!==undefined){choose(Number(button.dataset.guideVariant));return;}
  const action=button.dataset.guide;
  if(action==='exit'){store();token++;onClose();return;}
  if(action==='variants'){token++;entry=null;procedure=null;renderVariants();return;}
  if(!procedure)return;
  if(action==='start'||action==='resume'){trail=action==='resume'?(savedTrail()||[{step:procedure.steps[0].number}]):[{step:procedure.steps[0].number}];store();renderStep();}
  if(button.dataset.guideAnswer){const answer=button.dataset.guideAnswer,node=trail.at(-1),branch=stepBy(node.step)[answer];if(!branch||branch.unresolved||node.answer)return;trail.push(branch.target?{step:branch.target}:{step:node.step,answer});trail=trail.slice(-64);store();renderStep();}
  if(action==='back'&&trail.length>1){trail.pop();store();renderStep();}
  if(action==='full')renderFull();
  if(action==='return'){if(trail.length)renderStep();else renderReview();}
 });
 return {async open(value){
  const current=++token;fault=value;catalog=null;entry=null;procedure=null;trail=[];saved=false;
  fault={...value,family:value.family||window.T1NData.faultFamilies[value.module]};matching=null;
  if(!/^(?:[PCBU][0-9A-F]{4}|N[0-9A-F]{4}|[0-9A-F]{1,5})$/.test(fault.code)){message('This fault has no supported DTC lookup code.');return;}
  if(!window.T1NData.catalogFamilies.includes(fault.family)){message('This module has no troubleshooting catalog.');return;}
  message('Loading troubleshooting references from microSD…');
  try{
   // Standalone links resolve the saved ECU record, rather than trusting a URL subtype.
   if(!fault.subFault&&Number.isInteger(fault.module)){
    const data=await request('/api/monitor/faults');if(current!==token)return;
    if(data.schemaVersion!==2)throw Error('Unsupported fault response');
    const recorded=fault.eventId!==undefined?data.events?.find(e=>String(e.id)===String(fault.eventId)&&e.module===fault.module&&e.fault.code===fault.code)?.fault:data.modules?.find(m=>m.module===fault.module)?.codes.find(c=>c.code===fault.code);
    if(recorded)fault={...fault,subFault:recorded.subFault};
   }
   const result=await request('/api/sd/file?name=dtc-guide-'+fault.family+'-'+fault.code+'.json');if(current!==token)return;
   if(result.schemaVersion!==2||result.family!==fault.family||result.code!==fault.code||typeof result.sourceSha256!=='string'||!Array.isArray(result.variants)||!result.variants.length||result.variants.length>64||result.variants.some(v=>typeof v.variant!=='string'||!Array.isArray(v.issues)||!Number.isInteger(v.stepCount)))throw Error('Invalid troubleshooting index');
   catalog=result;
   const reference=await request('/api/sd/file?name=dtc-catalog-'+fault.family+'.json');if(current!==token)return;
   if(reference.schemaVersion!==1||reference.family!==fault.family||!Array.isArray(reference.records)||reference.records.length>600)throw Error('Invalid module fault catalog');
   if(!reference.records.some(r=>r.code===fault.code))throw Error('This code has no verified applicability in this ECU catalog');
   fault={...fault,...window.T1NData.resolveFault(fault,fault.module,reference)};
   matching=window.T1NData.matchingGuideIndexes(fault,catalog.variants);
   if(matching?.length===1)await choose(matching[0]);else renderVariants();
  }catch(error){if(current===token)message('Troubleshooting unavailable: '+error.message);}
 },close(){token++;store();onClose();}};
}
