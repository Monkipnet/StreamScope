# StreamScope

Cross-platform C++20 analyzer for UDP / HTTP / HLS / SRT MPEG-TS streams.

Current version: **0.3.1**

## v0.3.1 layout update

The interface has been reorganized to make long-running stream analysis more practical:

- `Numeric` statistics is now a narrow sidebar instead of a full-width block.
- The PID table receives most of the available window area.
- PID rows are more compact, so more streams/PIDs fit on screen.
- Event/GStreamer log is placed below the table in a draggable splitter.
- The log starts small but can be expanded manually.
- Instrument meters and trend graphs share one horizontal dashboard row.
- Status lamps, meters and trend widgets are more compact.
- Header/status area uses less vertical space.

## Analyzer features

- UDP / SRT / HTTP / HLS input via GStreamer
- raw data through `appsink`
- own MPEG-TS analyzer
- PAT / PMT
- PID list and bitrate
- CC / TEI
- PCR presence
- arrival gaps
- instrument status lamps
- meters
- bitrate/gap trends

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
