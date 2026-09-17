# StreamScope

Cross-platform C++20 stream analyzer foundation for:

- UDP
- HTTP / HTTPS
- HLS
- SRT
- MPEG-TS

Current version: **0.1.0**

## Current functionality

- Qt 6 GUI
- GStreamer initialization
- GStreamer runtime version display
- Detection of input protocol from URL
- Checks availability of:
  - `udpsrc`
  - `souphttpsrc`
  - `hlsdemux`
  - `srtclientsrc`
  - `tsparse`
  - `tsdemux`
  - `mpegtsmux`

## Windows build prerequisites

- Visual Studio 2022 / MSVC x64
- Qt 6.10.3 MSVC 2022 64-bit
- GStreamer 1.28.7 MSVC x86_64 development package
- CMake
- Git
- Ninja (optional for this build method)

## Windows build

Open PowerShell:

```powershell
cd D:\PROJECTS\StreamScope

$env:CMAKE_PREFIX_PATH = "C:\Qt\6.10.3\msvc2022_64"
$env:PKG_CONFIG_PATH = "C:\gstreamer\1.0\msvc_x86_64\lib\pkgconfig;C:\gstreamer\1.0\msvc_x86_64\share\pkgconfig"
$env:Path = "C:\Qt\6.10.3\msvc2022_64\bin;C:\gstreamer\1.0\msvc_x86_64\bin;$env:Path"

Remove-Item -Recurse -Force build -ErrorAction SilentlyContinue

cmake -S . -B build `
  -G "Visual Studio 17 2022" `
  -A x64 `
  -DCMAKE_PREFIX_PATH="C:\Qt\6.10.3\msvc2022_64"

cmake --build build --config Release --parallel

.\build\Release\StreamScope.exe
```

## Ubuntu 24.04 build

```bash
sudo apt update
sudo apt install -y \
    build-essential \
    cmake \
    ninja-build \
    git \
    pkg-config \
    qt6-base-dev \
    qt6-base-dev-tools \
    libgstreamer1.0-dev \
    libgstreamer-plugins-base1.0-dev \
    gstreamer1.0-tools \
    gstreamer1.0-plugins-base \
    gstreamer1.0-plugins-good \
    gstreamer1.0-plugins-bad \
    gstreamer1.0-plugins-ugly \
    gstreamer1.0-libav \
    libsrt-openssl-dev

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/StreamScope
```

## Planned next stage

- Real UDP / SRT / HTTP / HLS reception
- `appsink` raw stream capture
- Own MPEG-TS packet analyzer
- PID bitrate
- CC errors
- TEI
- PCR
- arrival gaps
- PAT / PMT
