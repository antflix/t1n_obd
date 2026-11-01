import {build} from 'esbuild';
import {readFile,writeFile,mkdir} from 'node:fs/promises';
const result=await build({entryPoints:['app.js'],bundle:true,minify:true,write:false,outdir:'build',format:'iife',target:'chrome100',legalComments:'inline'});
const js=result.outputFiles.find(f=>f.path.endsWith('.js')).text;
const css=result.outputFiles.find(f=>f.path.endsWith('.css')).text;
const template=await readFile('template.html','utf8');
await mkdir('build',{recursive:true});
await writeFile('build/preview.html',template.replace('/* BUNDLED_CSS */',()=>css).replace('/* BUNDLED_JS */',()=>js.replaceAll('</script','<\\/script')));
console.log(`Offline preview: build/preview.html; JS ${Math.round(js.length/1024)} KiB, CSS ${Math.round(css.length/1024)} KiB`);
