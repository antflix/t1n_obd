// Browser controls only. The firmware owns thresholds, episodes, sound and NVS.
const RULE_FIELDS=['enabled','sensor','direction','threshold','hysteresis','debounce'];
const FORM_FIELDS=['Enabled','Sensor','Direction','Threshold','Hysteresis','Debounce'];
const bit=v=>v===0||v===1||typeof v==='boolean';
const uint=(v,max=0xffffffff)=>Number.isInteger(v)&&v>=0&&v<=max;
const quantize=v=>Math.sign(Number(v))*Math.round(Math.abs(Number(v))*1000)/1000;

export function audioSettings(view){
  return {revision:view.revision,enabled:Number(view.enabled),customMute:Number(view.customMute),volume:Number(view.volume),tone:Number(view.tone),
    rules:view.rules.map(r=>Object.fromEntries(RULE_FIELDS.map(k=>[k,Number(r[k])]))) };
}
export function audioSaveFields(draft){
  const fields={action:'save',revision:String(draft.revision),enabled:String(Number(draft.enabled)),customMute:String(Number(draft.customMute)),volume:String(draft.volume),tone:String(draft.tone)};
  draft.rules.forEach((rule,i)=>RULE_FIELDS.forEach((key,j)=>{
    fields['r'+i+FORM_FIELDS[j]]=key==='threshold'||key==='hysteresis'?quantize(rule[key]).toFixed(3):String(Number(rule[key]));
  }));
  return fields;
}
function sameSettings(view,draft){
  return ['enabled','customMute','volume','tone'].every(k=>Number(view[k])===Number(draft[k]))&&
    view.rules.every((r,i)=>RULE_FIELDS.every(k=>Number(r[k])===(k==='threshold'||k==='hysteresis'?quantize(draft.rules[i][k]):Number(draft.rules[i][k]))));
}
export function validateAudioStatus(v){
  if(!v||v.schemaVersion!==1||typeof v.ready!=='boolean'||typeof v.hardware!=='string'||typeof v.message!=='string'||
    !uint(v.revision)||!v.revision||!uint(v.response)||!uint(v.savedRevision)||typeof v.saving!=='boolean'||typeof v.saveFailed!=='boolean'||
    !bit(v.enabled)||!bit(v.customMute)||!uint(v.volume,100)||!uint(v.tone,2)||
    !Array.isArray(v.sensors)||v.sensors.length!==9||!Array.isArray(v.rules)||v.rules.length!==4)throw Error('Invalid audio status; controls are unavailable.');
  for(const s of v.sensors)if(typeof s.label!=='string'||typeof s.unit!=='string'||!Number.isFinite(s.min)||!Number.isFinite(s.max)||s.min>=s.max)throw Error('Invalid audio sensor definition.');
  v.rules.forEach((r,i)=>{
    if(r.id!=='custom'+(i+1)||!bit(r.enabled)||!uint(r.sensor,8)||!uint(r.direction,1)||!Number.isFinite(r.threshold)||!Number.isFinite(r.hysteresis)||
      !uint(r.debounce)||r.debounce<1000||r.debounce>30000||!uint(r.generation)||
      ['active','acknowledged','fresh'].some(k=>typeof r[k]!=='boolean')||!(r.value===null||Number.isFinite(r.value)))throw Error('Invalid audio rule status.');
  });
  return v;
}

