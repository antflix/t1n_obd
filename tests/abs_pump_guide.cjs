'use strict';
const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm'),assert=require('node:assert/strict');
const source=fs.readFileSync(path.join(__dirname,'../firmware/t1n_obd/50_scanner_ui.ino'),'utf8');
const html=source.match(/R"HTML\(([\s\S]*?)\)HTML"/)[1];
const script=html.match(/<script>([\s\S]*?)<\/script>/)[1];
new vm.Script(script);
const guide=html.match(/<dialog id="absPumpGuide"[\s\S]*?<\/dialog>/)[0];
assert.match(guide,/pump control unavailable/);
assert.match(guide,/Run pump — unavailable/);
assert.match(guide,/<button disabled aria-describedby="absPumpGuideAvailability">/);
assert.match(guide,/no pump run duration/);
assert.match(guide,/Engine-code clearing in this WebUI does not clear ABS faults/);
assert.match(guide,/2003.*factory chassis diagnostic manual/);
assert.doesNotMatch(guide,/on(click|submit)="[^\"]*(post|fetch|start|clear)/i);
let opens=0,closes=0;
const dialog={open:false,showModal(){this.open=true;opens++;},close(){this.open=false;closes++;}};
const context=vm.createContext({$:id=>{assert.equal(id,'absPumpGuide');return dialog;},fetch(){assert.fail('Guide must not issue requests');}});
for(const name of ['openAbsPumpGuide','closeAbsPumpGuide']){
 const fn=script.match(new RegExp('function '+name+'\\(\\)\\{[^\\n]+'))[0];
 vm.runInContext(fn,context);
}
vm.runInContext('openAbsPumpGuide();openAbsPumpGuide();closeAbsPumpGuide();openAbsPumpGuide();closeAbsPumpGuide()',context);
assert.equal(opens,2);assert.equal(closes,2);assert.equal(dialog.open,false);
console.log('PASS ABS guide: valid script, repeatable open/close, no diagnostic requests, explicit unavailable control and source limitations');
