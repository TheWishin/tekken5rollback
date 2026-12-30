# SPDX-License-Identifier: GPL-3.0-or-later
"""Run two local rollback clients through a delayed, lossy UDP link.

python -B D:/tekken-ps2/slots/slot.py game --count 2 -- python -B devtools/rollback_pair.py t5 EXE OUTPUT --rtt 60 --loss 3
"""

import argparse
import ctypes
import heapq
import json
import os
from pathlib import Path
import random
import re
import select
import socket
import subprocess
import sys
import time


LOOPBACK = "127.0.0.1"
ROOT = Path(__file__).resolve().parents[1]
DATA = Path("D:/tekken-ps2")
GAMES = {
    "t5": (1900, "work/t5usa/private/image/SLUS_210.59.elf",
           "discs/tekken5/tekken5_usa.iso", "tests/scenarios/story_fight.txt"),
    "tag1": (1550, "work/tag1usa/private/SLUS_200.01",
             "discs/tag1/tag1_usa.iso", "tests/scenarios_tag/arcade_fight.txt"),
}


def start_peer(out, endpoint, command, args):
    out.mkdir(parents=True, exist_ok=True)
    env = {k: v for k, v in os.environ.items()
           if not k.upper().startswith(("PS2G_NET", "T5_", "TEKKEN5_NET", "TEKKENTAG_NET", "PS2G_FIGHT", "PS2G_CTL_DIR"))}
    env.update(PS2G_NET=endpoint, PS2G_NET_BIND=LOOPBACK, PS2G_NET_DELAY=args.delay,
               PS2G_NET_ROLLBACK="1", PS2G_NET_LIVE=str(args.first), PS2G_NET_END=str(args.first + args.frames),
               PS2G_NET_HASH_EVERY="10", PS2G_NET_DIR=str(out),
               PS2G_RESULT_FILE=str(out / "result.json"))
    if args.fight:
        env["PS2G_FIGHT"] = args.fight
    else:
        # These two boot scripts expect an empty card slot and the fixed test RTC.
        env.update(PS2G_NET_CARD="none", PS2G_NET_SEED="0")
    shots = out / "shots"
    shots.mkdir(exist_ok=True)
    command = [*command, "--frames-dir", str(shots), "--frame-every", "200"]
    with (out / "log.txt").open("wb") as log:
        return subprocess.Popen(command, cwd=out, env=env, stdin=subprocess.DEVNULL,
                                stdout=log, stderr=subprocess.STDOUT,
                                creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS | subprocess.CREATE_NO_WINDOW)


def relay(sock, host, peers, args):
    # Both clients see just one loopback address. The joiner chooses an ephemeral port.
    join = None
    pending = []
    rng = random.Random(args.seed)
    packets = dropped = 0
    deadline = time.monotonic() + args.timeout
    sock.setblocking(False)
    while any(p.poll() is None for p in peers):
        now = time.monotonic()
        if now >= deadline:
            raise TimeoutError(f"pair exceeded {args.timeout} s")
        while pending and pending[0][0] <= now:
            _, _, data, dest = heapq.heappop(pending)
            sock.sendto(data, dest)
        wait = min(0.02, max(0, pending[0][0] - now)) if pending else 0.02
        if not select.select([sock], [], [], wait)[0]:
            continue
        try:
            data, source = sock.recvfrom(65535)
        except (BlockingIOError, ConnectionResetError):
            # Windows can report an ICMP error from a client that has just exited.
            continue
        if source[0] != LOOPBACK:
            continue
        if source == host:
            dest = join
        else:
            if join is None:
                join = source
            if source != join:
                continue
            dest = host
        if dest is None:
            continue
        packets += 1
        if rng.random() * 100 < args.loss:
            dropped += 1
            continue
        heapq.heappush(pending, (time.monotonic() + args.rtt / 2000, packets, data, dest))
    print(f"RTT={args.rtt}ms loss={args.loss}% seed={args.seed} packets={packets} dropped={dropped}")


