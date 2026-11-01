import Framework7 from 'framework7/lite';
import Tabs from 'framework7/components/tabs';
import Popup from 'framework7/components/popup';
import 'framework7/css';
import 'framework7/components/popup/css';
import '../../firmware/sdcard/pi_dashboard.css';
import * as echarts from 'echarts/core';
import {LineChart} from 'echarts/charts';
import {GridComponent,TooltipComponent,LegendComponent,DataZoomComponent} from 'echarts/components';
import {SVGRenderer} from 'echarts/renderers';
Framework7.use([Tabs,Popup]);
echarts.use([LineChart,GridComponent,TooltipComponent,LegendComponent,DataZoomComponent,SVGRenderer]);
const app=new Framework7({el:'#app',name:'Sprinter Health',theme:'md',darkMode:true,touch:{tapHold:false},popup:{animate:false,closeOnEscape:true}});
const $=id=>document.getElementById(id);
const state={page:'health',scenario:'attention',metric:'rail',range:'1h',acknowledged:false,zoom:[0,100]};
const paths={
 health:'M3 12h4l3-7 4 14 3-7h4',trends:'M3 19V5m0 14h18M6 14l4-4 4 3 6-8',alerts:'M12 3 2.5 20h19L12 3Zm0 6v5m0 3h.01',faults:'M7 7V4h10v3m-13 4V8h16v10H4v-3m-2-4h2m16 0h2m-10 0v3m0 2h.01',system:'M12 8a4 4 0 1 0 0 8 4 4 0 0 0 0-8Zm0-6v3m0 14v3M2 12h3m14 0h3M5 5l2 2m10 10 2 2M5 19l2-2M17 7l2-2',coolant:'M10 14.5V5a2 2 0 0 1 4 0v9.5a4 4 0 1 1-4 0Zm2-7v10m5-10h3m-3 4h2',oil:'M8 4h8v5l4 4v7H4v-7l4-4V4Zm-2 12h12M7 2h10',battery:'M3 7h18v12H3V7Zm4-3v3m10-3v3M6 13h4m-2-2v4m6-2h4',rail:'M3 7h18v10H3V7Zm4-3v3m5-3v3m5-3v3M7 17v3m5-3v3m5-3v3',boost:'M5 18a8 8 0 1 1 14 0M12 12l5-5m-5 5-2 5M4 12h2m12 0h2',temp:'M4 7h16v10H4V7Zm4-3v3m8-3v3m-8 10v3m8-3v3M8 10h8m-8 4h8',check:'m5 12 4 4L19 6',clock:'M12 8v5l3 2m6-3a9 9 0 1 1-18 0 9 9 0 0 1 18 0'};
