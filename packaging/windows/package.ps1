param(
    [string]$BuildDir = "build",
    [string]$Version = "",
    [string]$Configuration = "Release"
)
$ErrorActionPreference = "Stop"
$Root = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
if (-not $Version) {
    $cm = Get-Content (Join-Path $Root "CMakeLists.txt") -Raw
    if ($cm -match 'project\(DeepTizBrowser VERSION ([0-9.]+)') { $Version = $Matches[1] } else { $Version = "1.2.11" }
}
$BuildPath = Join-Path $Root $BuildDir
$Dist = Join-Path $Root "dist"
New-Item -ItemType Directory -Force -Path $Dist | Out-Null
$Stage = Join-Path $Dist "DeepTiz-Browser-$Version-win64"
if (Test-Path $Stage) { Remove-Item -Recurse -Force $Stage }
New-Item -ItemType Directory -Force -Path $Stage | Out-Null

$exe = @(
    (Join-Path $BuildPath "$Configuration\deeptiz-browser.exe"),
    (Join-Path $BuildPath "deeptiz-browser.exe")
) | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $exe) { throw "deeptiz-browser.exe not found in $BuildPath" }
Copy-Item $exe (Join-Path $Stage "deeptiz-browser.exe")

$QtRoot = $env:QT_ROOT_DIR
if (-not $QtRoot) { $QtRoot = $env:Qt6_DIR }
if (-not $QtRoot) { throw "QT_ROOT_DIR is not set (path to Qt 6 MSVC 2022 x64 with WebEngine)" }
$windeployqt = Get-ChildItem -Path $QtRoot -Filter windeployqt.exe -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1

if (-not $windeployqt) { throw "windeployqt.exe not found in $QtRoot" }
$target = Join-Path $Stage "deeptiz-browser.exe"
& $windeployqt.FullName --release --no-translations --compiler-runtime --dir $Stage $target
if ($LASTEXITCODE -ne 0) { throw "windeployqt exited with code $LASTEXITCODE" }
$signScript = Join-Path $PSScriptRoot "sign.ps1"
if (Test-Path $signScript) {
    $signFiles = @($target)
    $engine = Join-Path $Stage "QtWebEngineProcess.exe"
    if (Test-Path $engine) { $signFiles += $engine }
    & $signScript -Files $signFiles
}

foreach ($doc in @("LICENSE", "README.md", "README.ru.md", "PRIVACY.md", "THIRD_PARTY_NOTICES.md", "FONT_LICENSES.md", "AI_DISCLOSURE.md", "CHANGELOG.md")) {
    $src = Join-Path $Root $doc
    if (Test-Path $src) { Copy-Item $src (Join-Path $Stage $doc) }
}
Copy-Item (Join-Path $Root "src/third_party/miniz/LICENSE") (Join-Path $Stage "miniz-LICENSE.txt")
$zip = Join-Path $Dist "DeepTiz-Browser-$Version-win64.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
Compress-Archive -Path (Join-Path $Stage "*") -DestinationPath $zip -Force
Write-Host "Windows package: $zip"
