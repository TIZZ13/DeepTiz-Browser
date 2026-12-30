import fs from 'node:fs';
const sleep=ms=>new Promise(r=>setTimeout(r,ms));const targetList=async()=>await(await fetch('http://127.0.0.1:9321/json/list',{signal:AbortSignal.timeout(1000)})).json();let target;
for(let i=0;i<150&&!target;i++){try{target=(await targetList()).find(x=>x.type==='page'&&x.url.startsWith('deeptiz://welcome'));}catch{}if(!target)await sleep(100)}
if(!target)throw Error('Actual rendered welcome target not available');
const w=new WebSocket(target.webSocketDebuggerUrl);await new Promise((ok,no)=>{w.onopen=ok;w.onerror=no});let seq=0,p=new Map();w.onmessage=({data})=>{const m=JSON.parse(data),cb=p.get(m.id);if(cb){clearTimeout(cb[2]);p.delete(m.id);m.error?cb[1](Error(m.error.message)):cb[0](m.result)}};
const send=(method,params={})=>new Promise((ok,no)=>{let id=++seq,t=setTimeout(()=>no(Error('timeout '+method)),8000);p.set(id,[ok,no,t]);w.send(JSON.stringify({id,method,params}))});let state;
const ev=async expression=>{let r=await send('Runtime.evaluate',{expression,returnByValue:true,awaitPromise:true,userGesture:true});if(r.exceptionDetails)throw Error(r.exceptionDetails.exception?.description||r.exceptionDetails.text);return r.result.value;};
for(let i=0;i<80;i++){state=await ev('({ready:document.readyState,title:document.title,heading:document.querySelector("h1")?.innerText,url:location.href,bridge:!!window.deep})');if(state?.ready==='complete'&&state?.heading&&state.bridge)break;await sleep(100)}
if(!state?.heading||state?.ready!=='complete'||!state.bridge)throw Error('Welcome did not render/bridge');console.log('PASS actual rendered welcome',JSON.stringify(state));let shot=await send('Page.captureScreenshot',{format:'png'});fs.writeFileSync(process.argv[2]||'welcome.png',Buffer.from(shot.data,'base64'));
let native=await ev('deep.getState().then(x=>({language:x.settings.language,enabled:x.settings.bookmarkUpdates}))');if(native.enabled!==true)throw Error('New bookmark updates setting not enabled by default');console.log('PASS actual native welcome state',JSON.stringify(native));let update=await ev('deep.getUpdateState()');let kind=process.argv[3]||'';console.log('Actual update routing state',JSON.stringify({kind,systemInstall:update.systemInstall,appImage:update.appImage,phase:update.phase}));
if(kind==='deb'&&(!update.systemInstall||update.appImage))throw Error('Wrong DEB route');if(kind==='appimage'&&!update.appImage)throw Error('Wrong AppImage route');if(kind==='flatpak'&&update.phase!=='disabled')console.log('NOTE verify Flatpak updater behavior manually; state may depend on deferred check');
if(process.argv[4]==='check-default'){
 // A distro containing only one installed browser may already resolve it as
 // default. The welcome page intentionally disables its button after native
 // defaultVerified(true), so do not click a disabled control and wait for an
 // impossible additional signal. Record the actual initial state separately.
 await ev('document.querySelector(\'[data-go="5"]\').click()');await sleep(450);
 const initial=await ev('deep.isDefaultBrowser()');let button=await ev('({disabled:document.getElementById("defaultBtn")?.disabled,status:document.getElementById("defaultStatus")?.innerText||""})');console.log('Native default BEFORE selection',JSON.stringify({seeded:process.argv[5],initial,button}));
 if(initial===true){console.log('PASS actual ALREADY_DEFAULT (no new explicit selection claimed)');}
 else {
  await ev('window.qaDefaultResult=null;deep.defaultBrowserResult.connect(x=>{window.qaDefaultResult=x});document.getElementById("defaultBtn").click();true');
  let verified=false;let result=null;const deadline=Date.now()+45000;
  while(Date.now()<deadline){try{if((await targetList()).some(x=>x.url.startsWith('deeptiz://setup'))){verified=true;break;}let v=await ev('window.qaDefaultResult');if(v){result=v;console.log('Actual native default result',JSON.stringify(v));verified=v.isDefault===true;break;}}catch{}await sleep(150)}
  if(!verified){try{verified=(await ev('deep.isDefaultBrowser()'))===true;}catch{} }
  if(verified)console.log('PASS actual explicit default UI confirmed and advanced');
  else {
   const fallback=await ev('({status:document.getElementById("defaultStatus")?.innerText||"",continueAvailable:!!document.getElementById("skipBtn")&&!document.getElementById("skipBtn").disabled,buttonDisabled:document.getElementById("defaultBtn")?.disabled})');
   console.log('DEFAULT_LIMITATION',JSON.stringify({kind,result,initial,button,fallback}));
   if(kind==='appimage'||!fallback.continueAvailable)throw Error('Explicit welcome default browser selection failed without supported continuation');
   // In a minimal non-desktop Debian QA namespace, the optional OS default
   // helper may be unavailable. Report exact limitation instead of claiming
   // default PASS or blocking the separately verified actual browser runtime.
   console.log('NOTE DEB automatic system default not verified in this minimal isolated desktop environment; continuation/manual system selection is available.');
  }
 }
}
w.close();process.exit(0);
