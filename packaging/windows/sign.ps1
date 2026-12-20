# Sign Windows binaries with Authenticode when certificate secrets are configured.
# Configure WINDOWS_PFX_BASE64 + WINDOWS_PFX_PASSWORD or WINDOWS_CERT_THUMBPRINT
# in GitHub Actions secrets / environment. Without a certificate, skips cleanly.
param(
    [Parameter(Mandatory = $true)]
    [string[]]$Files
)
$ErrorActionPreference = 'Stop'
$pfxB64 = $env:WINDOWS_PFX_BASE64
$pfxPwd = $env:WINDOWS_PFX_PASSWORD
$thumb = $env:WINDOWS_CERT_THUMBPRINT
if ([string]::IsNullOrWhiteSpace($pfxB64) -and [string]::IsNullOrWhiteSpace($thumb)) {
    Write-Host 'Code signing skipped: no Windows certificate configured (WINDOWS_PFX_BASE64 / WINDOWS_CERT_THUMBPRINT).'
    exit 0
}
$signtool = Get-Command signtool.exe -ErrorAction SilentlyContinue
if (-not $signtool) {
    $kits = Get-ChildItem 'C:\Program Files (x86)\Windows Kits\10\bin' -Directory -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending
    foreach ($k in $kits) {
        $cand = Join-Path $k.FullName 'x64\signtool.exe'
        if (Test-Path $cand) { $signtool = Get-Command $cand; break }
    }
}
if (-not $signtool) {
    throw 'signtool.exe not found in Windows SDK paths.'
}
$tmpPfx = $null
try {
    $signArgs = @('sign', '/fd', 'sha256', '/td', 'sha256', '/tr', 'http://timestamp.digicert.com')
    if (-not [string]::IsNullOrWhiteSpace($pfxB64)) {
        $tmpPfx = Join-Path $env:RUNNER_TEMP ('deeptiz-sign-' + [guid]::NewGuid().ToString('N') + '.pfx')
        [IO.File]::WriteAllBytes($tmpPfx, [Convert]::FromBase64String($pfxB64))
        $signArgs += @('/f', $tmpPfx, '/p', $pfxPwd)
    } else {
        $signArgs += @('/sha1', $thumb)
    }
    foreach ($f in $Files) {
        if ([string]::IsNullOrWhiteSpace($f) -or -not (Test-Path $f)) { continue }
        Write-Host "Signing $f"
        & $signtool.Source @signArgs $f
        if ($LASTEXITCODE -ne 0) { throw "signtool failed for $f ($LASTEXITCODE)" }
    }
}
finally {
    if ($tmpPfx -and (Test-Path $tmpPfx)) { Remove-Item -Force $tmpPfx -ErrorAction SilentlyContinue }
}
