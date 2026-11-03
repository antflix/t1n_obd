#ifndef T1N_USE_GZIP_PAGE
String scannerPage(){return R"HTML(<!doctype html><html><head><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover"><meta name="theme-color" content="#0d1117"><title>T1N Scanner</title><style>
body{margin:0;background:var(--bg);color:var(--text);font:15px var(--font-body)}.wrap{max-width:1120px;margin:auto;padding:14px 14px 90px}.top{display:flex;justify-content:space-between;gap:12px;align-items:center;padding:5px 0 14px}.brand{font-size:22px;font-weight:850}.sub{color:var(--muted);font-size:12px}.statusDot{width:10px;height:10px;border-radius:50%;display:inline-block;background:#64748b;margin-right:7px}.statusDot.ok{background:var(--green);box-shadow:0 0 12px color-mix(in srgb,var(--green) 50%,transparent)}.statusDot.bad{background:var(--red)}.statusDot.wait{background:var(--amber);box-shadow:0 0 12px color-mix(in srgb,var(--amber) 40%,transparent)}.nav{display:grid;grid-template-columns:repeat(5,1fr);gap:7px;background:var(--surface);border:1px solid var(--line);padding:6px;border-radius:14px;position:sticky;top:6px;z-index:10}.nav button{background:transparent;color:var(--muted);border:0;border-radius:10px;padding:10px 4px;font-weight:750}.nav button.on{background:var(--surface-selected);color:#fff}.view{display:none}.view.on{display:block}.hero{margin:12px 0;background:var(--panel);border:1px solid var(--line);border-radius:16px;padding:16px}.heroRow{display:flex;justify-content:space-between;gap:12px;align-items:flex-start}.moduleName{font-size:23px;font-weight:850}.badge{display:inline-flex;align-items:center;border:1px solid var(--line);border-radius:999px;padding:5px 9px;color:var(--text-secondary);font-size:12px}.actions{display:flex;gap:8px;flex-wrap:wrap;margin-top:14px}button{border:0;border-radius:10px;padding:10px 13px;background:var(--surface-raised);color:#fff;font-weight:800;cursor:pointer}.primary{background:var(--blue)!important}.cards{display:grid;grid-template-columns:repeat(auto-fit,minmax(165px,1fr));gap:9px;margin:10px 0}.metric{background:var(--panel);border:1px solid var(--line);border-radius:14px;padding:13px;min-height:116px}.metric{cursor:pointer;transition:border-color .15s,transform .15s}.metric:active{transform:scale(.99)}.metric.stale{opacity:.48}.metric.ok{border-color:var(--green)}.metric.warn{border-color:var(--amber)}.metric.bad{border-color:var(--red)}.metric .label{color:var(--text-secondary);font-size:12px;min-height:30px}.metric .value{font-size:27px;font-weight:850;line-height:1.15;margin-top:4px}.metricNumber,.metric .unit{display:inline-block;white-space:nowrap}.pairedCard{grid-column:span 2;min-width:0}.metric .unit{font-size:12px;color:var(--muted);margin-left:3px}.metric .imperial{font-size:12px;color:var(--text-secondary);margin-top:3px}.metric .expected{font-size:11px;color:var(--muted);line-height:1.35;margin-top:8px}.pairMetric{min-height:150px}.pairGrid{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1fr);gap:10px;margin-top:6px}.pairSide{background:var(--surface);border:1px solid var(--border);border-radius:10px;padding:9px}.pairTag{font-size:10px;letter-spacing:.08em;color:var(--muted);font-weight:850}.pairValue{font-size:22px;font-weight:850;line-height:1.15;margin-top:3px}.compare{font-size:12px;font-weight:750;margin-top:9px;color:var(--text-secondary)}.metric.ok .compare{color:var(--green)}.metric.warn .compare{color:var(--amber)}.metric.bad .compare{color:var(--red)}.metric.ok .expected{color:var(--green)}.metric.warn .expected{color:var(--amber)}.metric.bad .expected{color:var(--red)}.sectionTitle{font-size:17px;font-weight:850;margin:18px 2px 8px}.moduleGrid{display:grid;grid-template-columns:repeat(auto-fit,minmax(240px,1fr));gap:10px}.module{background:var(--panel);border:1px solid var(--line);border-radius:15px;padding:14px}.module.active{border-color:#3b82f6;box-shadow:inset 0 0 0 1px #3b82f633}.module h3{margin:0 0 5px}.pin{font-size:24px;font-weight:850;color:var(--accent)}.note{color:var(--muted);font-size:12px;line-height:1.45}.faultBox{white-space:pre-wrap;background:#050b12;border:1px solid var(--line);border-radius:13px;padding:13px;min-height:130px;font:13px ui-monospace,monospace;color:#dce9f7}.notice{border:1px solid #6b5229;background:#251d11;color:#ffd999;border-radius:12px;padding:10px 12px;margin:10px 0}.error{color:var(--red);font-size:13px;margin-top:8px}.footerLink{display:block;text-align:center;margin-top:22px;color:var(--accent);text-decoration:none}.tiny{font-size:11px;color:var(--muted)}.spinner{display:inline-block;width:14px;height:14px;border:2px solid #ffffff55;border-top-color:#fff;border-radius:50%;animation:spin .8s linear infinite;vertical-align:-2px;margin-right:6px}@keyframes spin{to{transform:rotate(360deg)}}.logBtns{display:flex;gap:8px;flex-wrap:wrap;margin:10px 0}@media(max-width:560px){.wrap{padding:10px 10px 80px}.nav{grid-template-columns:repeat(3,1fr)}.nav button{font-size:12px}.moduleName{font-size:20px}.metric .value{font-size:24px}}@media(max-width:380px){.pairedCard{grid-column:1/-1}}
 .trendBox{background:var(--panel);border:1px solid var(--border);border-radius:15px;padding:15px;margin:12px 0}.trendTitle{font-size:17px;font-weight:800}.trendBox{scroll-margin-top:105px}.historyLoading{min-height:160px;display:grid;align-content:center;gap:8px;padding:16px;border:1px dashed var(--line);border-radius:10px;margin-top:10px}.testResultGood{border-color:#248458;background:#0b231d}.testResultBad{border-color:#ac5158;background:#281518}.testResultWait{border-color:#997d38;background:#241f13}
.multiPicker{display:none;border:1px solid var(--line);background:var(--surface);border-radius:12px;padding:8px;margin-top:10px}.multiPicker.open{display:block}.multiPickerHeader{display:flex;align-items:center;justify-content:space-between;gap:8px;margin-bottom:8px}.multiPickerHeader button{min-height:44px}.multiOptions{max-height:235px;overflow:auto;overscroll-behavior:contain;display:grid;grid-template-columns:repeat(auto-fit,minmax(205px,1fr));gap:5px}.multiPicker input[type="search"]{width:100%;background:#081626;color:#fff;border:1px solid #36506d;padding:10px;border-radius:8px;margin-bottom:8px;font-size:16px}.multiOption{padding:7px;display:flex;align-items:center;gap:8px;font-size:12px;border-radius:7px}.multiOption:has(input:checked){background:var(--surface-selected)}.multiOption input{accent-color:var(--accent)}.multiLegend{display:flex;flex-wrap:wrap;gap:9px;margin:9px 0}.multiLegend span{font-size:12px;padding:5px 8px;background:#11253a;border-radius:8px}.multiControls{display:flex;gap:8px;flex-wrap:wrap;align-items:center}.multiControls label{font-size:13px;color:var(--text-secondary);display:flex;align-items:center;gap:4px}.multiControls input[type="checkbox"]{accent-color:var(--accent)}.multiHint{font-size:12px;color:var(--muted);margin-top:6px}

#trendPlot.t1n-chart-scroll{max-height:65vh}.metric .value,.pairValue{font-variant-numeric:tabular-nums}.nav button.on{color:var(--accent)}.primary{color:var(--on-accent)}
</style><link rel="stylesheet" href="/t1n-ui.css"></head><body><div class="wrap"><div class="top"><div><div class="brand">T1N Scanner</div><div class="sub">2003 Sprinter diagnostic scanner · <span id="fw">...</span></div></div><div class="badge"><span id="dot" class="statusDot"></span><span id="linkState">Disconnected</span></div></div>
<div class="nav"><button class="on" data-v="overview">Overview</button><button data-v="live">Live Data</button><button data-v="faults">Fault Codes</button><button data-v="modules">Modules</button><button data-v="logs">Logs</button></div>
<div id="faultAlerts" class="notice" hidden></div><section id="overview" class="view on"><div class="hero"><div class="heroRow"><div><div class="sub">ACTIVE MODULE</div><div id="moduleName" class="moduleName">Engine / CR2</div><div class="sub">Address <span id="addr">0x12</span> · OBD pin <b id="pin">7</b> · TLIN channel <b id="relay">K2</b> / RX GPIO <b id="relayGpio">37</b></div><div id="variantLine" class="sub" style="display:none">ECU variant <b id="variantId">--</b></div></div><span id="pollBadge" class="badge">Live data off</span></div><div id="err" class="error"></div><div id="sensorError" class="error"></div><div id="recordingHealth" class="note">Checking microSD recording…</div><div class="actions"><span class="note">Automatic monitoring connects and records without an open browser.</span><button onclick="showView('modules')">Choose Module</button></div></div><div class="sectionTitle">Key data</div><div id="keyCards" class="cards"></div><div class="note">Metric and imperial values are shown together where a useful conversion exists. Actual/target pairs share one card. Differences require fresh, time-aligned measurements; missing data never means healthy.</div></section>
<section id="live" class="view"><div class="sectionTitle">Live Data · <span id="liveModule">...</span></div><div class="note">Tap a measurement for saved microSD history, then add up to eight series. Live gauges use current ESP32 readings; charts and exports use saved records only.</div><div id="trend" class="trendBox" style="display:none"><div class="heroRow"><div><div id="trendTitle" class="trendTitle">History</div><div id="trendSubtitle" class="sub"></div></div><button onclick="closeTrend()">Close</button></div><div class="actions"><button id="multiPickerToggle" class="primary" aria-controls="multiPicker" aria-expanded="false" onclick="toggleMultiPicker()">+ Add metrics</button><button onclick="exportMultiCSV()">Export CSV</button><button onclick="exportMultiSVG()">Export SVG</button><button onclick="clearMultiMetrics()">Reset chart</button></div>
<div class="multiControls" style="margin-top:10px"><label><input id="multiPairTargets" type="checkbox" checked onchange="multiAutoTargets=this.checked;multiSelectionChanged()">Include target automatically</label></div>
<div id="multiPicker" class="multiPicker" aria-label="Add or remove measurements"><div class="multiPickerHeader"><span id="multiSelectionCount" class="note"></span><button id="multiPickerDone" class="primary" onclick="setMultiPicker(false,true)">Done</button></div><input id="multiSearch" type="search" placeholder="Find a measurement..." aria-label="Search chart measurements" oninput="renderMultiPicker()" onkeydown="if(event.key==='Escape')setMultiPicker(false,true)"><div id="multiOptions" class="multiOptions"></div></div>
<div class="actions" id="historyRanges">
<button onclick="setTrendRange('1h')">1 hour</button>
<button onclick="setTrendRange('24h')">24 hours</button>
<button onclick="setTrendRange('7d')">7 days</button>
<button onclick="setTrendRange('30d')">30 days</button>
<button onclick="setTrendRange('all')">All</button>
</div><div class="t1n-chart-tools"><button onclick="trendChart&&trendChart.zoomBy(.8)" aria-label="Zoom in">+</button><button onclick="trendChart&&trendChart.zoomBy(1.25)" aria-label="Zoom out">−</button><button onclick="trendChart&&trendChart.resetZoom()">Reset zoom</button></div><div id="trendPlot" class="t1n-chart-scroll" aria-live="polite" aria-label="Saved microSD history"></div><div id="trendLegend" class="note"></div><div class="note" id="trendFoot"></div><div class="note" id="historyStorage">Checking microSD storage…</div><button onclick="syncHistoryClock()">Set clock from this device</button></div><div id="allCards" class="cards"></div><div class="sectionTitle">ECU diagnostic groups / raw responses</div><div class="note">Raw frames are preserved for every captured group. Unlabelled bytes are displayed without guessing units or physical meaning. Frames below are captured by automatic monitoring.</div><div id="liveGroupCatalog" class="moduleGrid"></div></section>
<section id="faults" class="view"><div class="sectionTitle">Fault Codes · <span id="faultModule">...</span></div><div class="note">Verified fault scans are refreshed automatically. A failed scan is not an empty fault list.</div><div class="actions"><button id="clearFaults" onclick="clearEngineFaults()" disabled>Clear engine codes</button></div><p id="faultClearReason" class="note"></p><p id="faultActionMessage" class="note"></p><div id="faultText">Loading saved fault information…</div><div class="module" style="margin-top:12px"><b>Module code reference</b><div class="note">Reference catalog from microSD. Listed codes do not mean this module has been scanned.</div><div class="actions"><select id="faultFamily" aria-label="Reference module" onchange="loadFaultReference()"></select><input id="faultSearch" aria-label="Search reference" placeholder="Code or description" oninput="renderFaultReference()"></div><div id="faultReference" style="max-height:260px;overflow:auto"></div></div></section>
<section id="logs" class="view"><div class="sectionTitle">Diagnostic Activity Log</div><div class="note">Human-readable scanner events. Raw KWP traffic is still available in Advanced.</div><div class="logBtns"><button id="pauseLogBtn" onclick="toggleLog()">Pause</button><button onclick="copyLog()">Copy</button><button onclick="exportLog()">Export .txt</button><button onclick="clearActivityLog()">Clear</button></div><pre id="activityLog" class="faultBox" style="min-height:360px;max-height:65vh;overflow:auto">Loading...</pre></section><a class="footerLink" href="/advanced">Advanced tools, raw terminal, settings & firmware update →</a><div class="tiny" style="text-align:center;margin-top:8px">Diagnostics and recording run automatically.</div></div>
<script src="/t1n-data.js"></script>
<script src="/t1n-ui.js"></script>
<script>
const client=T1NData.createClient();
let S={moduleId:0,connected:0,polling:0},modulesCatalog=[],lastGroupUpdate=0,lastGroupModule=-1,items=[],logPaused=false,
selectedTrend=null,chartModule=0,multiPicked=[],multiAutoTargets=true,multiStored={},multiFetchedAt=0,multiFetchToken=0,
trendRange='1h',historyStorageChecked=0,snapshotReceivedMs=0,scannerOnline=false,sensorError='',refreshRunning=false,refreshTimer=null,
historyLoading=false,historyLoadedCount=0,historyError='',historyLoadPromise=null;
const metadataByModule={};
const $=x=>document.getElementById(x);document.querySelectorAll('.nav button').forEach(b=>b.onclick=()=>showView(b.dataset.v));function showView(v){document.querySelectorAll('.view').forEach(x=>x.classList.toggle('on',x.id===v));document.querySelectorAll('.nav button').forEach(x=>x.classList.toggle('on',x.dataset.v===v));}function esc(s){return String(s??'--').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));}function fmt(v,d){return Number(v).toFixed(d)}function imperial(x){if(!x||!x.valid)return'';let v=Number(x.value),u=x.unit||'';if(!Number.isFinite(v))return'';if(u==='°C')return fmt(v*9/5+32,1)+' °F';if(u==='km/h')return fmt(v*0.621371,1)+' mph';if(u==='km')return fmt(v*0.621371,0)+' mi';if(u==='bar')return fmt(v*14.5037738,x.id&&x.id.includes('lowFuel')?1:0)+' psi';if(u==='hPa'){if(x.id==='atmos')return fmt(v*0.0295299831,2)+' inHg';return fmt(v*0.0145037738,1)+' psi'}if(u==='mbar')return fmt(v*0.0145037738,1)+' psi';if(u==='Nm')return fmt(v*0.737562149,0)+' lb-ft';if(u==='mm')return fmt(v*0.0393700787,2)+' in';if(u==='kg/h')return fmt(v*2.20462262,1)+' lb/hr';if(u==='g/s')return fmt(v*7.93664144,1)+' lb/hr';if(u==='mg/stroke')return fmt(v*0.0154323584,3)+' gr/stroke';if(u==='mm³/stroke')return fmt(v*0.0000610237441,6)+' in³/stroke';return''}function primaryValue(x,cls='value'){let imp=imperial(x);return `<div class="${cls}"><span class="metricNumber">${esc(x&&x.valid?x.value:'--')}</span><span class="unit">${esc(x&&x.valid?x.unit:'')}</span></div>${imp?`<div class="imperial">${esc(imp)}</div>`:''}`}function card(x){let fresh=T1NData.sensorFresh(x,snapshotReceivedMs,Date.now()),st=fresh?(x.state||'neutral'):'neutral';return `<div class="metric ${fresh?'':'stale'} ${esc(st)}"><div class="label">${esc(x.label)}${fresh?'':' · '+(x.valid?'STALE':'UNAVAILABLE')}</div>${primaryValue(x)}<div class="expected">${esc(x.expected||'')}</div></div>`}const pairSpecs=T1NData.pairSpecs;let byId={};
const pairedTargets=new Set(Object.values(pairSpecs).map(s=>s.target));
function pairEval(a,t,s){
  if(!T1NData.sensorFresh(a,snapshotReceivedMs,Date.now())||!T1NData.sensorFresh(t,snapshotReceivedMs,Date.now()))
    return {state:'neutral',text:'Comparison unavailable: measurements missing or stale'};
  if(Math.abs(a.sampleMs-t.sampleMs)>2000)return {state:'neutral',text:'Live Δ unavailable · samples '+fmt(Math.abs(a.sampleMs-t.sampleMs)/1000,1)+' s apart. Saved charts remain available.'};
  if(s.mode==='gear')return {state:'neutral',text:a.value===t.value?'Actual matches target':'Actual gear differs from target'};
  const d=T1NData.pairDelta(a,t,{receivedMs:snapshotReceivedMs,nowMs:Date.now()});
  return {state:'neutral',text:d.valid?'Δ '+(d.value>=0?'+':'')+fmt(d.value,Math.abs(d.value)<10?2:0)+' '+d.unit:d.reason};
}
function pairCard(a,t,s){let ev=pairEval(a,t,s),stale=!T1NData.sensorFresh(a,snapshotReceivedMs,Date.now())||!T1NData.sensorFresh(t,snapshotReceivedMs,Date.now());return `<div class="metric pairMetric ${stale?'stale':''} ${ev.state}"><div class="label">${esc(s.title)}${stale?' · STALE / UNAVAILABLE':''}</div><div class="pairGrid"><div class="pairSide"><div class="pairTag">ACTUAL</div>${primaryValue(a,'pairValue')}</div><div class="pairSide"><div class="pairTag">${esc(s.targetLabel||'TARGET')}</div>${primaryValue(t,'pairValue')}</div></div><div class="compare">${esc(ev.text)}</div></div>`}function renderItems(xs){return xs.filter(x=>!pairedTargets.has(x.id)).map(x=>{let s=pairSpecs[x.id],t=s?byId[s.target]:null;return `<div data-metric-id="${esc(x.id)}" class="${s&&t?'pairedCard':''}">${s&&t?pairCard(x,t,s):card(x)}</div>`}).join('')}function keyItems(){let ids=S.moduleId===0?['rpm','speed','coolant','battery','lowFuel','boost','rail']:S.moduleId===2?['temp','gear','converterSlip','shiftCurrentActual','modCurrentActual','speed','battery']:S.moduleId===1?['wheelFL','wheelFR','wheelRL','wheelRR','voltage','brakeLamp']:S.moduleId===5?['kiFuel','kiOutside','kiDimmer','kiSpeed','kiSender']:S.moduleId===3?['g2164_b0','g2164_b1','g2164_b2']:[];return ids.map(id=>byId[id]).filter(Boolean)}function metadataFor(module){
  const all=new Map((T1NData.metricCatalog[module]||[]).map(x=>[x.id,x]));
  for(const x of metadataByModule[module]||[])all.set(x.id,x);
  return [...all.values()];
}
function closeTrend(){clearTrendChart();selectedTrend=null;multiPicked=[];multiStored={};multiFetchToken++;historyError='';historyLoading=false;$('trend').style.display='none';setMultiPicker(false);}
async function checkHistoryStorage(){
  historyStorageChecked=Date.now();
  try{
    const d=await client.historyStatus();
    const error=d.error||(!d.available?'microSD history unavailable':'');
    const text=error?'microSD history: '+error:'microSD history ready · '+(d.timeReady?'UTC clock valid':'UTC clock unavailable');
    $('historyStorage').textContent=text;
    $('recordingHealth').textContent=text+' · Recording policy: changes at least 10 seconds apart; unchanged-value heartbeat 30 minutes.';
  }catch(e){$('historyStorage').textContent='microSD history error: '+e.message;$('recordingHealth').textContent=$('historyStorage').textContent;}
}
async function syncHistoryClock(){
  $('historyStorage').textContent='Setting clock…';
  try{
    const r=await fetch('/api/history/clock',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams({epoch:Math.floor(Date.now()/1000)})});
    if(!r.ok)throw Error(await r.text());
    client.invalidateHistory();await checkHistoryStorage();if(selectedTrend)await loadMultiHistory(true);
  }catch(e){$('historyStorage').textContent='Clock synchronization failed: '+e.message;}
}
function updateTrendButtons(){
  $('historyRanges').querySelectorAll('button').forEach(b=>{
    const m=(b.getAttribute('onclick')||'').match(/'([^']+)'/);
    b.classList.toggle('primary',!!m&&m[1]===trendRange);
  });
}
function setTrendRange(range){
  if(!['1h','24h','7d','30d','all'].includes(range))return;
  trendRange=range;multiStored={};multiFetchedAt=0;multiFetchToken++;
  updateTrendButtons();loadMultiHistory();
}
function showTrend(id,module=S.moduleId){
  if(selectedTrend===id&&chartModule===Number(module)&&!historyError){
    $('trend').style.display='block';showView('live');$('trend').scrollIntoView({block:'start'});return;
  }
  chartModule=Number(module);
  if(!metadataFor(chartModule).some(x=>x.id===id))return;
  selectedTrend=id;multiPicked=[id];multiStored={};multiFetchToken++;
  setMultiPicker(false);$('multiSearch').value='';
  $('trend').style.display='block';showView('live');
  renderMultiPicker();checkHistoryStorage();setTrendRange('1h');
  $('trend').scrollIntoView({block:'start'});
}
let trendChart=null;
function clearTrendChart(){if(trendChart){trendChart.dispose();trendChart=null;}$('trendPlot').innerHTML='';}
function multiAvailable(){return metadataFor(chartModule).filter(x=>x.unit);}
function multiActiveIds(){
  const ids=[],available=new Set(metadataFor(chartModule).map(x=>x.id));
  for(const id of multiPicked){
    if(available.has(id)&&!ids.includes(id))ids.push(id);
    const target=pairSpecs[id]?.target;
    if(multiAutoTargets&&target&&available.has(target)&&!ids.includes(target))ids.push(target);
  }
  return ids;
}
function setMultiPicker(open,returnFocus=false){
  $('multiPicker').classList.toggle('open',open);
  $('multiPickerToggle').setAttribute('aria-expanded',String(open));
  $('multiPickerToggle').textContent=open?'Hide metrics':'+ Add metrics';
  if(open)renderMultiPicker();
  else{ $('multiSearch').blur();if(returnFocus)$('multiPickerToggle').focus(); }
}
function toggleMultiPicker(){setMultiPicker(!$('multiPicker').classList.contains('open'));}
function clearMultiMetrics(){multiPicked=selectedTrend?[selectedTrend]:[];multiSelectionChanged();}
function renderMultiPicker(){
  const q=($('multiSearch').value||'').trim().toLowerCase();
  const xs=multiAvailable().filter(x=>x.label.toLowerCase().includes(q)||x.id.toLowerCase().includes(q));
  $('multiSelectionCount').textContent=multiActiveIds().length+' of 8 chart series selected';
  $('multiOptions').innerHTML=xs.map(x=>'<label class="multiOption"><input type="checkbox" data-id="'+esc(x.id)+'" '+
    (multiPicked.includes(x.id)?'checked':'')+
    ' onchange="toggleMultiMetric(this.dataset.id,this.checked)"><span>'+esc(x.label)+
    (x.unit?' ('+esc(x.unit)+')':'')+'</span></label>').join('')||'<div class="note">No matching numeric measurements</div>';
}
function toggleMultiMetric(id,enabled){
  if(enabled&&!multiPicked.includes(id)){
    const prev=multiPicked.slice();multiPicked.push(id);
    if(multiActiveIds().length>8){multiPicked=prev;alert('Select up to eight series including targets.');return;}
  }else if(!enabled){multiPicked=multiPicked.filter(x=>x!==id);if(selectedTrend===id)selectedTrend=multiPicked[0]||null;}
  if(!multiPicked.length){closeTrend();return;}
  multiSelectionChanged();
}
function multiSelectionChanged(){
  if(multiActiveIds().length>8){$('multiPairTargets').checked=false;multiAutoTargets=false;alert('Automatic targets exceed eight series; target overlay disabled.');}
  multiStored={};multiFetchedAt=0;multiFetchToken++;renderMultiPicker();loadMultiHistory();
}
function multiData(){
  const meta=new Map(metadataFor(chartModule).map(x=>[x.id,x]));
  return multiActiveIds().map(id=>({module:chartModule,id,label:meta.get(id)?.label||id,unit:meta.get(id)?.unit||'',
    points:multiStored[id]?.points||[]}));
}
function drawTrend(){
  if(!selectedTrend)return;
  const series=multiData(),moduleName=modulesCatalog.find(x=>Number(x.id)===chartModule)?.name||'Module '+chartModule;
  $('trendTitle').textContent=moduleName+' · Saved history';
  $('trendSubtitle').textContent=trendRange+' · microSD records only';
  $('trendLegend').textContent=series.map(s=>s.label+(s.unit?' ('+s.unit+')':'')).join(' · ');
  $('trendPlot').setAttribute('aria-busy',String(historyLoading));
  if(historyError){clearTrendChart();$('trendFoot').textContent='History unavailable: '+historyError;return;}
  if(historyLoading){
    clearTrendChart();$('trendPlot').innerHTML='<div class="historyLoading" role="status"><b>Loading saved microSD measurements…</b><span class="note">'+historyLoadedCount+' of '+series.length+' series read. This can take several seconds; the chart appears automatically.</span></div>';
    $('trendFoot').textContent='Live comparison timing does not affect saved charts.';return;
  }
  if(!series.some(s=>s.points.length)){clearTrendChart();$('trendPlot').innerHTML='<div class="historyLoading" role="status">No saved microSD measurements for this selection.</div>';$('trendFoot').textContent='0 saved records · Choose another measurement or time range.';return;}
  if(!window.T1NCharts){clearTrendChart();$('trendFoot').textContent='Chart library unavailable. Check the matching microSD dashboard files; live readings remain available.';return;}
  if(!trendChart){$('trendPlot').innerHTML='<div id="trendCanvas"></div>';trendChart=window.T1NCharts.create($('trendCanvas'),{panelHeight:260});}
  trendChart.setSeries(series);
  const count=series.reduce((n,s)=>n+s.points.length,0),truncated=Object.values(multiStored).some(x=>x.truncated);
  $('trendFoot').textContent=count+' saved records'+(truncated?' · Response limited to newest records; choose a shorter range for detail.':'')+
    ' · Changes recorded at least 10 seconds apart; unchanged values every 30 minutes. Shading shows saved minimum/maximum; gaps remain gaps.';
}
async function loadMultiHistory(force=false){
  if(!selectedTrend)return;
  const ids=multiActiveIds(),module=chartModule,range=trendRange,token=++multiFetchToken;
  historyLoading=true;historyLoadedCount=0;historyError='';multiStored={};multiFetchedAt=Date.now();drawTrend();
  const loading=(async()=>{
    try{
      const loaded={};
      for(const id of ids){
        if(token!==multiFetchToken)return;
        loaded[id]=await client.history({module,id,range,force});
        if(token===multiFetchToken){historyLoadedCount++;drawTrend();}
      }
      if(token!==multiFetchToken)return;
      multiStored=loaded;historyLoading=false;drawTrend();
    }catch(e){
      if(token!==multiFetchToken)return;
      multiStored={};historyLoading=false;historyError=e.message;drawTrend();
    }
  })();
  historyLoadPromise=loading;await loading;
}
function multiDownload(name,body,mime){
  const blob=new Blob([body],{type:mime}),url=URL.createObjectURL(blob),a=document.createElement('a');
  a.href=url;a.download=name;document.body.appendChild(a);a.click();a.remove();setTimeout(()=>URL.revokeObjectURL(url),10000);
}
function multiFilename(ext){return 't1n_module'+chartModule+'_history_'+trendRange+'.'+ext;}
function exportMultiCSV(){
  if(historyLoading||historyError||!multiData().some(s=>s.points.length)){alert('No available saved records to export.');return;}
  multiDownload(multiFilename('csv'),T1NData.exportCsv(multiData()),'text/csv;charset=utf-8');
}
function exportMultiSVG(){
  if(!trendChart){alert('Chart library unavailable.');return;}
  if(historyLoading||historyError||!multiData().some(s=>s.points.length)){alert('No available saved records to export.');return;}
  multiDownload(multiFilename('svg'),trendChart.renderToSVGString(),'image/svg+xml;charset=utf-8');
}
window.addEventListener('resize',()=>trendChart&&trendChart.resize());
document.addEventListener('click',e=>{let box=e.target.closest('[data-metric-id]');if(box&&box.closest('#live'))showTrend(box.dataset.metricId);});
function render(){
  byId=Object.fromEntries(items.map(x=>[x.id,x]));
  $('keyCards').innerHTML=renderItems(keyItems());$('allCards').innerHTML=renderItems(items);
  $('moduleName').textContent=S.module||'Unknown module';$('liveModule').textContent=S.module||'Unknown module';
  $('faultModule').textContent=S.module||'Unknown module';$('addr').textContent=S.address||'--';
  $('pin').textContent=S.obdPin||'--';$('relay').textContent=S.relay?'K'+S.relay:'--';
  $('relayGpio').textContent=S.relayGpio===255?'--':S.relayGpio;
  const variant=(S.moduleId===2||S.moduleId===1)&&S.variant;
  $('variantLine').style.display=variant?'block':'none';$('variantId').textContent=variant||'--';
  $('fw').textContent='Firmware '+(S.firmware||'unknown');
  const state=String(S.status||''),pending=(!S.connected&&(state.startsWith('CONNECTING')||state.startsWith('CONNECT QUEUED')||state.startsWith('AUTO RECONNECT')));
  $('linkState').textContent=scannerOnline?'Scanner online':'Scanner offline';
  $('dot').className='statusDot '+(scannerOnline?'ok':'bad');
  $('pollBadge').textContent=scannerOnline?'ECU '+(pending?'connecting':S.connected?'connected':'disconnected')+' · '+(S.polling?'polling enabled':'polling off'):'ECU status unavailable';
  $('err').textContent=scannerOnline?S.error||'':'';$('sensorError').textContent=sensorError;

  document.querySelectorAll('[data-module-id]').forEach(x=>x.classList.toggle('active',Number(x.dataset.moduleId)===S.moduleId));

}
let referenceCatalog=null;
let faultData=null,faultsAt=0;const openFaults=new Set();
function renderFaults(data){
 faultData=data;
 $('clearFaults').disabled=!data.clear?.available;
 $('faultClearReason').textContent=data.clear?.reason||'Engine only. Clearing requires confirmation.';
 const notices=data.notifications||[];$('faultAlerts').hidden=!notices.length;
 $('faultAlerts').innerHTML=notices.map(n=>'<button onclick="openFault('+n.module+','+n.fault.rawCode+','+n.id+')">New fault: '+esc(n.fault.code)+' · '+esc(n.fault.description)+'</button>').join('');
 const codes=data.modules.flatMap(m=>m.codes.map(f=>({...f,module:m.module,scanEpoch:m.lastScanEpoch})));
 $('faultText').innerHTML='<a class="footerLink" href="/api/sd/file?name=troubleshoot.html.gz&library=1">Browse troubleshooting library →</a>'+codes.map(f=>{const key=f.module+':'+f.rawCode;return '<details class="module" data-fault-key="'+key+'" '+(openFaults.has(key)?'open':'')+' ontoggle="faultOpened(this,'+f.notificationId+')"><summary><b>'+esc(f.code)+'</b> · '+esc(['Engine / CR2','ABS','Transmission / EGS'][f.module]||'Module '+f.module)+(f.notificationId?' <span class="badge">NEW</span>':'')+'<p>'+esc(f.description)+'</p></summary><p>'+f.subFaultDescriptions.map(esc).join('<br>')+'</p>'+(f.referenceNotes||[]).map(note=>'<p class=note>'+esc(note)+'</p>').join('')+(f.catalogError?'<p class="error">Catalog unavailable: '+esc(f.catalogError)+'</p>':'')+'<details><summary>Technical details</summary><p>'+esc(T1NData.subFaultLabel(f))+'</p><p>Raw status '+esc(f.rawStatus)+'</p></details><div class="tiny">Last successful scan '+(f.scanEpoch?esc(new Date(f.scanEpoch*1000).toISOString()):'UTC unknown')+'</div><a class="footerLink" style="text-align:left" href="/api/sd/file?name=troubleshoot.html.gz&module='+f.module+'&code='+encodeURIComponent(f.code)+'">Troubleshoot →</a></details>';}).join('')+(!codes.length?'<p>No codes reported in the available scans.</p>':'')+data.modules.map(m=>'<p class="note">'+esc(['Engine / CR2','ABS','Transmission / EGS'][m.module]||'Module '+m.module)+' · '+(m.baseline?'Last successful scan: '+(m.lastScanEpoch?esc(new Date(m.lastScanEpoch*1000).toISOString()):'UTC unknown'):'Not scanned successfully; fault status unknown')+'</p>').join('')+(!S.connected?'<p class="note">ECU disconnected. Showing last successful scans, not a fresh fault check.</p>':'')+(data.notificationError?'<p class="error">'+esc(data.notificationError)+'</p>':'');
}
async function ackFault(id){
 if(!id)return;
 try{await client.acknowledgeFault(id);renderFaults(await client.faults());}
 catch(error){$('faultActionMessage').textContent='Could not mark fault as read: '+error.message;}
}
function faultOpened(el,id){const key=el.dataset.faultKey;if(el.open){openFaults.add(key);ackFault(id);}else if(el.isConnected)openFaults.delete(key);}
function openFault(module,raw,id){showView('faults');openFaults.add(module+':'+raw);if(faultData)renderFaults(faultData);ackFault(id);}
async function clearEngineFaults(){
 if(!confirm('Clear engine fault memory? Park the van, stop the engine and leave ignition ON. Diagnostic evidence will be erased. Codes may return. Other modules will not be cleared.'))return;
 $('clearFaults').disabled=true;
 try{const result=await client.clearEngineFaults();$('faultActionMessage').textContent=result.message;renderFaults(await client.faults());}
 catch(error){$('faultActionMessage').textContent=error.message;}
}

