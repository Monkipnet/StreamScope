"""Bundle native UCRT64 DLL dependencies and runtime-loaded plugins."""
import os
from pathlib import Path
import re
import shutil
import subprocess

prefix = Path(os.environ["MINGW_PREFIX"])
stage = Path("stage")
if stage.exists():
    shutil.rmtree(stage)
stage.mkdir()
bin_dir = prefix / "bin"
bins = {p.name.lower(): p for p in bin_dir.glob("*.dll")}
def copy(src, dst):
    if not src.is_file():
        raise RuntimeError(f"Missing required file: {src}")
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)

copy(Path("build/StreamScope.exe"), stage / "StreamScope.exe")
qt_plugins = prefix / "share/qt6/plugins"
for group in ("platforms", "tls", "imageformats", "styles", "networkinformation"):
    for p in (qt_plugins / group).glob("*.dll"):
        copy(p, stage / group / p.name)
for name in ("qwindows.dll",):
    assert (stage / "platforms" / name).is_file()
gst_plugins = prefix / "lib/gstreamer-1.0"
required = ("coreelements", "app", "udp", "soup", "srt", "typefindfunctions")
for name in required:
    p = gst_plugins / f"libgst{name}.dll"
    copy(p, stage / "lib/gstreamer-1.0" / p.name)
for p in gst_plugins.glob("libgstmpegts*.dll"):
    copy(p, stage / "lib/gstreamer-1.0" / p.name)
scanner = prefix / "libexec/gstreamer-1.0/gst-plugin-scanner.exe"
copy(scanner, stage / "libexec/gstreamer-1.0" / scanner.name)
for p in (prefix / "lib/gio/modules").glob("*.dll"):
    copy(p, stage / "lib/gio/modules" / p.name)
for p in bin_dir.glob("libsoup*.dll"):
    copy(p, stage / p.name)
for pattern in ("libssl*.dll", "libcrypto*.dll"):
    for p in bin_dir.glob(pattern):
        copy(p, stage / p.name)
for cert in (prefix / "ssl/certs/ca-bundle.crt", prefix / "etc/ssl/certs/ca-bundle.crt", prefix / "etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem"):
    if cert.is_file():
        copy(cert, stage / "ssl/certs/ca-bundle.crt")
        break
(stage / "qt.conf").write_text("[Paths]\nPlugins=.\n", encoding="utf-8")
# Resolve PE imports recursively, including imports of runtime-loaded plugins.
queue = [p for p in stage.rglob("*") if p.suffix.lower() in (".dll", ".exe")]
seen = set()
while queue:
    p = queue.pop()
    if p in seen:
        continue
    seen.add(p)
    output = subprocess.check_output(["objdump", "-p", str(p)], text=True, errors="replace")
    for name in re.findall(r"DLL Name:\s*(\S+)", output, flags=re.I):
        source = bins.get(name.lower())
        if source:
            dst = stage / source.name
            if not dst.exists():
                copy(source, dst)
                queue.append(dst)
# Preserve package license notices and package versions for the bundled runtime.
licenses = prefix / "share/licenses"
if licenses.is_dir():
    shutil.copytree(licenses, stage / "licenses", dirs_exist_ok=True)
(stage / "runtime-packages.txt").write_text(subprocess.check_output(["pacman", "-Q"], text=True), encoding="utf-8")
print(f"Bundled {len(list(stage.rglob('*.dll')))} DLL files")
