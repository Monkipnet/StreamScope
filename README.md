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
- continuous TS analysis without recording transport streams to disk

## Live Monitor 0.7.0 (source)

The live monitor processes TS in a separate worker thread. The application
does not write TS captures or retain a rolling TS history. A 16 MiB input
budget (including the block being analyzed) and 8192 queued-block limit
bound the analysis backlog. Overload is visible as dropped chunks/bytes;
the parser resets continuity baselines after a local drop. Events are
kept in a bounded GUI journal. Existing legacy capture files are not deleted.
The download above refers to the previous public installer, not this source version.

Run tests after building: `ctest --test-dir build -C Release --output-on-failure`.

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

## Windows x64 installer (0.7.0)

The Windows Installer CI builds with MSYS2 UCRT64, runs CTest, bundles Qt and GStreamer runtime dependencies, checks startup with an isolated PATH, and creates an offline Inno Setup installer. Download the installer and SHA256SUMS.txt from a successful [Windows Installer CI run](https://github.com/Monkipnet/StreamScope/actions/workflows/windows-installer.yml). The installer is unsigned.