function renderFaultReference(){
  if(!referenceCatalog)return;
  const q=$('faultSearch').value.trim().toUpperCase(),rows=referenceCatalog.records.filter(r=>(r.code+' '+r.label+' '+r.meaning).toUpperCase().includes(q));
  $('faultReference').innerHTML=rows.slice(0,50).map(r=>'<div style="padding:7px 0;border-bottom:1px solid var(--line)"><b>'+esc(r.code)+(r.subFault===null?'':' / '+r.subFault)+'</b> · '+esc(r.label)+'<div class="note">'+esc(r.definitionMeaning||r.meaning)+'</div></div>').join('')+(rows.length>50?'<p>Showing 50 matches. Refine your search.</p>':!rows.length?'<p>No matching reference.</p>':'');
}
async function loadFaultReference(){
  const family=$('faultFamily').value;referenceCatalog=null;$('faultReference').textContent='Loading module reference…';
  try{const result=await client.faultCatalog(family);if($('faultFamily').value!==family)return;referenceCatalog=result;renderFaultReference();}
  catch(error){$('faultReference').textContent='Reference unavailable: '+error.message;}
}
$('faultFamily').innerHTML=T1NData.catalogFamilies.map(f=>'<option value="'+f+'">'+f.toUpperCase()+'</option>').join('');
loadFaultReference();
async function refresh(){
  if(refreshRunning)return;
  refreshRunning=true;clearTimeout(refreshTimer);
  try{
    const snapshot=await client.snapshot();
    S=snapshot.status;scannerOnline=true;sensorError=snapshot.sensorsError||'';snapshotReceivedMs=snapshot.receivedMs;
    items=snapshot.sensors.items;
    const metadata=new Map((metadataByModule[S.moduleId]||[]).map(x=>[x.id,x]));
    for(const x of items)metadata.set(x.id,{module:S.moduleId,id:x.id,label:x.label,unit:x.unit});
    metadataByModule[S.moduleId]=[...metadata.values()];
    render();
    if(!modulesCatalog.length)await fetchModulesCatalog();
    if($('live').classList.contains('on'))await renderGroupCatalog();
    if(selectedTrend&&!historyLoading&&Date.now()-multiFetchedAt>60000)loadMultiHistory(true);
    if(Date.now()-historyStorageChecked>15000)await checkHistoryStorage();
    if($('logs').classList.contains('on'))await refreshLog();
    if(!faultsAt||Date.now()-faultsAt>20000){
      faultsAt=Date.now();
      try{renderFaults(await client.faults());}
      catch(e){$('faultText').textContent='Fault results unavailable: '+e.message;}
    }

  }catch(e){
    scannerOnline=false;items=[];byId={};render();
    $('linkState').textContent='Scanner offline';$('dot').className='statusDot bad';
    $('sensorError').textContent='Scanner connection error: '+e.message;
    $('pollBadge').textContent='ECU status unavailable';
    if(selectedTrend){multiStored={};historyError='Scanner unreachable';historyLoading=false;multiFetchToken++;multiFetchedAt=0;drawTrend();}
    client.invalidateHistory();
  }finally{refreshRunning=false;refreshTimer=setTimeout(refresh,3000);}
}
async function post(u,b){let o={method:'POST'};if(b){o.headers={'Content-Type':'application/x-www-form-urlencoded'};o.body=new URLSearchParams(b)}let r=await fetch(u,o),t=await r.text();if(!r.ok)alert(t);setTimeout(refresh,200);return r.ok;}
async function fetchModulesCatalog(){
 try{const d=await client.request('/api/modules');modulesCatalog=d.modules||[];renderModuleCatalog();}catch(e){}
}
function renderModuleCatalog(){
 const box=$('moduleCatalog');if(!box)return;
 box.innerHTML=modulesCatalog.map(m=>`<div class="module ${Number(m.id)===S.moduleId?'active':''}" data-module-id="${Number(m.id)}">
 <h3>${esc(m.name)}</h3><div class="pin">OBD pin ${esc(m.obdPin)} · chip ${esc(m.channel)} · ${esc(m.address)}</div>
 <div class="note">${esc(m.liveCapability)} · ${m.pollable?'live data supported':'status only'}</div>
 <div class="actions"><button onclick="selectModule(${Number(m.id)})">View saved history</button></div></div>`).join('');
}
async function renderGroupCatalog(force=false){
 if(!force&&Date.now()-lastGroupUpdate<3500&&lastGroupModule===S.moduleId)return;
 lastGroupModule=S.moduleId;lastGroupUpdate=Date.now();
 const b=$('liveGroupCatalog');if(!b)return;
 try{
  const d=await client.request('/api/module/groups');
  if(lastGroupModule!==S.moduleId)return;
  const groups=d.groups||[];
  b.innerHTML=groups.length?groups.map(g=>`<div class="module">
   <h3>${esc(g.label||g.id)}</h3><div class="pin">${esc(g.id)}</div>
   <div class="note">${g.unsupported?'Unsupported by this ECU · ':''}${esc(g.problem||'')}
   ${g.lastMs?' · received on device':' · not yet read'}</div>
   <pre style="white-space:pre-wrap;word-break:break-word;font-size:12px">${esc(g.raw||'No response captured yet')}</pre>
</div>`).join(''):
    '<div class="note">This module has no additional validated raw live-data groups yet.</div>';
 }catch(e){b.innerHTML='<div class="note">Unable to read group catalog</div>';}
}
function selectModule(id){const metrics=metadataFor(id).filter(x=>x.unit);if(metrics.length){showTrend(metrics[0].id,id);}else{closeTrend();showView('live');$('trend').style.display='block';$('trendTitle').textContent='Module '+id+' · Saved history';$('trendPlot').innerHTML='';$('trendFoot').textContent='No verified measurement definitions are available for this module.';}}async function refreshLog(){if(logPaused)return;let sel=window.getSelection&&window.getSelection().toString();if(sel)return;try{$('activityLog').textContent=await(await fetch('/api/activity-log',{cache:'no-store'})).text()}catch(e){}}function toggleLog(){logPaused=!logPaused;$('pauseLogBtn').textContent=logPaused?'Resume':'Pause';if(!logPaused)refreshLog()}async function copyLog(){try{await navigator.clipboard.writeText($('activityLog').textContent)}catch(e){alert('Copy failed. Pause the log and select the text manually.')}}function exportLog(){window.location='/api/activity-log.txt'}async function clearActivityLog(){await post('/api/activity-log/clear');$('activityLog').textContent='';}refresh();</script></body></html>)HTML";}
#endif // T1N_USE_GZIP_PAGE
