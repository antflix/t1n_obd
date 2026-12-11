import './troubleshooting.css';
import {steps,conditions,causes,title,label,blocksHtml,inlineHtml} from './dtc_text.js';

// Shared SD document viewer. It sends GETs only; instructions never operate the scanner.
export function createTroubleshooter(host,{request,onClose=()=>{},storage}={}){
 const esc=value=>String(value??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
 if(storage===undefined){try{storage=window.localStorage;}catch{storage=null;}}
 const homeParent=host.parentNode,homeNext=host.nextSibling;let modal;
 function dismiss(){token++;store();host.classList.remove('guide-open');if(modal){modal.close();homeParent.insertBefore(host,homeNext?.parentNode===homeParent?homeNext:null);modal.remove();modal=null;}onClose();}
 function activate(){if(modal)return;modal=document.createElement('dialog');modal.className='guide-modal';modal.setAttribute('aria-label','Troubleshooting');modal.addEventListener('cancel',event=>{event.preventDefault();dismiss();});document.body.appendChild(modal);modal.appendChild(host);host.classList.add('guide-open');modal.showModal();}
 const key='t1n-guide-progress-v2';let token=0,fault={family:'',code:''},catalog,entry,procedure,trail=[],saved=false,matching=null,library=false;
 const notes=()=>[...(fault.referenceNotes||[]),...(entry?.issues||[])].map(note=>'<p class="guide-error">'+esc(note)+'</p>').join('');
 function heading(){return `<header class="guide-heading"><div><span class="guide-eyebrow">${esc([fault.family?.toUpperCase(),fault.code].filter(Boolean).join(' · '))}</span><h1>Troubleshooting${library?' library':''}</h1></div><button data-guide="exit" class="guide-close" aria-label="Close troubleshooting">×</button></header>`;}
 function show(html){activate();host.innerHTML=heading()+html;}
 function message(text){show(`<div class="guide-message">${esc(text)}</div>`);}
 function progressId(){return catalog.sourceSha256+':'+fault.family+':'+(fault.subFault?.kind||'manual')+':'+(fault.subFault?.value??'unknown')+':'+(fault.code||'reference')+':'+entry.variant+':'+entry.file;}
 function readProgress(){try{const data=JSON.parse(storage.getItem(key)||'[]');return Array.isArray(data)?data.filter(item=>item&&typeof item.id==='string'&&Array.isArray(item.trail)).slice(-8):[];}catch{return [];}}
 function store(){if(!entry||!procedure||!trail.length)return;try{const data=readProgress().filter(item=>item.id!==progressId());data.push({id:progressId(),trail:trail.slice(-64)});storage.setItem(key,JSON.stringify(data.slice(-8)));saved=true;}catch{saved=false;}}
 function stepBy(number){return procedure.steps.find(step=>step.number===number);}
 function savedTrail(){const previous=readProgress().find(item=>item.id===progressId());return Array.isArray(previous?.trail)&&previous.trail.length>0&&previous.trail.length<=64&&previous.trail.every(node=>{const step=stepBy(node.step),branch=step?.choices[node.choice];return step&&(node.choice===undefined||Number.isInteger(node.choice)&&branch&&!branch.target&&!branch.unresolved);})?previous.trail:null;}
 function notice(){return '<div class="guide-notice">Imported reference · ECU applicability and procedure have not been verified. Instructions do not operate the scanner.</div>';}
 function provenance(step){const source=procedure.source,pages=step?.sourcePages||source?.pages;return source?`<p class="guide-provenance">${esc(source.file)}${pages?.length?' · PDF pages '+esc(pages.join(', ')):''}</p>`:'';}
 function renderVariants(){
  const indexes=matching===null?catalog.variants.map((_,i)=>i):[...new Map(matching.map(i=>[catalog.variants[i].file,i])).values()];
  const intro=library?'Manual reference library. Select the procedure and confirm vehicle applicability.':`${(fault.subFaultDescriptions||[]).join(' / ')||'Detailed condition unavailable'}. ${matching===null?'No ECU-identified failure type is available. Select only a fault condition independently confirmed against your service information.':indexes.length?'Only procedures with a reviewed match to the recorded ECU sub-fault are shown.':'No verified troubleshooting procedure matches this ECU sub-fault. Other fault conditions have not been substituted.'}`;
  show(`<div class="guide-variants guide-scroll">${notice()}${(fault.referenceNotes||[]).map(note=>'<p>'+esc(note)+'</p>').join('')}<p>${esc(intro)}</p><button class="guide-secondary" data-guide="library">Browse all module references</button>${library?'<label class="guide-search">Find a procedure<input data-guide-search type="search" placeholder="Name or code"></label>':''}${indexes.map(i=>{const v=catalog.variants[i];return `<button class="guide-variant" data-guide-variant="${i}" data-search="${esc([v.variant,title(v.variant),...(v.aliases||[])].join(' ').toLowerCase())}"><strong>${esc(title(v.variant))}</strong><span>${esc(v.sourceId)} · ${v.stepCount} steps${v.issues.length?' · Needs review':''} <b>›</b></span></button>`;}).join('')}</div>`);
 }
 function toolbar(){const change=library||matching===null||new Set(matching.map(i=>catalog.variants[i].file)).size>1;const labels=!library&&matching?.length?[...new Set(matching.filter(i=>catalog.variants[i].file===entry.file).map(i=>catalog.variants[i].variant))]:[entry.variant];return `<div class="guide-toolbar"><div class="guide-reference">${labels.map(v=>esc(title(v))).join(' · ')}</div><div class="guide-tools">${change?'<button class="guide-secondary" data-guide="variants">'+(library?'Other procedures':'Other fault conditions')+'</button>':''}<button class="guide-secondary" data-guide="full">Full procedure</button></div></div>`;}

 // Laid-out manual text (dtc_text.js): conditions, causes, and a step with its question apart.
 function conditionsHtml(){const b=conditions(procedure.conditions,procedure.title);return b.length?'<h3 class="dtc-section">When it sets</h3>'+blocksHtml(b):'';}
 function causesHtml(){const list=causes(procedure.possibleCauses);return list.length?'<h3 class="dtc-section">Possible causes</h3><ul class="dtc-causes">'+list.map(c=>'<li>'+esc(c)+'</li>').join('')+'</ul>':'';}
 function answersHtml(step){return '<ul class="dtc-answers">'+step.choices.map(branch=>'<li><strong>'+esc(label(branch.label))+'</strong>'+(branch.unresolved?' <span class="dtc-muted">→ Review required: no destination in the source</span>':branch.target?' <span class="dtc-muted">→ Step '+branch.target+'</span>':blocksHtml(steps(branch.text,{question:false})))+'</li>').join('')+'</ul>';}
 function renderReview(){const previous=savedTrail();show(`<div class="guide-layout">${toolbar()}<div class="guide-panel"><div class="guide-scroll guide-instructions">${notice()}<h2>${esc(title(entry.variant))}</h2>${notes()}${conditionsHtml()}${causesHtml()}${provenance()}<p>Confirm the fault condition and ECU against the source information before following these instructions.</p><p>Your step and answers are remembered on this display so you can continue later. The instructions are read-only.</p></div><div class="guide-actions">${previous?'<button class="guide-primary" data-guide="resume">Continue last step</button>':''}<button class="${previous?'guide-secondary':'guide-primary'}" data-guide="start">${previous?'Start over':'Start troubleshooting'}</button></div></div></div>`);}
 function renderStep(){
  const node=trail.at(-1),step=stepBy(node.step),outcome=node.choice!==undefined?step.choices[node.choice]:null;
  const blocks=outcome?steps(outcome.text,{question:false}):steps(step.text),question=blocks.find(b=>b.k==='question');
  const body=outcome?'<h3 class="dtc-section">What to do</h3>'+blocksHtml(blocks):blocksHtml(blocks.filter(b=>b!==question));
  const ask=!outcome&&question?'<p class="dtc-ask"><span>Question</span>'+inlineHtml(question.t)+'</p>':'';
  const actions=outcome?'':step.choices.length?step.choices.map((branch,index)=>`<button class="${index===0?'guide-primary':'guide-secondary'}" data-guide-choice="${index}" ${branch.unresolved?'disabled':''}>${esc(label(branch.label))}${branch.unresolved?' · Review required':branch.target?' → Step '+branch.target:' → Result'}</button>`).join(''):'<button class="guide-primary" data-guide="exit">Finish</button>';
  show(`<div class="guide-layout">${toolbar()}<div class="guide-panel"><div class="guide-scroll guide-instructions">${notice()}<span class="guide-eyebrow">STEP ${String(step.number).padStart(2,'0')} · ${procedure.steps.length}-STEP PROCEDURE${outcome?' · YOU ANSWERED '+esc(label(outcome.label).toUpperCase()):''}</span><div class="guide-step-text">${body}</div>${!outcome&&step.status==='manual_review'?'<p class="guide-error">This source step requires review. '+esc((step.reviewReasons||[]).join(' · '))+' No missing answer has been invented.</p>':''}${!outcome&&step.choices.some(branch=>branch.unresolved)?'<p class="guide-error">A branch could not be resolved. Check the full original procedure; no destination has been guessed.</p>':''}${provenance(step)}</div>${ask}<div class="guide-actions">${actions}</div><footer class="guide-step-footer"><button class="guide-secondary" data-guide="back" ${trail.length<2?'disabled':''}>← Back</button><small>${saved?'Step and answers remembered on this display':'Step '+step.number+' of '+procedure.steps.length}</small></footer></div></div>`);
 }
 function renderFull(){show(`<div class="guide-full"><div class="guide-scroll guide-instructions">${notice()}<h2>${esc(title(entry.variant))}</h2>${notes()}${provenance()}${conditionsHtml()}${causesHtml()}${procedure.steps.map(step=>`<section class="dtc-step"><h3 class="dtc-section">Step ${step.number}</h3>${blocksHtml(steps(step.text))}${answersHtml(step)}</section>`).join('')}</div><div class="guide-actions"><button class="guide-secondary" data-guide="return">← Return</button></div></div>`);}
 function validateIndex(result,family,code){if(result.schemaVersion!==3||result.family!==family||(code&&result.code!==code)||typeof result.sourceSha256!=='string'||!Array.isArray(result.variants)||!result.variants.length||result.variants.length>(code?64:256)||result.variants.some(v=>typeof v.variant!=='string'||!Array.isArray(v.issues)||!Number.isInteger(v.stepCount)))throw Error('Invalid troubleshooting index');}
 async function choose(index){
  const current=++token;entry=catalog.variants[index];procedure=null;trail=[];saved=false;
  if(!entry||(matching!==null&&!matching.includes(index)))return;message('Loading procedure from microSD…');
  try{
   if(!/^dtc-[a-f0-9]{16}\.json$/.test(entry.file))throw Error('Invalid procedure filename');
   const result=await request('/api/sd/file?name='+entry.file);if(current!==token)return;
   if(result.schemaVersion!==3||result.family!==fault.family||result.sourceId!==entry.sourceId||!Array.isArray(result.steps)||!result.steps.length||result.steps.length>64||!Array.isArray(result.possibleCauses))throw Error('Invalid procedure data');
   const numbers=new Set(result.steps.map(s=>s.number));
   if(numbers.size!==result.steps.length||result.steps.some(s=>!Number.isInteger(s.number)||typeof s.text!=='string'||typeof s.sourceText!=='string'||!Array.isArray(s.choices)||s.choices.length>8||s.choices.some(b=>typeof b.label!=='string'||typeof b.text!=='string'||b.target!==undefined&&!numbers.has(b.target)))||result.entryStep!==undefined&&!numbers.has(result.entryStep))throw Error('Invalid procedure steps or branch destinations');
   procedure=result;renderReview();
  }catch(error){if(current===token)message('Troubleshooting unavailable: '+error.message);}
 }
 async function browse(family){
  store();const current=++token;library=true;fault={family:family||'',code:''};catalog=null;entry=null;procedure=null;trail=[];matching=null;
  message('Loading reference library from microSD…');
  try{
   if(!family){const result=await request('/api/sd/file?name=dtc-library.json');if(current!==token)return;
    if(result.schemaVersion!==3||!Array.isArray(result.modules)||result.modules.length>16||result.modules.some(m=>!window.T1NData.catalogFamilies.includes(m.family)))throw Error('Invalid reference library');
    show(`<div class="guide-variants guide-scroll">${notice()}<p>Procedures are grouped by the source module. A named reference is not an automatically verified match to a recorded code.</p>${result.modules.map(m=>`<button class="guide-variant" data-guide-family="${esc(m.family)}"><strong>${esc(window.T1NData.faultFamilyLabels[m.family]||m.family.toUpperCase())}</strong><span>${m.procedures} procedures ›</span></button>`).join('')}</div>`);return;
   }
   if(!window.T1NData.catalogFamilies.includes(family))throw Error('Unknown module');
   const result=await request('/api/sd/file?name=dtc-library-'+family+'.json');if(current!==token)return;validateIndex(result,family);catalog=result;renderVariants();
  }catch(error){if(current===token)message('Troubleshooting unavailable: '+error.message);}
 }
 host.addEventListener('input',event=>{if(!event.target.matches('[data-guide-search]'))return;const q=event.target.value.trim().toLowerCase();host.querySelectorAll('[data-guide-variant]').forEach(button=>{button.hidden=!button.dataset.search.includes(q);});});
 host.addEventListener('click',event=>{
  const button=event.target.closest('button');if(!button||button.disabled)return;
  if(button.dataset.guideFamily){browse(button.dataset.guideFamily);return;}
  if(button.dataset.guideVariant!==undefined){choose(Number(button.dataset.guideVariant));return;}
  const action=button.dataset.guide;
  if(action==='exit'){dismiss();return;}
  if(action==='library'){browse();return;}
  if(action==='variants'){token++;entry=null;procedure=null;renderVariants();return;}
  if(!procedure)return;
  if(action==='start'||action==='resume'){trail=action==='resume'?(savedTrail()||[{step:procedure.entryStep??procedure.steps[0].number}]):[{step:procedure.entryStep??procedure.steps[0].number}];store();renderStep();}
  if(button.dataset.guideChoice!==undefined){const index=Number(button.dataset.guideChoice),node=trail.at(-1),branch=stepBy(node.step).choices[index];if(!branch||branch.unresolved||node.choice!==undefined)return;trail.push(branch.target?{step:branch.target}:{step:node.step,choice:index});trail=trail.slice(-64);store();renderStep();}
  if(action==='back'&&trail.length>1){trail.pop();store();renderStep();}
  if(action==='full')renderFull();
  if(action==='return'){if(trail.length)renderStep();else renderReview();}
 });
 return {browse,async open(value){
  const current=++token;library=false;fault={...value,family:value.family||window.T1NData.faultFamilies[value.module]};catalog=null;entry=null;procedure=null;trail=[];saved=false;matching=null;
  if(!/^(?:[PCBU][0-9A-F]{4}|N[0-9A-F]{4}|[0-9A-F]{1,5})$/.test(fault.code)){message('This fault has no supported DTC lookup code.');return;}
  if(!window.T1NData.catalogFamilies.includes(fault.family)){message('This module has no troubleshooting catalog.');return;}
  message('Loading troubleshooting references from microSD…');
  try{
   if(!fault.subFault&&Number.isInteger(fault.module)){
    const data=await request('/api/monitor/faults');if(current!==token)return;
    if(data.schemaVersion!==2)throw Error('Unsupported fault response');
    const recorded=fault.eventId!==undefined?data.events?.find(e=>String(e.id)===String(fault.eventId)&&e.module===fault.module&&e.fault.code===fault.code)?.fault:data.modules?.find(m=>m.module===fault.module)?.codes.find(c=>c.code===fault.code);
    if(recorded)fault={...fault,subFault:recorded.subFault};
   }
   const result=await request('/api/sd/file?name=dtc-guide-'+fault.family+'-'+fault.code+'.json');if(current!==token)return;validateIndex(result,fault.family,fault.code);catalog=result;
   const reference=await request('/api/sd/file?name=dtc-catalog-'+fault.family+'.json');if(current!==token)return;
   if(reference.schemaVersion!==1||reference.family!==fault.family||!Array.isArray(reference.records)||reference.records.length>600)throw Error('Invalid module fault catalog');
   if(!reference.records.some(r=>r.code===fault.code))throw Error('This code has no verified applicability in this ECU catalog');
   fault={...fault,...window.T1NData.resolveFault(fault,fault.module,reference)};matching=window.T1NData.matchingGuideIndexes(fault,catalog.variants);
   if(matching?.length&&new Set(matching.map(i=>catalog.variants[i].file)).size===1)await choose(matching[0]);else renderVariants();
  }catch(error){if(current===token)message('Troubleshooting unavailable: '+error.message);}
 },close:dismiss};
}
