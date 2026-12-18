/* Shared display model. Measurements are never collected or persisted here.
 * History comes only from /api/history/data; failures never return cached rows. */
(function (root, factory) {
  const api = factory();
  if (typeof module === 'object' && module.exports) module.exports = api;
  else root.T1NData = api;
})(typeof globalThis !== 'undefined' ? globalThis : this, function () {
  'use strict';
  const MAX_POINTS = 200, MAX_SERIES = 8, FRESH_MS = 24000;
  // Presentation only: ECU values, validation, alert thresholds and SD records
  // retain their native units. All displays and exports use these conversions.
  const US_UNITS=Object.freeze({
    '°C':['°F',1.8,32,1], 'km/h':['mph',1/1.609344,0,1],
    'km':['mi',1/1.609344,0,1], 'bar':['psi',14.503773773,0,1],
    'hPa':['psi',0.014503773773,0,1], 'mbar':['psi',0.014503773773,0,1],
    'Nm':['lb-ft',0.737562149277,0,1], 'mm':['in',1/25.4,0,2],
    'L':['US gal',1/3.785411784,0,2], 'kg/h':['lb/hr',2.20462262185,0,1],
    'g/s':['lb/hr',7.93664143866,0,1], 'mg/stroke':['gr/stroke',0.015432358353,0,3]
  });
  function displayUnit(unit){return US_UNITS[unit]?.[0]||unit||'';}
  function displayMeasurement(value,unit,{delta=false}={}){
    const rule=US_UNITS[unit];
    if(value===null||value===undefined||String(value).trim()===''||!Number.isFinite(Number(value)))return {value,unit:displayUnit(unit)};
    return {value:rule?Number(value)*rule[1]+(delta?0:rule[2]):Number(value),unit:displayUnit(unit)};
  }
  function formatMeasurement(value,unit,options){
    const converted=displayMeasurement(value,unit,options),digits=US_UNITS[unit]?.[3]??2;
    return {...converted,value:typeof converted.value==='number'?converted.value.toLocaleString('en-US',{maximumFractionDigits:digits,useGrouping:true}):String(converted.value??'—')};
  }
  // Presentation for current EGS fault rows only. Never attach these values to
  // saved events or notifications; callers choose the current row explicitly.
  function freezeFrameHtml(fault){
    if(fault?.module!==2)return '';
    const esc=v=>String(v??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
    const frame=fault.freezeFrame;
    const unavailable='<p>Snapshot unavailable.</p>';
    let body=unavailable;
    if(frame?.state==='failed')body='<p>Snapshot read failed.</p>';
    else if(frame?.state==='available'&&frame.first&&typeof frame.first==='object'){
      const value=(v,unit)=>{
        if(v===null||v===undefined||typeof v!=='number'||!Number.isFinite(v))return 'Not available';
        const formatted=formatMeasurement(v,unit);return esc(formatted.value)+' '+esc(formatted.unit);
      };
      const label=v=>typeof v==='string'&&v.trim()?esc(v):'Not available';
      const section=(title,f)=>'<h4>'+title+'</h4><dl>'+[
        ['Recorded mileage',value(f.odometerKm,'km')],['Battery voltage',value(f.batteryV,'V')],
        ['Transmission temperature',value(f.temperatureC,'°C')],['Output speed',value(f.outputRpm,'rpm')],
        ['Turbine speed',value(f.turbineRpm,'rpm')],['Actual gear',label(f.actualGear)],
        ['Target gear',label(f.targetGear)],['Selector',label(f.selector)]
      ].map(([name,v])=>'<div class="freeze-row"><dt>'+name+'</dt><dd>'+v+'</dd></div>').join('')+'</dl>';
      body=section('First occurrence',frame.first);
      if(frame.history==='first-and-last')body+=frame.last&&typeof frame.last==='object'?section('Last occurrence',frame.last):'<p>Last occurrence unavailable.</p>';
      else if(frame.history!=='first-only')body+='<p>Last occurrence availability unknown.</p>';
    }
    return '<section class="fault-freeze"><h3>Freeze frame</h3><p>Recorded values, not live data.</p>'+body+'</section>';
  }
  function displayExpected(text){
    // Convert complete numeric ranges together, rather than relabeling a metric
    // bound. This applies to scanner-generated hints, never source procedures.
    return String(text||'').replace(/([-+−]?(?:\d+(?:\.\d+)?|\.\d+))(?:\s*([–—-])\s*([-+−]?(?:\d+(?:\.\d+)?|\.\d+)))?\s*(mm³\/stroke|mg\/stroke|km\/h|kg\/h|g\/s|°C|hPa|mbar|bar|Nm|mm|km|L)(?=$|[\s·,;])/g,
      (_,first,dash,last,unit)=>formatMeasurement(Number(first.replace('−','-')),unit).value+(dash?dash+formatMeasurement(Number(last.replace('−','-')),unit).value:'')+' '+displayUnit(unit));
  }
  function displaySeries(series){
    return prepareSeries(series).map(s=>({...s,unit:displayUnit(s.unit),points:s.points.map(p=>({...p,
      min:displayMeasurement(p.min,s.unit).value,avg:displayMeasurement(p.avg,s.unit).value,max:displayMeasurement(p.max,s.unit).value}))}));
  }

  const pairSpecs = Object.freeze({
    rpm: {target:'idleTarget',title:'Engine speed',targetLabel:'IDLE TARGET'},
    lowFuel: {target:'lowFuelMin',title:'Low-side fuel pressure',mode:'min',targetLabel:'ECU MINIMUM'},
    boost: {target:'boostTarget',title:'Boost / MAP'},
    rail: {target:'railTarget',title:'Rail pressure'},
    gear: {target:'targetGear',title:'Gear',mode:'gear'},
    converterSlip: {target:'converterTargetSlip',title:'Converter slip'},
    shiftCurrentActual: {target:'shiftCurrentTarget',title:'Shift regulator current'},
    modCurrentActual: {target:'modCurrentTarget',title:'Modulating regulator current'}
  });
  const metricCatalog = Object.freeze({
    0: [ ['rpm','Engine RPM','rpm'], ['idleTarget','Idle-speed target','rpm'],
      ['speed','Vehicle speed','km/h'], ['coolant','Coolant temperature','°C'],
      ['oilTemp','Engine oil temperature','°C'], ['battery','Battery voltage','V'],
      ['rail','Rail pressure actual','bar'], ['railTarget','Rail pressure target','bar'],
      ['boost','Boost / MAP actual','hPa'], ['boostTarget','Boost target','hPa'],
      ['load','Calculated engine load','%'], ['lowFuel','Low-side fuel pressure','bar'],
      ['lowFuelMin','Low-side pressure ECU minimum','bar'] ],
    2: [ ['temp','Transmission temperature','°C'], ['gear','Actual gear',''],
      ['targetGear','Target gear',''], ['converterSlip','Converter slip actual','rpm'],
      ['converterTargetSlip','Converter slip target','rpm'], ['battery','TCM battery voltage','V'],
      ['speed','Rear-wheel vehicle speed','km/h'], ['engineRpm','Engine RPM received by EGS','rpm'],
      ['outputRpm','Output shaft RPM','rpm'], ['turbineRpm','Turbine RPM','rpm'] ]
  });
  Object.keys(metricCatalog).forEach(module => {
    metricCatalog[module].forEach((row,i) => {
      metricCatalog[module][i] = Object.freeze({module:Number(module),id:row[0],label:row[1],unit:row[2]});
    });
    Object.freeze(metricCatalog[module]);
  });
  const faultFamilies=Object.freeze(['cr2','abs','egs','hzr','ewm','ki']);
  const catalogFamilies=Object.freeze(['cr2','cr3','egs','ewm','abs','esp','airbag','alarm','ki','radio','park','wsp','zv','hzr','zhe','zuh']);
  const faultFamilyLabels=Object.freeze({cr2:'Engine / CR2',cr3:'Engine / CR3',egs:'Transmission / EGS',ewm:'Shifter / EWM',abs:'ABS brakes',esp:'Stability / ESP',airbag:'Airbag / SRS',alarm:'Alarm / SSM',ki:'Instrument cluster',radio:'Radio',park:'Park assist',wsp:'Immobilizer / SKREEM',zv:'Central locking / RKE',hzr:'Heating & A/C',zhe:'Cabin heater',zuh:'Heater booster'});
  function sensorCategory(module,item){
    const id=item.id,label=item.label||'';
    if(/^g[0-9a-f]+_b\d+$/i.test(id)||/\braw\b/i.test(label))return 'Raw readings';
    if(/temp|coolant|intake|egt|hzOutside|hzCabin|hzEvap|hzOutlet|kiOutside/i.test(id)||item.unit==='°C')return 'Temperatures';
    if(/battery|voltage|sensor5v|supply|lowFuelRaw/i.test(id)||item.unit==='V')return 'Electrical';
    if(/wheel|brake|pump|outletFL/i.test(id)&&module===1)return 'Wheels & brakes';
    if(module===3)return 'Climate';
    if(/fuel|rail|drvCurrent|cylCorr/i.test(id))return 'Fuel & injection';
    if(/boost|maf|atmos|egr|airMass/i.test(id))return 'Air & boost';
    if(module===2&&/gear|rpm|slip|pressure|current|torque|converter|selector|program|^n[23]$|tcc/i.test(id))return 'Transmission';
    if(/rpm|speed|load|pedal|torque|oilLevel|oilQuality/i.test(id))return 'Engine & driving';
    if(!item.unit||/switch|command|status|limp|kickdown|upshift|downshift/i.test(label))return 'Controls & status';
    return 'Other readings';
  }
  function faultSearchUrl(fault){
    const family=fault.family||faultFamilies[fault.module];
    return 'https://www.google.com/search?q='+encodeURIComponent([fault.code,'T1N OM612',faultFamilyLabels[family]||family].filter(Boolean).join(' '));
  }
  function validSubFault(module,sub){
    const kind=module===0?'cr2-mask':module===2?'egs-symptom':null;
    return !!sub&&sub.state==='known'&&sub.kind===kind&&Number.isInteger(sub.value)&&sub.value>=0&&sub.value<=255;
  }
  function subFaultLabel(fault){
    const s=fault.subFault;
    if(!validSubFault(fault.module,s))return 'Sub-fault '+(s?.state||'unknown')+(Number.isInteger(s?.nrc)?' (NRC 0x'+s.nrc.toString(16).toUpperCase()+')':'');
    return (s.kind==='cr2-mask'?'Failure mask ':'Symptom ')+s.value+' (0x'+s.value.toString(16).toUpperCase().padStart(2,'0')+')';
  }
  function matchingGuideIndexes(fault,entries){
    if(!validSubFault(fault.module,fault.subFault))return null;
    if(fault.referenceConflict||fault.catalogError)return [];
    const sub=fault.subFault;
    return entries.map((entry,index)=>({entry,index})).filter(({entry})=>entry.selector?.verified===true&&entry.selector.kind===sub.kind&&Array.isArray(entry.selector.values)&&entry.selector.values.some(value=>Number.isInteger(value)&&value>=0&&value<=255&&(sub.kind==='cr2-mask'?value>0&&(value&(value-1))===0&&(sub.value&value)===value:sub.value===value))).map(item=>item.index);
  }
  // Pure metadata resolver. This never reads sensors, starts polling or manufactures evidence.
  function faultMetrics(fault,index) {
    if(index?.schemaVersion!==1||index.family!==faultFamilies[fault.module]||index.code!==fault.code||
       !Array.isArray(index.variants)||index.variants.length>64||!Array.isArray(index.catalogConditions)||index.catalogConditions.length>64)
      throw failure('INVALID_METRIC_MAPPING','Metric mapping does not match this module/code');
    if(fault.referenceConflict||fault.catalogError)return {status:'review-required',match:'none',metrics:[]};
    const all=[...index.variants,...index.catalogConditions];
    if(all.some(p=>!Array.isArray(p.metrics)||p.metrics.length>MAX_SERIES||p.metrics.some(m=>m.module!==fault.module||
        !/^[a-z0-9_]+$/i.test(m.id)||typeof m.label!=='string'||!['primary','supporting','context'].includes(m.role))))
      throw failure('INVALID_METRIC_MAPPING','Invalid sensor identity or metric list');
    const plans=all.filter(p=>p.status!=='review-required');
    const matched=matchingGuideIndexes(fault,plans)||[];
    let chosen,match;
    if(matched.length){chosen=matched.map(i=>plans[i]);match='sub-fault';}
    else{
      // A general code view contains only readings common to every documented condition.
      chosen=plans;match='general-code';
      if(plans.length!==all.length)return {status:'review-required',match:'none',metrics:[]};
    }
    if(chosen.some(p=>p.referenceConflict))return {status:'review-required',match:'none',metrics:[]};
    const byId=new Map(),roles={primary:0,supporting:1,context:2};
    for(const plan of chosen)for(const metric of plan.metrics){
      if(match==='general-code'&&!chosen.every(p=>p.metrics.some(m=>m.id===metric.id)))continue;
      const previous=byId.get(metric.id);
      if(!previous||roles[metric.role]<roles[previous.role])byId.set(metric.id,{...metric});
    }
    if(match==='general-code')for(const metric of byId.values()){
      const rank=Math.max(...chosen.map(p=>roles[p.metrics.find(m=>m.id===metric.id).role]));
      metric.role=Object.keys(roles).find(role=>roles[role]===rank);
    }
    const metrics=[...byId.values()].sort((a,b)=>roles[a.role]-roles[b.role]).slice(0,MAX_SERIES);
    const unavailable=[...new Set(chosen.flatMap(p=>p.unavailable||[]))];
    let unmappedMask=0;
    if(match==='sub-fault'&&fault.subFault.kind==='cr2-mask'){
      const covered=chosen.flatMap(p=>p.selector.values).reduce((mask,value)=>mask|value,0);
      unmappedMask=fault.subFault.value&~covered;
    }
    return {status:chosen.length&&chosen.every(p=>p.status==='unsupported-module')?'unsupported-module':unmappedMask?'partial':metrics.some(m=>m.role!=='context')?'associated':metrics.length?'context-only':'unmapped',
      match,metrics,unavailable,unmappedMask};
  }
  function resolveFault(fault,module,catalog){
    const result={...fault,module,family:faultFamilies[module],description:'',subFaultDescriptions:[],catalogError:'',referenceNotes:[],referenceConflict:false};
    const records=catalog.records.filter(r=>r.code===fault.code);
    result.description=[...new Set(records.map(r=>r.label).filter(Boolean))].join(' / ')||'Code not present in this module’s reference catalog';
    if(validSubFault(module,fault.subFault)){
      const sub=fault.subFault;
      const selected=records.filter(r=>r.subFault!==null&&(sub.kind==='cr2-mask'?r.subFault>0&&(sub.value&r.subFault)===r.subFault:r.subFault===sub.value));
      result.subFaultDescriptions=[...new Set(selected.map(r=>r.definitionMeaning||r.meaning||r.label))];
      result.referenceNotes=[...new Set(selected.flatMap(r=>r.notes||[]))];
      result.referenceConflict=selected.some(r=>r.definitionMeaning&&r.meaning&&r.definitionMeaning!==r.meaning&&r.notes?.some(note=>/differs|guide says/i.test(note)));
      if(!result.subFaultDescriptions.length)result.subFaultDescriptions=['No verified description for the returned sub-fault value'];
    }
    return result;
  }
  function failure(code, message) { return Object.assign(new Error(message), {code}); }
  function yes(value) { return value === true || value === 1; }
  function normalizeSensor(item) {
    if (!item || typeof item.id !== 'string') throw failure('INVALID_SENSORS','Invalid sensor record');
    const age = Number(item.ageMs), sample = Number(item.sampleMs);
    const timingValid = Number.isFinite(age) && age >= 0 && Number.isFinite(sample) && sample >= 0;
    return Object.assign({}, item, {valid:yes(item.valid),stale:yes(item.stale) || !timingValid,
      ageMs:timingValid ? age : Infinity,sampleMs:timingValid ? sample : null});
  }
  function sensorFresh(item, receivedMs, nowMs) {
    if(item?.source==='microSD')return false; // Recorded values are not live vehicle-health evidence.
    if (!item || !yes(item.valid) || yes(item.stale)) return false;
    const age = Number(item.ageMs), sample = Number(item.sampleMs);
    const received = Number(receivedMs), now = Number(nowMs === undefined ? Date.now() : nowMs);
    return Number.isFinite(age) && age >= 0 && Number.isFinite(sample) && sample >= 0 &&
      Number.isFinite(received) && Number.isFinite(now) && now >= received && age + now - received <= FRESH_MS;
  }
  function pairDelta(actual, target, options) {
    const opts = options || {}, now = opts.nowMs === undefined ? Date.now() : opts.nowMs;
    const received = opts.receivedMs === undefined ? now : opts.receivedMs;
    const invalid = reason => ({valid:false,value:null,unit:actual && actual.unit || '',reason});
    if (!sensorFresh(actual,received,now) || !sensorFresh(target,received,now)) return invalid('Measurements unavailable or stale');
    if (Math.abs(actual.sampleMs-target.sampleMs) > (opts.maxSkewMs === undefined ? 2000 : opts.maxSkewMs))
      return invalid('Measurements are not time-aligned');
    if (actual.unit !== target.unit) return invalid('Measurement units differ');
    if (String(actual.value).trim() === '' || String(target.value).trim() === '') return invalid('Comparison is not numeric');
    const a = Number(actual.value), b = Number(target.value);
    if (!Number.isFinite(a) || !Number.isFinite(b)) return invalid('Comparison is not numeric');
    return {valid:true,value:a-b,unit:actual.unit,reason:''};
  }
  function validatePoints(points) {
    if (!Array.isArray(points) || points.length > MAX_POINTS) throw failure('INVALID_HISTORY','History points exceed the response limit');
    const rows = points.map(p => {
      if (!p || !Number.isFinite(p.t) || p.t <= 0 || p.t > 4294967295 || !Number.isFinite(p.min) || !Number.isFinite(p.avg) ||
        !Number.isFinite(p.max) || p.min > p.avg || p.avg > p.max || !Number.isInteger(p.count) || p.count < 1 ||
        ![0,1,2].includes(p.tier)) throw failure('INVALID_HISTORY','Malformed SD history record');
      return Object.assign({},p);
    });
    return rows.sort((a,b) => a.t-b.t);
  }
  function validateHistory(data, query) {
    if (!data || data.ok !== true) throw failure(data && data.code || 'HISTORY_UNAVAILABLE',data && data.error || 'SD history unavailable');
    if (data.schemaVersion !== 1 || data.storage !== 'microSD' || Number(data.module) !== query.module ||
      data.id !== query.id || data.range !== query.range || !data.recording ||
      data.recording.minimumChangeSeconds !== 10 || data.recording.heartbeatSeconds !== 1800)
      throw failure('INVALID_HISTORY','Unsupported SD history response');
    const points = validatePoints(data.points);
    if (data.count !== points.length || typeof data.truncated !== 'boolean') throw failure('INVALID_HISTORY','History count mismatch');
    return Object.assign({},data,{points});
  }
  function clone(value) { return JSON.parse(JSON.stringify(value)); }
  function createClient(options) {
    const opts = options || {}, fetcher = opts.fetchImpl || globalThis.fetch.bind(globalThis);
    const now = opts.now || Date.now, base = (opts.baseUrl || '').replace(/\/$/,'');
    const cache = new Map(), pending = new Map(), catalogs = new Map(), guideIndexes = new Map();
    let queue = Promise.resolve(), historyQueue = Promise.resolve(), cacheGeneration = 0;
    function serialize(task) {
      const result = queue.then(task);
      queue = result.catch(() => {});
      return result;
    }
    async function getRaw(path) {
      if (typeof path !== 'string' || !/^\/api\/[a-z0-9/_?=&%.+-]+$/i.test(path)) throw failure('INVALID_PATH','Expected an API GET path');
      const controller = typeof AbortController !== 'undefined' ? new AbortController() : null;
      const timeout = controller ? setTimeout(() => controller.abort(),12000) : null;
      try {
        const response = await fetcher(base+path,{method:'GET',cache:'no-store',signal:controller ? controller.signal : undefined});
        let data;
        try { data = await response.json(); } catch (err) { throw failure('INVALID_JSON','Scanner returned malformed JSON'); }
        if (!data || typeof data !== 'object' || Array.isArray(data)) throw failure('INVALID_JSON','Scanner returned an invalid object');
        return {response,data};
      } finally { if (timeout) clearTimeout(timeout); }
    }
    const get = path => serialize(() => getRaw(path));
    async function request(path) {
        const {response,data} = await get(path);
        if (!response.ok) throw failure(data.code || 'HTTP_'+response.status,data.error || 'Scanner request failed ('+response.status+')');
        return data;
    }
    function faultAction(action,fields) {
      return serialize(async()=>{
        const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),12000);
        try{
          const response=await fetcher(base+'/api/monitor/faults/'+action,{method:'POST',cache:'no-store',signal:controller.signal,headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(fields).toString()});
          const data=await response.json();
          if(!response.ok)throw failure(data.code||'FAULT_ACTION_FAILED',data.error||'Fault action failed');
          return data;
        }finally{clearTimeout(timer);}
      });
    }
    async function snapshot() {
      const status = await request('/api/status');
      if (!Number.isInteger(status.moduleId)) throw failure('INVALID_STATUS','Invalid scanner status');
      try {
        const sensors = await request('/api/sensors');
        if (typeof sensors.module !== 'string' || !Array.isArray(sensors.items) || sensors.items.length > 256)
          throw failure('INVALID_SENSORS','Invalid scanner sensor response');
        if (status.module && status.module !== sensors.module)
          throw failure('MODULE_CHANGED','Diagnostic module changed during refresh');
        return {online:true,receivedMs:now(),status,sensors:{module:sensors.module,moduleId:status.moduleId,items:sensors.items.map(normalizeSensor)}};
      } catch (err) {
        return {online:true,receivedMs:now(),status,sensors:{module:status.module,moduleId:status.moduleId,items:[]},
          sensorsError:err.message || 'Sensor readings unavailable',sensorsErrorCode:err.code || 'SENSORS_UNAVAILABLE'};
      }
    }
    async function latest(module){
      module=Number(module);if(!Number.isInteger(module)||module<0||module>5)throw failure('INVALID_MODULE','Invalid saved-value module');
      const items=[],ids=new Set();let offset=0;
      for(let page=0;page<5;page++){
        const data=await request('/api/history/latest?module='+module+'&offset='+offset);
        if(data.ok!==true||data.schemaVersion!==1||data.storage!=='microSD'||data.source!=='persisted-record-cache'||data.module!==module||!Array.isArray(data.items)||data.items.length>32||data.count!==data.items.length)
          throw failure('INVALID_SAVED_VALUES','Invalid saved-value response');
        for(const item of data.items){
          if(typeof item.id!=='string'||ids.has(item.id)||typeof item.label!=='string'||typeof item.unit!=='string'||!Number.isFinite(item.value)||!Number.isInteger(item.recordedEpoch)||item.recordedEpoch<1609459200||item.source!=='microSD')
            throw failure('INVALID_SAVED_VALUES','Invalid saved measurement');
          ids.add(item.id);
          const ageMs=data.clockValid&&data.now>=item.recordedEpoch?(data.now-item.recordedEpoch)*1000:Infinity;
          items.push({...item,valid:true,stale:!Number.isFinite(ageMs)||ageMs>FRESH_MS,ageMs,sampleMs:null,state:'neutral'});
        }
        if(data.nextOffset===null)return {module,items,receivedMs:now(),source:'microSD'};
        if(!Number.isInteger(data.nextOffset)||data.nextOffset!==offset+data.items.length||data.nextOffset<=offset||data.nextOffset>=160)
          throw failure('INVALID_SAVED_VALUES','Invalid saved-value pagination');
        offset=data.nextOffset;
      }
      throw failure('INVALID_SAVED_VALUES','Saved-value response exceeds 160 measurements');
    }
    async function faultCatalog(family){
      if(!catalogFamilies.includes(family))throw failure('INVALID_MODULE','Unsupported fault catalog module');
      if(catalogs.has(family))return catalogs.get(family);
      const result=await request('/api/sd/file?name=dtc-catalog-'+family+'.json');
      if(result.schemaVersion!==1||result.family!==family||!Array.isArray(result.records)||result.records.length>600||result.records.some(r=>typeof r.code!=='string'||typeof r.label!=='string'||typeof r.meaning!=='string'||r.subFault!==null&&(!Number.isInteger(r.subFault)||r.subFault<0||r.subFault>255)))throw failure('INVALID_CATALOG','Invalid module fault catalog');
      catalogs.set(family,result);return result;
    }
    async function guideAvailability(fault){
      const family=fault.family||faultFamilies[fault.module],code=fault.code;
      if(!catalogFamilies.includes(family)||!/^(?:[PCBU][0-9A-F]{4}|N[0-9A-F]{4}|[0-9A-F]{1,5})$/.test(code))
        return {available:false,reason:'No troubleshooting steps are available for this code.'};
      const key=family+':'+code;
      if(!guideIndexes.has(key)){
        const loading=request('/api/sd/file?name=dtc-guide-'+family+'-'+code+'.json').then(index=>{
          if(index.schemaVersion!==3||index.family!==family||index.code!==code||!Array.isArray(index.variants)||index.variants.length>64||index.variants.some(v=>!Number.isInteger(v.stepCount)||v.stepCount<0))
            throw failure('INVALID_GUIDE','Invalid troubleshooting index');
          return index;
        }).catch(error=>{
          if(['ASSET_NOT_FOUND','HTTP_404'].includes(error.code))return null;
          guideIndexes.delete(key);throw error;
        });
        guideIndexes.set(key,loading);
        while(guideIndexes.size>64)guideIndexes.delete(guideIndexes.keys().next().value);
      }
      const index=await guideIndexes.get(key);
      if(!index||!index.variants.some(v=>v.stepCount>0))return {available:false,reason:'No troubleshooting steps are available for this code.'};
      const matched=matchingGuideIndexes(fault,index.variants),variants=matched===null?index.variants:matched.map(i=>index.variants[i]);
      return variants.some(v=>v.stepCount>0)?{available:true,reason:''}:{available:false,reason:'No verified troubleshooting steps are available for this fault condition.'};
    }
    async function faults(){
      const data=await request('/api/monitor/faults');
      if(data.schemaVersion!==2||!Array.isArray(data.modules)||!Array.isArray(data.events))throw failure('INVALID_FAULTS','Unsupported fault response');
      const loaded=new Map();
      for(const module of new Set([...data.modules.filter(m=>m.codes?.length).map(m=>m.module),...data.events.map(e=>e.module),...(data.notifications||[]).map(n=>n.module)])){
        try{loaded.set(module,await faultCatalog(faultFamilies[module]));}
        catch(error){loaded.set(module,{error:error.message});}
      }
      const enrich=(fault,module)=>{
        const catalog=loaded.get(module);
        return catalog&&!catalog.error?resolveFault(fault,module,catalog):{...fault,module,family:faultFamilies[module],description:'Description unavailable',subFaultDescriptions:[],referenceNotes:[],referenceConflict:false,catalogError:catalog?.error||'Module catalog unavailable'};
      };
      return {...data,notifications:(data.notifications||[]).map(n=>({...n,fault:enrich(n.fault,n.module)})),modules:data.modules.map(m=>({...m,codes:m.codes.map(f=>({...enrich(f,m.module),scanEpoch:m.lastScanEpoch}))})),events:data.events.map(e=>({...e,fault:enrich(e.fault,e.module)}))};
    }
    // One explicitly confirmed clear for one module (0 engine, 2 transmission).
    // The only vehicle condition is that it is not moving; the scanner checks.
    async function clearFaults({module=0,onProgress=()=>{}}={}) {
      const name=module===2?'transmission':'engine';
      const before=await request('/api/monitor/faults');
      const previous=before.modules?.find(m=>m.module===module);
      if(!previous)throw failure('INVALID_FAULTS',(module===2?'Transmission':'Engine')+' fault status is unavailable; no clear command sent');
      // Exactly one clear command. Readback retries are GETs only.
      const accepted=await faultAction('clear',{confirm:'stationary',module:String(module)});
      onProgress('The '+name+' accepted the clear command. Checking which codes remain…');
      const deadline=Date.now()+30000;
      for(let attempt=0;attempt<15&&Date.now()<deadline;attempt++){
        let data;
        try{data=await faults();}catch(error){return {...accepted,verified:false,message:'Codes cleared, but the follow-up fault read failed: '+error.message+'. Read faults again to check.'};}
        const now=data.modules.find(m=>m.module===module);
        if(now?.baseline&&Number.isFinite(now.lastScanUptimeMs)&&now.lastScanUptimeMs!==previous.lastScanUptimeMs){
          const count=now.codes.length;
          return {...accepted,verified:true,faults:data,remaining:count,message:'Clear accepted and verified. '+(count?count+' '+name+' code'+(count===1?' is':'s are')+' still reported.':'The new '+name+' scan reports no codes.')+' Codes may return if the cause remains.'};
        }
        await new Promise(resolve=>setTimeout(resolve,2000));
      }
      return {...accepted,verified:false,message:'Codes cleared. The follow-up scan is still running; the list will refresh automatically.'};
    }
    const clearEngineFaults=(options={})=>clearFaults({...options,module:0});
    function history(query) {
      const q = {module:Number(query.module),id:String(query.id),range:String(query.range || '24h')};
      if (!Number.isInteger(q.module) || q.module < 0 || q.module > 5 || !/^[a-z0-9_]+$/i.test(q.id) || !['1h','24h','7d','30d','all'].includes(q.range))
        return Promise.reject(failure('INVALID_QUERY','Invalid history selection'));
      const key = q.module+':'+q.id+':'+q.range, saved = cache.get(key);
      if (!query.force && saved && now()-saved.savedMs >= 0 && now()-saved.savedMs < 15000) return Promise.resolve(clone(saved.data));
      if (pending.has(key)) return pending.get(key).then(clone);
      const generation = cacheGeneration;
      const result = historyQueue.then(async () => {
        const started = Date.now();
        try {
          for (let attempt=0; attempt<120 && Date.now()-started<30000; attempt++) {
            const {response,data} = await get('/api/history/data?module='+q.module+'&id='+encodeURIComponent(q.id)+'&range='+q.range);
            if ((response.status === 202 && data.code === 'HISTORY_LOADING') || (response.status === 503 && data.code === 'HISTORY_QUERY_BUSY')) {
              const delay = Math.max(50,Math.min(1000,Number(data.retryAfterMs) || 250));
              await new Promise(resolve => setTimeout(resolve,delay));
              continue;
            }
            if (!response.ok) throw failure(data.code || 'HTTP_'+response.status,data.error || 'SD history request failed');
            const validated = validateHistory(data,q);
            cache.delete(key);
            if (generation === cacheGeneration) cache.set(key,{savedMs:now(),data:validated});
            while (cache.size>16) cache.delete(cache.keys().next().value);
            return validated;
          }
          throw failure('HISTORY_TIMEOUT','SD history query did not finish; please retry');
        } catch (err) { cache.clear(); cacheGeneration++; throw err; }
      });
      historyQueue = result.catch(() => {});
      pending.set(key,result);
      result.then(() => pending.delete(key),() => pending.delete(key));
      return result.then(clone);
    }
    return {request,snapshot,latest,history,faults,faultCatalog,guideAvailability,acknowledgeFault:id=>faultAction('ack',{id:String(id)}),clearFaults,clearEngineFaults,historyStatus:() => request('/api/history/status'),invalidateHistory:() => { cache.clear(); cacheGeneration++; }};
  }
  function prepareSeries(series) {
    if (!Array.isArray(series) || series.length > MAX_SERIES) throw failure('INVALID_SERIES','Select up to eight history series');
    return series.map(s => Object.assign({},s,{unit:s.unit || '',points:validatePoints(s.points)}));
  }
  function splitGaps(points) {
    const segments = [];
    points.forEach(p => {
      const segment = segments[segments.length-1], prev = segment && segment[segment.length-1];
      const allowed = tier => tier === 2 ? 129600 : tier === 1 ? 1350 : 1830;
      if (!prev || p.t-prev.t > Math.max(allowed(p.tier),allowed(prev.tier))) segments.push([p]);
      else segment.push(p);
    });
    return segments;
  }
  function exportCsv(series) {
    const quote = value => '"'+String(value === undefined ? '' : value).replace(/"/g,'""')+'"';
    const lines = ['utc,module,sensor_id,sensor_label,units,average,minimum,maximum,sample_count,tier'];
    displaySeries(series).forEach(s => s.points.forEach(p => lines.push([
      new Date(p.t*1000).toISOString(),s.module,s.id,s.label,s.unit,p.avg,p.min,p.max,p.count,
      ['recent','15m','daily'][p.tier]
    ].map(quote).join(','))));
    return lines.join('\r\n')+'\r\n';
  }
  return {displayUnit,displayMeasurement,formatMeasurement,freezeFrameHtml,displayExpected,displaySeries,createClient,sensorCategory,faultSearchUrl,faultFamilies,catalogFamilies,faultFamilyLabels,faultMetrics,validSubFault,subFaultLabel,matchingGuideIndexes,resolveFault,normalizeSensor,sensorFresh,pairDelta,pairSpecs,metricCatalog,splitGaps,prepareSeries,exportCsv};
});
