# StreamScope

Cross-platform C++20 analyzer for UDP / HTTP / HLS / SRT MPEG-TS streams.

Current version: **0.4.0**

## v0.4.0 major UI and analysis update

This version introduces a more broadcast-analyzer style workflow:

### Tabs
- **Overview**
- **PID**
- **Timing**
- **Network**
- **Events**

### Important quality indicators added

#### Common MPEG-TS quality
- total bitrate
- payload bitrate
- NULL bitrate
- TS packet count
- CC errors
- TEI errors
- sync losses
- PAT present
- PMT count
- program count
- video/audio PID count
- PCR-bearing PID count
- input gap max/last
- gap counters >50 / >100 / >250 ms

#### UDP quality focus
- active datagram flow
- multicast detection
- gap / CC / TEI / sync state

#### SRT quality focus
- active source flow
- SRT mode from URL
- configured latency hint
- MPEG-TS integrity after SRT transport

#### HTTP/HTTPS quality focus
- active source flow
- HTTPS flag
- MPEG-TS integrity after HTTP transport

#### HLS quality focus
- HLS source detection
- confirmation that the HLS media is TS-based
- MPEG-TS integrity / gaps / CC / TEI after HLS demux

### Instrument view
- status lamps
- bar meters
- bitrate and gap trends
- compact transport summary
- protocol/network information
- protocol-specific quality checklist
- full PID table
- event log

## Windows build

```powershell
cd D:\PROJECTS\StreamScope
powershell -ExecutionPolicy Bypass -File .\build_windows.ps1
.\build\Release\StreamScope.exe
```

## GitHub push

```powershell
cd D:\PROJECTS\StreamScope
powershell -ExecutionPolicy Bypass -File .\push_git.ps1
```

## Ubuntu 24.04

```bash
chmod +x build_ubuntu.sh
./build_ubuntu.sh
./build/StreamScope
```
