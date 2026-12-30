/* Actual prior public native tar executable upgrades to the exact candidate tar.
   This fixture uses only loopback, the disposable runner and a synthetic profile. */
import fs from 'node:fs'; import path from 'node:path'; import net from 'node:net'; import http from 'node:http'; import crypto from 'node:crypto'; import {spawn} from 'node:child_process';
const [scratch,oldExe,newExe,archive,out]=process.argv.slice(2).map(p=>path.resolve(p));
if(process.platform!=='linux'||process.env.GITHUB_ACTIONS!=='true'||process.env.RUNNER_OS!=='Linux'||!process.env.RUNNER_TEMP)throw Error('Hosted disposable Linux runner required');
if(!oldExe.startsWith(path.resolve(process.env.RUNNER_TEMP)+path.sep))throw Error('Unsafe old executable path');
const hash=async p=>{let h=crypto.createHash('sha256');for await(const b of fs.createReadStream(p))h.update(b);return h.digest('hex')};
const targetName='DeepTiz-Browser-1.2.12-linux-x64.tar.gz', expected=await hash(newExe),before=await hash(oldExe),artifact=await hash(archive);
if(expected===before)throw Error('Expected different old/new binaries');
const home=path.join(scratch,'home'),conf=path.join(home,'.config','deeptiz-browser'),runtime=path.join(scratch,'run');
fs.mkdirSync(conf,{recursive:true});fs.mkdirSync(runtime,{recursive:true,mode:0o700});
fs.writeFileSync(path.join(conf,'settings.json'),JSON.stringify({onboardingDone:true,setupDone:true,language:'en',autoUpdate:true,filterLists:false}));
const marker=path.join(conf,'qa-preservation.txt');fs.writeFileSync(marker,'synthetic native upgrade fixture');
const calls=[];let origin='';
const srv=http.createServer((req,res)=>{calls.push(req.url);if(req.url==='/release'){res.setHeader('content-type','application/json');res.end(JSON.stringify({tag_name:'v1.2.12',html_url:origin+'/release',draft:false,prerelease:false,assets:[
 {name:'DeepTiz-Browser-1.2.12-win64-setup.exe',browser_download_url:origin+'/unexpected-win'},
 {name:'DeepTiz-Browser-1.2.12-linux-amd64.deb',browser_download_url:origin+'/unexpected-deb'},
 {name:'DeepTiz-Browser-1.2.12-linux-x64.AppImage',browser_download_url:origin+'/unexpected-image'},
 {name:'DeepTiz-Browser-1.2.12-linux-x64.flatpak',browser_download_url:origin+'/unexpected-flatpak'},
 {name:targetName,browser_download_url:origin+'/package'},
 {name:'SHA256SUMS',browser_download_url:origin+'/sha'}
 ]}));}
 else if(req.url==='/sha')res.end(artifact+'  '+targetName+'\n');
 else if(req.url==='/package'){res.setHeader('content-length',fs.statSync(archive).size);fs.createReadStream(archive).pipe(res);}
 else{res.statusCode=404;res.end();}});
