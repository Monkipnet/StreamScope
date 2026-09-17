$ErrorActionPreference = "Stop"

$ProjectRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $ProjectRoot

$QtRoot = "C:\Qt\6.10.3\msvc2022_64"
$GstRoot = "C:\gstreamer\1.0\msvc_x86_64"

if (-not (Test-Path "$QtRoot\lib\cmake\Qt6\Qt6Config.cmake")) {
    throw "Qt not found: $QtRoot"
}

if (-not (Test-Path "$GstRoot\include\gstreamer-1.0\gst\gst.h")) {
    throw "GStreamer development headers not found: $GstRoot"
}

$env:CMAKE_PREFIX_PATH = $QtRoot
$env:PKG_CONFIG_PATH = "$GstRoot\lib\pkgconfig;$GstRoot\share\pkgconfig"
$env:Path = "$QtRoot\bin;$GstRoot\bin;$env:Path"

Write-Host "=== StreamScope Windows build ==="
Write-Host "Qt:         $QtRoot"
Write-Host "GStreamer:  $GstRoot"

Write-Host ""
Write-Host "=== Configure ==="
Remove-Item -Recurse -Force build -ErrorAction SilentlyContinue

cmake -S . -B build `
  -G "Visual Studio 17 2022" `
  -A x64 `
  -DCMAKE_PREFIX_PATH="$QtRoot"

Write-Host ""
Write-Host "=== Build ==="
cmake --build build --config Release --parallel

$Exe = Join-Path $ProjectRoot "build\Release\StreamScope.exe"

if (-not (Test-Path $Exe)) {
    throw "Build completed but StreamScope.exe was not created."
}

Write-Host ""
Write-Host "=== BUILD OK ==="
Write-Host $Exe
