/* Native Windows ordinary profile UI: actual package, no global settings.
 * Hosted runner only. Actual OS maximize/restore plus app-scale simulation. */
import fs from 'node:fs'; import path from 'node:path'; import net from 'node:net'; import {spawn,execFileSync} from 'node:child_process'; import {fileURLToPath} from 'node:url';
const [exe,out,scale='1']=process.argv.slice(2);
if(process.platform!=='win32'||process.env.GITHUB_ACTIONS!=='true'||process.env.RUNNER_OS!=='Windows'||!process.env.RUNNER_TEMP)throw Error('Disposable hosted runner only');
const tmp=fs.mkdtempSync(path.join(process.env.RUNNER_TEMP,'deeptiz-ui-qa-'));
const profile=path.join(tmp,'roaming','DeepTiz Browser'); fs.mkdirSync(profile,{recursive:true});fs.mkdirSync(path.join(tmp,'local'),{recursive:true});
fs.writeFileSync(path.join(profile,'settings.json'),JSON.stringify({onboardingDone:true,setupDone:true,language:'ru',autoUpdate:false,filterLists:false}));
const port=await new Promise((ok,no)=>{const s=net.createServer();s.listen(0,'127.0.0.1',()=>{let p=s.address().port;s.close(()=>ok(p))});s.on('error',no)});
const env={...process.env,APPDATA:path.join(tmp,'roaming'),LOCALAPPDATA:path.join(tmp,'local'),QT_QPA_PLATFORM:'windows',QT_SCALE_FACTOR:scale,QTWEBENGINE_REMOTE_DEBUGGING:'127.0.0.1:'+port,DEEPTIZ_NO_UPDATE_PROMPT:'1'};
for(const k of ['QTWEBENGINE_DISABLE_SANDBOX','QTWEBENGINE_CHROMIUM_FLAGS','QT_OPENGL','QT_PLUGIN_PATH','QT_QPA_PLATFORM_PLUGIN_PATH','QTWEBENGINEPROCESS_PATH','QTWEBENGINE_RESOURCES_PATH','DEEPTIZ_SOFTWARE_GPU','DEEPTIZ_FORCE_GPU'])delete env[k];
env.PATH=path.join(process.env.SystemRoot,'System32')+';'+process.env.SystemRoot;
const fd=fs.openSync(path.join(tmp,'app.log'),'w');const child=spawn(exe,['deeptiz://newtab'],{env,cwd:path.dirname(exe),stdio:['ignore',fd,fd]});fs.closeSync(fd);
const testEnv={...process.env,QA_HOTFIX_TEST:'1',QA_CDP_PORT:String(port),QA_BROWSER_PID:String(child.pid),QA_BROWSER_EXE:path.resolve(exe)};
const here=path.dirname(fileURLToPath(import.meta.url));
const evidence=out.replace(/\.json$/,'')+'-details';
try {
 const result=execFileSync(process.execPath,[path.join(here,'ui-hotfix-ci.mjs'),evidence],{env:testEnv,encoding:'utf8',timeout:120000});
 fs.writeFileSync(out,JSON.stringify({pass:true,scaleOverride:scale,physicalWindows:false,evidence:path.basename(evidence),output:result},null,2));
 console.log(result);
} catch(e){fs.writeFileSync(out,JSON.stringify({pass:false,scaleOverride:scale,error:String(e),stdout:String(e.stdout||'')},null,2));throw e;}
finally{try{execFileSync('taskkill.exe',['/PID',String(child.pid),'/T','/F'],{stdio:'ignore'})}catch{}}
