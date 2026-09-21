# StreamScope

**UDP / SRT / HTTP / HLS / MPEG-TS stream analyzer**

Current public release: **v0.6.2**

## Windows x64

### [Download StreamScope v0.6.2]([https://github.com/monkipnet-spec/StreamScope/releases/download/v0.6.2/StreamScope_Setup_0.6.2_x64.exe])

Latest release page:

https://github.com/monkipnet-spec/StreamScope/releases/latest

Installer SHA-256:

```text
e9234ba7650e17ad9a9b90990da9739f39c3e973d041b5899b7806d4cd362733
```

## Features

- UDP / SRT / HTTP / HLS inputs
- MPEG-TS PID analysis
- total / payload / NULL bitrate
- per-PID bitrate and PID spectrum
- PAT / PMT / program discovery
- continuity-counter errors
- TEI errors
- TS sync-loss monitoring
- PCR interval / discontinuity analysis
- PTS / DTS extraction and PTS jump detection
- A/V PTS delta
- TR 101 290-like Priority 1 / 2 / 3 diagnostics
- HLS playlist and segment-publication timing
- SRT native statistics when exposed by GStreamer/libsrt
- automatic ring-buffer capture around detected errors

## Installation

See [docs/INSTALL.md](docs/INSTALL.md).

## Windows build from source

```powershell
cd D:\PROJECTS\StreamScope
powershell -ExecutionPolicy Bypass -File .\build_windows.ps1
.\build\Release\StreamScope.exe
```

## Ubuntu 24.04

```bash
chmod +x build_ubuntu.sh
./build_ubuntu.sh
./build/StreamScope
```

## Author

**Лукомский Виталий**

E-mail: `monkipnet@gmail.com`
