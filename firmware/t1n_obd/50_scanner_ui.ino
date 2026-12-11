#ifndef T1N_USE_GZIP_PAGE
String scannerPage(){return R"HTML(<!doctype html><html><head><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover"><meta name="theme-color" content="#0d1117"><title>T1N Scanner</title><style>
body{margin:0;background:var(--bg);color:var(--text);font:15px var(--font-body)}
.wrap{max-width:1120px;margin:auto;padding:14px 14px 90px}.top{display:flex;justify-content:space-between;gap:12px;align-items:center;padding:5px 0 14px}.brand{font-size:22px;font-weight:850}.sub{color:var(--muted);font-size:12px}
.statusDot{width:10px;height:10px;border-radius:50%;display:inline-block;background:var(--muted);margin-right:7px}.statusDot.ok{background:var(--green)}.statusDot.bad{background:var(--red)}
.nav{display:grid;grid-template-columns:repeat(4,1fr);gap:7px;background:var(--surface);border:1px solid var(--line);padding:6px;border-radius:14px;position:sticky;top:6px;z-index:10}.nav button{background:transparent;color:var(--muted);border:0;border-radius:10px;padding:12px 4px;font-weight:750}.nav button.on{background:var(--surface-selected);color:var(--accent)}.view{display:none}.view.on{display:block}
.hero{margin:12px 0;background:var(--panel);border:1px solid var(--line);border-radius:16px}.heroRow{display:flex;justify-content:space-between;gap:12px}.badge{display:inline-flex;align-items:center;border:1px solid var(--line);border-radius:999px;padding:5px 9px;color:var(--text-secondary);font-size:12px}.actions{display:flex;gap:8px;flex-wrap:wrap;margin-top:14px}
button{border:0;border-radius:10px;padding:10px 13px;background:var(--surface-raised);color:var(--text);font-weight:750;cursor:pointer}.primary{background:var(--accent)!important;color:var(--on-accent)}
.cards{display:grid;gap:8px;margin:10px 0}.metric{background:var(--panel);border:1px solid var(--line);border-radius:12px;cursor:pointer}.metric.ok{border-color:var(--green)}.metric.warn{border-color:var(--amber)}.metric.bad{border-color:var(--red)}.metric .label{color:var(--text-secondary)}.metric .value,.pairValue{font-variant-numeric:tabular-nums;font-weight:800;line-height:1.15}.metricNumber,.metric .unit{display:inline-block;white-space:nowrap}.metric .unit{font-size:11px;color:var(--muted);margin-left:3px}.metric .expected{color:var(--muted);line-height:1.35}.metric.ok .expected{color:var(--green)}.metric.warn .expected{color:var(--amber)}.metric.bad .expected{color:var(--red)}
.pairGrid{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1fr);margin-top:8px}.pairSide{background:var(--surface);border:1px solid var(--line);border-radius:8px}.pairTag{letter-spacing:.08em;color:var(--muted);font-weight:750}.pairValue{margin-top:4px}.compare{margin-top:9px;color:var(--text-secondary)}.pairedCard{min-width:0}
.sectionTitle{font-size:17px;font-weight:850;margin:18px 2px 8px}.moduleGrid{display:grid;grid-template-columns:repeat(auto-fit,minmax(240px,1fr));gap:10px}.module{background:var(--panel);border:1px solid var(--line);border-radius:14px;padding:14px}.module h3{margin:0 0 5px}.pin{font-size:20px;font-weight:800;color:var(--accent)}.note{color:var(--muted);font-size:12px;line-height:1.5}.faultBox{white-space:pre-wrap;background:var(--surface);border:1px solid var(--line);border-radius:13px;padding:13px;font:13px var(--font-mono);color:var(--text-secondary)}.notice{border:1px solid var(--amber);background:var(--surface);color:var(--amber);border-radius:12px;padding:10px 12px;margin:10px 0}.error{color:var(--red);font-size:13px;margin-top:8px}.footerLink{display:block;text-align:center;margin-top:22px;color:var(--accent);text-decoration:none}.tiny{font-size:11px;color:var(--muted)}.logBtns{display:flex;gap:8px;flex-wrap:wrap;margin:10px 0}
@media(max-width:560px){.wrap{padding:10px 10px 80px}.nav button{font-size:12px}.brand{font-size:20px}}
#trendPlot.t1n-chart-scroll{max-height:65vh}
.absPumpGuide{box-sizing:border-box;position:fixed;inset:0;margin:0;width:100%;max-width:none;height:100%;height:100dvh;max-height:none;padding:0;border:0;background:var(--bg);color:var(--text)}.absPumpGuide[open]{display:flex;flex-direction:column}.absPumpGuide header{display:flex;align-items:center;justify-content:space-between;gap:12px;padding:14px;border-bottom:1px solid var(--line)}.absPumpGuide h2{margin:0;font-size:21px}.absPumpGuide header button{min-width:48px;min-height:48px;font-size:24px}.absPumpGuide main{overflow:auto;overscroll-behavior:contain;touch-action:pan-y;padding:16px;line-height:1.6;font-size:18px}.absPumpGuide li{margin-bottom:16px}.absPumpGuide footer{padding:12px 16px;border-top:1px solid var(--line)}.absPumpGuide footer button{min-height:48px;opacity:.65}.absPumpGuide a{color:var(--accent)}
 .trendBox{background:var(--panel);border:1px solid var(--border);border-radius:15px;padding:15px;margin:12px 0}.trendTitle{font-size:17px;font-weight:800}.trendBox{scroll-margin-top:105px}.historyLoading{min-height:160px;display:grid;align-content:center;gap:8px;padding:16px;border:1px dashed var(--line);border-radius:10px;margin-top:10px}