await new Promise(ok=>srv.listen(0,'127.0.0.1',ok));origin='http://127.0.0.1:'+srv.address().port;
const debug=await new Promise((ok,no)=>{const s=net.createServer();s.listen(0,'127.0.0.1',()=>{let p=s.address().port;s.close(()=>ok(p))});s.on('error',no)});
const env={...process.env,HOME:home,XDG_CONFIG_HOME:path.join(home,'.config'),XDG_DATA_HOME:path.join(home,'.local','share'),XDG_CACHE_HOME:path.join(home,'.cache'),XDG_RUNTIME_DIR:runtime,QT_QPA_PLATFORM:'xcb',QTWEBENGINE_REMOTE_DEBUGGING:'127.0.0.1:'+debug,DEEPTIZ_UPDATE_URL:origin+'/release',DEEPTIZ_NO_UPDATE_PROMPT:'1',DEEPTIZ_UPDATE_INITIAL_DELAY_MS:'200'};
for(const k of ['QTWEBENGINE_DISABLE_SANDBOX','QTWEBENGINE_CHROMIUM_FLAGS','APPIMAGE','FLATPAK_ID'])delete env[k];
const wait=ms=>new Promise(r=>setTimeout(r,ms));
async function poll(f,ms,label){let until=Date.now()+ms;while(Date.now()<until){try{let x=await f();if(x)return x}catch{}await wait(150)}throw Error(label)}
function start(label,updates=true){let fd=fs.openSync(path.join(scratch,label+'.log'),'w');let e={...env};if(!updates)e.DEEPTIZ_UPDATE_INITIAL_DELAY_MS='600000';let p=spawn(oldExe,['deeptiz://settings'],{env:e,cwd:path.dirname(oldExe),stdio:['ignore',fd,fd]});fs.closeSync(fd);return p}
async function bridge(){let target=await poll(async()=>{let a=await(await fetch('http://127.0.0.1:'+debug+'/json/list',{signal:AbortSignal.timeout(1000)})).json();return a.find(x=>x.type==='page'&&x.url.startsWith('deeptiz://settings')&&x.webSocketDebuggerUrl)},40000,'No settings target');
 let ws=new WebSocket(target.webSocketDebuggerUrl);await new Promise((ok,no)=>{ws.onopen=ok;ws.onerror=no});let seq=0,p=new Map();ws.onmessage=({data})=>{let m=JSON.parse(data),cb=p.get(m.id);if(cb){clearTimeout(cb[2]);p.delete(m.id);m.error?cb[1](Error(m.error.message)):cb[0](m.result)}};
 const cdp=(method,params={})=>new Promise((ok,no)=>{let id=++seq,t=setTimeout(()=>no(Error('timeout '+method)),8000);p.set(id,[ok,no,t]);ws.send(JSON.stringify({id,method,params}))});
 const ev=async expression=>{let r=await cdp('Runtime.evaluate',{expression,returnByValue:true,awaitPromise:true,userGesture:true});if(r.exceptionDetails)throw Error(r.exceptionDetails.text);return r.result.value;};
 await poll(()=>ev('!!window.deep'),15000,'No internal bridge');return {ws,ev};}
function stopFixture(){for(let s of fs.readdirSync('/proc').filter(x=>/^\d+$/.test(x))){try{let e=fs.readlinkSync('/proc/'+s+'/exe');if(e===oldExe||e===oldExe+' (deleted)'||e===oldExe+'.old')process.kill(Number(s),'SIGTERM')}catch{}}}
const report={oldExeSha256:before,expectedNewExeSha256:expected,candidateArchiveSha256:artifact};
let p,b;
try{
 p=start('old');b=await bridge();
 report.ready=await poll(async()=>{let v=await b.ev('deep.getUpdateState()');if(v.phase==='error')throw Error('Updater error '+v.error);return v.phase==='ready'&&v.canInstall?v:null},45000,'Old updater did not verify candidate tar');
 if(report.ready.version!=='1.2.11'||report.ready.latestVersion!=='1.2.12'||report.ready.assetName!==targetName||report.ready.systemInstall!==false)throw Error('Wrong old-update selector state');
 report.install=await b.ev('deep.installUpdate()');if(!report.install.ok)throw Error('Native replacement rejected');
 b.ws.close();b=null;
 await poll(async()=>await hash(oldExe)===expected,30000,'Exact new native executable was not installed');
 report.afterExeSha256=await hash(oldExe);
 // Unchanged updater may not reopen on every platform; prove actual replacement
 // and real new-executable launch, and report auto reopen separately.
 await wait(1800);
 try{b=await bridge();let v=await b.ev('deep.getUpdateState()');report.autoReopenVersion=v.version;if(v.version!=='1.2.12')throw Error('wrong reopened version')}
 catch(e){if(b)b.ws.close();stopFixture();await wait(1500);p=start('manual-reopen',false);b=await bridge();report.manualReopenVersion=(await b.ev('deep.getUpdateState()')).version;if(report.manualReopenVersion!=='1.2.12')throw Error('wrong manual reopened version');}
 report.profileMarkerPreserved=fs.readFileSync(marker,'utf8')==='synthetic native upgrade fixture';if(!report.profileMarkerPreserved)throw Error('Profile marker changed');
 report.requests=calls;if(!calls.includes('/package')||calls.some(x=>x.startsWith('/unexpected-')))throw Error('Wrong download asset selected');
 report.pass=true;fs.writeFileSync(out,JSON.stringify(report,null,2)+'\n');
}catch(e){report.pass=false;report.error=String(e);report.requests=calls;fs.writeFileSync(out,JSON.stringify(report,null,2)+'\n');throw e}
finally{if(b)b.ws.close();stopFixture();srv.close();}
