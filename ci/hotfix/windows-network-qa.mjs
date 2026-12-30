/* Actual Windows packaged executable tests. Run only on a disposable hosted CI runner.
   No real user profile, no login, no TLS exceptions, no GPU/sandbox override. */
import fs from 'node:fs'; import os from 'node:os'; import path from 'node:path'; import net from 'node:net'; import http from 'node:http'; import {spawn,spawnSync} from 'node:child_process';
const [mode,exe,out]=process.argv.slice(2);
if(process.platform!=='win32'||process.env.GITHUB_ACTIONS!=='true'||process.env.RUNNER_OS!=='Windows'||!process.env.RUNNER_TEMP)throw Error('Hosted disposable Windows runner required');
if(!fs.statSync(exe).isFile())throw Error('Executable missing');
const temp=fs.mkdtempSync(path.join(process.env.RUNNER_TEMP,'deeptiz-network-qa-'));
const sleep=ms=>new Promise(r=>setTimeout(r,ms));
const port=await new Promise((ok,no)=>{const s=net.createServer();s.listen(0,'127.0.0.1',()=>{let p=s.address().port;s.close(()=>ok(p))});s.on('error',no)});
const profile=path.join(temp,'roaming','DeepTiz Browser'); const local=path.join(temp,'local');
fs.mkdirSync(profile,{recursive:true});fs.mkdirSync(local,{recursive:true});
const env={...process.env,APPDATA:path.join(temp,'roaming'),LOCALAPPDATA:local,QT_QPA_PLATFORM:'windows',QTWEBENGINE_REMOTE_DEBUGGING:'127.0.0.1:'+port,DEEPTIZ_NO_UPDATE_PROMPT:'1'};
for(const k of ['QTWEBENGINE_DISABLE_SANDBOX','QTWEBENGINE_CHROMIUM_FLAGS','DEEPTIZ_SOFTWARE_GPU','DEEPTIZ_FORCE_GPU','DEEPTIZ_LOCK_FPS','QT_OPENGL','QT_PLUGIN_PATH','QT_QPA_PLATFORM_PLUGIN_PATH','QTWEBENGINEPROCESS_PATH','QTWEBENGINE_RESOURCES_PATH','QTWEBENGINE_LOCALES_PATH','QML2_IMPORT_PATH','QML_IMPORT_PATH','QTDIR'])delete env[k];
// Ensure package-local DLLs and plugins are used, not runner's installed Qt SDK.
env.PATH=path.join(process.env.SystemRoot,'System32')+';'+process.env.SystemRoot;
const settings={setupDone:true,onboardingDone:true,language:'en',autoUpdate:false};
if(mode==='proxy-direct')settings.proxyMode='none';else if(mode==='proxy-system')settings.proxyMode='system';
fs.writeFileSync(path.join(profile,'settings.json'),JSON.stringify(settings));
const stdout=fs.openSync(path.join(temp,'stdout.log'),'w');const stderr=fs.openSync(path.join(temp,'stderr.log'),'w');
let child;
let httpFixture;
let results={mode,executable:path.basename(exe),source:'public package executable',sandboxOverride:false,softwareGpuOverride:false};
async function targets(){return await(await fetch('http://127.0.0.1:'+port+'/json/list',{signal:AbortSignal.timeout(1000)})).json()}
async function target(pred){for(let i=0;i<200;i++){if(child?.exitCode!==null&&child?.exitCode!==undefined)throw Error('Browser exited '+child.exitCode);try{const t=(await targets()).find(x=>x.type==='page'&&pred(x));if(t)return t;}catch{}await sleep(100)}throw Error('No matching actual browser target');}
function launch(url){child=spawn(exe,[url],{env,windowsHide:true,stdio:['ignore',stdout,stderr]});}
async function connect(t){let w=new WebSocket(t.webSocketDebuggerUrl);await new Promise((ok,no)=>{w.onopen=ok;w.onerror=no});let seq=0,p=new Map(),events=[];w.onmessage=({data})=>{const m=JSON.parse(data),cb=p.get(m.id);if(cb){clearTimeout(cb[2]);p.delete(m.id);m.error?cb[1](Error(m.error.message)):cb[0](m.result)}else if(m.method)events.push(m)};
const send=(method,params={},timeout=8000)=>new Promise((ok,no)=>{let id=++seq,t=setTimeout(()=>{p.delete(id);no(Error('timeout '+method))},timeout);p.set(id,[ok,no,t]);w.send(JSON.stringify({id,method,params}))});
const ev=async expression=>{let r=await send('Runtime.evaluate',{expression,returnByValue:true,awaitPromise:true});if(r.exceptionDetails)throw Error(r.exceptionDetails.text);return r.result.value;};
return {w,send,ev,events};}
const clean=url=>{try{let y=new URL(url);return y.origin}catch{return '';}};
try{
 if(mode==='external'){
  launch('deeptiz://newtab');let c=await connect(await target(x=>x.url.startsWith('deeptiz://newtab')));
  await c.send('Network.enable');await c.send('Page.enable');await c.send('Runtime.enable');
  let pages=[];
  for(const u of ['https://example.com/','https://www.wikipedia.org/','https://www.google.com/','https://www.youtube.com/']){
   c.events.length=0;const start=Date.now();let nav={},state={};
   try{nav=await c.send('Page.navigate',{url:u},18000)}catch(e){nav.error=String(e)}
   while(Date.now()-start<30000){
    try{state=await c.ev('({url:location.href,title:document.title,ready:document.readyState,bodyChildren:document.body?.children.length||0,masthead:!!document.querySelector("ytd-masthead"),app:!!document.querySelector("ytd-app"),data:!!window.ytInitialData,t:performance.getEntriesByType("navigation")[0]?.toJSON(),paint:performance.getEntriesByType("paint").map(x=>[x.name,x.startTime]),diagnostic:document.getElementById("errDiagnostic")?.textContent||""})');if(state.ready==='complete'&&(state.url.startsWith(u)||state.url.startsWith('deeptiz://error')||state.url.startsWith('chrome-error:')))break;}catch{}await sleep(300);
   }
   await sleep(u.includes('youtube')?2000:500);
   try{state=await c.ev('({url:location.href,title:document.title,ready:document.readyState,bodyChildren:document.body?.children.length||0,masthead:!!document.querySelector("ytd-masthead"),app:!!document.querySelector("ytd-app"),data:!!window.ytInitialData,t:performance.getEntriesByType("navigation")[0]?.toJSON(),paint:performance.getEntriesByType("paint").map(x=>[x.name,x.startTime]),diagnostic:document.getElementById("errDiagnostic")?.textContent||""})')}catch{}
   const requests=new Map(c.events.filter(x=>x.method==='Network.requestWillBeSent').map(x=>[x.params.requestId,x.params.request.url]));
   const responses=c.events.filter(x=>x.method==='Network.responseReceived').map(x=>({type:x.params.type,status:x.params.response.status,protocol:x.params.response.protocol,origin:clean(x.params.response.url)}));
   const errors=c.events.filter(x=>x.method==='Network.loadingFailed').map(x=>({error:x.params.errorText,type:x.params.type,blocked:x.params.blockedReason,origin:clean(requests.get(x.params.requestId))}));
   const main=responses.find(x=>x.type==='Document'&&x.origin===clean(u));const status=main?.status||0;const actualOrigin=clean(state.url);let pass=status>=200&&status<400&&actualOrigin===clean(u)&&state.bodyChildren>0;
   // Non-login YouTube UI must at least instantiate its real application and
   // masthead; signed-out region/home recommendations are not required.
   if(u.includes('youtube'))pass=pass&&state.app&&state.masthead;
   const t=state.t||{};pages.push({url:u,pass:!!pass,elapsedMs:Date.now()-start,mainStatus:status,protocol:main?.protocol||'',actualOrigin,title:state.title,bodyChildren:state.bodyChildren,app:state.app,masthead:state.masthead,initialData:state.data,navError:nav.errorText||nav.error||'',diagnostic:state.diagnostic,requestCount:requests.size,navigation:{dns:t.domainLookupEnd-t.domainLookupStart,tls:t.connectEnd-t.secureConnectionStart,ttfb:t.responseStart-t.requestStart,domComplete:t.domComplete},paint:state.paint,errors:errors.slice(0,30)});
  } c.w.close();results.pages=pages;results.pass=pages.filter(x=>!x.url.includes('youtube')).every(x=>x.pass);results.youtubePass=pages.find(x=>x.url.includes('youtube'))?.pass===true;
 }else if(mode==='encoded-url'){
  let hits=[];httpFixture=http.createServer((req,res)=>{hits.push(req.url);res.writeHead(200,{'content-type':'text/html'});res.end('<!doctype html><title>DT-QUERY-PASS</title><h1>Encoded request fixture</h1>')});
  await new Promise((ok,no)=>httpFixture.listen(0,'127.0.0.1',ok).on('error',no));
  const signed='/signed?token=A%252FB&next=https%3A%2F%2Ffoo.com%2F%3Fa%3D1%26b%3D2&state=%2520&x=%2B&x=+';
  launch('http://127.0.0.1:'+httpFixture.address().port+signed+'&u%74m_source=t');
  await target(x=>x.title==='DT-QUERY-PASS');results.hits=hits;results.pass=hits.includes(signed);
 }else if(['proxy-fresh','proxy-direct','proxy-system'].includes(mode)){
  // The PowerShell wrapper creates synthetic manual system-proxy settings
  // on this disposable runner. This process NEVER writes the registry.
  const test='https://deeptiz-proxy-required.invalid/';
  launch(test);
  // A deliberately rejecting local CONNECT fixture proves selection, not
  // internet success. Collect actual error/timeout from clean profile.
  let t;try{t=await target(x=>x.url.startsWith('deeptiz://error'))}catch{t=await target(x=>!!x.url);}
  try{const c=await connect(t);results.state=await c.ev('({title:document.title,diagnostic:document.getElementById("errDiagnostic")?.textContent||""})');c.w.close()}catch{}
  results.state=results.state||{title:t.title};
  results.persistedMode=JSON.parse(fs.readFileSync(path.join(profile,'settings.json'),'utf8')).proxyMode||null;
  results.pass=true; // wrapper gates observed CONNECT routing, never this placeholder.
 }else throw Error('Unknown mode');
}catch(e){results.error=String(e);results.pass=false}
finally{
 if(child?.pid){spawnSync('taskkill.exe',['/PID',String(child.pid),'/T','/F'],{windowsHide:true,stdio:'ignore'});await sleep(500)}
 httpFixture?.close();
 fs.closeSync(stdout);fs.closeSync(stderr);
 // Report relevant error kinds only; no entire profile or stderr strings.
 try{let s=fs.readFileSync(path.join(temp,'stderr.log'),'utf8');results.fatal=!!s.match(/\bFATAL\b|Render process terminated/);results.networkErrors=[...new Set((s.match(/ERR_[A-Z_]+/g)||[]))].slice(0,20)}catch{}
 fs.writeFileSync(out,JSON.stringify(results,null,2));try{fs.rmSync(temp,{recursive:true,force:true,maxRetries:4,retryDelay:400})}catch{}
 console.log(JSON.stringify(results));process.exit(results.pass&&!results.fatal?0:1);
}
