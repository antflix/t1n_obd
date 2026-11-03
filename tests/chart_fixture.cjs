'use strict';
const D=require('../firmware/sdcard/t1n-data.js'),{createCharts}=require('../firmware/sdcard/history-chart.js');
exports.theme={palette:['#83d5e8','#b7a7df','#e8ba83','#9bceb8','#df94ac','#a6b9e0','#caca89','#e5a3a0'],font:'system-ui',text:'#eef3fa',muted:'#8b98aa',surface:'#202b38',border:'#2a323e',axis:'#3b4a5e'};
exports.create=({setOption=()=>{},clear=()=>{}}={})=>createCharts({init:element=>({on(){},setOption(options){element.innerHTML='<svg></svg>';setOption(options);},resize(){},clear(){element.innerHTML='';clear();},dispose(){element.innerHTML='';},dispatchAction(){},renderToSVGString(){return '<svg></svg>';}})},D,()=>exports.theme);
