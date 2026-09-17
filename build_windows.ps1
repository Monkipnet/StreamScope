$ErrorActionPreference = "Stop"

$ProjectRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $ProjectRoot

$QtRoot = "C:\Qt\6.10.3\msvc2022_64"
$GstRoot = "C:\gstreamer\1.0\msvc_x86_64"

$env:CMAKE_PREFIX_PATH = $QtRoot
$env:PKG_CONFIG_PATH = "$GstRoot\lib\pkgconfig;$GstRoot\share\pkgconfig"
$env:Path = "$QtRoot\bin;$GstRoot\bin;$env:Path"

Write-Host "=== Configure ==="
Remove-Item -Recurse -Force build -ErrorAction SilentlyContinue

cmake -S . -B build `
  -G "Visual Studio 17 2022" `
  -A x64 `
  -DCMAKE_PREFIX_PATH="$QtRoot"

Write-Host "=== Build ==="
cmake --build build --config Release --parallel

$Exe = Join-Path $ProjectRoot "build\Release\StreamScope.exe"

if (Test-Path $Exe) {
    Write-Host ""
    Write-Host "Build OK:"
    Write-Host $Exe
} else {
    throw "StreamScope.exe was not created."
}