function icon(name){return `<svg class="icon" viewBox="0 0 24 24" aria-hidden="true"><path d="${paths[name]||paths.health}"/></svg>`;}
const cards=[
 {id:'coolant',label:'Coolant temperature',value:'84.4',unit:'°C',icon:'coolant',detail:'Engine / CR2',aside:'View trend'},
 {id:'oilTemp',label:'Oil temperature',value:'116.0',normal:'104.0',unit:'°C',icon:'oil',detail:'Above example rule',aside:'Review alert'},
 {id:'battery',label:'Charging voltage',value:'13.82',unit:'V',icon:'battery',detail:'Engine / CR2',aside:'View trend'},
 {id:'rail',label:'Fuel rail pressure',value:'954',unit:'bar',icon:'rail',detail:'Requested 962 bar',aside:'Δ −8 bar'},
 {id:'boost',label:'Boost / MAP',value:'1,634',unit:'hPa abs',icon:'boost',detail:'Requested 1,638 hPa',aside:'Δ −4 hPa'},
 {id:'temp',label:'Transmission temperature',value:'78.0',unit:'°C',icon:'temp',detail:'Last saved sample',aside:'3 min old'}
];
const metricNames=Object.fromEntries(cards.map(c=>[c.id,c.label]));
function isUnavailable(){return ['stale','offline'].includes(state.scenario);}
function navigation(){
 $('navigation').innerHTML=[['health','Health'],['trends','Trends'],['alerts','Alerts'],['faults','Faults'],['system','System']].map(([id,label])=>{
  const count=state.scenario==='offline'?0:id==='faults'?1:id==='alerts'?(state.scenario==='normal'?1:2):0;
  return `<button data-page="${id}" aria-current="${id===state.page?'page':'false'}">${icon(id)}${label}${count?`<span class="nav-count">${count}</span>`:''}</button>`;
 }).join('');
}
function render(){
 const unavailable=isUnavailable(),offline=state.scenario==='offline',attention=state.scenario==='attention';
 $('connection').innerHTML=offline?'<span><i class="dot bad"></i>Scanner offline</span>':`<span><i class="dot ${unavailable?'warn':''}"></i>${unavailable?'Engine data stale':'Engine data fresh'}</span><span><i class="dot"></i>${unavailable?'SD ready':'SD recording'}</span>`;
 $('healthBanner').innerHTML=`<button class="attention-banner " data-review="${unavailable?'system':attention?'alert':'fault'}">${icon(unavailable?'alerts':attention?'oil':'faults')}<div><strong>${offline?'Scanner connection lost':unavailable?'Live measurements are stale':attention?'Oil temperature needs attention':'New engine fault recorded'}</strong><small>${offline?'Live readings and SD history are unavailable':unavailable?'Current condition cannot be assessed':attention?'116.0 °C · above the example alert rule':'Example code P0XXX · not present in the previous complete scan'}</small></div><div class="banner-side">${unavailable?'System':attention?'Review alert':'1 new fault'} <span>›</span></div></button>`;
 $('healthGrid').innerHTML=cards.map(c=>{
  const warning=attention&&c.id==='oilTemp',old=c.id==='temp',val=unavailable?'—':c.id==='oilTemp'&&!attention?c.normal:c.value;
  return `<button class="health-card ${warning?'warning':''} ${old||unavailable?'stale':''}" data-metric="${c.id}"><span class="card-label">${icon(c.icon)}${c.label}<span class="chevron">›</span></span><span class="card-value">${val}<span class="unit">${c.unit}</span>${old&&!unavailable?'<span class="age">LAST SAMPLE</span>':''}</span><span class="card-bottom"><span>${unavailable?(offline?'Scanner unavailable':'No fresh reading'):c.id==='oilTemp'&&!attention?'Engine / CR2':c.detail}</span><span class="${warning?'warning-text':old?'':'tracking'}">${unavailable?'':warning?'Review alert':c.id==='oilTemp'?'View trend':c.aside}</span></span></button>`;
 }).join('');
 $('alertList').innerHTML=unavailable?`<button class="event-card" data-review="system"><span class="event-symbol">${icon('alerts')}</span><span class="event-copy"><strong>${offline?'Scanner connection lost':'Fresh readings unavailable'}</strong><p>Vehicle condition unknown · history availability is shown separately</p></span><span class="event-tag">UNAVAILABLE</span></button>`:attention?`<button class="event-card" data-review="alert"><span class="event-symbol">${icon('oil')}</span><span class="event-copy"><strong>Oil temperature above example limit</strong><p>116.0 °C · Engine / CR2 · first observed 10:42 UTC</p></span><span class="event-tag">${state.acknowledged?'ACKNOWLEDGED':'WARNING'}</span><span class="event-arrow">›</span></button><p class="list-note">Example persistent warning. Acknowledging records that you have seen it; the condition stays active until valid readings satisfy the rule’s recovery criteria.</p>`:'<div class="empty-state">No active alerts in this example.<br>Missing or stale measurements are shown as unavailable.</div>';
 if(!offline){
  $('alertList').innerHTML+=`<button class="event-card" data-review="fault"><span class="event-symbol">${icon('faults')}</span><span class="event-copy"><strong>New engine fault recorded</strong><p>P0XXX · example code · ${unavailable?'last observed before readings became stale':'detected by the next complete scan'}</p></span><span class="event-tag">NEW DTC</span><span class="event-arrow">›</span></button>`;
 }
 $('faultList').innerHTML=offline?'<div class="empty-state">Scanner offline.<br>Current faults and stored fault events cannot be retrieved.</div>':`<button class="event-card" data-review="fault"><span class="event-symbol">${icon('faults')}</span><span class="event-copy"><strong>P0XXX <span class="muted">/ Example fault</span></strong><p>Engine / CR2 · new since the previous complete successful scan</p></span><span class="event-tag">NEW</span><span class="event-arrow">›</span></button><button class="event-card" data-review="baseline"><span class="event-symbol" style="color:#99aec3;background:#273341">${icon('faults')}</span><span class="event-copy"><strong>Transmission baseline</strong><p>Existing faults stay separate from newly observed faults</p></span><span class="event-tag baseline">BASELINE</span><span class="event-arrow">›</span></button><p class="list-note">P0XXX is a design placeholder, not a real diagnostic code. Failed or incomplete scans never establish that a module has no faults.</p>`;
 const rows=(title,items)=>`<div class="system-panel"><h2>${title}</h2>${items.map(([label,value,warn])=>`<div class="system-row"><span>${label}</span><strong class="${warn?'warning-text':''}">${value}</strong></div>`).join('')}</div>`;
 $('systemGrid').innerHTML=rows('SCANNER & STORAGE', [['Scanner',offline?'Offline':'Online',offline],['Automatic monitoring',offline?'Unknown':'Enabled',offline],['SD history',offline?'Unavailable':'Available',offline],['UTC clock',offline?'Unknown':'Valid',offline],['History source','ESP32 microSD']])+rows('MODULE CONTACT', [['Engine / CR2',offline?'Unknown':unavailable?'Data stale':'Fresh sample',unavailable],['Transmission / EGS','Last sample 3 min ago',true],['ABS','Not qualified',true],['HVAC','No fresh sample',true],['DTC scans','Engine & EGS supported']]);
 $('footerState').textContent=offline?'Scanner unavailable':'microSD history';navigation();
 if(state.page==='trends')drawChart();
}
let chart;
function historyFixture(id){
 // Synthetic fixture rows only. This preview never samples, polls or connects to a device.
 const start=Date.UTC(2026,10,1,10,0);const shapes=[0,10,7,24,30,25,20,38,45,43,34,29,40,47,39,32,45,50,47,55,62,55,49,59,66,57,64,70,65,59];
 const base=id==='rail'?900:id==='boost'?1550:id==='coolant'?82:id==='oilTemp'?103:id==='battery'?13.7:74;
 const scale=id==='rail'?1.2:id==='boost'?2:id==='battery'?.001:.12;
 return shapes.map((v,i)=>({t:start+i*60000,avg:i>=12&&i<=15?null:base+v*scale,target:i>=12&&i<=15?null:base+v*scale+(id==='rail'?8:id==='boost'?4:0)}));
}
function drawChart(){
 if(!chart)chart=echarts.init($('chart'),null,{renderer:'svg'});
 $('trendTitle').textContent=metricNames[state.metric];
 $('chartUnavailable').hidden=state.scenario!=='offline';
 if(state.scenario==='offline'){$('chartUnavailable').textContent='Scanner offline. Saved history cannot be retrieved.';chart.clear();return;}
 const rows=historyFixture(state.metric),card=cards.find(c=>c.id===state.metric),paired=['rail','boost'].includes(state.metric);
 const series=[{name:'Actual',type:'line',data:rows.map(p=>[p.t,p.avg]),showSymbol:false,symbolSize:5,connectNulls:false,lineStyle:{width:2.4},itemStyle:{color:'#83d5e8'}}];
 if(paired)series.push({name:'Requested',type:'line',data:rows.map(p=>[p.t,p.target]),showSymbol:false,connectNulls:false,lineStyle:{width:1.6,type:'dashed'},itemStyle:{color:'#b7a7df'}});
 chart.setOption({animation:false,textStyle:{fontFamily:'system-ui',fontSize:10},backgroundColor:'transparent',legend:{show:paired,top:3,left:48,itemHeight:3,itemWidth:14,textStyle:{color:'#a2b5cb',fontSize:10}},grid:{left:52,right:18,top:36,bottom:30},tooltip:{trigger:'axis',triggerOn:'click',confine:true,backgroundColor:'#202b38',borderColor:'#4a5c71',textStyle:{fontSize:11,color:'#edf3fa'},axisPointer:{type:'line'},order:'seriesAsc',formatter:params=>{const p=params.find(p=>p.value?.[1]!=null);if(!p)return '';return new Date(p.value[0]).toISOString().replace('T',' ').slice(0,19)+' UTC<br>'+params.filter(p=>p.value?.[1]!=null).map(p=>p.marker+p.seriesName+': '+Number(p.value[1]).toFixed(1)+' '+card.unit).join('<br>')}},xAxis:{type:'time',min:rows[0].t,max:rows.at(-1).t,axisLine:{lineStyle:{color:'#3b4a5e'}},splitLine:{show:false},axisTick:{show:false},axisLabel:{color:'#7f92ab',hideOverlap:true,formatter:v=>new Date(v).toISOString().slice(11,16)}},yAxis:{type:'value',scale:true,name:card.unit,nameTextStyle:{color:'#899bb2',fontSize:10,padding:[0,0,0,-25]},splitNumber:3,splitLine:{lineStyle:{color:'#293546',type:'dashed'}},axisLabel:{color:'#8a9cb4',fontSize:10}},dataZoom:[{type:'inside',start:state.zoom[0],end:state.zoom[1],filterMode:'none',zoomOnMouseWheel:false,moveOnMouseMove:true}],series},true);
 $('chartMeta').textContent=`${rows.filter(p=>p.avg!==null).length} example SD records · UTC · missing interval preserved`;
 chart.resize();
}
const popup=app.popup.create({el:'#detail',animate:false,closeOnEscape:true,closeByBackdropClick:true});
function openDetail(type){
 const titles={alert:['ACTIVE WARNING','Oil temperature'],fault:['NEW FAULT · ENGINE / CR2','P0XXX · Example fault'],baseline:['DTC COMPARISON','Transmission baseline'],metrics:['SAVED HISTORY','Choose a measurement'],range:['SAVED HISTORY','Time range']};
 const [eyebrow,title]=titles[type];$('detailEyebrow').textContent=eyebrow;$('detailTitle').textContent=title;
 if(type==='alert')$('detailBody').innerHTML=`<p class="detail-summary">Oil temperature is above the configured limit in this example.</p><div class="evidence"><div>Observed<strong>116.0 °C</strong></div><div>Example limit<strong>115.0 °C</strong></div><div>First observed<strong>10:42 UTC</strong></div></div><p class="detail-note">Preview rule only. Production limits, duration and recovery hysteresis require vehicle validation and will be evaluated by the ESP32.</p><button id="ackAlert" class="action ${state.acknowledged?'acknowledged':''}">${state.acknowledged?'Acknowledged · condition still active':'Acknowledge warning'}</button>`;
 if(type==='fault')$('detailBody').innerHTML=`<div class="fault-detail-layout"><div><h2>WHAT WAS OBSERVED</h2><p>A new code appeared after an earlier successful, complete scan. It is distinct from faults present at the first baseline scan.</p><div class="system-row"><span>Source</span><strong>Engine / CR2</strong></div><div class="system-row"><span>First / last observed</span><strong>Example · 10:42 / 10:44 UTC</strong></div></div><div><h2>CODE INFORMATION</h2><p>P0XXX is a placeholder. A verified code definition and raw status will appear here when supplied by the diagnostic API.</p><h2>TROUBLESHOOTING</h2><p>No verified guide is available for this example. Guidance will be specific to the code and module.</p></div></div><p class="detail-note">A fault identifies a condition to investigate; it does not by itself confirm that a component needs replacement.</p>`;
 if(type==='baseline')$('detailBody').innerHTML='<p class="detail-summary">The first successful complete scan establishes the baseline. Codes already present are shown as existing faults.</p><div class="evidence"><div>Classification<strong>Baseline</strong></div><div>Module<strong>EGS</strong></div><div>Last scan<strong>Example</strong></div></div><p class="detail-note">Only a subsequent successful complete scan can establish a new fault, a changed status, or a code no longer reported. Communication failure remains unknown.</p>';
 if(type==='metrics')$('detailBody').innerHTML=`<div class="metric-options">${cards.map(c=>`<button data-select="${c.id}" class="${state.metric===c.id?'selected':''}">${c.label}</button>`).join('')}</div><div class="picker-bottom"><span class="muted">Actual / requested values are paired automatically.</span><button id="pickerDone" class="action">Done</button></div>`;
 if(type==='range')$('detailBody').innerHTML='<div class="metric-options">'+[['1h','Last hour'],['24h','Last 24 hours'],['7d','Last 7 days'],['30d','Last 30 days']].map(([id,label])=>`<button data-range="${id}" class="${state.range===id?'selected':''}">${label}</button>`).join('')+'</div><p class="detail-note">Design preview uses one fixed example dataset. Production ranges load the corresponding saved SD tier.</p><div class="picker-bottom"><span></span><button id="pickerDone" class="action">Done</button></div>';
 popup.open(false);
}
function navigate(page){state.page=page;app.tab.show('#'+page,false);navigation();if(page==='trends')requestAnimationFrame(drawChart);}
$('app').addEventListener('click',event=>{
 const el=event.target.closest('button');if(!el)return;
 if(el.dataset.page)navigate(el.dataset.page);
 if(el.dataset.metric){state.metric=el.dataset.metric;state.zoom=[0,100];navigate('trends');}
 if(el.dataset.review){if(el.dataset.review==='system')navigate('system');else openDetail(el.dataset.review);}
 if(el.dataset.select){state.metric=el.dataset.select;state.zoom=[0,100];openDetail('metrics');drawChart();}
 if(el.dataset.range){state.range=el.dataset.range;$('rangeButton').textContent=el.textContent;openDetail('range');}
 if(['closeDetail','pickerDone'].includes(el.id))popup.close(false);
 if(el.id==='ackAlert'){state.acknowledged=true;render();openDetail('alert');}
 if(el.id==='chooseMetric')openDetail('metrics');
 if(el.id==='rangeButton')openDetail('range');
 if(el.id==='zoomIn'){state.zoom=[Math.min(40,state.zoom[0]+10),Math.max(60,state.zoom[1]-10)];drawChart();}
 if(el.id==='zoomOut'){state.zoom=[Math.max(0,state.zoom[0]-10),Math.min(100,state.zoom[1]+10)];drawChart();}
 if(el.id==='resetZoom'){state.zoom=[0,100];drawChart();}
});
$('scenario').addEventListener('change',()=>{state.scenario=$('scenario').value;popup.close(false);render();});
function fit(){const width=Math.min(800,document.body.clientWidth-24),scale=width/800;$('frame').style.width=width+'px';$('frame').style.height=480*scale+'px';$('app').style.transform=`scale(${scale})`;if(chart)chart.resize();}
window.addEventListener('resize',fit);render();fit();
window.preview={state,navigate,render,getChart:()=>chart};
