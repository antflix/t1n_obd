import {createTroubleshooter} from './troubleshooting.js';
import Framework7 from 'framework7/lite';
import Tabs from 'framework7/components/tabs';
import Popup from 'framework7/components/popup';
import 'framework7/css';
import 'framework7/components/popup/css';
import './pi_live.css';
import * as echarts from 'echarts/core';
import {LineChart,CustomChart} from 'echarts/charts';
import {GridComponent,TooltipComponent,LegendComponent,DataZoomComponent} from 'echarts/components';
import {SVGRenderer} from 'echarts/renderers';
Framework7.use([Tabs,Popup]);echarts.use([LineChart,CustomChart,GridComponent,TooltipComponent,LegendComponent,DataZoomComponent,SVGRenderer]);
const app=new Framework7({el:'#app',name:'Sprinter Health',theme:'md',darkMode:true,popup:{animate:false,closeOnEscape:true}});
const T1NData=window.T1NData,client=T1NData.createClient(),$=id=>document.getElementById(id);
const escape=value=>String(value??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
const state={page:'health',online:false,error:'Connecting',snapshot:null,health:null,healthAt:0,healthError:'',faults:null,faultError:'',latest:new Map(),historyModule:0,selected:new Set(['rail','railTarget']),range:'1h',series:[],historyBusy:false,historyToken:0,historyAt:0,historyError:'',truncated:false,zoom:[0,100],draft:null};
// Preserve scrollable content and touch targets between unchanged status refreshes.
function renderHtml(id,html){const el=$(id);if(el.renderedHtml===html)return;const top=el.scrollTop;el.innerHTML=html;el.renderedHtml=html;el.scrollTop=top;}
const guide=createTroubleshooter($('guide'),{request:client.request,onClose:()=>navigate('faults')});
const paths={health:'M3 12h4l3-7 4 14 3-7h4',trends:'M3 19V5m0 14h18M6 14l4-4 4 3 6-8',alerts:'M12 3 2.5 20h19L12 3Zm0 6v5m0 3h.01',faults:'M7 7V4h10v3m-13 4V8h16v10H4v-3m-2-4h2m16 0h2m-10 0v3m0 2h.01',system:'M12 8a4 4 0 1 0 0 8 4 4 0 0 0 0-8Zm0-6v3m0 14v3M2 12h3m14 0h3M5 5l2 2m10 10 2 2M5 19l2-2M17 7l2-2',coolant:'M10 14.5V5a2 2 0 0 1 4 0v9.5a4 4 0 1 1-4 0Zm2-7v10m5-10h3m-3 4h2',oil:'M8 4h8v5l4 4v7H4v-7l4-4V4Zm-2 12h12M7 2h10',battery:'M3 7h18v12H3V7Zm4-3v3m10-3v3M6 13h4m-2-2v4m6-2h4',rail:'M3 7h18v10H3V7Zm4-3v3m5-3v3m5-3v3M7 17v3m5-3v3m5-3v3',boost:'M5 18a8 8 0 1 1 14 0M12 12l5-5m-5 5-2 5M4 12h2m12 0h2',temp:'M4 7h16v10H4V7Zm4-3v3m8-3v3m-8 10v3m8-3v3M8 10h8m-8 4h8'};
function icon(name){return `<svg class="icon" viewBox="0 0 24 24" aria-hidden="true"><path d="${paths[name]||paths.health}"/></svg>`;}
const cards=[{id:'coolant',label:'Coolant temperature',unit:'°C',icon:'coolant',module:0},{id:'oilTemp',label:'Oil temperature',unit:'°C',icon:'oil',module:0},{id:'battery',label:'Charging voltage',unit:'V',icon:'battery',module:0},{id:'rail',label:'Fuel rail pressure',unit:'bar',icon:'rail',module:0},{id:'boost',label:'Boost / MAP',unit:'hPa',icon:'boost',module:0},{id:'temp',label:'Transmission temperature',unit:'°C',icon:'temp',module:2}];
function moduleName(id){return ['Engine / CR2','ABS','Transmission / EGS','HVAC','EWM','Instrument cluster'][id]||'Unknown module';}
function sample(id,module=0){return state.latest.get(module+':'+id);}
function fresh(entry){return state.online&&!!entry&&T1NData.sensorFresh(entry.sensor,entry.received,Date.now())&&String(entry.sensor.value).trim()!==''&&Number.isFinite(Number(entry.sensor.value));}
function age(entry){return entry?Math.max(0,Number(entry.sensor.ageMs)+Date.now()-entry.received):Infinity;}
function ageText(entry){const seconds=Math.floor(age(entry)/1000);return !Number.isFinite(seconds)?'No sample':seconds<60?seconds+'s old':Math.floor(seconds/60)+' min old';}
function number(value){return Number(value).toLocaleString(undefined,{maximumFractionDigits:2});}
function utc(epoch){return Number(epoch)>0?new Date(epoch*1000).toISOString().slice(0,19).replace('T',' ')+' UTC':'Time unknown';}
function currentFaults(){return state.faults?.modules?.flatMap(m=>(m.codes||[]).map(code=>({module:m.module,...code})))||[];}
function lastEvent(fault){return state.faults?.eventHistoryAvailable?[...(state.faults.events||[])].reverse().find(e=>e.module===fault.module&&e.fault.rawCode===fault.rawCode):null;}
function newFaults(){return currentFaults().filter(f=>['NEW','SUBFAULT_CHANGED'].includes(lastEvent(f)?.type));}
function issues(){
 const out=[];
 if(!state.online)return [{id:'offline',title:'Scanner connection lost',detail:state.error,severity:'warning'}];
 const history=state.health?.history,monitor=state.health?.monitor;
 if(!cards.some(c=>c.module===0&&fresh(sample(c.id,0))))out.push({id:'fresh',title:'Fresh engine measurements unavailable',detail:state.snapshot?.status?.error||'Vehicle condition cannot be assessed',severity:'warning'});
 for(const [key,entry] of state.latest){if(fresh(entry)&&['warn','bad'].includes(entry.sensor.state))out.push({id:key,title:entry.sensor.label,detail:entry.sensor.value+' '+entry.sensor.unit+' · '+(entry.sensor.expected||'Warning reported by scanner'),severity:entry.sensor.state==='bad'?'critical':'warning'});}
 if(history&&(!history.available||history.error||history.writeErrors>0))out.push({id:'storage',title:'SD recording needs attention',detail:history.error||'Storage errors reported',severity:'warning'});
 if(history&&!history.clock?.valid)out.push({id:'clock',title:'UTC clock is not synchronized',detail:'New saved measurements need a valid timestamp',severity:'warning'});
 if(state.snapshot?.sensorsError)out.push({id:'sensors',title:'Sensor response unavailable',detail:state.snapshot.sensorsError,severity:'warning'});
 if(state.healthError)out.push({id:'health',title:'System status unavailable',detail:state.healthError,severity:'warning'});
 if(state.faults?.error)out.push({id:'faultHistory',title:'Saved fault changes unavailable',detail:state.faults.error,severity:'warning'});
 const catalogFailure=currentFaults().find(f=>f.catalogError);if(catalogFailure)out.push({id:'faultCatalog',title:'Fault descriptions unavailable',detail:catalogFailure.catalogError,severity:'warning'});
 if(state.faultError)out.push({id:'faultError',title:'Fault information unavailable',detail:state.faultError,severity:'warning'});
 if(monitor?.error)out.push({id:'monitor',title:'Monitoring needs attention',detail:monitor.error,severity:'warning'});
 for(const f of newFaults())out.push({id:'fault:'+f.module+':'+f.rawCode,title:(lastEvent(f)?.type==='SUBFAULT_CHANGED'?'Fault condition changed: ':'New fault: ')+f.code,detail:moduleName(f.module)+' · '+[f.description,T1NData.subFaultLabel(f),...(f.subFaultDescriptions||[])].filter(Boolean).join(' · '),severity:'warning',fault:f});
 return out;
}
function navigation(){const count=issues().length,faultCount=state.online?currentFaults().length:0;renderHtml('navigation',[['health','Health'],['trends','Trends'],['alerts','Alerts'],['faults','Faults'],['system','System']].map(([id,label])=>`<button data-page="${id}" aria-current="${(state.page===id||state.page==='guide'&&id==='faults')?'page':'false'}">${icon(id)}${label}${(id==='alerts'?count:id==='faults'?faultCount:0)?`<span class="nav-count">${id==='alerts'?count:faultCount}</span>`:''}</button>`).join(''));}
function renderLive(){
 const warnings=issues(),first=warnings.find(i=>i.severity==='critical')||warnings[0],history=state.health?.history,engineFresh=cards.some(c=>c.module===0&&fresh(sample(c.id))),ready=state.online&&history?.available&&!history.error&&!history.writeErrors;
 const recording=ready&&history?.clock?.valid&&state.health?.monitor?.enabled&&engineFresh&&Number(history.successfulWrites)>0;
 renderHtml('connection',state.online?`<span><i class="dot ${engineFresh?'':'warn'}"></i>Engine data ${engineFresh?'fresh':'unavailable'}</span><span><i class="dot ${ready?'':'warn'}"></i>${recording?'SD recording':ready?'SD ready':'Storage unavailable'}</span>`:'<span><i class="dot bad"></i>Scanner offline</span>');
 $('clockBadge').textContent=state.online&&history?.clock?.valid?'UTC':'UTC?';
 renderHtml('healthBanner',`<button class="attention-banner ${first?.severity==='critical'?'critical':''}" data-review="${first?'issues':'faults'}">${icon(first?'alerts':'health')}<div><strong>${escape(first?.title||(engineFresh?'Fresh engine measurements':'Waiting for engine data'))}</strong><small>${escape(first?.detail||(state.faults?'No current sensor warnings reported':'Fault status not yet available'))}</small></div><div class="banner-side">${first?'Review':'Faults'} ›</div></button>`);
 renderHtml('healthGrid',cards.map(c=>{
  const entry=sample(c.id,c.module),good=fresh(entry),item=entry?.sensor,reported=good&&['warn','bad'].includes(item.state),last=state.online&&item?.valid&&!good;
  let detail=!state.online?'Scanner unavailable':!entry?'Waiting for '+moduleName(c.module):!good?(last?'Last received sample':'Invalid reading'):ageText(entry),aside='View trend';
  const spec=T1NData.pairSpecs[c.id],target=spec&&sample(spec.target,c.module);
  if(good&&spec){const delta=T1NData.pairDelta(item,target?.sensor,{receivedMs:entry.received,nowMs:Date.now()});detail=fresh(target)?'Requested '+number(target.sensor.value)+' '+target.sensor.unit:'Target unavailable';aside=delta.valid&&fresh(target)?'Δ '+number(delta.value)+' '+delta.unit:'Not time-aligned';}
  if(reported){detail=item.expected||'Scanner-reported warning';aside='Review alert';}
  return `<button class="health-card ${!good?'stale':''} ${reported?'warning':''} ${good&&item.state==='bad'?'critical':''}" data-metric="${c.id}" data-module="${c.module}" data-warning="${reported?1:0}"><span class="card-label">${icon(c.icon)}${c.label}<span class="chevron">›</span></span><span class="card-value">${good||last?escape(number(item.value)):'—'}<span class="unit">${escape(item?.unit||c.unit)}</span>${last?'<span class="age">'+ageText(entry)+'</span>':''}</span><span class="card-bottom"><span>${escape(detail)}</span><span>${escape(!good?'':aside)}</span></span></button>`;
 }).join(''));
 $('footerState').textContent=state.online?'microSD history':'Scanner unavailable';navigation();renderIssues();renderFaults();renderSystem();
}
function renderIssues(){const list=issues();renderHtml('alertList',list.length?list.map((i,index)=>`<button class="event-card ${i.severity==='critical'?'critical':''}" data-issue="${index}"><span class="event-symbol">${icon(i.fault?'faults':'alerts')}</span><span class="event-copy"><strong>${escape(i.title)}</strong><p>${escape(i.detail)}</p></span><span class="event-tag">${i.fault?(lastEvent(i.fault)?.type==='SUBFAULT_CHANGED'?'CHANGED DTC':'NEW DTC'):i.severity.toUpperCase()}</span><span class="event-arrow">›</span></button>`).join(''):'<div class="empty-state">No current warnings reported.<br>Continuous sensor alerts are shown here; persistent sensor alert history is not yet available.</div>');}
function renderFaults(){
 if(!state.online||state.faultError||!state.faults){renderHtml('faultList',`<div class="empty-state">Fault information unavailable.<br>${escape(state.faultError||state.error||'Waiting for scanner')}</div>`);return;}
 const list=currentFaults();let html='<button class="guide-secondary" data-guide-library>Browse troubleshooting library</button>'+list.map(f=>{const event=lastEvent(f),kind=event?.type||'STORED';return `<button class="event-card" data-fault="${f.module}:${f.rawCode}"><span class="event-symbol">${icon('faults')}</span><span class="event-copy"><strong>${escape(f.code)} <span class="muted">/ ${moduleName(f.module)}</span></strong><p>${escape([f.description,...(f.subFaultDescriptions||[])].join(' · '))}</p></span><span class="event-tag ${kind==='NEW'?'':'baseline'}">${escape(T1NData.faultEventLabel(kind==='BASELINE'?'STORED':kind))}</span><span class="event-arrow">›</span></button>`;}).join('');
 for(const module of state.faults.modules||[]){if(!module.baseline)html+=`<div class="event-card"><span class="event-copy"><strong>${moduleName(module.module)}: fault status unknown</strong><p>No successful fault scan has been saved yet.</p></span></div>`;else if(!module.codes.length)html+=`<div class="event-card"><span class="event-copy"><strong>${moduleName(module.module)}: no codes in stored snapshot</strong><p>Last complete scan: ${utc(module.lastScanEpoch)}</p></span></div>`;}
 if(!state.faults.eventHistoryAvailable)html+='<p class="list-note">Saved fault-change history unavailable. Stored snapshots remain separate from current ECU availability.</p>';
 if(state.faults.invalidRows)html+='<p class="list-note">'+state.faults.invalidRows+' older-format or invalid event rows were not interpreted as sub-fault records.</p>';
 if(state.faults.truncated)html+='<p class="list-note">Showing the newest saved change events; older events remain on microSD.</p>';
 const events=[...(state.faults.events||[])].reverse();if(events.length)html+='<details class="fault-history"><summary>Fault history ('+events.length+')</summary><p class="list-note">The first scan records faults already present. Later successful scans record newly detected faults and changes. A fault no longer reported is not proof of a repair.</p>'+events.map(e=>`<button class="event-card" data-event="${e.id}"><span class="event-copy"><strong>${escape(e.fault.code)} · ${escape(T1NData.faultEventLabel(e.type))}</strong><p>${moduleName(e.module)} · ${utc(e.epoch)}</p></span><span class="event-arrow">›</span></button>`).join('')+'</details>';
 renderHtml('faultList',html||'<div class="empty-state">No verified fault information available.</div>');
}
function renderSystem(){
 const h=state.health?.history,m=state.health?.monitor,s=state.snapshot?.status;
 const panel=(title,rows)=>`<div class="system-panel"><h2>${title}</h2>${rows.map(([key,val])=>`<div class="system-row"><span>${escape(key)}</span><strong>${escape(val)}</strong></div>`).join('')}</div>`;
 renderHtml('systemGrid',panel('SCANNER & STORAGE',[['Scanner',state.online?'Online':'Offline'],['Firmware',state.online?s?.firmware||'Unknown':'Unknown'],['Diagnostic session',state.online?(s?.connected?moduleName(s.moduleId):'Disconnected'):'Unknown'],['Monitoring',state.online&&m?(m.enabled?'Enabled':'Paused'):'Unknown'],['SD history',state.online&&h?(h.available?'Available':'Unavailable'):'Unknown'],['Writes / errors',state.online&&h?(h.successfulWrites??0)+' / '+(h.writeErrors??0):'Unknown'],['UTC clock',state.online&&h?.clock?.valid?'Valid':'Unknown']])+panel('MODULES & DATA', [0,2,1,3].map(id=>{const module=m?.modules?.find(v=>v.id===id);return[moduleName(id),!state.online?'Unknown':id===1?'Automatic visits disabled':module?.lastConnectionUptimeMs?'Contact '+Math.max(0,Math.floor((Number(s?.uptimeMs||0)-module.lastConnectionUptimeMs)/60000))+' min ago':'No contact this boot'];}).concat([['Fault scans','Engine & EGS supported'],['Storage error',h?.error||m?.error||state.healthError||'None reported']])));
}
let chart;
function historyNotice(text){$('chartUnavailable').hidden=false;$('chartUnavailable').textContent=text;}
async function loadHistory(){
 const token=++state.historyToken,module=state.historyModule,range=state.range,ids=[...state.selected];
 state.series=[];$('trendTitle').textContent=T1NData.metricCatalog[module]?.find(m=>m.id===ids[0])?.label||'Saved history';state.historyError='';state.historyBusy=true;state.historyAt=Date.now();state.zoom=[0,100];$('exportCsv').disabled=true;$('exportSvg').disabled=true;if(chart)chart.clear();historyNotice(ids.length?'Loading saved microSD measurements…':'Choose measurements.');
 try{
  const series=[];let limited=false;
  for(const id of ids){const result=await client.history({module,id,range,force:true});if(token!==state.historyToken)return;const meta=T1NData.metricCatalog[module]?.find(m=>m.id===id);series.push({module,id,label:result.label||meta?.label||id,unit:result.unit||meta?.unit||'',points:result.points});limited=limited||result.truncated;}
  if(token!==state.historyToken)return;state.series=series;state.truncated=limited;
  const count=series.reduce((n,s)=>n+s.points.length,0);$('chartMeta').textContent=count+' saved records · UTC'+(limited?' · newest records only':' · min/avg/max; gaps preserved');
  if(!count)historyNotice('No saved records for this selection.');else{drawChart();$('exportCsv').disabled=false;$('exportSvg').disabled=false;}
 }catch(error){if(token!==state.historyToken)return;state.series=[];state.historyError=error.message;if(chart)chart.clear();historyNotice('SD history unavailable: '+error.message);$('chartMeta').textContent='History request failed';}
 finally{if(token===state.historyToken)state.historyBusy=false;}
}
function drawChart(){
 if(!state.series.some(s=>s.points.length))return;
 if(!chart)chart=echarts.init($('chart'),null,{renderer:'svg'});
 const units=[...new Set(state.series.map(s=>s.unit))],height=units.length>1?units.length*180:203;
 $('chart').style.height=height+'px';$('chartUnavailable').hidden=true;
 const grids=[],xAxes=[],yAxes=[],series=[],colors=['#83d5e8','#b7a7df','#e8ba83','#9bceb8','#df94ac','#a6b9e0','#caca89','#e5a3a0'];
 units.forEach((unit,index)=>{grids.push({left:55,right:18,top:30+index*180,height:units.length>1?119:143});xAxes.push({type:'time',gridIndex:index,axisLabel:{color:'#8fa2ba',fontSize:10,hideOverlap:true,formatter:v=>new Date(v).toISOString().slice(11,16)},axisLine:{lineStyle:{color:'#3b4a5e'}},axisTick:{show:false}});yAxes.push({type:'value',gridIndex:index,scale:true,name:unit,splitNumber:3,nameTextStyle:{color:'#98a9bd',fontSize:10},axisLabel:{color:'#8fa2ba',fontSize:10,formatter:value=>Number(value).toLocaleString(undefined,{maximumFractionDigits:1})},splitLine:{lineStyle:{color:'#2b3748',type:'dashed'}}});});
 state.series.forEach((source,index)=>{const axis=units.indexOf(source.unit),color=colors[index],segments=T1NData.splitGaps(source.points),data=[];
  segments.forEach((segment,part)=>{if(part)data.push([segment[0].t*1000,null]);for(const p of segment)data.push([p.t*1000,p.avg,p.min,p.max,p.count]);});
  if(source.points.some(p=>p.max!==p.min))series.push({type:'custom',name:source.label,itemStyle:{color},id:source.id+'-band',xAxisIndex:axis,yAxisIndex:axis,silent:true,tooltip:{show:false},data:segments.map(segment=>[segment[0].t*1000,segment[0].avg]),clip:true,renderItem:(params,api)=>{const segment=segments[params.dataIndex];if(segment.length===1){const low=api.coord([segment[0].t*1000,segment[0].min]),high=api.coord([segment[0].t*1000,segment[0].max]);return {type:'line',shape:{x1:low[0],y1:low[1],x2:high[0],y2:high[1]},style:{stroke:color,lineWidth:1,opacity:.5}};}return {type:'polygon',shape:{points:segment.map(p=>api.coord([p.t*1000,p.max])).concat([...segment].reverse().map(p=>api.coord([p.t*1000,p.min])))},style:{fill:color,opacity:.12}};}});
  series.push({name:source.label,id:source.id,type:'line',xAxisIndex:axis,yAxisIndex:axis,showSymbol:true,symbolSize:4,connectNulls:false,lineStyle:{color,width:2,type:source.id.toLowerCase().includes('target')?'dashed':'solid'},itemStyle:{color},data});
 });
 units.forEach((unit,index)=>{const points=state.series.filter(s=>s.unit===unit).flatMap(s=>s.points);if(points.length){const lo=Math.min(...points.map(p=>p.min)),hi=Math.max(...points.map(p=>p.max)),pad=Math.max((hi-lo)*.1,Math.abs(lo)*.005,.01);yAxes[index].min=lo>=0?Math.max(0,lo-pad):lo-pad;yAxes[index].max=hi+pad;}});
 chart.setOption({animation:false,color:colors,backgroundColor:'transparent',textStyle:{fontFamily:'system-ui'},grid:grids,xAxis:xAxes,yAxis:yAxes,legend:{type:'scroll',top:0,textStyle:{color:'#a3b7cf',fontSize:9},data:state.series.map(s=>s.label)},tooltip:{trigger:'item',triggerOn:'click',confine:true,backgroundColor:'#202b38',borderColor:'#4c6179',textStyle:{color:'#edf3fa',fontSize:11},formatter:p=>`${escape(p.seriesName)}<br>${new Date(p.value[0]).toISOString().slice(0,19).replace('T',' ')} UTC<br>Avg ${p.value[1]} · min ${p.value[2]} · max ${p.value[3]}<br>${p.value[4]} contributing samples`},dataZoom:[{type:'inside',xAxisIndex:units.map((_,i)=>i),start:state.zoom[0],end:state.zoom[1],filterMode:'none',zoomOnMouseWheel:false,moveOnMouseMove:true}],series},true);chart.resize();
 const first=state.series[0];$('trendTitle').textContent=state.series.length<=2?(first?.label||'Saved history'):'Saved comparison';
}
const popup=app.popup.create({el:'#detail',animate:false,closeOnEscape:true,closeByBackdropClick:true});
function detail(title,eyebrow,html){$('detailTitle').textContent=title;$('detailEyebrow').textContent=eyebrow;$('detailBody').innerHTML=html;popup.open(false);}
function faultDetail(fault,event){state.guideFault=fault;detail(fault.code,moduleName(fault.module)+' · '+T1NData.faultEventLabel(event?.type),`<div class="fault-detail-layout"><div><h2>CODE INFORMATION</h2><p>${escape(fault.description||'Description unavailable')}</p><p>${(fault.subFaultDescriptions||[]).map(escape).join('<br>')}</p>${(fault.referenceNotes||[]).map(note=>'<p class=detail-note>'+escape(note)+'</p>').join('')}${fault.catalogError?'<p class=detail-note>Catalog error: '+escape(fault.catalogError)+'</p>':''}<details class="fault-technical"><summary>Technical details</summary><p>${escape(T1NData.subFaultLabel(fault))}</p><div class="system-row"><span>Raw code / status</span><strong>${fault.rawCode.toString(16).toUpperCase().padStart(4,'0')} / ${escape(fault.rawStatus)}</strong></div></details><div class="system-row"><span>Saved observation</span><strong>${utc(event?.epoch||fault.scanEpoch)}</strong></div></div><div><h2>WHAT THIS MEANS</h2><p>${event?.type==='SUBFAULT_CHANGED'?'The ECU reported a different detailed failure condition for this code.':event?.type==='NEW'?'This code appeared after an earlier complete successful scan.':event?.type==='BASELINE'?'This code was present in the first complete successful scan.':event?.type==='NOT_REPORTED'?'This code was no longer reported in a later complete scan.':'Stored fault data. Current presence requires a complete successful scan.'}</p><h2>TROUBLESHOOTING</h2><p>Troubleshooting uses the recorded fault condition to select a matching procedure.</p><button class="action" data-guide-code="${escape(fault.code)}" data-guide-module="${fault.module}">Troubleshoot</button></div></div>`);}
function metricPicker(){const module=state.draft.module;detail('Choose measurements','SAVED MICROSD HISTORY',`<div class="picker-layout"><select id="pickerModule" aria-label="History module">${Object.keys(T1NData.metricCatalog).map(id=>`<option value="${id}" ${Number(id)===module?'selected':''}>${moduleName(Number(id))}</option>`).join('')}</select><div class="metric-options">${(T1NData.metricCatalog[module]||[]).map(m=>`<label><input type="checkbox" data-select="${m.id}" ${state.draft.selected.has(m.id)?'checked':''}>${escape(m.label)} ${escape(m.unit)}</label>`).join('')}</div><div class="picker-bottom"><span id="pickerStatus" class="muted">Up to 8 series · separate axes for different units</span><button id="pickerDone" class="action">Done</button></div></div>`);}
function navigate(page){state.page=page;app.tab.show('#'+page,false);navigation();if(page==='trends')loadHistory();}
function saveFile(data,name,type){const url=URL.createObjectURL(new Blob([data],{type})),a=document.createElement('a');a.href=url;a.download=name;a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);}
$('app').addEventListener('click',event=>{
 const el=event.target.closest('button');if(!el)return;
 if(el.dataset.page)navigate(el.dataset.page);
 if(el.dataset.guideCode){popup.close(false);navigate('guide');guide.open(state.guideFault);return;}
 if(el.dataset.metric&&el.dataset.warning==='1'){navigate('alerts');return;}
 if(el.dataset.metric){state.historyModule=Number(el.dataset.module);state.selected=new Set([el.dataset.metric]);const pair=T1NData.pairSpecs[el.dataset.metric];if(pair)state.selected.add(pair.target);navigate('trends');}
 if(el.dataset.review==='issues')navigate('alerts');if(el.dataset.review==='faults')navigate('faults');
 if(el.dataset.issue!==undefined){const issue=issues()[Number(el.dataset.issue)];if(issue?.fault)faultDetail(issue.fault,lastEvent(issue.fault));else if(issue)detail(issue.title,issue.severity.toUpperCase(),`<p class="detail-summary">${escape(issue.detail)}</p><p class="detail-note">This is the current reported condition. Persistent sensor alert history and acknowledgment are not available yet.</p>`);}
 if(el.dataset.fault){const fault=currentFaults().find(f=>f.module+':'+f.rawCode===el.dataset.fault);if(fault)faultDetail(fault,lastEvent(fault));}
 if(el.hasAttribute('data-guide-library')){navigate('guide');guide.browse();}
 if(el.dataset.event){const item=state.faults?.events?.find(e=>String(e.id)===el.dataset.event);if(item)faultDetail({...item.fault,module:item.module},item);}
 if(el.id==='chooseMetric'){state.draft={module:state.historyModule,selected:new Set(state.selected)};metricPicker();}
 if(el.id==='pickerDone'){state.historyModule=state.draft.module;state.selected=state.draft.selected;popup.close(false);state.draft=null;loadHistory();}
 if(el.id==='closeDetail')popup.close(false);
 if(el.id==='rangeButton')detail('Time range','SAVED MICROSD HISTORY',`<div class="metric-options">${[['1h','Last hour'],['24h','Last 24 hours'],['7d','Last 7 days'],['30d','Last 30 days'],['all','All retained']].map(([id,label])=>`<button data-range="${id}" class="${state.range===id?'selected':''}">${label}</button>`).join('')}</div>`);
 if(el.dataset.range){state.range=el.dataset.range;$('rangeButton').textContent=el.textContent;popup.close(false);loadHistory();}
 if(el.id==='refreshHistory')loadHistory();
 if(el.id==='zoomIn'){state.zoom=[Math.min(40,state.zoom[0]+10),Math.max(60,state.zoom[1]-10)];drawChart();}
 if(el.id==='zoomOut'){state.zoom=[Math.max(0,state.zoom[0]-10),Math.min(100,state.zoom[1]+10)];drawChart();}
 if(el.id==='resetZoom'){state.zoom=[0,100];drawChart();}
 if(el.id==='exportCsv'&&state.series.length)saveFile(T1NData.exportCsv(state.series),'sprinter-sd-history.csv','text/csv;charset=utf-8');
 if(el.id==='exportSvg'&&chart&&state.series.length)saveFile(chart.renderToSVGString(),'sprinter-sd-history.svg','image/svg+xml');
});
$('app').addEventListener('change',event=>{const el=event.target;if(el.id==='pickerModule'){state.draft={module:Number(el.value),selected:new Set()};metricPicker();}if(el.dataset.select&&state.draft){if(el.checked&&state.draft.selected.size>=8){el.checked=false;$('pickerStatus').textContent='Select at most eight series.';return;}if(el.checked)state.draft.selected.add(el.dataset.select);else state.draft.selected.delete(el.dataset.select);}});
async function refreshHealth(){
 try{const history=await client.historyStatus(),monitor=await client.request('/api/monitor/status');state.health={history,monitor};state.healthError='';}catch(error){state.health=null;state.healthError=error.message;}
 try{const faults=await client.faults();if(!Array.isArray(faults.modules)||!Array.isArray(faults.events))throw Error('Invalid fault response');state.faults=faults;state.faultError='';}catch(error){state.faults=null;state.faultError=error.message;}
 state.healthAt=Date.now();
}
async function poll(){
 try{const snapshot=await client.snapshot();state.snapshot=snapshot;state.online=true;state.error='';const sensors=snapshot.sensors;
  for(const sensor of sensors?.items||[]){const key=sensors.moduleId+':'+sensor.id;if(state.latest.has(key)||state.latest.size<960)state.latest.set(key,{sensor,received:snapshot.receivedMs??Date.now()});}
 }catch(error){state.online=false;state.error=error.message;state.snapshot=null;state.health=null;state.faults=null;state.healthAt=0;state.historyToken++;state.historyBusy=false;state.historyAt=0;if(chart)chart.clear();state.series=[];$('exportCsv').disabled=true;$('exportSvg').disabled=true;if(state.page==='trends')historyNotice('Scanner offline. Saved history cannot be retrieved.');}
 renderLive();if(state.online&&Date.now()-state.healthAt>20000){await refreshHealth();renderLive();}
 if(state.online&&state.page==='trends'&&!state.historyBusy&&Date.now()-state.historyAt>60000)loadHistory();
 setTimeout(poll,state.online?3000:5000);
}
function fit(){const scale=Math.min(window.innerWidth/800,window.innerHeight/480);$('frame').style.width=800*scale+'px';$('frame').style.height=480*scale+'px';$('app').style.transform=`scale(${scale})`;if(chart)chart.resize();}
function initialize(){const wrap=document.createElement('div'),node=$('chart');wrap.className='chart-viewport';node.replaceWith(wrap);wrap.appendChild(node);renderLive();fit();window.addEventListener('resize',fit);setInterval(renderLive,1000);poll();}
initialize();