.multiPicker{display:none;border:1px solid var(--line);background:var(--surface);border-radius:12px;padding:8px;margin-top:10px}.multiPicker.open{display:block}.multiPickerHeader{display:flex;align-items:center;justify-content:space-between;gap:8px;margin-bottom:8px}.multiPickerHeader button{min-height:44px}.multiOptions{max-height:235px;overflow:auto;overscroll-behavior:contain;display:grid;grid-template-columns:repeat(auto-fit,minmax(205px,1fr));gap:5px}.multiPicker input[type="search"]{width:100%;background:#081626;color:#fff;border:1px solid #36506d;padding:10px;border-radius:8px;margin-bottom:8px;font-size:16px}.multiOption{padding:7px;display:flex;align-items:center;gap:8px;font-size:12px;border-radius:7px}.multiOption:has(input:checked){background:var(--surface-selected)}.multiOption input{accent-color:var(--accent)}.multiLegend{display:flex;flex-wrap:wrap;gap:9px;margin:9px 0}.multiLegend span{font-size:12px;padding:5px 8px;background:#11253a;border-radius:8px}.multiControls{display:flex;gap:8px;flex-wrap:wrap;align-items:center}.multiControls label{font-size:13px;color:var(--text-secondary);display:flex;align-items:center;gap:4px}.multiControls input[type="checkbox"]{accent-color:var(--accent)}.multiHint{font-size:12px;color:var(--muted);margin-top:6px}

.liveHeader{padding:14px}.moduleChooser{display:grid;gap:6px;font-size:10px;letter-spacing:.09em;color:var(--muted);min-width:0}.moduleChooser select{min-height:44px;max-width:100%;font-size:17px;font-weight:750;background:var(--surface);color:var(--text);border:1px solid var(--line);border-radius:9px;padding:8px;letter-spacing:normal}.liveHeader .note{margin-top:8px}.liveHeader .heroRow{flex-wrap:wrap;align-items:center}.liveToolbar{display:flex;gap:8px;margin:14px 0 8px}.sensorSearch{flex:1;min-width:0}.sensorSearch input{width:100%;min-height:44px;background:var(--surface);border:1px solid var(--line);border-radius:9px;padding:10px;color:var(--text);font-size:16px}.srOnly{position:absolute;width:1px;height:1px;overflow:hidden;clip:rect(0,0,0,0)}.sensorGroup h2{font-size:13px;margin:20px 0 8px;font-weight:700;color:var(--text-secondary)}.sensorGroup h2 span{font-size:11px;color:var(--muted);margin-left:7px}.sensorGroup .cards{grid-template-columns:repeat(auto-fill,minmax(145px,1fr));gap:8px}.metric{padding:11px;min-height:102px;height:100%}.metric .label{font-size:12px;min-height:0;line-height:1.35}.metric .value{font-size:24px;margin-top:8px}.metric .expected{font-size:11px;margin-top:6px}.metric.stale{opacity:1;border-style:dashed}.metric.stale .metricNumber{color:var(--muted)}.readingAge{font-size:10px;color:var(--muted);margin-top:5px}.pairedCard{grid-column:span 2}.pairMetric{min-height:0}.pairGrid{gap:8px}.pairSide{padding:8px;min-width:0}.pairValue{font-size:23px}.pairTag{font-size:9px}.compare{font-size:11px;line-height:1.4;font-weight:500}.rawReadings{margin:24px 0 12px;border-top:1px solid var(--line);padding-top:16px}.rawReadings>summary{cursor:pointer;color:var(--muted);font-size:13px}.rawReadings .cards{grid-template-columns:repeat(auto-fill,minmax(145px,1fr))}.faultCard{padding:0;margin:10px 0;overflow:hidden}.faultCard>details>summary{padding:14px;cursor:pointer;list-style:none}.faultCard>details>summary::-webkit-details-marker{display:none}.faultHeading{display:flex;align-items:center;gap:8px;flex-wrap:wrap}.faultCode{font:750 18px var(--font-mono);color:var(--accent)}.faultModule{color:var(--muted);font-size:12px}.faultDescription{font-size:14px;line-height:1.5;margin:8px 0 0;color:var(--text);font-weight:550;overflow-wrap:anywhere}.faultExpand{font-size:11px;color:var(--muted);margin-top:9px}.faultCard details[open] .faultExpand{display:none}.faultBody{padding:0 14px 14px;font-size:13px;line-height:1.6}.faultConditions{margin:0 0 12px;padding-left:18px;color:var(--text-secondary)}.faultConditions li+li{margin-top:6px}.faultTechnical{border-top:1px solid var(--line);padding-top:10px;margin:12px 0}.faultActions{padding:11px 14px;border-top:1px solid var(--line);display:flex;align-items:center;justify-content:space-between;gap:10px;flex-wrap:wrap}.faultGuide{flex:1;min-width:160px}.faultGuide .note{margin:0}.faultGuide a{color:var(--accent);font-size:13px;font-weight:700;text-decoration:none;display:inline-flex;padding:8px 0;align-items:center;min-height:44px}.faultScan{font-size:11px;color:var(--muted)}@media(max-width:380px){.sensorGroup .cards{grid-template-columns:repeat(2,minmax(0,1fr))}.pairedCard{grid-column:1/-1}.metric .value{font-size:22px}.pairValue{font-size:22px}}@media(min-width:850px){.sensorGroup .cards{grid-template-columns:repeat(auto-fill,minmax(165px,1fr))}.pairedCard{grid-column:span 2}}
.fault-freeze{margin:14px 0;padding:12px;border:1px solid #344c61;border-radius:10px}.fault-freeze h3,.fault-freeze h4{margin:4px 0}.fault-freeze p{margin:5px 0}.fault-freeze dl{margin:8px 0}.freeze-row{display:flex;justify-content:space-between;gap:12px}.freeze-row dd{margin:0;text-align:right;overflow-wrap:anywhere}
</style><link rel="stylesheet" href="/t1n-ui.css"><link rel="stylesheet" href="/operator-tests.css"></head><body><div class="wrap"><div class="top"><div><div class="brand">T1N Scanner</div><div class="sub">2003 Sprinter diagnostic scanner · <span id="fw">...</span></div></div><div class="audio-entry"><div class="badge"><span id="dot" class="statusDot"></span><span id="linkState">Disconnected</span></div><span data-audio-controls></span></div></div>
<div class="nav"><button class="on" data-v="live">Live Data</button><button data-v="faults">Fault Codes</button><button data-v="tests">Tests</button><button data-v="logs">Logs</button></div>
<div id="faultAlerts" class="notice" hidden></div>
<section id="live" class="view on"><div class="hero liveHeader"><div class="heroRow"><label class="moduleChooser">MODULE<select id="liveModuleSelect" onchange="selectModule(this.value)" aria-label="View module"><option value="0">Engine / CR2</option></select></label><span id="pollBadge" class="badge">Checking ECU…</span></div><div id="activeSession" class="note"></div><div id="viewState" class="note"></div><div id="err" class="error"></div><div id="sensorError" class="error"></div><div id="recordingHealth" class="note">Checking microSD recording…</div></div>

<div class="liveToolbar"><label class="sensorSearch"><span class="srOnly">Find a sensor</span><input id="sensorSearch" type="search" placeholder="Find a sensor…" oninput="renderSensorCards()"></label><button id="moduleHistory" onclick="openModuleHistory()">Saved history</button><button id="absPumpGuideOpen" hidden onclick="openAbsPumpGuide()">ABS pump diagnostic guide</button></div><div id="sensorCount" class="note"></div><div class="note">Tap any reading for saved microSD history. Changing modules here only changes this view.</div><div id="trend" class="trendBox" style="display:none"><div class="heroRow"><div><div id="trendTitle" class="trendTitle">History</div><div id="trendSubtitle" class="sub"></div></div><button onclick="closeTrend()">Close</button></div><div class="actions"><button id="multiPickerToggle" class="primary" aria-controls="multiPicker" aria-expanded="false" onclick="toggleMultiPicker()">+ Add metrics</button><button onclick="exportMultiCSV()">Export CSV</button><button onclick="exportMultiSVG()">Export SVG</button><button onclick="clearMultiMetrics()">Reset chart</button></div>
<div class="multiControls" style="margin-top:10px"><label><input id="multiPairTargets" type="checkbox" checked onchange="multiAutoTargets=this.checked;multiSelectionChanged()">Include target automatically</label></div>
<div id="multiPicker" class="multiPicker" aria-label="Add or remove measurements"><div class="multiPickerHeader"><span id="multiSelectionCount" class="note"></span><button id="multiPickerDone" class="primary" onclick="setMultiPicker(false,true)">Done</button></div><input id="multiSearch" type="search" placeholder="Find a measurement..." aria-label="Search chart measurements" oninput="renderMultiPicker()" onkeydown="if(event.key==='Escape')setMultiPicker(false,true)"><div id="multiOptions" class="multiOptions"></div></div>
<div class="actions" id="historyRanges">
<button onclick="setTrendRange('1h')">1 hour</button>
<button onclick="setTrendRange('24h')">24 hours</button>
<button onclick="setTrendRange('7d')">7 days</button>
<button onclick="setTrendRange('30d')">30 days</button>
<button onclick="setTrendRange('all')">All</button>
</div><div class="t1n-chart-tools"><button onclick="trendChart&&trendChart.zoomBy(.8)" aria-label="Zoom in">+</button><button onclick="trendChart&&trendChart.zoomBy(1.25)" aria-label="Zoom out">−</button><button onclick="trendChart&&trendChart.resetZoom()">Reset zoom</button></div><div id="trendPlot" class="t1n-chart-scroll" aria-live="polite" aria-label="Saved microSD history"></div><div id="trendLegend" class="note"></div><div class="note" id="trendFoot"></div><div class="note" id="historyStorage">Checking microSD storage…</div><button onclick="syncHistoryClock()">Set clock from this device</button></div><div id="allCards" class="sensorGroups"></div><details id="rawReadings" class="rawReadings" ontoggle="if(this.open)renderGroupCatalog(true)"><summary>Raw sensors &amp; diagnostic responses</summary><p class="note">Captured by automatic monitoring. Raw bytes have no assumed units or physical meaning.</p><div id="rawCards" class="cards"></div><div id="liveGroupCatalog" class="moduleGrid"></div></details></section>
<section id="faults" class="view"><div class="sectionTitle">Fault Codes · <span id="faultModule">...</span></div><div class="note">Verified fault scans are refreshed automatically. A failed scan is not an empty fault list.</div><div class="actions"><button id="clearFaults" onclick="clearEngineFaults()" disabled>Clear engine codes</button></div><div class="faultClearHint"><strong>Engine codes only · parked, engine OFF, ignition ON</strong><span id="faultClearReason">Checking availability…</span></div><div id="faultActionMessage" class="faultFeedback" role="status" aria-live="polite" aria-atomic="true" hidden></div><div id="faultText">Loading saved fault information…</div><div class="module" style="margin-top:12px"><b>Module code reference</b><div class="note">Reference catalog from microSD. Listed codes do not mean this module has been scanned.</div><div class="actions"><select id="faultFamily" aria-label="Reference module" onchange="loadFaultReference()"></select><input id="faultSearch" aria-label="Search reference" placeholder="Code or description" oninput="renderFaultReference()"></div><div id="faultReference" style="max-height:260px;overflow:auto"></div></div></section>
<section id="tests" class="view"><div id="operatorTests"></div></section>
<section id="logs" class="view"><div class="sectionTitle">Diagnostic Activity Log</div><div class="note">Human-readable scanner events. Raw KWP traffic is still available in Advanced.</div><div class="logBtns"><button id="pauseLogBtn" onclick="toggleLog()">Pause</button><button onclick="copyLog()">Copy</button><button onclick="exportLog()">Export .txt</button><button onclick="clearActivityLog()">Clear</button></div><pre id="activityLog" class="faultBox" style="min-height:360px;max-height:65vh;overflow:auto">Loading...</pre></section><a class="footerLink" href="/advanced">Advanced tools, raw terminal, settings & firmware update →</a><div class="tiny" style="text-align:center;margin-top:8px">Diagnostics and recording run automatically.</div></div>
<dialog id="absPumpGuide" class="absPumpGuide" aria-labelledby="absPumpGuideTitle" aria-describedby="absPumpGuideAvailability">
<header><div><div class="sub">2003 Sprinter · Bosch ABS/TCS</div><h2 id="absPumpGuideTitle">ABS pump motor diagnosis</h2></div><button onclick="closeAbsPumpGuide()" aria-label="Close ABS pump guide">×</button></header>
<main><div id="absPumpGuideAvailability" class="notice"><strong>Procedure available · pump control unavailable</strong><p>This scanner cannot run or stop the pump yet. The pump-only command, release sequence and operating limits need verification. Opening this guide leaves automatic monitoring running.</p></div>
<h3>Before testing</h3><p>Park and secure the van before any actuator test. Keep clear of moving parts. Record the original ABS faults before erasing anything. Engine-code clearing in this WebUI does not clear ABS faults.</p>
<h3>Factory diagnostic sequence</h3>
<ol><li>With ignition ON, use an ABS-capable scan tool to read and record faults. The factory sequence then clears ABS faults, cycles ignition OFF/ON, and checks whether the pump fault returns.</li><li>If the pump fault returns, cycle ignition OFF/ON again. Use the supported scan tool’s pump-motor actuation test and observe whether the motor runs. Follow that tool’s prompts and stop control; the manual gives no pump run duration.</li><li>If it runs, investigate intermittent wiring or connector problems. If it does not, switch ignition OFF before disconnecting and inspecting the CAB connector.</li><li>Follow the factory circuit checks: switched relay feed, both fused battery feeds, then grounds, using the specified loaded test-light checks. Repair failed circuits before condemning the motor.</li><li>If the original pump fault does not return after the initial ignition cycle, inspect wiring and terminals for intermittent damage.</li><li>After repairs, perform the factory ABS verification procedure.</li></ol>
<p>A command acknowledgment or saved pump-status value alone does not prove that the motor physically ran. A communication failure is not a pump-test failure.</p>
<p class="note"><a href="https://www.mercedes.gen.in/Downloads/Sprinter%202003%20Svs%20Manual/18865-va-chassis_sgmldiag.pdf#page=39" target="_blank" rel="noopener noreferrer">2003 factory chassis diagnostic manual · printed pages 37–39</a>. This is a summary; use the full manual for circuit checks and verification. The DRB III guide describes F4/STOP, but that does not establish an equivalent stop command for our scanner.</p>
</main><footer><button disabled aria-describedby="absPumpGuideAvailability">Run pump — unavailable</button></footer></dialog>
<script src="/t1n-data.js"></script>
<script src="/t1n-ui.js"></script>
<script src="/operator-tests.js"></script><script>
const client=T1NData.createClient();
let S={moduleId:0,connected:0,polling:0},modulesCatalog=[],lastGroupUpdate=0,lastGroupModule=-1,items=[],logPaused=false,
selectedTrend=null,chartModule=0,multiPicked=[],multiAutoTargets=true,multiStored={},multiFetchedAt=0,multiFetchToken=0,
trendRange='1h',historyStorageChecked=0,snapshotReceivedMs=0,scannerOnline=false,sensorError='',refreshRunning=false,refreshTimer=null,
historyLoading=false,historyLoadedCount=0,historyError='',historyLoadPromise=null;
const metadataByModule={};let viewModule=0,savedSnapshot=null,savedError='',savedAt=0,savedToken=0,savedPending=false;
const $=x=>document.getElementById(x);
const operatorTests=window.createOperatorTests($('operatorTests'));operatorTests.setVisible(false);
document.querySelectorAll('.nav button').forEach(b=>b.onclick=()=>showView(b.dataset.v));function showView(v){document.querySelectorAll('.view').forEach(x=>x.classList.toggle('on',x.id===v));document.querySelectorAll('.nav button').forEach(x=>x.classList.toggle('on',x.dataset.v===v));if(v==='faults')checkVisibleFaultGuides();operatorTests.setVisible(v==='tests');}function esc(s){return String(s??'--').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));}function fmt(v,d){return Number(v).toFixed(d)}function primaryValue(x,cls='value'){const shown=x&&x.valid?T1NData.formatMeasurement(x.value,x.unit):{value:'--',unit:''};return `<div class="${cls}"><span class="metricNumber">${esc(shown.value)}</span><span class="unit">${esc(shown.unit)}</span></div>`}function readingAge(x){if(x?.source==='microSD'){const age=Number(x.ageMs)+Math.max(0,Date.now()-(savedSnapshot?.receivedMs||Date.now()));return 'Saved '+(Number.isFinite(age)?Math.floor(age/60000)>=1?Math.floor(age/60000)+' min ago':Math.floor(age/1000)+' s ago':'· age unknown')+(x.unitKnown===false?' · units unknown':'');}if(!x||!x.valid)return 'Unavailable';const seconds=Math.floor((Number(x.ageMs)+Math.max(0,Date.now()-snapshotReceivedMs))/1000);return seconds<2?'Just updated':seconds<60?seconds+' s ago':Math.floor(seconds/60)+' min ago';}
function card(x){let fresh=T1NData.sensorFresh(x,snapshotReceivedMs,Date.now()),st=fresh?(x.state||'neutral'):'neutral';return `<div class="metric ${fresh?'':'stale'} ${esc(st)}"><div class="label">${esc(x.label)}${fresh?'':' · '+(x.source==='microSD'?'SAVED':x.valid?'STALE':'UNAVAILABLE')}</div>${primaryValue(x)}<div class="readingAge">${esc(readingAge(x))}</div>${x.expected?'<div class="expected">'+esc(T1NData.displayExpected(x.expected))+'</div>':''}</div>`}const pairSpecs=T1NData.pairSpecs;let byId={};
function pairEval(a,t,s){
  if(a?.source==='microSD'||t?.source==='microSD')return {state:'neutral',text:'Saved records · view the chart to compare source timestamps'};
  if(!T1NData.sensorFresh(a,snapshotReceivedMs,Date.now())||!T1NData.sensorFresh(t,snapshotReceivedMs,Date.now()))
    return {state:'neutral',text:'Comparison unavailable: measurements missing or stale'};
  if(Math.abs(a.sampleMs-t.sampleMs)>2000)return {state:'neutral',text:'Live Δ unavailable · samples '+fmt(Math.abs(a.sampleMs-t.sampleMs)/1000,1)+' s apart. Saved charts remain available.'};
  if(s.mode==='gear')return {state:'neutral',text:a.value===t.value?'Actual matches target':'Actual gear differs from target'};
  const d=T1NData.pairDelta(a,t,{receivedMs:snapshotReceivedMs,nowMs:Date.now()});
  const shown=T1NData.formatMeasurement(d.value,d.unit,{delta:true});
  return {state:'neutral',text:d.valid?'Δ '+(d.value>=0?'+':'')+shown.value+' '+shown.unit:d.reason};
}
function pairCard(a,t,s){let ev=pairEval(a,t,s),stale=!T1NData.sensorFresh(a,snapshotReceivedMs,Date.now())||!T1NData.sensorFresh(t,snapshotReceivedMs,Date.now());return `<div class="metric pairMetric ${stale?'stale':''} ${ev.state}"><div class="label">${esc(s.title)}${a.source==='microSD'||t.source==='microSD'?' · SAVED':stale?' · STALE / UNAVAILABLE':''}</div><div class="pairGrid"><div class="pairSide"><div class="pairTag">ACTUAL</div>${primaryValue(a,'pairValue')}<div class="readingAge">${esc(readingAge(a))}</div></div><div class="pairSide"><div class="pairTag">${esc(s.targetLabel||'TARGET')}</div>${primaryValue(t,'pairValue')}<div class="readingAge">${esc(readingAge(t))}</div></div></div><div class="compare">${esc(ev.text)}</div></div>`}
function sampled(x){return !!x&&(x.valid||Number(x.sampleMs)>0);}
function renderSensorCards(){
 const q=$('sensorSearch').value.trim().toLowerCase(),groups=new Map(),raw=[];
 const available=Object.values(byId).filter(sampled), paired=new Set();
 for(const x of available){const p=pairSpecs[x.id];if(p&&sampled(byId[p.target]))paired.add(p.target);}
 for(const x of available){
  if(paired.has(x.id))continue;
  const spec=pairSpecs[x.id],target=spec&&sampled(byId[spec.target])?byId[spec.target]:null;
  if(q&&![x.label,x.id,spec?.title,target?.label,target?.id].filter(Boolean).join(' ').toLowerCase().includes(q))continue;
  const category=target?'Actual & target':T1NData.sensorCategory(viewModule,x);
  const html=`<div data-metric-id="${esc(x.id)}" class="${target?'pairedCard':''}">${target?pairCard(x,target,spec):card(x)}</div>`;
  if(category==='Raw readings')raw.push(html);else{if(!groups.has(category))groups.set(category,[]);groups.get(category).push(html);}
 }
 const order=['Actual & target','Temperatures','Fuel & injection','Air & boost','Electrical','Engine & driving','Transmission','Wheels & brakes','Climate','Controls & status','Other readings'];
 $('allCards').innerHTML=order.filter(k=>groups.has(k)).map(k=>'<section class="sensorGroup"><h2>'+esc(k)+'<span>'+groups.get(k).length+'</span></h2><div class="cards">'+groups.get(k).join('')+'</div></section>').join('')||'<p class="note">'+(!scannerOnline?'Scanner unavailable. Live readings cannot be updated.':q?'No readings match your search.':'No measured values received for this module yet. Saved history remains available.')+'</p>';
 $('rawCards').innerHTML=raw.join('');
 $('sensorCount').textContent=available.length+' measured values'+(Object.keys(byId).length>available.length?' · '+(Object.keys(byId).length-available.length)+' unpopulated sensors hidden':'');
}
function metadataFor(module){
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
function showTrend(id,module=viewModule){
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
    (x.unit?' ('+esc(T1NData.displayUnit(x.unit))+')':'')+'</span></label>').join('')||'<div class="note">No matching numeric measurements</div>';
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
  $('trendLegend').textContent=series.map(s=>s.label+(s.unit?' ('+T1NData.displayUnit(s.unit)+')':'')).join(' · ');
  $('trendPlot').setAttribute('aria-busy',String(historyLoading));
  if(historyError){clearTrendChart();$('trendFoot').textContent='History unavailable: '+historyError;return;}
  if(historyLoading){
    clearTrendChart();$('trendPlot').innerHTML='<div class="historyLoading" role="status"><b>Loading saved microSD measurements…</b><span class="note">'+historyLoadedCount+' of '+series.length+' series read. This can take several seconds; the chart appears automatically.</span></div>';
    $('trendFoot').textContent='Live comparison timing does not affect saved charts.';return;
  }
  if(!series.some(s=>s.points.length)){clearTrendChart();$('trendPlot').innerHTML='<div class="historyLoading" role="status">No saved microSD measurements for this selection.</div>';$('trendFoot').textContent='0 saved records · Choose another measurement or time range.';return;}
  if(!window.T1NCharts){clearTrendChart();$('trendFoot').textContent='Chart library unavailable. Reload the page and check the scanner connection; live readings remain available.';return;}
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
document.addEventListener('click',e=>{let box=e.target.closest('[data-metric-id]');if(box&&box.closest('#live'))showTrend(box.dataset.metricId,viewModule);});
function moduleLabel(id){return modulesCatalog.find(m=>Number(m.id)===Number(id))?.name||T1NData.faultFamilyLabels[T1NData.faultFamilies[id]]||'Module '+id;}
function openAbsPumpGuide(){const d=$('absPumpGuide');if(!d.open)d.showModal();}
function closeAbsPumpGuide(){$('absPumpGuide').close();}
function render(){
 $('absPumpGuideOpen').hidden=viewModule!==1;
 const recorded=scannerOnline&&savedSnapshot?.module===viewModule?savedSnapshot.items:[];
 const live=scannerOnline&&S.moduleId===viewModule?items:[];
 const merged=new Map(recorded.map(x=>[x.id,x]));
 for(const x of live)if(sampled(x))merged.set(x.id,x);
 // Never revive old placeholder samples when the current engine block is unavailable.
 if(viewModule===0)for(const id of ['egtPre','egtPost','egr','boostDuty','cylRpm1','cylRpm2','cylRpm3','cylRpm4','cylRpm5','cylCorr1','cylCorr2','cylCorr3','cylCorr4','cylCorr5','oilLevelMm','oilQualityScaled']){
   if(!live.some(x=>x.id===id&&x.valid))merged.delete(id);
 }
 byId=Object.fromEntries(merged);
 renderSensorCards();
 $('fw').textContent='Firmware '+(S.firmware||'unknown');
 $('linkState').textContent=scannerOnline?'Scanner online':'Scanner offline';$('dot').className='statusDot '+(scannerOnline?'ok':'bad');
 $('pollBadge').textContent=scannerOnline?'ECU '+(S.connected?'connected':String(S.status||'').includes('CONNECT')?'connecting':'disconnected')+' · '+(S.polling?'polling enabled':'polling off'):'ECU status unavailable';
 $('activeSession').textContent=scannerOnline?'Active diagnostic module: '+(S.module||moduleLabel(S.moduleId))+(S.address?' · '+S.address:''):'';
 $('viewState').textContent='Viewing '+moduleLabel(viewModule)+'. '+(savedError?'Saved values unavailable: '+savedError:savedPending?'Loading last saved SD measurements…':'Last saved SD values remain visible between module visits.');
 $('faultModule').textContent='All monitored modules';
 $('err').textContent=scannerOnline?S.error||'':'';$('sensorError').textContent=sensorError;
 $('moduleHistory').disabled=!metadataFor(viewModule).some(x=>x.unit);
 renderClearControls();
}
let referenceCatalog=null;
let faultData=null,faultsAt=0,clearInFlight=false;const openFaults=new Set();
function renderClearControls(){
 $('clearFaults').disabled=clearInFlight||!scannerOnline||!faultData?.clear?.available;
 $('clearFaults').textContent=clearInFlight?'Clearing…':'Clear engine codes';
 $('faultClearReason').textContent=clearInFlight?'Clear in progress. Please wait for the ECU result.':!scannerOnline?'Disabled: scanner connection unavailable.':faultData?.clear?.available?'Ready. You will be asked to confirm before anything is erased.':'Disabled: '+(faultData?.clear?.reason||'Waiting for current ECU fault status.');
}
function renderFaults(data){
 faultData=data;
 renderClearControls();
 const notices=data.notifications||[];$('faultAlerts').hidden=!notices.length;
 $('faultAlerts').innerHTML=notices.map(n=>'<button onclick="openFault('+n.module+','+n.fault.rawCode+','+n.id+')">New fault: '+esc(n.fault.code)+' · '+esc(n.fault.description)+'</button>').join('');
 const codes=data.modules.flatMap(m=>m.codes.map(f=>({...f,module:m.module,scanEpoch:m.lastScanEpoch})));
 $('faultText').innerHTML='<a class="footerLink" href="/api/sd/file?name=troubleshoot.html.gz&library=1">Browse troubleshooting library →</a>'+codes.map(f=>{const key=f.module+':'+f.rawCode;return `<article class="module faultCard"><details data-fault-key="${key}" ${openFaults.has(key)?'open':''} ontoggle="faultOpened(this,${f.notificationId||0})"><summary><div class="faultHeading"><span class="faultCode">${esc(f.code)}</span><span class="faultModule">${esc(moduleLabel(f.module))}</span>${f.notificationId?'<span class="badge">NEW</span>':''}</div><p class="faultDescription">${esc(f.description)}</p><div class="faultExpand">View fault condition &amp; technical details ▾</div></summary><div class="faultBody">${f.subFaultDescriptions?.length?'<ul class="faultConditions">'+f.subFaultDescriptions.map(d=>'<li>'+esc(d)+'</li>').join('')+'</ul>':''}${(f.referenceNotes||[]).map(note=>'<p class="note">'+esc(note)+'</p>').join('')}${f.catalogError?'<p class="error">Catalog unavailable: '+esc(f.catalogError)+'</p>':''}${T1NData.freezeFrameHtml(f)}<details class="faultTechnical"><summary>Technical details</summary><p>${esc(T1NData.subFaultLabel(f))}</p><p>Raw status ${esc(f.rawStatus)}</p></details><div class="faultScan">Last successful scan ${f.scanEpoch?esc(new Date(f.scanEpoch*1000).toISOString()):'UTC unknown'}</div></div></details><div class="faultActions"><div class="faultGuide" id="faultGuide-${f.module}-${f.rawCode}"><p class="note">Checking troubleshooting availability…</p></div><a class="dtcSearch" href="${esc(T1NData.faultSearchUrl(f))}" target="_blank" rel="noopener noreferrer" aria-label="Search Google for ${esc(f.code)} and T1N OM612"><svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="10.5" cy="10.5" r="6.5"/><path d="m16 16 5 5"/></svg>Search Google <span aria-hidden="true">↗</span></a></div></article>`;}).join('')+(!codes.length?'<p>No codes reported in the available scans.</p>':'')+data.modules.map(m=>'<p class="note">'+esc(moduleLabel(m.module))+' · '+(m.baseline?'Last successful scan: '+(m.lastScanEpoch?esc(new Date(m.lastScanEpoch*1000).toISOString()):'UTC unknown'):'Not scanned successfully; fault status unknown')+'</p>').join('')+(!S.connected?'<p class="note">ECU disconnected. Showing last successful scans, not a fresh fault check.</p>':'')+(data.notificationError?'<p class="error">'+esc(data.notificationError)+'</p>':'');
 checkVisibleFaultGuides();
}
function checkVisibleFaultGuides(){
 if(!$('faults').classList.contains('on')||!faultData)return;
 for(const m of faultData.modules)for(const f of m.codes){
  const fault={...f,module:m.module},box=$('faultGuide-'+m.module+'-'+f.rawCode);if(!box)continue;
  client.guideAvailability(fault).then(result=>{if(!box.isConnected)return;box.innerHTML=result.available?'<a href="/api/sd/file?name=troubleshoot.html.gz&module='+m.module+'&code='+encodeURIComponent(f.code)+'">Troubleshoot →</a>':'<p class="note">'+esc(result.reason)+'</p>';}).catch(error=>{if(box.isConnected)box.innerHTML='<p class="note">Troubleshooting availability unavailable: '+esc(error.message)+'</p>';});
 }
}
async function ackFault(id){
 if(!id)return;
 try{await client.acknowledgeFault(id);renderFaults(await client.faults());}
 catch(error){showFaultFeedback('error','Could not mark fault as read: '+error.message);}
}
function faultOpened(el,id){const key=el.dataset.faultKey;if(el.open){openFaults.add(key);ackFault(id);}else if(el.isConnected)openFaults.delete(key);}
function openFault(module,raw,id){showView('faults');openFaults.add(module+':'+raw);if(faultData)renderFaults(faultData);ackFault(id);}
function showFaultFeedback(state,message){const box=$('faultActionMessage');box.hidden=false;box.dataset.state=state;box.textContent=message;}
async function clearEngineFaults(){
 if(clearInFlight)return;
 if(!confirm('Clear engine fault memory? Park the van, stop the engine and leave ignition ON. Diagnostic evidence will be erased. Codes may return. Other modules will not be cleared.')){showFaultFeedback('notice','Canceled. No clear command was sent.');return;}
 clearInFlight=true;renderClearControls();showFaultFeedback('pending','Clearing engine codes… Waiting for the ECU to confirm.');
 try{
  const result=await client.clearEngineFaults({onProgress:message=>showFaultFeedback('pending',message)});
  if(result.faults)renderFaults(result.faults);
  showFaultFeedback(result.verified?'success':'notice',result.message);
 }catch(error){showFaultFeedback('error','Clearing not confirmed: '+error.message);}
 finally{clearInFlight=false;renderClearControls();faultsAt=0;refresh();}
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
    if(S.uptimeMs>snapshot.status.uptimeMs){savedSnapshot=null;savedAt=0;}
    S=snapshot.status;scannerOnline=true;sensorError=snapshot.sensorsError||'';snapshotReceivedMs=snapshot.receivedMs;
    items=snapshot.sensors.items;
    const metadata=new Map((metadataByModule[S.moduleId]||[]).map(x=>[x.id,x]));
    for(const x of items)metadata.set(x.id,{module:S.moduleId,id:x.id,label:x.label,unit:x.unit});
    metadataByModule[S.moduleId]=[...metadata.values()];
    render();
    if(!modulesCatalog.length)await fetchModulesCatalog();
    if(!savedPending&&(savedSnapshot?.module!==viewModule||Date.now()-savedAt>15000))await loadSavedValues();
    if($('live').classList.contains('on')&&$('rawReadings').open)await renderGroupCatalog();
    if(selectedTrend&&!historyLoading&&Date.now()-multiFetchedAt>60000)loadMultiHistory(true);
    if(Date.now()-historyStorageChecked>15000)await checkHistoryStorage();
    if($('logs').classList.contains('on'))await refreshLog();
    if(!faultsAt||Date.now()-faultsAt>20000){
      faultsAt=Date.now();
      try{renderFaults(await client.faults());}
      catch(e){$('faultText').textContent='Fault results unavailable: '+e.message;}
    }

  }catch(e){
    scannerOnline=false;items=[];byId={};savedSnapshot=null;savedToken++;savedPending=false;render();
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
 const catalog=modulesCatalog.length?modulesCatalog:T1NData.faultFamilies.map((_,id)=>({id,name:moduleLabel(id)}));
 $('liveModuleSelect').innerHTML=catalog.map(m=>'<option value="'+Number(m.id)+'">'+esc(m.name)+'</option>').join('');$('liveModuleSelect').value=String(viewModule);
}
async function renderGroupCatalog(force=false){
 if(!force&&Date.now()-lastGroupUpdate<3500&&lastGroupModule===S.moduleId)return;
 lastGroupModule=S.moduleId;lastGroupUpdate=Date.now();
 const b=$('liveGroupCatalog');if(!b)return;if(viewModule!==S.moduleId){b.textContent='Raw responses are available for the active diagnostic module: '+moduleLabel(S.moduleId)+'.';return;}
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
async function loadSavedValues(){
 const module=viewModule,token=++savedToken;savedPending=true;savedAt=Date.now();
 try{
  const result=await client.latest(module);if(token!==savedToken)return;
  savedSnapshot=result;savedError='';
  const meta=new Map((metadataByModule[module]||[]).map(x=>[x.id,x]));
  for(const x of result.items)meta.set(x.id,{module,id:x.id,label:x.label,unit:x.unit});metadataByModule[module]=[...meta.values()];
 }catch(error){if(token===savedToken){savedSnapshot=null;savedError=error.message;}}
 finally{if(token===savedToken){savedPending=false;render();}}
}
function selectModule(id){id=Number(id);if(!Number.isInteger(id)||id<0||id>5)return;viewModule=id;savedToken++;savedPending=false;savedSnapshot=null;savedError='';savedAt=0;closeTrend();$('liveModuleSelect').value=String(id);showView('live');render();loadSavedValues();if($('rawReadings').open)renderGroupCatalog(true);}

function openModuleHistory(){const metric=metadataFor(viewModule).find(x=>x.unit);if(metric)showTrend(metric.id,viewModule);}
async function refreshLog(){if(logPaused)return;let sel=window.getSelection&&window.getSelection().toString();if(sel)return;try{$('activityLog').textContent=await(await fetch('/api/activity-log',{cache:'no-store'})).text()}catch(e){}}function toggleLog(){logPaused=!logPaused;$('pauseLogBtn').textContent=logPaused?'Resume':'Pause';if(!logPaused)refreshLog()}async function copyLog(){try{await navigator.clipboard.writeText($('activityLog').textContent)}catch(e){alert('Copy failed. Pause the log and select the text manually.')}}function exportLog(){window.location='/api/activity-log.txt'}async function clearActivityLog(){await post('/api/activity-log/clear');$('activityLog').textContent='';}refresh();</script></body></html>)HTML";}
#endif // T1N_USE_GZIP_PAGE