// A global response counter is not a request receipt. Confirm the requested state
// as well. Preview has no playback telemetry: report only the firmware's message.
export class AudioOperation {
  constructor(view,action,data,now){
    this.action=action;this.data=data;this.before=audioSettings(view);this.response=view.response;
    this.started=now;this.deadline=now+15000;this.phase='sending';this.done=false;this.applied=false;
    this.message='Sending request…';
  }
  queued(){this.phase='queued';this.message='Queued · waiting for firmware confirmation.';}
  finish(phase,message){this.phase=phase;this.message=message;this.done=true;return this;}
  observe(v,now){
    if(this.done||this.phase==='sending')return this;
    if(v){
      if(v.revision<this.before.revision||v.response<this.response)return this.finish('unconfirmed','Scanner restarted or status reset. The request outcome is unconfirmed; reload settings.');
      const processed=v.response!==this.response;
      if(this.action==='save'){
        if(this.applied&&v.revision!==this.appliedRevision)return this.finish('conflict','Settings changed again elsewhere. Load current settings before saving.');
        if(!this.applied&&v.revision!==this.before.revision){
          if(v.revision!==this.before.revision+1||!processed||!sameSettings(v,this.data))return this.finish('conflict','Settings changed elsewhere. Your edits are retained; load current settings before saving.');
          this.applied=true;this.appliedRevision=v.revision;this.deadline=now+20000;
        }
        if(this.applied){
          if(v.saveFailed)return this.finish('failed','Settings applied for this boot, but saving failed. Retry Save to persist them.');
          if(v.savedRevision===this.appliedRevision&&!v.saving)return this.finish('persisted','Settings applied and saved on the scanner.');
          this.phase='applied';this.message='Settings applied · saving on the scanner…';
        }else if(processed&&/^(Settings changed;|Invalid setting\.|An active custom rule|Speaker is not ready\.|Settings storage worker)/.test(v.message))return this.finish('failed',v.message);
      }else if(this.action==='ack'){
        const r=v.rules.find(r=>r.id===this.data.id);
        if(!r||!r.active||r.generation!==Number(this.data.generation))return this.finish('unconfirmed','Alert ended or changed. Acknowledgment was not confirmed for that episode.');
        if(processed&&r.acknowledged)return this.finish('acknowledged','Acknowledged on the scanner. The warning remains visible until fresh readings confirm recovery.');
        if(processed&&v.message.startsWith('Alert changed;'))return this.finish('failed',v.message);
      }else if(processed){
        if(v.message==='Test sound requested.')return this.finish('reported','Firmware reports: test sound requested at the saved volume, for up to 15 seconds. Audible output is unverified.');
        if(v.message.startsWith('Test Sound unavailable:'))return this.finish('failed',v.message);
      }
    }
    if(now>=this.deadline)return this.finish('unconfirmed',this.applied?'Settings applied; saving is still unconfirmed. Refresh status before retrying.':'Request outcome unconfirmed. Refresh status before trying again; no automatic retry was sent.');
    return this;
  }
}

export async function requestAudio(fetcher,fields){
  const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),8000);
  try{
    const response=await fetcher('/api/audio',fields?{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(fields),signal:controller.signal}:{cache:'no-store',signal:controller.signal});
    let result;
    try{result=await response.json();}catch{
      if(!response.ok){const e=Error(response.status===404?'Audio controls are unavailable on this firmware.':'Audio request failed (HTTP '+response.status+').');e.status=response.status;throw e;}
      throw Error('Audio response was unreadable; the request outcome is unconfirmed.');
    }
    if(!response.ok){const e=Error(result.error||(response.status===404?'Audio controls are unavailable on this firmware.':'Audio request failed (HTTP '+response.status+').'));e.status=response.status;throw e;}
    if(fields){if(response.status!==202||result.queued!==true)throw Error('Audio request outcome unconfirmed: no queue receipt.');return result;}
    return validateAudioStatus(result);
  }finally{clearTimeout(timer);}
}

