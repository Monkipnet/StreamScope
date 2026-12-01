import json, os, pathlib, socket, subprocess, sys, tempfile, time
exe = str(pathlib.Path(sys.argv[1]).resolve())
sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
    probe.bind(("127.0.0.1",0))
    port = probe.getsockname()[1]
packet = bytes([0x47,0x1f,0xff,0x10])+bytes([0xff])*184
with tempfile.TemporaryDirectory() as tmp:
    report=pathlib.Path(tmp)/"monitor.json"
    p=subprocess.Popen([exe,"--headless","--url",f"udp://127.0.0.1:{port}","--seconds","18","--report",str(report)],cwd=tmp)
    try:
        start=time.monotonic()
        while p.poll() is None and time.monotonic()-start<30:
            elapsed=time.monotonic()-start
            if elapsed<4 or elapsed>12:
                sock.sendto(packet*7,("127.0.0.1",port))
            time.sleep(0.01)
        if p.wait(timeout=5)!=0: raise RuntimeError("headless exit failure")
        data=json.loads(report.read_text())
        total=data["rows"][0]
        assert data["ts_disk_bytes"]==0 and not list(pathlib.Path(tmp).rglob("*.ts"))
        assert float(total["Avg_Mbps"])>0
        assert int(total["Reconnect_attempts"])>=1, total
    finally:
        if p.poll() is None: p.kill(); p.wait()
