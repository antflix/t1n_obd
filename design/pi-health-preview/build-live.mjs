import {build} from 'esbuild';
import {readFile,writeFile} from 'node:fs/promises';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
const here=path.dirname(fileURLToPath(import.meta.url));
const root=path.resolve(here,'../..'),folder=path.join(root,'firmware/sdcard');
const shared=await build({entryPoints:[path.join(folder,'t1n-ui.js')],nodePaths:[path.join(here,'node_modules')],bundle:true,minify:true,write:false,format:'iife',target:['chrome100','safari15'],legalComments:'inline'});
await writeFile(path.join(folder,'t1n-ui.bundle.js'),shared.outputFiles[0].text);
async function bundle(entry,templateName,output){
const result=await build({entryPoints:[path.join(folder,entry)],nodePaths:[path.join(here,'node_modules')],bundle:true,minify:true,write:false,outdir:'build',format:'iife',target:'chrome100',legalComments:'inline'});
const js=result.outputFiles.find(f=>f.path.endsWith('.js')).text,css=result.outputFiles.find(f=>f.path.endsWith('.css')).text;
const template=await readFile(path.join(folder,templateName),'utf8');
await writeFile(path.join(folder,output),template.replace('/* BUNDLED_CSS */',()=>css).replace('/* BUNDLED_JS */',()=>js.replaceAll('</script','<\\/script')));
}
await bundle('pi_live.js','pi.html','pi_bundle.html');
await bundle('troubleshooting_entry.js','troubleshoot.html','troubleshoot_bundle.html');
console.log('Built shared ECharts runtime, Pi dashboard and troubleshooting viewer for offline use.');
