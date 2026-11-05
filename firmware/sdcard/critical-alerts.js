// One shared emergency presentation for Pi and mobile. No sensor history or ECU
// commands: the ESP32 evaluates a fixed, small alert set independently of views.
export function startCriticalAlerts(){
 const dialog=document.createElement('dialog');dialog.className='critical-dialog';
 dialog.setAttribute('aria-label','Critical vehicle warning');
 dialog.innerHTML='<div class="critical-content"><div class="critical-eyebrow">CRITICAL VEHICLE WARNING</div><h1>Stop safely</h1><div class="critical-readings"></div><p class="critical-connection" role="status"></p><button class="critical-ack" type="button">Acknowledge · stop pulse</button><p class="critical-footnote">Acknowledging keeps the warning visible until fresh readings confirm recovery.</p></div>';
 const strip=document.createElement('button');strip.type='button';strip.className='critical-strip';strip.hidden=true;
 strip.setAttribute('aria-label','Open active critical vehicle warnings');
 document.body.append(dialog,strip);
 let rules=[],receivedAt=0,lastUptime=0,online=false,ackError='',openRequested=false;
 let localAck=new Set();
 const key=r=>r.id+':'+r.generation;
 const known=r=>online&&r.fresh&&Number.isFinite(r.ageMs)&&r.ageMs+Date.now()-receivedAt<=24000;
 const el=selector=>dialog.querySelector(selector);
 function render(){
  const active=rules.filter(r=>r.active);
  localAck=new Set([...localAck].filter(k=>active.some(r=>key(r)===k)));
  const unacknowledged=active.some(r=>!r.acknowledged&&!localAck.has(key(r)));
  if(!active.length){if(dialog.open)dialog.close();strip.hidden=true;openRequested=false;return;}
  dialog.classList.toggle('critical-pulsing',unacknowledged);
  // A native modal reaches the browser's top layer, including above the
  // troubleshooting dialog. Outside the Pi's scaled viewport, it fits any screen.
  if(unacknowledged&&dialog.open&&!dialog.contains(document.elementFromPoint(16,16)))dialog.close();
  if((unacknowledged||openRequested)&&!dialog.open)dialog.showModal();
  if(!unacknowledged&&!openRequested&&dialog.open)dialog.close();
  el('.critical-readings').replaceChildren(...active.map(r=>{
   const box=document.createElement('section'),title=document.createElement('h2'),value=document.createElement('div'),action=document.createElement('p'),age=document.createElement('p');
   title.textContent=r.label;value.className='critical-value';const shown=window.T1NData.formatMeasurement(r.value,r.unit);value.textContent=Number.isFinite(r.value)?shown.value+' '+shown.unit:'Reading unavailable';
   action.textContent=r.action;age.className='critical-age';
   age.textContent=known(r)?'Fresh engine measurement':'Last critical reading · current condition unknown';
   box.append(title,value,action,age);return box;
  }));
  el('.critical-connection').textContent=[!online?'Scanner connection lost. The warning remains unconfirmed.':active.some(r=>!known(r))?'Live data is stale or unavailable. Recovery has not been confirmed.':'',ackError].filter(Boolean).join(' ');
  el('.critical-ack').textContent=unacknowledged?'Acknowledge · stop pulse':'Close · warning stays visible';
  strip.hidden=dialog.open;strip.textContent='⚠ '+active.map(r=>r.label).join(' · ')+(active.some(r=>!known(r))?' · condition unknown':' · critical');
 }
 async function acknowledge(){
  openRequested=false;ackError='';const pending=rules.filter(r=>r.active&&!r.acknowledged&&!localAck.has(key(r)));
  for(const r of pending)localAck.add(key(r));render();
  for(const r of pending){
   try{
    const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),8000);
    try{const response=await fetch('/api/alerts/ack',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams({id:r.id,generation:String(r.generation)}),signal:controller.signal});if(!response.ok)throw Error('Acknowledgment not saved');}
    finally{clearTimeout(timer);}
   }catch(error){ackError='Acknowledged on this display only; scanner acknowledgment failed.';}
  }
  render();
 }
 el('.critical-ack').addEventListener('click',acknowledge);
 dialog.addEventListener('cancel',event=>{event.preventDefault();acknowledge();});
 strip.addEventListener('click',()=>{openRequested=true;render();});
 async function poll(){
  const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),8000);
  try{
   const response=await fetch('/api/alerts',{cache:'no-store',signal:controller.signal});
   if(!response.ok)throw Error('Alerts unavailable');const result=await response.json();
   if(result.schemaVersion!==1||!Array.isArray(result.rules)||result.rules.length>3)throw Error('Invalid alert response');
   if(result.uptimeMs<lastUptime){localAck.clear();openRequested=false;}
   lastUptime=result.uptimeMs;rules=result.rules;receivedAt=Date.now();online=true;
  }catch(error){online=false;}
  finally{clearTimeout(timer);render();setTimeout(poll,3000);}
 }
 setInterval(render,1000);poll();
}
