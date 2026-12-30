"""One headless run of a PS2 game build: run.py <exe> <run folder> <frames> -- <t5run arguments...>  (below normal priority, log in <run folder>\\log.txt)"""
import subprocess, sys, time
from pathlib import Path
exe, out, frames = sys.argv[1], Path(sys.argv[2]), sys.argv[3]; rest = sys.argv[5:]
(out / "shots").mkdir(parents=True, exist_ok=True); t = time.time()
with open(out / "log.txt", "wb") as log:
    p = subprocess.Popen([exe, *rest, "--frames", frames], stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, creationflags=0x4000 | 0x08000000)
    try: code = p.wait(timeout=float(__import__("os").environ.get("RUN_TIMEOUT", "110")))
    except subprocess.TimeoutExpired: p.kill(); code = "stopped after the time limit"
print("exit", code, f"{time.time() - t:.1f} s"); print("\n".join((out / "log.txt").read_text(errors="replace").splitlines()[-int(__import__("os").environ.get("RUN_TAIL", "25")):]))