def summary(out, expected):
    with (out / "log.txt").open(encoding="utf-8", errors="replace") as log:
        passes = [line.strip() for line in log if line.startswith("[rb-pair] PASS ")]
    if len(passes) != 1:
        raise ValueError(f"expected one [rb-pair] PASS in {out / 'log.txt'}")
    values = dict(re.findall(r"(\w+)=(\S+)", passes[0]))
    digest = values.get("hash", "").lower()
    result = json.loads((out / "result.json").read_text(encoding="utf-8"))
    if result["hash"].lower() != digest or not result["hash_agreed"] or result["end"] != "finished":
        raise ValueError(f"result was not confirmed in {out}")
    if expected is None:
        if not result["match_result_proven"] or result["winner"] not in (1, 2):
            raise ValueError(f"match winner was not proven in {out}")
        expected = result["live_frames"]
    if (not re.fullmatch(r"[0-9a-f]{16}", digest) or int(values.get("frames", -1)) != expected
            or int(values.get("compared", 0)) != 1 + (expected + 9) // 10 or int(values.get("mismatches", -1)) != 0):
        raise ValueError(f"invalid rollback results in {out / 'log.txt'}")
    print(out.name, " ".join(f"{k}={values[k]}" for k in
                             ("frames", "hash", "compared", "mismatches", "rollbacks", "fps") if k in values))
    return digest, result["winner"], result["rounds"], result["pad_frames"], expected


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", choices=GAMES)
    parser.add_argument("exe", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--first", type=int)
    parser.add_argument("--fight", help="run a direct VS match through its confirmed result")
    parser.add_argument("--frames", type=int, default=600)
    parser.add_argument("--rtt", type=int, default=60)
    parser.add_argument("--loss", type=float, default=3)
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--delay", choices=["auto", "0", "1", "2", "3", "4"], default="auto")
    parser.add_argument("--timeout", type=int, default=520)
    args = parser.parse_args()
    if os.getenv("PS2G_SLOT") != "1":
        parser.error("run under slot.py game --count 2")
    first, boot, disc, script = GAMES[args.game]
    if args.first is None:
        args.first = first
    if (args.first < 1 or args.frames < 1 or args.rtt < 0 or not 0 <= args.loss <= 100
            or not 1 <= args.timeout <= 540):
        parser.error("invalid frame range, link parameters or timeout (1..540 s)")
    args.output.mkdir(parents=True, exist_ok=True)
    second = args.output.resolve() / "pad2.txt"
    second.write_text("".join(f"{f}:triangle:4\n{f+8}:left:3\n"
                              for f in range(args.first + 5, args.first + args.frames, 29)), encoding="ascii")
    command = [str(args.exe.resolve()), str(DATA / boot), "--disc", str(DATA / disc),
               "--gs", "irongs", "--threads", "ee-vu-gs", "--rtc", "1735689600",
               "--press-file", str(ROOT / script), "--press-file2", str(second), "--frames", str(9000 if args.fight else args.first + args.frames + 10)]
    dirs = [args.output.resolve() / name for name in ("host", "join")]
    peers = []
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as proxy:
        proxy.bind((LOOPBACK, 0))
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as reserve:
            reserve.bind((LOOPBACK, 0))
            host = reserve.getsockname()
        timer = ctypes.windll.winmm.timeBeginPeriod(1) == 0
        try:
            peers.append(start_peer(dirs[0], f"host:{host[1]}", command, args))
            peers.append(start_peer(dirs[1], f"join:{LOOPBACK}:{proxy.getsockname()[1]}", command, args))
            relay(proxy, host, peers, args)
        finally:
            if timer:
                ctypes.windll.winmm.timeEndPeriod(1)
            for peer in peers:
                if peer.poll() is None:
                    peer.kill()
                peer.wait()
    if any(p.returncode for p in peers):
        raise ValueError(f"host/join exit codes {[p.returncode for p in peers]}, logs in {args.output}")
    expected = None if args.fight else args.frames
    if summary(dirs[0], expected) != summary(dirs[1], expected):
        raise ValueError("final hashes, results, input counts or lengths differ")
    shots = [sorted(p.name for p in (out / "shots").glob("frame_*.ppm")) for out in dirs]
    if not shots[0] or shots[0] != shots[1]:
        raise ValueError("missing frame dumps")
    for name in shots[0]:
        if (dirs[0] / "shots" / name).read_bytes() != (dirs[1] / "shots" / name).read_bytes():
            raise ValueError(f"peer pictures differ at {name}")
    print(f"{len(shots[0])} equal frame dumps")
    print("rollback pair PASS")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        sys.exit(f"rollback pair FAIL: {error}")
