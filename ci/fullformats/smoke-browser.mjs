import fs from 'node:fs';
const sleep=ms=>new Promise(r=>setTimeout(r,ms));let target;
for(let i=0;i<150&&!target;i++){try{target=(await(await fetch('http://127.0.0.1:9321/json/list',{signal:AbortSignal.timeout(1000)})).json()).find(x=>x.type==='page'&&x.url.startsWith('deeptiz://welcome'));}catch{}if(!target)await sleep(100)}
if(!target)throw Error('Actual rendered welcome target not available');
const w=new WebSocket(target.webSocketDebuggerUrl);await new Promise((ok,no)=>{w.onopen=ok;w.onerror=no});let seq=0,p=new Map();w.onmessage=({data})=>{const m=JSON.parse(data),cb=p.get(m.id);if(cb){clearTimeout(cb[2]);p.delete(m.id);m.error?cb[1](Error(m.error.message)):cb[0](m.result)}};
const send=(method,params={})=>new Promise((ok,no)=>{let id=++seq,t=setTimeout(()=>no(Error('timeout '+method)),8000);p.set(id,[ok,no,t]);w.send(JSON.stringify({id,method,params}))});let state;
for(let i=0;i<80;i++){const r=await send('Runtime.evaluate',{expression:'({ready:document.readyState,title:document.title,heading:document.querySelector("h1")?.innerText,url:location.href})',returnByValue:true});state=r.result.value;if(state?.ready==='complete'&&state?.heading)break;await sleep(100)}
if(!state?.heading||state?.ready!=='complete')throw Error('Welcome did not render');console.log('PASS actual rendered welcome',JSON.stringify(state));let shot=await send('Page.captureScreenshot',{format:'png'});fs.writeFileSync(process.argv[2]||'welcome.png',Buffer.from(shot.data,'base64'));w.close();process.exit(0);
