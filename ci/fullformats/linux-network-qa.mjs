import fs from 'node:fs';
const sleep=ms=>new Promise(r=>setTimeout(r,ms));
const port=process.argv[3]||'9423'; const output=process.argv[2];if(!output)throw Error('Usage: node linux-network-qa.mjs OUTPUT CDP_PORT URL...');
let t;for(let i=0;i<200&&!t;i++){try{t=(await(await fetch('http://127.0.0.1:'+port+'/json/list',{signal:AbortSignal.timeout(1000)})).json()).find(x=>x.type==='page');}catch{}if(!t)await sleep(100)}if(!t)throw Error('CDP not available');
const w=new WebSocket(t.webSocketDebuggerUrl);await new Promise((ok,no)=>{w.onopen=ok;w.onerror=no});let seq=0,p=new Map(),event=[];w.onmessage=({data})=>{const m=JSON.parse(data),cb=p.get(m.id);if(cb){clearTimeout(cb[2]);p.delete(m.id);m.error?cb[1](Error(m.error.message)):cb[0](m.result)}else if(m.method)event.push(m)};
const send=(method,params={})=>new Promise((ok,no)=>{let id=++seq,t=setTimeout(()=>{p.delete(id);no(Error('timeout '+method))},9000);p.set(id,[ok,no,t]);w.send(JSON.stringify({id,method,params}))});
const ev=async expression=>{let r=await send('Runtime.evaluate',{expression,returnByValue:true,awaitPromise:true});if(r.exceptionDetails)throw Error(r.exceptionDetails.text);return r.result.value;};
await send('Network.enable');await send('Page.enable');await send('Runtime.enable');
let results=[];
for(const u of process.argv.slice(4)){
 event=[];const st=Date.now(); let nav={},state={},seen='';
 try{nav=await send('Page.navigate',{url:u});}catch(e){nav.error=String(e)}
 while(Date.now()-st<22000){try{state=await ev('({url:location.href,title:document.title,state:document.readyState,body:document.body?.children.length||0,video:document.querySelectorAll("video").length,app:!!document.querySelector("ytd-app"),masthead:!!document.querySelector("ytd-masthead"),t:performance.getEntriesByType("navigation")[0]?.toJSON(),fp:performance.getEntriesByType("paint").map(x=>[x.name,x.startTime]),err:document.querySelector("#error-code")?.textContent||""})');seen=state.url; if((state.url.startsWith(u)||state.url.startsWith('deeptiz://error')||state.url.startsWith('chrome-error:'))&&state.state==='complete'&&(state.body||state.title))break;}catch{}await sleep(250)}
 await sleep(u.includes('youtube')?2000:900);
 try{state=await ev('({url:location.href,title:document.title,state:document.readyState,body:document.body?.children.length||0,video:document.querySelectorAll("video").length,app:!!document.querySelector("ytd-app"),masthead:!!document.querySelector("ytd-masthead"),nav:performance.getEntriesByType("navigation")[0]?.toJSON(),fp:performance.getEntriesByType("paint").map(x=>[x.name,x.startTime]),text:document.querySelector("h1")?.textContent?.slice(0,100)||""})')}catch{}
 const reqs=new Map(event.filter(x=>x.method==='Network.requestWillBeSent').map(x=>[x.params.requestId,x.params.request.url]));
 const clean=url=>{try{let y=new URL(url);return y.origin+y.pathname}catch{return String(url).slice(0,100)}};
 const fails=event.filter(x=>x.method==='Network.loadingFailed').map(x=>({error:x.params.errorText,type:x.params.type,blocked:x.params.blockedReason,url:clean(reqs.get(x.params.requestId)||'')}));
 const responses=event.filter(x=>x.method==='Network.responseReceived').map(x=>({type:x.params.type,status:x.params.response.status,protocol:x.params.response.protocol,url:clean(x.params.response.url)}));
 let row={url:u,ms:Date.now()-st,navError:nav.errorText||nav.error||'',state,requests:reqs.size,document:responses.filter(r=>r.type==='Document'),failCounts:fails.reduce((o,e)=>(o[e.error]=(o[e.error]||0)+1,o),{}),failures:fails.slice(0,15),statusCounts:responses.reduce((o,e)=>(o[e.status]=(o[e.status]||0)+1,o),{})};
 const origin=clean(u).split('/').slice(0,3).join('/');
 row.negativeTls=u.startsWith('https://127.0.0.1:');
 row.pass=row.negativeTls ? row.navError.includes('ERR_CERT_AUTHORITY_INVALID') || fails.some(x=>x.error==='net::ERR_CERT_AUTHORITY_INVALID') :
  row.document.some(x=>x.url.startsWith(origin)&&x.status>=200&&x.status<400)&&state.url?.startsWith(origin)&&state.body>0;
 if(u.includes('youtube'))row.pass=row.pass&&state.app===true&&state.masthead===true;
 console.log(JSON.stringify(row));results.push(row);
}
w.close();fs.writeFileSync(output,JSON.stringify(results,null,2));process.exit(results.length&&results.filter(x=>!x.url.includes('youtube')).every(x=>x.pass)?0:1);
