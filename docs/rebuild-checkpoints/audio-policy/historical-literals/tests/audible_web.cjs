// Execute the production Web editor against the production C++ HTTP backend.
// This DOM fixture does not assert browser layout or produce synthetic screenshots.
'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),vm=require('node:vm'),readline=require('node:readline'),{spawn}=require('node:child_process');
const root=path.resolve(__dirname,'..'),backend=spawn(path.join(root,'artifacts/runtime/audio-server'),[],{stdio:['pipe','pipe','inherit']});let pending=[],serial=Promise.resolve();
readline.createInterface({input:backend.stdout}).on('line',line=>{const f=pending.shift();assert(f,line);f(line);});
function command(line){const task=()=>new Promise(resolve=>{pending.push(resolve);backend.stdin.write(line+'\n');});const result=serial.then(task);serial=result.catch(()=>{});return result.then(line=>{const i=line.indexOf('\t');return {status:Number(line.slice(0,i)),body:JSON.parse(line.slice(i+1))};});}
class Node {
 constructor(tag,text=''){this.tagName=tag;this.children=[];this.text=text;this.attrs={};this.listeners={};this.value='';this.checked=false;this.disabled=false;this.open=false;this.className='';this.id='';}
 append(...nodes){this.children.push(...nodes);}replaceChildren(...nodes){this.children=nodes;this.text='';}
 get textContent(){return this.text+this.children.map(c=>c.textContent||'').join('');}set textContent(t){this.text=String(t);this.children=[];}
 setAttribute(k,v){this.attrs[k]=v;}addEventListener(k,f){this.listeners[k]=f;}
 showModal(){this.open=true;observers.forEach(f=>f());}close(){this.open=false;observers.forEach(f=>f());this.listeners.close?.();}
}
let observers=[];
function nodes(n){return [n,...n.children.flatMap(nodes)];}
async function run(surface){
 observers=[];await command('REBOOT');const body=new Node('body'),head=new Node('head'),host=new Node('div');host.className=surface==='pi'?'page-heading':'top';body.append(host);let posts=[];const intervals=[];
 const document={body,head,readyState:'complete',createElement:tag=>new Node(tag),createTextNode:text=>new Node('#text',text),getElementById:id=>nodes(body).find(e=>e.id===id),querySelector(selector){if(selector==='#alerts .page-heading')return surface==='pi'?host:null;if(selector==='.top')return surface==='mobile'?host:null;if(selector==='#soundSetup')return this.getElementById('soundSetup');if(selector==='.critical-dialog[open]')return nodes(body).find(e=>e.className==='critical-dialog'&&e.open);throw Error('Unimplemented DOM selector '+selector);}};
 const context=vm.createContext({document,MutationObserver:class{constructor(fn){this.fn=fn;}observe(){observers.push(this.fn);}},URLSearchParams,setTimeout:fn=>fn(),setInterval:fn=>{intervals.push(fn);return intervals.length;},clearInterval(){},fetch:async(url,options)=>{if(options?.method==='POST')posts.push(String(options.body));const r=await command(options?.method==='POST'?'POST '+options.body:'GET');return {ok:r.status<300,json:async()=>r.body};}});
 vm.runInContext(fs.readFileSync(path.join(root,'firmware/sdcard/audible-alerts.js'),'utf8'),context);
 const dialog=nodes(body).find(e=>e.tagName==='dialog'),button=document.getElementById('soundSetup');assert(button);await button.onclick();assert(dialog.open);
 function label(text,index=0){const l=nodes(dialog).filter(n=>n.tagName==='label'&&n.textContent===text)[index];assert(l,'label '+text);return l.children.find(n=>n.tagName==='input'||n.tagName==='select');}
 function action(text){const b=nodes(dialog).find(n=>n.tagName==='button'&&n.textContent===text);assert(b,text);return b;}
 assert.match(dialog.textContent,/Unsupported: speaker off/);assert(label(' Automatic sound').disabled);assert(action('Preview unsupported · speaker off').disabled);assert.equal(posts.length,0);
 const change=(input,value)=>{input.value=value;input.oninput?.();input.onchange();};
 change(label('Volume % (0–40)'),'17');change(label('Custom tone (critical tone is fixed)'),'2');change(label('Threshold (F)'),'239.5');
 await action('Save settings').onclick();let status=(await command('GET')).body;assert.equal(status.volume,17);assert.equal(status.tone,2);assert.equal(status.rules[0].threshold,239.5);assert.equal(status.savedRevision,status.revision);
 await command('REBOOT');assert.equal((await command('GET')).body.volume,17);assert.equal((await command('GET')).body.enabled,0);
 await command('NATIVE');await intervals.at(-1)();assert.equal(String(label('Volume % (0–40)').value),'22');
 // Malformed edits are rejected by the real firmware handler, leaving all prior settings.
 change(label('Threshold (F)'),'NaN');await action('Save settings').onclick();assert.match(document.getElementById('soundMessage').textContent,/Invalid settings/);assert.equal((await command('GET')).body.rules[0].threshold,239.5);
 assert.equal((await command('POST action=preview')).status,501);
 const critical=new Node('dialog');critical.className='critical-dialog';body.append(critical);critical.showModal();assert(!dialog.open);await button.onclick();assert(!dialog.open);critical.close();await button.onclick();assert(dialog.open);
 assert(posts.every(p=>new URLSearchParams(p).get('action')==='save'));
 console.log(surface+': production JS editor, complete bounded form, Unsupported preview, Web→native/NVS/reboot→native→Web settings, invalid edit and critical dialog priority PASS');
}
(async()=>{try{await run('mobile');await run('pi');}finally{backend.stdin.end();}})().catch(e=>{console.error(e);backend.kill();process.exitCode=1;});
