# SPDX-License-Identifier: GPL-3.0-or-later
"""Two games in one rollback session over a bad line on this PC, from the lobby's start line to the result.

  python -B D:/tekken-ps2/slots/slot.py game --count 2 -- python -B tests/net/rollback_match.py
    --game t5 --exe <t5run.exe> --dll <game.dll> --out <folder> --rtt 100 --loss 3 --jitter 5

Both sides press buttons all the time (their own list each, so every second press is a surprise for the other side).
--case rematch (default) plays the fight line and a rematch in the same two processes, normal one match,
quit: the joiner closes the game in the fight, kill: its process ends without a word, draw: nobody presses anything and the
time runs out. --slow N keeps the joiner on N processors. One table row per match and side goes to standard output and
<out>/summary.json; the exit code is 0 only when every check held.
"""
import argparse
import ctypes
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lockstep_pair import GAMES, Proxy, command, free_port, result

FIGHTS = {"t5": "0,2,4,1,30,0,1", "tag": "0+1,2+3,4,1,30,0+1,1+0"}
MOVES = (("right", "square", "right+triangle", "down+circle", "left", "cross", "up", "triangle"),
         ("left", "circle", "left+square", "down+cross", "right", "triangle", "square", "down"))


def presses(path, side, frames, idle, seed=0):
    """A press or release every 3 to 11 frames, different on both sides and always the same for one side."""
    with path.open("w") as f:
        f.write("1:left:1\n")
        n = 7 * side + 3
        k = 1 + side + 2 * seed
        while not idle and n < frames:
            k = (k * 1103515245 + 12345) & 0x7FFFFFFF
            hold = 2 + (k >> 8) % 7
            f.write(f"{n}:{MOVES[side][(k >> 16) % 8]}:{hold}\n")
            n += hold + 1 + (k >> 20) % 4
    return path


