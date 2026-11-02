import {createTroubleshooter} from './troubleshooting.js';
const client=window.T1NData.createClient(),params=new URLSearchParams(location.search);
const viewer=createTroubleshooter(document.getElementById('guide'),{request:client.request,onClose:()=>{location.href='/';}});
if(params.has('library'))viewer.browse(params.get('family')||undefined);
else viewer.open({code:(params.get('code')||'').toUpperCase(),module:Number(params.get('module')||0),eventId:params.has('event')?params.get('event'):undefined});
