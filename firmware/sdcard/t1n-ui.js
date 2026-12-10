import * as echarts from 'echarts/core';
import {LineChart,CustomChart} from 'echarts/charts';
import {GridComponent,TooltipComponent,LegendComponent,DataZoomComponent} from 'echarts/components';
import {SVGRenderer} from 'echarts/renderers';
import {createCharts} from './history-chart.js';
echarts.use([LineChart,CustomChart,GridComponent,TooltipComponent,LegendComponent,DataZoomComponent,SVGRenderer]);
function readTheme(element){
  const css=getComputedStyle(element),value=name=>css.getPropertyValue(name).trim();
  return {palette:Array.from({length:8},(_,i)=>value('--series-'+(i+1))),font:value('--font-body'),text:value('--text'),muted:value('--muted'),surface:value('--surface-raised'),border:value('--border'),axis:value('--chart-axis')};
}
window.T1NCharts=createCharts(echarts,window.T1NData,readTheme);
import {startCriticalAlerts} from './critical-alerts.js';
import {startAudibleAlerts} from './audible-alerts.js';
function startControls(){startCriticalAlerts();startAudibleAlerts();}
if(document.readyState==='loading')document.addEventListener('DOMContentLoaded',startControls,{once:true});else startControls();
