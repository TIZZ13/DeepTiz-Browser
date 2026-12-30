param([Parameter(Mandatory=$true)][int]$ProcessId,[Parameter(Mandatory=$true)][string]$ExpectedExe,[Parameter(Mandatory=$true)][ValidateSet('maximize','restore')][string]$Mode)
$ErrorActionPreference='Stop'
if($env:QA_HOTFIX_TEST -ne '1'){throw 'Only isolated synthetic QA is allowed'}
$p=Get-Process -Id $ProcessId -ErrorAction Stop
$p.Refresh()
if(-not $p.Path -or -not [string]::Equals([IO.Path]::GetFullPath($p.Path),[IO.Path]::GetFullPath($ExpectedExe),[StringComparison]::OrdinalIgnoreCase)){throw 'Unexpected browser process'}
$h=$p.MainWindowHandle
if($h -eq [IntPtr]::Zero){throw 'Expected real native browser HWND not present'}
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class DeepTizQaWindow {
 [StructLayout(LayoutKind.Sequential)] public struct RECT {public int Left,Top,Right,Bottom;}
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
 [DllImport("user32.dll")] public static extern bool ShowWindowAsync(IntPtr h,int cmd);
 [DllImport("user32.dll")] public static extern bool IsZoomed(IntPtr h);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out RECT rect);
}
'@
[uint32]$owner=0;[void][DeepTizQaWindow]::GetWindowThreadProcessId($h,[ref]$owner)
if($owner -ne $ProcessId){throw 'Native HWND not owned by exact QA browser process'}
$want=$Mode -eq 'maximize';$cmd=if($want){3}else{9};[void][DeepTizQaWindow]::ShowWindowAsync($h,$cmd)
for($i=0;$i -lt 100;$i++){if([DeepTizQaWindow]::IsZoomed($h) -eq $want){break};Start-Sleep -Milliseconds 30}
if([DeepTizQaWindow]::IsZoomed($h) -ne $want){throw 'Native window state did not change'}
$rect=New-Object DeepTizQaWindow+RECT;if(-not [DeepTizQaWindow]::GetWindowRect($h,[ref]$rect)){throw 'GetWindowRect failed'}
[ordered]@{mode=$Mode;verified_pid=$owner;is_maximized=[DeepTizQaWindow]::IsZoomed($h);width=$rect.Right-$rect.Left;height=$rect.Bottom-$rect.Top}|ConvertTo-Json -Compress
