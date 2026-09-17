# StreamScope

Cross-platform C++20 analyzer for UDP / HTTP / HLS / SRT MPEG-TS streams.

Current version: **0.2.1**

## v0.2.1 features

- Qt 6 desktop GUI
- GStreamer input engine
- Real input from:
  - UDP
  - SRT
  - HTTP/HTTPS MPEG-TS
  - HLS (`.m3u8`, MPEG-TS based)
- Raw data is taken through `appsink` before `tsdemux`
- Own MPEG-TS packet analyzer:
  - 188-byte packet synchronization
  - PID list
  - total bitrate
  - per-PID bitrate
  - packet counts
  - continuity counter errors
  - TEI errors
  - PCR detection
  - input arrival gap monitoring
  - PAT parsing
  - PMT parsing
  - elementary stream type labels
- Live statistics table
- Start / Stop controls
- GStreamer error/status log

## Windows prerequisites

Validated target environment:

- Windows 11 x64
- Visual Studio 2022 / MSVC x64
- CMake 4.x
- Qt 6.10.3 MSVC 2022 64-bit
- GStreamer 1.28.7 MSVC x86_64 Development
- Git
- Ninja

## Build on Windows

```powershell
cd D:\PROJECTS\StreamScope
powershell -ExecutionPolicy Bypass -File .\build_windows.ps1
```

Run:

```powershell
.\build\Release\StreamScope.exe
```

## Update GitHub

```powershell
cd D:\PROJECTS\StreamScope
powershell -ExecutionPolicy Bypass -File .\push_git.ps1
```

Repository:

`https://github.com/monkipnet-spec/StreamScope.git`

## Ubuntu 24.04

Install dependencies:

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
```

Build:

```bash
chmod +x build_ubuntu.sh
./build_ubuntu.sh
```

## Example URLs

UDP multicast:

```text
udp://236.1.1.1:20000
```

SRT:

```text
srt://192.168.148.17:5900?mode=caller&latency=500
```

HTTP MPEG-TS:

```text
http://192.168.1.10/live/channel.ts
```

HLS:

```text
http://192.168.1.10/live/channel.m3u8
```

## Notes

v0.2 focuses on MPEG-TS. HLS streams using fragmented MP4 rather than MPEG-TS
will connect, but the TS analyzer will not produce meaningful PID statistics.

Next stages will add:
- PCR interval/jitter analysis
- PTS/DTS extraction
- AV sync
- automatic ring-buffer capture around failures
- SRT transport statistics
- HLS segment timing statistics

## v0.2.1 fix

- Fixed MSVC compilation error caused by `std::min(qsizetype, int)` in `TsAnalyzer.cpp`.
