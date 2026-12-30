param([Parameter(Mandatory=$true)][string]$NewExe,[Parameter(Mandatory=$true)][string]$OutputDir,[string]$OldExe='')
$ErrorActionPreference='Stop'
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_OS -ne 'Windows' -or -not $env:RUNNER_TEMP) { throw 'Disposable hosted Windows CI only' }
if (-not (Test-Path -LiteralPath $NewExe -PathType Leaf)) { throw 'Candidate missing' }
$policy='HKLM:\Software\Policies\Microsoft\Windows\CurrentVersion\Internet Settings'
if ((Get-ItemProperty -LiteralPath $policy -Name ProxySettingsPerUser -ErrorAction SilentlyContinue).ProxySettingsPerUser -eq 0) { throw 'Machine-wide proxy policy; do not modify' }
$registry='HKCU:\Software\Microsoft\Windows\CurrentVersion\Internet Settings'
$key=[Microsoft.Win32.Registry]::CurrentUser.OpenSubKey('Software\Microsoft\Windows\CurrentVersion\Internet Settings',$true)
if ($null -eq $key) { throw 'Current-user Internet Settings unavailable' }
$names=@('ProxyEnable','ProxyServer','ProxyOverride','AutoConfigURL')
$saved=@{}
foreach($name in $names){
 if ($key.GetValueNames() -contains $name) { $saved[$name]=@{Present=$true;Kind=$key.GetValueKind($name);Data=$key.GetValue($name,$null,[Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)} }
 else { $saved[$name]=@{Present=$false} }
}
$fixtureDir=Join-Path $env:RUNNER_TEMP ('deep-proxy-'+[Guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $fixtureDir,$OutputDir -Force | Out-Null
$proxySource=Join-Path $fixtureDir 'fixture.mjs'
$log=Join-Path $fixtureDir 'connect.log'
$portFile=Join-Path $fixtureDir 'port.txt'
@'
import http from 'node:http';import fs from 'node:fs';
const [portFile,log]=process.argv.slice(2);
const s=http.createServer((req,res)=>{res.writeHead(502);res.end()});
s.on('connect',(req,socket)=>{
 if(req.url==='deeptiz-proxy-required.invalid:443')fs.appendFileSync(log,'CONNECT fixture\n');
 socket.end('HTTP/1.1 502 Bad Gateway\r\nConnection: close\r\nContent-Length: 0\r\n\r\n');
});
s.listen(0,'127.0.0.1',()=>fs.writeFileSync(portFile,String(s.address().port)));
'@ | Set-Content -LiteralPath $proxySource -Encoding utf8
$fixture=Start-Process -FilePath 'node.exe' -ArgumentList @('"' + $proxySource + '"','"' + $portFile + '"','"' + $log + '"') -PassThru -WindowStyle Hidden
$script=Join-Path $PSScriptRoot 'windows-network-qa.mjs'
try{
 for($i=0;$i -lt 100 -and -not(Test-Path $portFile);$i++){Start-Sleep -Milliseconds 100}
 if(-not(Test-Path $portFile)){throw 'Proxy fixture failed to bind'}
 $port=(Get-Content -LiteralPath $portFile -Raw).Trim()
 if($port -notmatch '^\d{1,5}$'){throw 'Invalid fixture port'}
 $key.SetValue('ProxyEnable',1,[Microsoft.Win32.RegistryValueKind]::DWord)
 $key.SetValue('ProxyServer',('127.0.0.1:'+ $port),[Microsoft.Win32.RegistryValueKind]::String)
 $key.SetValue('ProxyOverride','',[Microsoft.Win32.RegistryValueKind]::String)
 $key.DeleteValue('AutoConfigURL',$false)
 function Run-Probe($exe,$mode,$name,$expected){
   Set-Content -LiteralPath $log -Value '' -Encoding utf8
   & node.exe $script $mode $exe (Join-Path $OutputDir ($name+'.json')) | Out-Host
   if($LASTEXITCODE -ne 0){throw "Probe process failed: $name"}
   $count=@(Get-Content -LiteralPath $log | Where-Object {$_ -eq 'CONNECT fixture'}).Count
   $observed=$count -gt 0
   if($observed -ne $expected){throw "Unexpected system proxy routing for $name (CONNECT count=$count)"}
   [pscustomobject]@{test=$name;connectCount=$count;expected=$expected}
 }
 $rows=@()
 if ($OldExe) {$rows+=Run-Probe $OldExe 'proxy-fresh' 'old-1.2.11-fresh' $false}
 $rows+=Run-Probe $NewExe 'proxy-fresh' 'new-fresh-system-proxy' $true
 $rows+=Run-Probe $NewExe 'proxy-direct' 'new-explicit-none' $false
 $rows+=Run-Probe $NewExe 'proxy-system' 'new-explicit-system' $true
 $rows|ConvertTo-Json -Depth 4|Set-Content -LiteralPath (Join-Path $OutputDir 'windows-proxy-routing.json') -Encoding utf8
}finally{
 foreach($name in $names){
  $old=$saved[$name]
  if($old.Present){$key.SetValue($name,$old.Data,$old.Kind)}else{$key.DeleteValue($name,$false)}
 }
 $key.Dispose()
 Stop-Process -Id $fixture.Id -ErrorAction SilentlyContinue
 Remove-Item -LiteralPath $fixtureDir -Recurse -Force -ErrorAction SilentlyContinue
}
