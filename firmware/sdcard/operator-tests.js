/* Shared Tests surface. GETs never run tests; all outputs need explicit actions. */
window.createOperatorTests=function(root){
 const escape=x=>String(x??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
 let catalog=[],selected=null,status={},owner=0,visible=true,inFlight=false,filter='',renderKey='',notice='';
 const call=async(path,options={})=>{const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),9000);try{const res=await fetch(path,{cache:'no-store',...options,signal:controller.signal});const data=await res.json();return {ok:res.ok,data};}finally{clearTimeout(timer);}};
 root.classList.add('operator-tests');
 root.innerHTML='<div class="ot-toolbar"><h2>Tests</h2><input type="search" aria-label="Find a test" placeholder="Find a test or module"></div><p class="ot-notice" role="status"></p><div class="ot-current"></div><div class="ot-list"></div><div class="ot-detail" hidden></div>';
 const list=root.querySelector('.ot-list'),detail=root.querySelector('.ot-detail'),note=root.querySelector('.ot-notice'),current=root.querySelector('.ot-current');
 const currentId=()=>Number.isInteger(status.id)&&status.id>0?status.id:0;
 const hasCurrent=()=>!!(status.id||status.pending||status.active||status.state&&status.state!=='idle');
 const needsAttention=()=>!!(status.pending||status.active||status.state==='stop unconfirmed');
 function select(id){selected=id;notice='';renderKey='';detail.innerHTML='';detail.scrollTop=0;}
 function renderList(){
  const groups=new Map();for(const t of catalog.filter(t=>t.enabled&&(t.title+' '+t.module+' '+t.id).toLowerCase().includes(filter.trim().toLowerCase()))){if(!groups.has(t.module))groups.set(t.module,[]);groups.get(t.module).push(t);}
  list.innerHTML=[...groups].map(([module,tests])=>`<section><h3>${escape(module)}</h3><div class="ot-cards">${tests.map(t=>`<button class="ot-card" data-guide="${t.id}"><span class="ot-number">${t.id}</span><span><strong>${escape(t.title)}</strong><small>${escape(t.kind)} · Setup required</small></span><span aria-hidden="true">›</span></button>`).join('')}</div></section>`).join('')||'<p class="ot-empty" role="status">No runnable tests match. Try another test name or module.</p>';
 }
 function draw(){
  if(selected!==null&&!catalog.some(t=>t.id===selected&&t.enabled)&&(!hasCurrent()||currentId()!==selected)){
   selected=null;renderKey='';detail.innerHTML='';
  }
  note.textContent=notice||(needsAttention()?'A test owns diagnostics. Stop or complete physical recovery before starting another test.':'Choose a test. Opening a guide sends no diagnostic commands.');
  // Browse uses enabled entries only. Current job/result access never uses that
  // filter: a retained or newer firmware job can have a disabled or unknown ID.
  const same=hasCurrent()&&currentId()===selected;
  current.hidden=!hasCurrent()||same;
  current.innerHTML=current.hidden?'':`<p>${escape(status.state)} · ${escape(status.message)}<br><button data-current>${needsAttention()?'View current test / Stop &amp; recovery':'View last test result'}</button></p>`;
  list.hidden=selected!==null;root.querySelector('.ot-toolbar').hidden=selected!==null;detail.hidden=selected===null;
  const known=catalog.find(t=>t.id===selected);
  const t=known||(same?{id:currentId(),enabled:false,title:currentId()?'Test #'+currentId():'Current diagnostic job',module:'Current job',kind:'Status / recovery',
   reason:'This job is not in the matching browser catalog. Reconnect with matching UI assets; do not start another test while recovery is pending.',
   setup:'Check the current output and the status below.',run:'No new test is available from this status view.',watch:'Verify the physical output and normal controls.',
   stop:'Use Stop or the explicit physical-recovery confirmation below when available.',implication:'Keep the job and reply evidence. A command reply does not prove physical recovery.',evidence:''}:null);
  if(!t)return;
  const s=same?status:{},active=!!s.active,uncertain=s.state==='stop unconfirmed',locked=needsAttention();
  const key=JSON.stringify([selected,s,locked,inFlight,notice]);if(key===renderKey)return;renderKey=key;
  const checked=detail.querySelector('[data-setup]')?.checked||false;
  const actions=`  <div class="ot-actions">
  ${t.enabled&&!locked?`<button data-action="start" class="ot-primary" ${inFlight?'disabled':''}>${same?'Run again':'Run Test'}</button>`:''}
  ${same&&(s.pending||active||uncertain)?`<button data-action="stop" class="ot-stop" ${inFlight?'disabled':''}>${uncertain?'Retry Stop':t.kind==='Read only'?'Stop read / Back':'Stop Test'}</button>`:''}
  ${same&&t.enabled&&s.state==='ready'?`<button data-action="next" class="ot-primary" ${inFlight||selected===28&&!s.fresh?'disabled':''}>${selected===28?'Turn lamps ON':'Second LCD pattern'}</button>`:''}
  ${same&&uncertain?'<label class="ot-check ot-recovery"><input type="checkbox" data-normal> I checked: '+(selected===10?'needles returned to normal key-on readings.':selected===1?'blower is off and the normal knob works.':selected===3?'normal fresh-air and recirc controls work.':selected===28?'reversing lamps are off.':known?'normal instrument readings and indications are restored.':'the physical output is off and normal controls work.')+'</label><button data-action="recover" class="ot-recovery-button">Confirm physical recovery &amp; resume</button>':''}
  </div>`;
  detail.innerHTML=`<button data-back class="ot-back">‹ All tests</button><div class="ot-heading"><span>${escape(t.module)} / #${t.id} / ${escape(t.kind)}</span><h2>${escape(t.title)}</h2></div>${actions}
  ${!t.enabled?`<p class="ot-blocked"><strong>Unavailable</strong><br>${escape(t.reason)}</p>`:''}
  <section><h3>Before you start</h3><p>${escape(t.setup)}</p>${t.enabled&&!locked?`<label class="ot-check"><input type="checkbox" data-setup ${checked?'checked':''}> Setup complete; this is the fitted module and equipment.</label>`:''}</section>
  <section><h3>Run &amp; observe</h3><p>${escape(t.run)}</p><p>${escape(t.watch)}</p><p class="ot-muted">${escape(t.stop)}</p></section>
  <section class="ot-result" aria-live="polite"><h3>Result / what it means</h3><strong class="ot-state">${escape(s.state||'Not started')}</strong><p>${escape(s.message||'No command has been sent.')}</p>
  ${same?`<dl><dt>Command</dt><dd>${escape(s.command)}</dd><dt>Cleanup</dt><dd>${escape(s.cleanup)}</dd><dt>Physical observation</dt><dd>${s.observation===1?'Observed (your input)':s.observation===2?'Not observed (your input)':'Not checked'}</dd></dl>`:''}
  ${s.hasSample?`<p class="ot-reading ${s.fresh?'':'ot-stale'}">${s.fresh?'Fresh':'STALE / last reply'} · Supply ${Number(s.sample.supplyV).toFixed(2)} V · Raw selector ${s.sample.selectorRaw}<br>Actual-values lamp bit: ${s.sample.actualLamp?'set':'clear'} · Guided command bit: ${s.sample.guidedLampCommand?'set':'clear'}<br>Plus: ${s.sample.plus?'set':'clear'} · Minus: ${s.sample.minus?'set':'clear'}. Bits are module readouts, not proof the lamps lit.</p>`:''}
  ${same&&!active&&t.kind==='Output test'?`<p>Did you observe the requested output?</p><div class="ot-observations">${[[1,'Yes'],[2,'No'],[0,'Not checked']].map(([value,label])=>`<button data-observe="${value}" aria-pressed="${s.observation===value}">${label}</button>`).join('')}</div>`:''}
  <p>${escape(s.observation===1?'You observed the output. Confirm normal operation after the test. This does not verify calibration or the whole system.':t.implication)}</p><p class="ot-muted">${escape(t.evidence)}</p>
  ${same?`<details><summary>Request evidence</summary><p>Start / read reply</p><code>${escape(s.startReply||'No confirmed reply')}</code><p>Stop / cleanup reply</p><code>${escape(s.stopReply||'No confirmed reply')}</code></details>`:''}</section>
`;
 }
 async function action(action,observation=0){
  if(inFlight)return;
  const setup=detail.querySelector('[data-setup]')?.checked,normal=detail.querySelector('[data-normal]')?.checked;
  if(action==='start'&&!setup){notice='Complete Before you start and check the setup confirmation.';note.textContent=notice;return;}
  if(action==='recover'&&!normal){notice='Check normal physical operation, then check the recovery confirmation.';note.textContent=notice;return;}
  const body=new URLSearchParams({action,id:selected,job:status.job||0,confirmed:setup||normal?'yes':'no',observation});
  inFlight=true;notice='Sending one request…';draw();
  try{const r=await call('/api/tests/action',{method:'POST',body});status=r.data;if(r.ok&&action==='start')owner=status.job;notice=r.ok?'':status.error||status.message||'Action declined. Check the active test and setup.';}
  catch(e){notice='Connection interrupted. The command may have reached the scanner. Recheck status; do not repeat Start. Firmware still attempts bounded cleanup.';}
  finally{inFlight=false;renderKey='';draw();}
 }
 function cancelOnLeave(){if(owner&&status.pending&&owner===status.job&&status.active){navigator.sendBeacon('/api/tests/action',new URLSearchParams({action:'cancel',job:owner}));owner=0;}}
 root.addEventListener('input',e=>{if(e.target.type==='search'){filter=e.target.value;renderList();}});
 root.addEventListener('click',e=>{const el=e.target.closest('button');if(!el)return;
  if(el.dataset.guide){const id=Number(el.dataset.guide);if(!catalog.some(t=>t.id===id&&t.enabled))return;select(needsAttention()?currentId():id);draw();}
  else if(el.hasAttribute('data-current')){if(hasCurrent()){select(currentId());draw();}}
  else if(el.hasAttribute('data-back')){if(status.pending&&currentId()===selected){notice='Stop Test first. If Stop is unconfirmed, retry or explicitly confirm normal physical operation.';draw();return;}selected=null;draw();}
  else if(el.dataset.action)action(el.dataset.action);
  else if(el.dataset.observe!==undefined)action('observe',Number(el.dataset.observe));
 });
 async function refresh(){if(!visible||inFlight)return;try{const r=await call('/api/tests/status');if(!r.ok)throw Error();status=r.data;if(needsAttention()&&selected!==currentId())select(currentId());draw();}catch(e){notice='Scanner status unavailable. Stop may be unconfirmed; reconnect and verify the physical output.';note.textContent=notice;}}
 const ready=call('/operator-tests.json').then(r=>{if(!r.ok||!Array.isArray(r.data.tests))throw Error();catalog=r.data.tests;}).catch(()=>{notice='Test catalog unavailable. Reload the matching firmware/UI assets.';}).then(()=>{renderList();draw();return refresh();});
 const timer=setInterval(refresh,1000);window.addEventListener('pagehide',cancelOnLeave);
 return {ready,setVisible(value){if(!value)cancelOnLeave();visible=value;if(value)refresh();},destroy(){cancelOnLeave();clearInterval(timer);window.removeEventListener('pagehide',cancelOnLeave);}};
};