export function startAudibleAlerts(){
  if(document.querySelector('.audio-dialog'))return;
  let hosts=[...document.querySelectorAll('[data-audio-controls]')];
  // Matching older SD templates can still use the shared runtime.
  if(!hosts.length){const old=document.querySelector('#alerts .page-heading')||document.querySelector('.top');if(old)hosts=[old];}
  if(!hosts.length)return;
  const el=(tag,text,parent)=>{const n=document.createElement(tag);if(text!==undefined)n.textContent=text;if(parent)parent.append(n);return n;};
  const buttons=hosts.map(host=>{const b=el('button','Sound & alerts',host);b.type='button';b.className='audio-launch';b.setAttribute('aria-haspopup','dialog');return b;});
  const dialog=el('dialog',undefined,document.body);dialog.className='audio-dialog';dialog.setAttribute('aria-labelledby','audio-title');
  const header=el('header',undefined,dialog);el('h2','Sound & custom alerts',header).id='audio-title';
  const close=el('button','Close',header);close.type='button';close.onclick=()=>dialog.close();
  const status=el('p','Loading audio settings…',dialog);status.id='audio-status';status.setAttribute('role','status');status.setAttribute('aria-live','polite');
  const hardware=el('p','',dialog);hardware.className='audio-note';
  const feedback=el('p','',dialog);feedback.className='audio-note';
  const form=el('form',undefined,dialog);form.hidden=true;
  const settings=el('fieldset',undefined,form);el('legend','Sound',settings);
  const refs={};
  function input(parent,key,title,type='number'){
    const label=el('label',title,parent),control=el('input',undefined,label);control.type=type;control.id='audio-'+key;
    if(type==='number'){control.step='0.001';control.required=true;}
    control.addEventListener('input',()=>edit(key,type==='checkbox'?Number(control.checked):control.value));
    refs[key]=control;return control;
  }
  input(settings,'enabled','Automatic sound','checkbox');input(settings,'customMute','Mute custom sound only','checkbox');
  const grid=el('div',undefined,settings);grid.className='audio-grid';
  const volume=input(grid,'volume','Volume (0–100%)','range');volume.min=0;volume.max=100;volume.step=1;
  const volumeText=el('output','',volume.parentElement);volumeText.htmlFor=volume.id;
  function select(parent,key,title,options){
    const label=el('label',title,parent),control=el('select',undefined,label);control.id='audio-'+key;
    options.forEach(([value,text])=>{const o=el('option',text,control);o.value=value;});
    control.onchange=()=>edit(key,Number(control.value));refs[key]=control;return control;
  }
  select(grid,'tone','Custom tone',[[0,'Chime'],[1,'Double beep'],[2,'Low pulse']]);
  el('p','Critical alerts use a fixed siren. Custom mute does not mute critical sound. Visual warnings remain active.',settings).className='audio-note';
  const editors=[],rows=[];
  for(let i=0;i<4;i++){
    const details=el('details',undefined,form),summary=el('summary','Rule '+(i+1),details),fieldset=el('fieldset',undefined,details);
    details.className='audio-rule';el('legend','Rule '+(i+1),fieldset).className='audio-sr';
    const prefix='r'+i;
    input(fieldset,prefix+'enabled','Enable rule','checkbox');
    const g=el('div',undefined,fieldset);g.className='audio-grid';
    select(g,prefix+'sensor','Measurement',[]);select(g,prefix+'direction','Direction',[[0,'Above'],[1,'Below']]);
    input(g,prefix+'threshold','Threshold');input(g,prefix+'hysteresis','Recovery margin');
    const delay=input(g,prefix+'debounce','Delay (ms)');delay.min=1000;delay.max=30000;delay.step=1;
    const range=el('p','',details);range.className='audio-note';
    editors.push({details,summary,fieldset,range});
  }
  const actions=el('div',undefined,form);actions.className='audio-actions';
  const save=el('button','Save settings',actions);save.type='submit';save.className='audio-primary';
  const preview=el('button','Preview · up to 15 seconds',actions);preview.type='button';
  const reload=el('button','Discard edits & load current',actions);reload.type='button';reload.hidden=true;
  const previewNote=el('p','Preview uses saved tone and volume, including when automatic sound is off. Save edits first. Alerts can interrupt it.',form);previewNote.className='audio-note';
  const active=el('section',undefined,form);active.className='audio-active';active.setAttribute('aria-label','Custom alert status');el('h3','Custom alert status',active);
  for(let i=0;i<4;i++){
    const row=el('div',undefined,active);row.className='audio-episode';
    const text=el('p','',row),ack=el('button','Acknowledge rule '+(i+1),row);ack.type='button';ack.hidden=true;
    ack.onclick=()=>{const r=view?.rules[i];if(r?.active&&!r.acknowledged)send('ack',{id:r.id,generation:String(r.generation)});};rows.push({text,ack});
  }
  const refreshButton=el('button','Refresh status',dialog);refreshButton.type='button';
  let view=null,draft=null,dirty=false,online=false,operation=null,note=null,pollTimer=null,inflight=null,previewUntil=0,pollCycle=0;
  const criticalOpen=()=>!!document.querySelector('.critical-dialog[open]');
  const pending=()=>operation&&!operation.done;
  const setText=(node,text)=>{if(node.textContent!==text)node.textContent=text;};
  function edit(key,value){
    if(!draft)return;
    const rule=key.match(/^r([0-3])(.*)$/);
    if(rule)draft.rules[Number(rule[1])][rule[2]]=value;else draft[key]=value;
    dirty=true;note=null;if(operation?.done)operation=null;render();
  }
  function loadDraft(){
    draft=audioSettings(view);dirty=false;
    Object.entries(refs).forEach(([key,control])=>{
      const rule=key.match(/^r([0-3])(.*)$/),value=rule?draft.rules[Number(rule[1])][rule[2]]:draft[key];
      if(control.type==='checkbox')control.checked=!!value;else control.value=value;
    });
  }
  function render(){
    buttons.forEach(b=>b.disabled=criticalOpen());
    if(criticalOpen()&&dialog.open){dialog.close();return;}
    form.hidden=!view;
    const conflict=!!draft&&draft.revision!==view.revision;
    const locked=!online||!!pending();
    let phase='ready',message='Settings loaded from the scanner.';
    if(view){
      if(view.saveFailed){phase='failed';message='Current settings are applied, but saving failed. Retry Save to persist them.';}
      else if(view.saving||view.savedRevision!==view.revision){phase='applied';message='Current settings are applied; persistence is not yet confirmed.';}
      else{phase='persisted';message='Current settings are saved on the scanner.';}
    }
    if(dirty){phase='draft';message='Unsaved edits · Save settings to apply them.';}
    if(conflict){phase='conflict';message='Settings changed elsewhere. Your edits are retained. Discard edits & load current before saving.';}
    if(note){phase=note.phase;message=note.message;}
    if(operation){phase=operation.phase;message=operation.message;}
    if(!online){phase='offline';message=(note?.message||operation?.message||'Audio status unavailable. Refresh status to reconnect.')+(view?' Last known readings are shown; controls are disabled.':'');}
    setText(status,message);status.dataset.phase=phase;
    setText(hardware,view?view.hardware:'Audio settings have not been loaded.');
    setText(feedback,view?'Firmware: '+view.message:'');
    if(!draft)return;
    settings.disabled=locked;
    refs.enabled.disabled=locked||(!view.ready&&!draft.enabled);
    save.disabled=locked||conflict||(!view.ready&&!!Number(draft.enabled));
    preview.disabled=locked||!view.ready||!view.volume||Date.now()<previewUntil||criticalOpen();
    preview.title=!view.ready?'Speaker unavailable':!view.volume?'Saved volume is zero':Date.now()<previewUntil?'Wait before requesting another preview':'Uses saved settings; audible output is unverified';
    setText(previewNote,'Preview uses saved tone and volume, including when automatic sound is off. Save edits first. Alerts can interrupt it.'+(Date.now()<previewUntil?' Wait before requesting another preview.':''));
    reload.hidden=!dirty&&!conflict;reload.disabled=locked;
    volumeText.value=draft.volume+'%';
    editors.forEach((e,i)=>{
      const r=draft.rules[i],info=view.sensors[Number(r.sensor)],current=view.rules[i],prefix='r'+i;
      e.fieldset.disabled=locked||current.active;
      setText(e.summary,'Rule '+(i+1)+' · '+info.label+' · '+(Number(r.enabled)?'On':'Off'));
      refs[prefix+'threshold'].parentElement.firstChild.textContent='Threshold ('+info.unit+')';
      refs[prefix+'hysteresis'].parentElement.firstChild.textContent='Recovery margin ('+info.unit+')';
      refs[prefix+'threshold'].min=info.min;refs[prefix+'threshold'].max=info.max;
      refs[prefix+'hysteresis'].min=.001;refs[prefix+'hysteresis'].max=(info.max-info.min)/2;
      setText(e.range,(current.active?'This rule is active. Editing is locked until fresh readings confirm recovery. ':'')+'Range: '+info.min+'–'+info.max+' '+info.unit+'. Recovery margin prevents repeated alerts near the threshold. Delay: 1000–30000 ms.');
      const infoNow=view.sensors[current.sensor],reading=current.value===null?'no reading':current.value+' '+infoNow.unit;
      setText(rows[i].text,'Rule '+(i+1)+' · '+infoNow.label+': '+(current.active?(current.acknowledged?'ACKNOWLEDGED':'ACTIVE')+' · '+reading+(online&&current.fresh?'':' · NO FRESH DATA / last reading'):current.enabled?(online&&current.fresh?'Monitoring · '+reading:'No fresh data'):'Disabled'));
      rows[i].ack.hidden=!current.active||current.acknowledged;rows[i].ack.disabled=locked;
    });
  }
  function observe(next){
    if(operation?.done&&next.revision!==view?.revision)operation=null;
    if(note?.phase==='offline')note=null;
    view=next;online=true;
    if(!draft){
      for(let i=0;i<4;i++)view.sensors.forEach((s,n)=>{const o=el('option',s.label,refs['r'+i+'sensor']);o.value=n;});
      loadDraft();
    }
    if(operation){
      const wasApplied=operation.applied;operation.observe(view,Date.now());
      if(!wasApplied&&operation.applied)loadDraft();
    }
    if(!dirty&&!pending()&&draft.revision!==view.revision)loadDraft();
    render();
  }
  async function refresh(){
    if(inflight)return inflight;
    inflight=(async()=>{
      try{observe(await requestAudio(fetch));}
      catch(error){online=false;note={phase:'offline',message:error.message};operation?.observe(null,Date.now());render();}
      finally{inflight=null;}
    })();
    return inflight;
  }
  async function poll(){
    const cycle=++pollCycle;clearTimeout(pollTimer);await refresh();
    if(cycle===pollCycle&&dialog.open)pollTimer=setTimeout(poll,1500);
  }
  async function send(action,data){
    if(!online||!view||pending()||criticalOpen())return;
    const op=new AudioOperation(view,action,data,Date.now());operation=op;note=null;
    if(action==='preview')previewUntil=Date.now()+15000;
    render();
    try{
      const fields=action==='save'?audioSaveFields(data):{action,...data};
      await requestAudio(fetch,fields);op.queued();render();await refresh();
    }catch(error){
      op.finish(error.status?'failed':'unconfirmed',error.status?error.message:'Request outcome unconfirmed. '+error.message+' No automatic retry was sent.');
      if(!error.status)online=false;render();
    }
  }
  form.onsubmit=event=>{
    event.preventDefault();if(!draft||save.disabled||!form.reportValidity())return;
    // Form validation mirrors configuration bounds, never alert evaluation.
    for(let i=0;i<4;i++){
      const r=draft.rules[i],s=view.sensors[r.sensor],t=Number(r.threshold),h=Number(r.hysteresis);
      if(!Number.isFinite(t)||!Number.isFinite(h)||h<=0||(Number(r.direction)===0?t-h<s.min:t+h>s.max)){
        operation=null;note={phase:'failed',message:'Rule '+(i+1)+': recovery margin must stay inside the measurement range.'};render();editors[i].details.open=true;return;
      }
    }
    send('save',JSON.parse(JSON.stringify(draft)));
  };
  preview.onclick=()=>{if(!preview.disabled)send('preview',{});};
  reload.onclick=()=>{if(online&&!pending()){loadDraft();operation=null;note=null;render();}};
  refreshButton.onclick=()=>{note=null;poll();};
  buttons.forEach(button=>button.onclick=()=>{
    if(criticalOpen())return;
    dialog.showModal();render();poll();
  });
  dialog.addEventListener('close',()=>{++pollCycle;clearTimeout(pollTimer);});
  // Never acknowledge, save or start sound when a critical modal takes priority.
  new MutationObserver(()=>{buttons.forEach(b=>b.disabled=criticalOpen());if(criticalOpen()&&dialog.open)dialog.close();}).observe(document.body,{subtree:true,attributes:true,attributeFilter:['open']});
}