def words(text):
    return {k: v for k, v in re.findall(r"(\w+)=(\S+)", text)}


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--game", required=True, choices=GAMES)
    a.add_argument("--exe", required=True)
    a.add_argument("--exe-join")
    a.add_argument("--dll")
    a.add_argument("--dll-join")
    a.add_argument("--build", help="PS2G_NET_BUILD of both sides, for two different game.dll that must agree")
    a.add_argument("--disc")
    a.add_argument("--out", required=True, type=Path)
    a.add_argument("--fight")
    a.add_argument("--case", default="rematch", choices=("rematch", "normal", "quit", "kill", "draw"))
    a.add_argument("--at", type=int, default=400, help="live frame of the joiner's end (quit, kill)")
    a.add_argument("--rtt", type=float, default=60)
    a.add_argument("--jitter", type=float, default=0)
    a.add_argument("--loss", type=float, default=0)
    a.add_argument("--delay", default="auto")
    a.add_argument("--delay-join")
    a.add_argument("--slow", type=int, default=0)
    a.add_argument("--gs", default="irongs")
    a.add_argument("--gs-join", help="the joiner's renderer: none leaves the graphics card to one game, as with two PCs")
    a.add_argument("--frames", type=int, default=20000)
    a.add_argument("--timeout", type=int, default=400)
    a.add_argument("--net-timeout", type=int, default=10)
    a.add_argument("--env", action="append", default=[], help="NAME=VALUE for both games, host:NAME=VALUE or join:NAME=VALUE for one")
    a.add_argument("--seed", type=int, default=0, help="another list of presses")
    a.add_argument("--pads", help="FILE,FILE: the press files of both sides instead of random presses")
    a.add_argument("--dump", action="store_true", help="both sides write the state of every compared frame: state_diff.py")
    a.add_argument("--lockstep", action="store_true", help="the same match with input delay, to compare")
    o = a.parse_args()
    g = GAMES[o.game]
    out = o.out.resolve()
    fight = o.fight or FIGHTS[o.game]
    if o.case == "draw" and not o.fight:
        fight = fight.replace(",1,30,", ",1,30,")
    secret, port = os.urandom(16).hex(), free_port()
    if os.name == "nt":
        ctypes.windll.winmm.timeBeginPeriod(1)  # else the proxy's waits end on 15.6 ms steps
    proxy = Proxy(0, port, o.loss, o.rtt, o.jitter)
    procs, logs, fail, first = {}, {}, [], {}
    t0, ended, quit_sent = time.monotonic(), None, False

    def expect(ok, text):
        if not ok:
            fail.append(text)

    try:
        for side in ("host", "join"):
            d = out / side
            d.mkdir(parents=True, exist_ok=True)
            for old in ("result.json", "status.json", "state.json", "cmd.json", "first.json"):
                (d / old).unlink(missing_ok=True)
            for old in d.glob("state.bin*"):
                old.unlink()
            env = {k: v for k, v in os.environ.items() if not k.startswith(("PS2G_", "TEKKEN5_NET", "TEKKENTAG_NET", "T5_"))}
            env.update(PS2G_NET=f"host:{port}" if side == "host" else f"join:127.0.0.1:{proxy.port}", PS2G_NET_DIR=str(d),
                       PS2G_RESULT_FILE=str(d / "result.json"), PS2G_CTL_DIR=str(d), PS2G_FIGHT=fight, PS2G_NET_MATCH=out.name,
                       PS2G_NET_SEED="0x20250101", PS2G_NET_KEY=secret, PS2G_NET_BIND="127.0.0.1", PS2G_NET_CONNECT_TIMEOUT="60",
                       PS2G_NET_TIMEOUT=str(o.net_timeout), PS2G_NET_DELAY=o.delay_join if side == "join" and o.delay_join else o.delay,
                       PS2G_NET_ROLLBACK="0" if o.lockstep else "1")
            env["PS2G_NET_TRACE"] = str(d / "trace.csv")
            if o.dump:
                env["PS2G_NET_STATE_DUMP"] = str(d / "state.bin")
            if side == "host":
                env["PS2G_NET_PEER"] = f"127.0.0.1:{proxy.back.getsockname()[1]}"
            if o.build:
                env["PS2G_NET_BUILD"] = o.build
            for x in o.env:
                who, _, rest = x.partition(":") if x.startswith(("host:", "join:")) else ("", "", x)
                if who in ("", side):
                    k, _, v = rest.partition("=")
                    env[k] = v
            dll = (o.dll_join if side == "join" else None) or o.dll
            if dll:
                env["PS2G_GAME_DLL"] = str(Path(dll).resolve())
            pads = [Path(p).resolve() for p in o.pads.split(",")] if o.pads else \
                [presses(d / f"pad{n + 1}.txt", n, o.frames, o.case == "draw", o.seed) for n in (0, 1)]
            exe = str(Path((o.exe_join if side == "join" else None) or o.exe).resolve())
            logs[side] = open(d / "log.txt", "wb")
            procs[side] = subprocess.Popen([exe, str(g["boot"]), "--disc", o.disc or str(g["disc"]), "--gs", side == "join" and o.gs_join or o.gs, "--threads", "ee-vu-gs",
                                            "--press-file", str(pads[0]), "--press-file2", str(pads[1]), "--frames", str(o.frames)],
                                           stdout=logs[side], stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, env=env, cwd=d,
                                           creationflags=0x4000 | 0x08000000)
        if o.slow:

            ctypes.windll.kernel32.SetProcessAffinityMask(ctypes.c_void_p(int(procs["join"]._handle)), ctypes.c_size_t((1 << o.slow) - 1))
        while any(p.poll() is None for p in procs.values()):
            time.sleep(0.05)
            st = {s: result(out / s / "status.json") for s in procs}
            if o.case in ("quit", "kill") and ended is None and st["join"] and st["join"].get("phase") == "fight":
                ended = st["join"]["frame"]
            if o.case in ("quit", "kill") and isinstance(ended, int) and st["join"] and st["join"]["frame"] >= ended + o.at:
                ended = time.monotonic()
                if o.case == "kill":
                    procs["join"].kill()
                else:
                    command(out / "join", 1, "quit")
            if o.case in ("rematch", "normal", "draw") and not quit_sent:
                res = {s: result(out / s / "result.json") for s in procs}
                want = "second" if first else out.name
                if all(x and x.get("phase") == "idle" and x.get("match") == want for x in st.values()) and \
                        all(r and r.get("match") == want for r in res.values()):
                    again = o.case == "rematch" and not first
                    if again:
                        first = res
                    for s in procs:
                        command(out / s, 1 if again else 2, "fight" if again else "quit", fight)
                    quit_sent = not again
            if time.monotonic() - t0 > o.timeout:
                fail.append(f"not finished after {o.timeout} s")
                break
        over = time.monotonic()
    finally:
        for p in procs.values():
            if p.poll() is None:
                p.kill()
            p.wait()
        for log in logs.values():
            log.close()
        proxy.close()

    codes = {s: p.returncode for s, p in procs.items()}
    last = {s: result(out / s / "result.json") for s in procs}
    text = {s: (out / s / "log.txt").read_text(encoding="utf-8", errors="replace") for s in procs}
    rows = []
    for s in procs:
        passes = [words(x) for x in re.findall(r"\[rb-pair\] PASS (.*)", text[s])]
        found = [r for r in ((first.get(s) if first else None), last[s]) if r]
        for n, r in enumerate(found):
            w = passes[n] if n < len(passes) else {}
            rows.append(dict(match=r["match"][:12], side=s, end=r["end"], winner=r["winner"], rounds=r["rounds"], frames=r["live_frames"],
                             delay=r["delay"], rtt=r["rtt_ms"], fps=r["fps"], hashes=r["hashes_compared"], different=r["hash_mismatches"],
                             **{k: w.get(k) for k in ("rollbacks", "replayed", "deepest", "stalls", "stalled_ms", "gave_way_ms", "pauses", "busy_ms", "again_ms") if k in w}))
    for r in rows:
        print(" ".join(f"{k}={v}" for k, v in r.items()), flush=True)

    fields = ("match", "end", "winner", "rounds", "frames", "hash", "chars", "costumes", "stage", "delay", "seed", "rtc", "settings",
              "live_frames", "pad_frames")
    if o.case in ("rematch", "normal", "draw"):
        expect(codes == {"host": 0, "join": 0}, f"exit codes {codes}")
        pairs = ([first] if first else []) + [last]
        expect(len(pairs) == (2 if o.case == "rematch" else 1), "a match is missing")
        for p in pairs:
            if not all(p.values()):
                fail.append("a result is missing")
                continue
            for k in fields:
                expect(p["host"][k] == p["join"][k], f"{k} differs: {p['host'][k]} / {p['join'][k]}")
            for s, r in p.items():
                expect(r["end"] == "finished" and r["match_result_proven"] and not r["hash_mismatches"] and r["hashes_compared"] > 1,
                       f"{s}: {r['end']}, {r['hash_mismatches']} different of {r['hashes_compared']}")
            if o.case == "draw":
                expect(p["host"]["winner"] == 0, f"no draw: winner {p['host']['winner']}")
            else:
                expect(min(p["host"]["pad_frames"]) > 0, "both pads must be active")
    elif all(last.values()) or last["host"]:
        wait = over - ended if isinstance(ended, float) else None
        print(f"the host ended {wait:.1f} s after the joiner" if wait is not None else "the joiner never ended")
        r = last["host"]
        want = ("peer_quit", 11) if o.case == "quit" else ("peer_gone", 12)
        expect((r["end"], codes["host"]) == want, f"host: {r['end']}, code {codes['host']}, expected {want}")
        expect(not r["match_result_proven"], "an open match may not count")
        expect(wait is not None and wait < (5 if o.case == "quit" else o.net_timeout + 5), "the host waited too long")
        if o.case == "quit":
            expect(last["join"] and last["join"]["end"] == "quit" and codes["join"] == 14, f"joiner: code {codes['join']}")
    else:
        fail.append("the host wrote no result")
    for s in procs:
        for line in re.findall(r".*(?:DESYNC|session over|\[rollback\] (?!\d+ snap)|halt).*", text[s])[:3]:
            if fail:
                print(f"  {s}: {line.strip()[:700]}")
    (out / "summary.json").write_text(json.dumps(dict(args={k: str(v) for k, v in vars(o).items()}, rows=rows, codes=codes, failures=fail,
                                                      proxy=proxy.stats), indent=1))
    print(("FAIL " + "; ".join(fail) if fail else "PASS") + f" [{o.game} {o.case} rtt {o.rtt:g} jitter {o.jitter:g} loss {o.loss:g}, {time.monotonic() - t0:.0f} s]", flush=True)
    return int(bool(fail))


if __name__ == "__main__":
    sys.exit(main())
