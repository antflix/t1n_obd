import {build} from 'esbuild';
import {readFile,writeFile} from 'node:fs/promises';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {gzipSync} from 'node:zlib';
import {createHash} from 'node:crypto';
const here=path.dirname(fileURLToPath(import.meta.url));
const root=path.resolve(here,'../..'),folder=path.join(root,'firmware/sdcard');
const shared=await build({entryPoints:[path.join(folder,'t1n-ui.js')],nodePaths:[path.join(here,'node_modules')],bundle:true,minify:true,write:false,format:'iife',target:['chrome100','safari15'],legalComments:'inline'});
await writeFile(path.join(folder,'t1n-ui.bundle.js'),shared.outputFiles[0].text);
// The P4 has room to serve this static runtime directly from program flash.
const chartGzip=gzipSync(Buffer.from(shared.outputFiles[0].text),{level:9,mtime:0});
const chartTag=createHash('sha256').update(chartGzip).digest('hex').slice(0,16);
const rows=[];
for(let i=0;i<chartGzip.length;i+=16)rows.push('  '+Array.from(chartGzip.subarray(i,i+16),n=>'0x'+n.toString(16).padStart(2,'0')).join(', ')+',');
await writeFile(path.join(root,'firmware/t1n_obd/chart_runtime_generated.h'),
  '#pragma once\n#include <Arduino.h>\nstatic const uint8_t T1N_CHART_GZIP[] PROGMEM = {\n'+rows.join('\n')+'\n};\n'+
  'static const size_t T1N_CHART_GZIP_LEN = sizeof(T1N_CHART_GZIP);\n'+
  'static const char T1N_CHART_ETAG[] = "\\"'+chartTag+'\\"";\n');
async function bundle(entry,templateName,output){
const result=await build({entryPoints:[path.join(folder,entry)],nodePaths:[path.join(here,'node_modules')],bundle:true,minify:true,write:false,outdir:'build',format:'iife',target:'chrome100',legalComments:'inline'});
const js=result.outputFiles.find(f=>f.path.endsWith('.js')).text,css=result.outputFiles.find(f=>f.path.endsWith('.css')).text;
const template=await readFile(path.join(folder,templateName),'utf8');
await writeFile(path.join(folder,output),template.replace('/* BUNDLED_CSS */',()=>css).replace('/* BUNDLED_JS */',()=>js.replaceAll('</script','<\\/script')));
}
await bundle('pi_live.js','pi.html','pi_bundle.html');
await bundle('troubleshooting_entry.js','troubleshoot.html','troubleshoot_bundle.html');
console.log('Built shared ECharts runtime, Pi dashboard and troubleshooting viewer for offline use.');
