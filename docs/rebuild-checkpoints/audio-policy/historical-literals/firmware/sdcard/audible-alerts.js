/* Shared Web consumer of the native alert backend. No local rules or sound. */
(function(root){
'use strict';
function fields(view){
 const f={action:'save',revision:String(view.revision),enabled:String(Number(view.enabled)),customMute:String(Number(view.customMute)),volume:String(view.volume),tone:String(view.tone)};
 view.rules.forEach((r,i)=>Object.entries({Enabled:Number(r.enabled),Sensor:r.sensor,Direction:r.direction,Threshold:r.threshold,Hysteresis:r.hysteresis,Debounce:r.debounce}).forEach(([k,v])=>f['r'+i+k]=String(v)));
 return f;
}
async function request(fetcher,action,data={}){
 const response=await fetcher('/api/audio'+(action?'/action':''),action?{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams({action,...data})}:{cache:'no-store'});
 const result=await response.json();if(!response.ok)throw Error(result.error||'Alert controls unavailable');return result;
}
if(typeof module==='object'&&module.exports){module.exports={fields,request};return;}
if(!root.document)return;
function mount(){
 if(document.getElementById('soundSetup'))return;
 const host=document.querySelector('#alerts .page-heading')||document.querySelector('.top');if(!host)return;
 const button=document.createElement('button');button.id='soundSetup';button.className='quiet';button.textContent='Sound / custom alerts';host.append(button);
 const style=document.createElement('style');style.textContent='.sound-dialog{box-sizing:border-box;max-width:960px;width:96vw;max-height:94dvh;background:var(--bg,#101f2c);color:var(--text,#eaf3f8);border:1px solid var(--line,#36506d);border-radius:14px;padding:20px;font:16px system-ui;overflow:auto}.sound-dialog::backdrop{background:#000b}.sound-dialog header{display:flex;align-items:center;justify-content:space-between;gap:16px}.sound-dialog h2{margin:0}.sound-dialog label{display:block;margin:12px 0}.sound-dialog select,.sound-dialog input[type=number]{font:inherit;padding:8px;border:1px solid var(--line,#36506d);border-radius:6px;background:var(--surface,#182b3d);color:inherit;width:100%;box-sizing:border-box}.sound-dialog fieldset{margin:16px 0;border:1px solid var(--line,#36506d);border-radius:10px}.sound-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(180px,1fr));gap:12px}.sound-dialog button{min-height:44px;margin:4px;padding:10px 16px}.sound-dialog button:disabled{opacity:.5}.sound-dialog [role=status]{white-space:pre-wrap}.sound-active{border-top:1px solid var(--line,#36506d);padding:10px 0}';document.head.append(style);
 const dialog=document.createElement('dialog');dialog.className='sound-dialog';dialog.setAttribute('aria-label','Sound and custom alert setup');document.body.append(dialog);
 let view=null,draft=null,timer=null,dirty=false,waiting=false;
 function element(tag,text,parent){const e=document.createElement(tag);if(text!==undefined)e.textContent=text;if(parent)parent.append(e);return e;}
 function paint(){
 dialog.replaceChildren();const header=element('header',undefined,dialog);element('h2','Sound / custom alerts',header);const close=element('button','Close',header);close.onclick=()=>dialog.close();
 element('p',view.hardware,dialog);element('p','Sound starts muted at every boot. Hardware sound has not been measured offline. Critical visual warnings remain active.',dialog);
 const status=element('p',view.message+(view.saveFailed?' Save failed; retry Save.':view.saving?' Saving…':''),dialog);status.setAttribute('role','status');status.id='soundMessage';
 function check(label,value,change,disabled=false){const l=element('label',undefined,dialog),i=element('input',undefined,l);i.type='checkbox';i.checked=!!value;i.disabled=disabled;l.append(document.createTextNode(' '+label));i.onchange=()=>{dirty=true;change(i.checked);};return i;}
 check('Automatic sound',draft.enabled,v=>draft.enabled=Number(v),!view.ready);check('Mute custom sound only',draft.customMute,v=>draft.customMute=Number(v));
 const grid=element('div',undefined,dialog);grid.className='sound-grid';
 function input(parent,label,value,change,options){const l=element('label',label,parent),i=element(options?'select':'input',undefined,l);if(options){options.forEach(([value,text])=>{const o=element('option',text,i);o.value=value;});}else{i.type='number';i.step='0.001';}i.value=value;i.onchange=()=>{dirty=true;change(i.value);};return i;}
 const vol=input(grid,'Volume % (0–40)',draft.volume,v=>draft.volume=v);vol.min=0;vol.max=40;vol.step=1;
 input(grid,'Custom tone (critical tone is fixed)',draft.tone,v=>draft.tone=v,[[0,'Chime'],[1,'Double beep'],[2,'Low pulse']]);
 draft.rules.forEach((r,index)=>{
 const f=element('fieldset',undefined,dialog);element('legend','Rule '+(index+1),f);const g=element('div',undefined,f);g.className='sound-grid';
 const toggle=element('label',undefined,g),en=element('input',undefined,toggle);en.type='checkbox';en.checked=!!r.enabled;toggle.append(document.createTextNode(' Enabled'));en.onchange=()=>{dirty=true;r.enabled=Number(en.checked);};
 input(g,'Measurement',r.sensor,v=>{r.sensor=Number(v);const s=view.sensors[r.sensor];r.threshold=Number(((s.min+s.max)/2).toFixed(3));r.hysteresis=Number(Math.max(.001,(s.max-s.min)/100).toFixed(3));paint();},view.sensors.map((s,i)=>[i,s.label]));
 input(g,'Direction',r.direction,v=>r.direction=v,[[0,'Above'],[1,'Below']]);const info=view.sensors[r.sensor];
 const threshold=input(g,'Threshold ('+info.unit+')',r.threshold,v=>r.threshold=v);threshold.min=info.min;threshold.max=info.max;
 const hysteresis=input(g,'Hysteresis ('+info.unit+')',r.hysteresis,v=>r.hysteresis=v);hysteresis.min=.001;hysteresis.max=(info.max-info.min)/2;
 input(g,'Debounce',r.debounce,v=>r.debounce=v,[[2000,'2 seconds'],[5000,'5 seconds'],[10000,'10 seconds'],[30000,'30 seconds']]);
 element('p','Allowed range '+info.min+' to '+info.max+' '+info.unit+'. Active rules stay visible until fresh readings confirm recovery.',f);
 });
 const save=element('button','Save settings',dialog);save.onclick=async()=>{if(waiting)return;waiting=true;save.disabled=true;try{await request(fetch,'save',fields(draft));dirty=false;await refresh();}catch(e){status.textContent=e.message;}finally{waiting=false;save.disabled=false;}};
 const preview=element('button',view.ready?'Quiet preview (saved settings, ≤5%, 180 ms)':'Preview unsupported · speaker off',dialog);preview.disabled=!view.ready;preview.onclick=async()=>{preview.disabled=true;try{await request(fetch,'preview');status.textContent='Preview requested; hardware sound unverified.';}catch(e){status.textContent=e.message;}finally{setTimeout(()=>preview.disabled=!view.ready,2000);}};
 for(const r of view.rules){if(!r.active)continue;const row=element('div',undefined,dialog);row.className='sound-active';element('p',r.id+': '+view.sensors[r.sensor].label+' · '+r.value+' '+view.sensors[r.sensor].unit+(r.fresh?'':' · NO FRESH DATA')+(r.acknowledged?' · acknowledged':''),row);if(!r.acknowledged){const ack=element('button','Acknowledge',row);ack.onclick=async()=>{try{await request(fetch,'ack',{id:r.id,generation:String(r.generation)});await refresh();}catch(e){status.textContent=e.message;}};}}
 }
 async function refresh(){try{const next=await request(fetch);if(next.schemaVersion!==1||next.rules.length!==4||next.sensors.length!==9)throw Error('Invalid alert status');const changed=!view||view.revision!==next.revision;view=next;if(!dirty||changed){draft=JSON.parse(JSON.stringify(view));dirty=false;paint();}}catch(e){const s=document.getElementById('soundMessage');if(s)s.textContent=e.message;else dialog.textContent=e.message;}}
 button.onclick=async()=>{await refresh();dialog.showModal();clearInterval(timer);timer=setInterval(refresh,1500);};dialog.addEventListener('close',()=>{clearInterval(timer);timer=null;dirty=false;});
}
if(document.readyState==='loading')document.addEventListener('DOMContentLoaded',mount);else mount();
})(typeof globalThis!=='undefined'?globalThis:this);
