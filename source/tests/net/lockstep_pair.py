# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the VBlank driver through a lossy loopback proxy. Run from the worktree:

  python -B D:/tekken-ps2/slots/slot.py game --count 2 -- python -B tests/net/lockstep_pair.py
    --game tag --exe <t5run.exe> --out <folder> --case normal --loss 5 --rtt 60 --jitter 5

--case matrix runs one offline reference, then 0 and 5 percent loss at 0, 60 and 150 ms RTT in sequence.
Give the outer slot a long enough --timeout for all seven runs. Each case writes summary.json.
The peer's script stops before --live, so only the network supplies the opponent's inputs from that point.
--case rematch tests two scripted match boundaries and the control folder in the same processes.
--fight LINE runs the linked match driver through MatchOver, with --frames as a safety limit.
Combine with --case rematch [--next-fight LINE] to require two scored fights in the same session.
--at selects the frame for the first match end, killed joiner, quit, or changed memory word.
"""
import argparse
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "devtools"))
from udp_proxy import Proxy

ROOT = Path(os.environ.get("TEKKEN_PS2_ROOT", "D:/tekken-ps2"))
HERE = Path(__file__).resolve().parents[2]
GAMES = {
    "tag": dict(game="tag1", live=1640, boot=ROOT / "work/tag1usa/private/SLUS_200.01",
                disc=ROOT / "discs/tag1/tag1_usa.iso", scripts=HERE / "tests/scenarios_tag",
                words="43B7F8,5F5C20,5F5E88,5F5C18,5F5C98,5F5CA0,879A34,8852D4,890B74,89C414"),
    # Leave time to fill the input delay before the first attack at frame 2010.
    "t5": dict(game="t5ps2", live=1990, boot=ROOT / "work/t5usa/private/image/SLUS_210.59.elf",
               disc=ROOT / "discs/tekken5/tekken5_usa.iso", scripts=HERE / "tests/scenarios",
               words="3A83C0,3A88A8,3A885C,3A8868,15512C,151FAC,3A8B60,3A9430"),
}


def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def hashes(path):
    """Return the full NETHASH log, keyed by frame."""
    if not path.exists():
        return {}
    return {int(line.split()[1][2:]): line for line in path.read_text().splitlines() if line.startswith("NETHASH f=")}


def result(path):
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None


def boot_only(script, dest, live):
    lines = []
    for raw in script.read_text(encoding="utf-8").splitlines():
        line = raw.split("#")[0].strip()
        if line and int(line.split(":")[0]) < live:
            lines.append(line)
    dest.write_text("\n".join(lines) + "\n")
    return dest


def attacks(path, pad, frames):
    # Driver live frames vary with the match. Repeat both attacks through rematch.
    inputs = (("right", "square", "right+triangle", "down+circle"),
              ("left", "circle", "left+square", "down+cross"))[pad]
    with path.open("w") as stream:
        for n, frame in enumerate(range(1 + 7 * pad, frames, 24)):
            stream.write(f"{frame}:{inputs[n % len(inputs)]}:10\n")
    return path


def command(folder, seq, cmd, fight=None):
    body = {"seq": seq, "cmd": cmd}
    if cmd == "fight":
        body["match"] = "second"
        if fight:
            body["fight"] = fight
    tmp = folder / "cmd.tmp"
    tmp.write_text(json.dumps(body))
    for attempt in range(10):
        try:
            tmp.replace(folder / "cmd.json")
            return
        except PermissionError:  # The player can have the previous command open on Windows.
            if attempt == 9:
                raise
            time.sleep(0.01)


def run_case(o):
    g, out = GAMES[o.game], Path(o.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    p1 = Path(o.p1).resolve() if o.p1 else g["scripts"] / "vs_p1.txt"
    p2 = Path(o.p2).resolve() if o.p2 else g["scripts"] / "vs_p2.txt"
    if o.fight:
        if not o.p1:
            p1 = attacks(out / "attacks1.txt", 0, o.frames)
        if not o.p2:
            p2 = attacks(out / "attacks2.txt", 1, o.frames)
    words = o.words if o.words is not None else g["words"]
    procs, logs, proxy = {}, {}, None
    failures = []
    first = {}
    killed_at = None

    def expect(condition, text):
        if not condition:
            failures.append(text)

    def start(side, role, more=None):
        folder = out / side
        folder.mkdir(parents=True, exist_ok=True)
        for name in ("result.json", "status.json", "state.json", "cmd.json", "first.json", f"net_hashes_{side}.log"):
            (folder / name).unlink(missing_ok=True)
        env = {k: v for k, v in os.environ.items()
               if not k.startswith(("PS2G_NET", "TEKKEN5_NET", "TEKKENTAG_NET", "T5_"))
               and k not in ("PS2G_FIGHT", "PS2G_CTL_DIR", "PS2G_RESULT_FILE")}
        env.update(PS2G_NET=role, PS2G_NET_DIR=str(folder), PS2G_RESULT_FILE=str(folder / "result.json"),
                   PS2G_NET_HASH_EVERY=str(o.hash_every), PS2G_NET_TIMEOUT=str(o.net_timeout), PS2G_NET_SEED=o.seed,
                   PS2G_NET_KEY=secret, PS2G_NET_MATCH=out.name, PS2G_NET_LIVE=str(o.live), PS2G_NET_DELAY=o.delay,
                   PS2G_NET_CARD=o.card, PS2G_NET_BIND="127.0.0.1", PS2G_NET_CONNECT_TIMEOUT="30")
        if o.fight:
            env["PS2G_FIGHT"] = o.fight
        if o.case == "timeout":
            env["PS2G_NET_CONNECT_TIMEOUT"] = "3"
        if words:
            env["PS2G_NET_RESULT_WORDS"] = words
        if o.case == "rematch":
            env["PS2G_CTL_DIR"] = str(folder)
            if not o.fight:
                env["PS2G_NET_ROUND_END"] = str(o.at)
        if o.build:
            env["PS2G_NET_BUILD"] = o.build
        env.update(more or {})
        cutoff = 1 if o.fight else o.live
        a = boot_only(p1, folder / "boot1.txt", cutoff) if side == "join" else p1
        b = boot_only(p2, folder / "boot2.txt", cutoff) if side == "host" else p2
        # Old against new: the joining side may run another program and another translation (game.dll).
        exe = o.exe_join if side == "join" and o.exe_join else o.exe
        dll = o.dll_join if side == "join" else o.dll
        if dll:
            env["PS2G_GAME_DLL"] = str(Path(dll).resolve())
        cmd = [exe, str(g["boot"]), "--disc", str(g["disc"]), "--gs", o.gs, "--threads", o.threads,
               "--press-file", str(a), "--press-file2", str(b), "--frames", str(o.frames)]
        logs[side] = open(folder / "log.txt", "wb")
        procs[side] = subprocess.Popen(cmd, stdout=logs[side], stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                                       env=env, cwd=folder, creationflags=0x4000 | 0x08000000)

    secret = os.urandom(16).hex()
    t0 = time.monotonic()
    quit_sent = False
    try:
        if o.case == "offline":
            start("offline", "offline")
        else:
            host_port = free_port()
            proxy = Proxy(0, host_port, o.loss, o.rtt, o.jitter)
            extra = {}
            if o.case == "poke":
                extra["T5_POKE_AT"] = f"{o.at}:{o.poke}:5A5A5A5A"
            elif o.case == "quit":
                extra["PS2G_NET_TEST_QUIT"] = str(o.at)
            elif o.case == "build":
                extra["PS2G_NET_BUILD"] = "0123456789abcdef"
            start("host", f"host:{host_port}", {"PS2G_NET_PEER": f"127.0.0.1:{proxy.back.getsockname()[1]}"})
            start("join", f"join:127.0.0.1:{proxy.port}", extra)
        while any(p.poll() is None for p in procs.values()):
            time.sleep(0.05)
            if o.case == "kill" and killed_at is None and procs["join"].poll() is None:
                seen = hashes(out / "join" / "net_hashes_join.log")
                if seen and max(seen) >= o.at:
                    procs["join"].kill()
                    killed_at = max(seen)
            if o.case == "rematch" and not quit_sent:
                statuses = {s: result(out / s / "status.json") for s in procs}
                results = {s: result(out / s / "result.json") for s in procs}
                target = "second" if first else out.name
                if all(st and st.get("phase") == "idle" and st.get("match") == target
                       for st in statuses.values()) and all(
                        r and r.get("match") == target for r in results.values()):
                    if not first:
                        first = results
                        for s in procs:
                            (out / s / "first.json").write_text(json.dumps(first[s], indent=1))
                            command(out / s, 1, "fight", o.next_fight or o.fight)
                    else:
                        for s in procs:
                            command(out / s, 2, "quit")
                        quit_sent = True
            if time.monotonic() - t0 > o.timeout:
                failures.append(f"not finished after {o.timeout} s")
                break
    finally:
        for p in procs.values():
            if p.poll() is None:
                p.kill()
            p.wait()
        for log in logs.values():
            log.close()
        if proxy:
            proxy.close()

    codes = {s: p.returncode for s, p in procs.items()}
    wall = time.monotonic() - t0
    summary = {"game": o.game, "case": o.case, "frames": o.frames, "live": None if o.fight else o.live,
               "card": o.card, "threads": o.threads, "fight": o.fight, "loss": o.loss,
               "rtt": o.rtt, "jitter": o.jitter, "codes": codes, "wall_s": round(wall, 1)}
    wanted = set(range(((o.live + o.hash_every - 1) // o.hash_every) * o.hash_every, o.frames + 1, o.hash_every))
    wanted.update((o.live, o.frames))

    def check_finished(pair, match, end, line=None):
        for s, r in pair.items():
            expect(r and r["end"] == "finished" and r["match"] == match, f"{s} did not finish {match}")
            if r:
                expect(r["last_hash"]["frame"] == r["frames"] and
                       (r["frames"] <= end if line else r["frames"] == end), f"{s} wrong end frame")
                expect(r["last_hash"]["agreed"] is True, f"{s} never confirmed the last hash")
                expect(r["hash_mismatches"] == 0, f"{s} counted mismatches")
                if line or (o.frames >= 4000 and o.case == "normal" and not o.p1 and not o.p2):
                    expect(min(r.get("pad_frames", [0])) > 0, f"{s}: both pads must be active")
                if line:
                    a, b, stage, rounds, _, *costumes = line.split(",")
                    chars = [int(x) for team in (a, b) for x in team.split("+")]
                    outfits = [int(x) for team in costumes for x in team.split("+")] or [0] * len(chars)
                    expect((r["chars"], r["costumes"], r["stage"]) == (chars, outfits, int(stage)),
                           f"{s}: wrong fighters, costumes or stage")
                    # Two attackers can also draw: then both have all their rounds.
                    expect(r["match_result_proven"] and (r["rounds"] == [int(rounds)] * 2 if r["winner"] == 0 else
                           r["rounds"][r["winner"] - 1] == int(rounds)), f"{s}: unproven score")
                    expect(r["frames"] in hh and r["frames"] in hj, f"{s}: missing final hash")
        if all(pair.values()):
            for field in ("game", "match", "end", "winner", "rounds", "frames", "hash", "chars", "costumes",
                          "stage", "words", "delay", "seed", "rtc", "settings", "live_frames", "pad_frames"):
                expect(pair["host"][field] == pair["join"][field], f"{match}: {field} differs")

    if o.case == "offline":
        r = result(out / "offline" / "result.json")
        h = hashes(out / "offline" / "net_hashes_offline.log")
        expect(codes["offline"] == 0 and r and r["end"] == "finished", f"offline run ended with code {codes['offline']}")
        expect(set(h) == wanted, f"{len(h)} offline hashes, expected {len(wanted)} at scheduled frames")
        summary.update(hashes=len(h), last=r and r["last_hash"]["hash"])
    else:
        rh, rj = result(out / "host" / "result.json"), result(out / "join" / "result.json")
        hh, hj = hashes(out / "host" / "net_hashes_host.log"), hashes(out / "join" / "net_hashes_join.log")
        common = sorted(set(hh) & set(hj))
        different = [f for f in common if hh[f] != hj[f]]
        if o.words is None and o.frames >= 4000 and o.case in ("normal", "rematch"):
            # Require the USA VS scene and a playable round on both machines.
            def fighting(line):
                words = dict(field.split("=") for field in line.split()[1:])
                def word(address):
                    return int(words.get(f"{address:08x}", "0"), 16)
                if o.game == "tag":
                    return word(0x43B7F8) & 255 == 1 and word(0x5F5C20) == 0x80004 and word(0x5F5E88) == 1
                return word(0x3A83C0) == 3 and word(0x3A885C) == 4 and word(0x15512C) == 5
            active = [f for f in common if fighting(hh[f]) and fighting(hj[f])]
            summary["vs_fight_samples"] = len(active)
            expect(active, "no sampled VS fight frame on both machines")
        summary.update(proxy=proxy.stats, hashes_host=len(hh), hashes_join=len(hj), frames_compared=len(common),
                       frames_different=len(different), first_different=different[0] if different else None)
        for side, r in (("host", rh), ("join", rj)):
            if r:
                summary[side] = {k: r.get(k) for k in ("reason", "end", "exit_code", "frames", "delay", "rtt_ms",
                                 "hashes_made", "hashes_compared", "hash_mismatches", "net", "pad_frames",
                                 "live_frames", "fps", "winner", "rounds", "match_result_proven")}
                expect(r["exit_code"] == codes[side], f"{side} exit code differs from result")
        expect(rh is not None, "the host wrote no result file")
        if o.case != "kill":
            expect(rj is not None, "the joiner wrote no result file")
        if o.case != "poke":
            expect(not different, f"{len(different)} frames with different state, first {different[:1]}")
        if o.case in ("normal", "rematch"):
            expect(codes == {"host": 0, "join": 0}, f"exit codes {codes}, expected 0 and 0")
            if o.case == "rematch":
                expect(first and quit_sent, "did not reach idle twice")
                if first:
                    check_finished(first, out.name, o.frames if o.fight else o.at, o.fight)
                    if rh:
                        expect(first["host"]["frames"] < rh["frames"], "frame counter did not advance")
                wanted.update((o.at, o.at + 1))
            check_finished({"host": rh, "join": rj}, "second" if first else out.name, o.frames, o.next_fight or o.fight)
            if rh and rj:
                for r in (rh, rj):
                    expect(r["game"] == g["game"], f"wrong game id {r['game']}")
                    if o.case == "normal" and not o.fight:
                        expect(r["hashes_compared"] >= len(wanted) - 1,
                               f"compared {r['hashes_compared']} of {len(wanted)} over the network")
                summary.update(last=rh["last_hash"]["hash"], delay=rh["delay"])
            if o.fight:
                expect(set(hh) == set(hj) and len(hh) > 1, "inconsistent direct-match hash logs")
                summary["live"] = min(common, default=None)
            else:
                expect(set(hh) == set(hj) == wanted, f"{len(hh)} / {len(hj)} hashes logged, expected {len(wanted)} at scheduled frames")
            if o.reference:
                ref = hashes(Path(o.reference))
                off = [f for f in sorted(hh) if ref.get(f) != hh[f]]
                summary["different_from_reference"] = len(off)
                expect(len(ref) >= len(hh) > 0 and not off, f"{len(off)} differ from offline, first {off[:1]}")
        elif o.case == "kill":
            expect(killed_at is not None, "the joiner was never killed")
            expect(codes["host"] == 12 and rh and rh["end"] == "peer_gone", "expected 12 peer_gone")
            summary["killed_after_frame"] = killed_at
        elif o.case == "quit":
            expect(codes["join"] == 14 and rj and rj["end"] == "quit", "expected 14 quit")
            expect(codes["host"] == 11 and rh and rh["end"] == "peer_quit", "expected 11 peer_quit")
        elif o.case == "build":
            expect(codes == {"host": 10, "join": 10}, f"exit codes {codes}, expected 10 and 10")
            expect(rh and rj and rh["end"] == rj["end"] == "build_mismatch", "expected build_mismatch")
            expect(not hh and not hj, "the game ran")
        elif o.case == "timeout":
            expect(codes == {"host": 10, "join": 10}, f"exit codes {codes}, expected handshake failure")
            expect(rh and rj and rh["end"] == rj["end"] == "timeout", "expected timeout")
            expect(not hh and not hj, "unexpected live frame during timeout")
        elif o.case == "poke":
            changed = min(f for f in wanted if f >= o.at)
            expect(codes == {"host": 13, "join": 13}, f"exit codes {codes}, expected 13 and 13")
            expect(different[:1] == [changed], f"first different frame {different[:1]}, expected {changed}")
            parts = []
            for side, r in (("host", rh), ("join", rj)):
                expect(r and r["end"] == "desync", f"{side}: expected desync")
                expect(r and r["desync"] and r["desync"]["frame"] == changed, f"{side} did not name frame {changed}")
            if rh and rj and rh["desync"] and rj["desync"]:
                x, y = rh["desync"], rj["desync"]
                expect(x["local"] == y["peer"] and x["peer"] == y["local"], "the two sides name different hashes")
                parts = [k for k in x if k not in ("frame", "local", "peer") and x[k] != y.get(k)]
                expect(parts == ["ram"], f"parts that differ: {parts}, expected ['ram']")
            summary.update(desync_frame=changed, parts=parts, changed_at=o.at)
    summary["failures"] = failures
    summary["pass"] = not failures
    (out / "summary.json").write_text(json.dumps(summary, indent=1) + "\n")
    print(("PASS" if not failures else "FAIL: " + ", ".join(failures)) +
          f" [{o.game} {o.case}, loss {o.loss}%, RTT {o.rtt} ms, {wall:.1f} s, {out}]", flush=True)
    return not failures


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--game", required=True, choices=GAMES)
    a.add_argument("--exe", required=True)
    a.add_argument("--out", required=True, type=Path)
    a.add_argument("--exe-join", help="program of the joining side, when it differs")
    a.add_argument("--dll", help="game.dll of the host side (PS2G_GAME_DLL)")
    a.add_argument("--dll-join", help="game.dll of the joining side")
    a.add_argument("--build", help="PS2G_NET_BUILD of both sides: 16 hex digits, for a pair of two builds that must agree")
    a.add_argument("--frames", type=int, default=4200)
    a.add_argument("--live", type=int)
    a.add_argument("--fight", help="PS2G_FIGHT for a linked match driver")
    a.add_argument("--next-fight", help="PS2G_FIGHT for a direct rematch, defaults to --fight")
    a.add_argument("--card", choices=("session", "none"), help="defaults to session for direct fights, none for menu scripts")
    a.add_argument("--loss", type=float, default=0)
    a.add_argument("--rtt", type=float, default=0)
    a.add_argument("--jitter", type=float)
    a.add_argument("--case", default="normal", choices=["normal", "kill", "quit", "poke", "build", "offline", "rematch", "matrix", "timeout"])
    a.add_argument("--at", type=int, default=2400)
    a.add_argument("--hash-every", type=int, default=30)
    a.add_argument("--threads", choices=("1", "ee-vu-gs"), default="ee-vu-gs")
    a.add_argument("--gs", default="none")
    a.add_argument("--reference")
    a.add_argument("--seed", default="0x20250101")
    a.add_argument("--delay", default="auto")
    a.add_argument("--timeout", type=int, default=540, help="seconds per case")
    a.add_argument("--net-timeout", type=int, default=20)
    a.add_argument("--poke", default="000F0000")
    a.add_argument("--p1")
    a.add_argument("--p2")
    a.add_argument("--words")
    o = a.parse_args()
    o.exe = str(Path(o.exe).resolve())
    if o.exe_join:
        o.exe_join = str(Path(o.exe_join).resolve())
    if not o.card:
        o.card = "session" if o.fight else "none"
    if o.fight and o.case not in ("normal", "rematch"):
        a.error("--fight requires --case normal or rematch")
    if o.next_fight and (not o.fight or o.case != "rematch"):
        a.error("--next-fight requires --fight and --case rematch")
    if o.case == "timeout":
        o.loss = 100
    if not 0 <= o.loss <= 100 or o.rtt < 0 or (o.jitter is not None and o.jitter < 0):
        a.error("use loss 0..100 and nonnegative rtt and jitter")
    if o.live is None:
        o.live = 1 if o.fight else GAMES[o.game]["live"]
    if not 1 <= o.live <= o.frames or o.hash_every < 1:
        a.error("need 1 <= live <= frames and a positive hash interval")
    if not o.fight and o.case in ("kill", "poke", "quit", "rematch") and not o.live <= o.at < o.frames:
        a.error("need live <= at < frames")
    if o.case != "matrix":
        o.jitter = o.jitter or 0
        return int(not run_case(o))
    base = vars(o)
    ref = o.out / "offline"
    if not run_case(argparse.Namespace(**{**base, "out": ref, "case": "offline", "jitter": 0})):
        return 1
    ok = True
    for loss in (0, 5):
        for rtt in (0, 60, 150):
            jitter = o.jitter if o.jitter is not None else (5 if rtt else 0)
            opts = {**base, "out": o.out / f"loss{loss}_rtt{rtt}", "case": "normal", "loss": loss,
                    "rtt": rtt, "jitter": jitter, "reference": ref / "offline/net_hashes_offline.log"}
            ok &= run_case(argparse.Namespace(**opts))
    return int(not ok)


if __name__ == "__main__":
    sys.exit(main())
