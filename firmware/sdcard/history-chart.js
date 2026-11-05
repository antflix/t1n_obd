'use strict';

// The sole history renderer for Pi and full WebUI. It accepts validated SD rows;
// requesting/caching records remains the shared data client's responsibility.
function buildHistoryOptions(input, data, theme, {panelHeight=180,zoom=[0,100]}={}) {
  const sources=data.displaySeries(input),units=[...new Set(input.map(s=>s.unit||''))];
  const rows=sources.flatMap(s=>s.points),height=Math.max(1,units.length)*panelHeight;
  const times=rows.map(p=>p.t*1000);
  let first=times.length?Math.min(...times):0,last=times.length?Math.max(...times):1;
  if(first===last){first-=1000;last+=1000;}
  const grids=[],xAxes=[],yAxes=[],series=[];
  // Preserve the original unit groups: rail and boost must not collapse onto
  // one axis merely because bar and hPa both display as psi.
  units.forEach((nativeUnit,index)=>{
    const unit=data.displayUnit(nativeUnit);
    grids.push({left:60,right:18,top:32+index*panelHeight,height:panelHeight-66});
    xAxes.push({type:'time',gridIndex:index,min:first,max:last,axisLabel:{color:theme.muted,fontSize:10,hideOverlap:true,formatter:v=>new Date(v).toISOString().slice(11,19)},axisLine:{lineStyle:{color:theme.axis}},axisTick:{show:false}});
    const points=sources.filter((s,i)=>(input[i].unit||'')===nativeUnit).flatMap(s=>s.points);
    const lo=points.length?Math.min(...points.map(p=>p.min)):0,hi=points.length?Math.max(...points.map(p=>p.max)):1;
    const pad=Math.max((hi-lo)*.1,Math.abs(lo)*.005,.01);
    yAxes.push({type:'value',gridIndex:index,scale:true,name:unit,min:lo>=0?Math.max(0,lo-pad):lo-pad,max:hi+pad,splitNumber:3,nameTextStyle:{color:theme.muted,fontSize:10},axisLabel:{color:theme.muted,fontSize:10,formatter:value=>Number(value).toLocaleString(undefined,{maximumFractionDigits:1})},splitLine:{lineStyle:{color:theme.border,type:'dashed'}}});
  });
  sources.forEach((source,index)=>{
    const axis=units.indexOf(input[index].unit||''),color=theme.palette[index],segments=data.splitGaps(source.points),points=[];
    segments.forEach((segment,part)=>{
      if(part)points.push([segment[0].t*1000,null]);
      for(const p of segment)points.push([p.t*1000,p.avg,p.min,p.max,p.count]);
    });
    if(source.points.some(p=>p.min!==p.max))series.push({type:'custom',name:source.label,id:source.id+'-band',itemStyle:{color},xAxisIndex:axis,yAxisIndex:axis,silent:true,tooltip:{show:false},data:segments.map(segment=>[segment[0].t*1000,segment[0].avg]),clip:true,renderItem:(params,api)=>{
      const segment=segments[params.dataIndex];
      if(segment.length===1){const low=api.coord([segment[0].t*1000,segment[0].min]),high=api.coord([segment[0].t*1000,segment[0].max]);return {type:'line',shape:{x1:low[0],y1:low[1],x2:high[0],y2:high[1]},style:{stroke:color,lineWidth:1,opacity:.5}};}
      return {type:'polygon',shape:{points:segment.map(p=>api.coord([p.t*1000,p.max])).concat([...segment].reverse().map(p=>api.coord([p.t*1000,p.min])))},style:{fill:color,opacity:.12}};
    }});
    series.push({name:source.label,id:source.id,type:'line',xAxisIndex:axis,yAxisIndex:axis,showSymbol:true,symbolSize:4,connectNulls:false,lineStyle:{color,width:2,type:source.id.toLowerCase().includes('target')?'dashed':'solid'},itemStyle:{color},data:points});
  });
  const escape=value=>String(value??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
  return {height,option:{animation:false,color:theme.palette,backgroundColor:'transparent',textStyle:{fontFamily:theme.font},grid:grids,xAxis:xAxes,yAxis:yAxes,legend:{type:'scroll',top:0,textStyle:{color:theme.muted,fontSize:10},data:sources.map(s=>s.label)},tooltip:{trigger:'item',triggerOn:'click',confine:true,backgroundColor:theme.surface,borderColor:theme.border,textStyle:{color:theme.text,fontSize:12},formatter:p=>{const unit=sources.find(s=>s.id===p.seriesId)?.unit||'',number=v=>Number(v).toLocaleString('en-US',{maximumFractionDigits:3});return `${escape(p.seriesName)}<br>${new Date(p.value[0]).toISOString().slice(0,19).replace('T',' ')} UTC<br>Avg ${number(p.value[1])} · min ${number(p.value[2])} · max ${number(p.value[3])} ${escape(unit)}<br>${p.value[4]} contributing samples`;}},dataZoom:[{type:'inside',xAxisIndex:units.map((_,i)=>i),start:zoom[0],end:zoom[1],filterMode:'none',zoomOnMouseWheel:true,moveOnMouseMove:true,preventDefaultMouseMove:false}],series}};
}

function createCharts(echarts,data,readTheme){
  return {create(element,{panelHeight=203}={}){
    const instance=echarts.init(element,null,{renderer:'svg'});
    let zoom=[0,100];
    instance.on('datazoom',event=>{const update=event.batch?.[0]||event;if(Number.isFinite(update.start)&&Number.isFinite(update.end))zoom=[update.start,update.end];});
    return {
      setSeries(series,{resetZoom=false}={}){
        if(resetZoom)zoom=[0,100];
        const built=buildHistoryOptions(series,data,readTheme(element),{panelHeight,zoom});
        element.classList.add('t1n-chart');element.style.height=built.height+'px';
        instance.setOption(built.option,true);instance.resize();
      },
      clear(){instance.clear();zoom=[0,100];},
      resize(){instance.resize();},
      zoomBy(amount){const center=(zoom[0]+zoom[1])/2,width=Math.max(2,Math.min(100,(zoom[1]-zoom[0])*amount));zoom=[Math.max(0,Math.min(100-width,center-width/2)),0];zoom[1]=zoom[0]+width;instance.dispatchAction({type:'dataZoom',start:zoom[0],end:zoom[1]});},
      resetZoom(){zoom=[0,100];instance.dispatchAction({type:'dataZoom',start:0,end:100});},
      renderToSVGString(){return instance.renderToSVGString();},
      dispose(){instance.dispose();}
    };
  }};
}
module.exports={buildHistoryOptions,createCharts};
