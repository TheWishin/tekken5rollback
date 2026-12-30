# SPDX-License-Identifier: GPL-3.0-or-later
"""The plans of devtools/online/run.py: what two (or three) players do, step by step.

    smoke      one match, then both leave
    flow       login, quick match, result, rematch, leave, next opponent (a third player), next game, leave
    line       one match each over a simulated line: 50, 100 and 150 ms round trip with 2 % loss
    cases      the unpleasant ones: window closed in the fight, game process killed, line dead for 30 s,
               and a match after each to prove both can play again
    draw       nobody touches anything until the match is a draw, then a rematch with a winner
    ten        ten matches with changing fighters, winners and lines (the acceptance run)

Test names only; no real player's name is used anywhere.
"""
import json
import time

import run as R

NAMES = {"p1": "TestAlpha", "p2": "TestBravo", "p3": "TestCharlie"}
# "cases --only window" and "draw" run in both games; the other plans name Tekken 5 fighters
PAIR = {"t5ps2": {"p1": "jin", "p2": "king"}, "tag1": {"p1": "jin+king", "p2": "paul+law"}}
WIN = {"kind": "attack"}                 # walks up and kicks low: wins against the other two
BUSY = {"kind": "punch"}                 # presses buttons the whole time, rarely hits
MIXED = {"kind": "mixed", "period": 31}


IDLE = {"pads": {"p1": {"kind": "idle"}, "p2": {"kind": "idle"}}}


def login(t, p):
    got = p.ask("login", 120, server=t.address, name=NAMES[p.name])
    R.say(f"{p.name}: logged in as {got['name']}")
    return got


def players(t, *names):
    out = [t.player(n) for n in names]
    for p in out:
        login(t, p)
    return out


def pads(winner, loser, loser_style=BUSY):
    return {winner.name: WIN, loser.name: loser_style}


def leave(t, pair, who=None):
    """`who` presses Leave on the rematch bar; the other one's bar goes away with the lobby's message."""
    who = who or pair[0]
    who.ask("press", 25, label="Leave")
    out = R.both(pair, "wait", 40, **{"for": "idle"})
    return out


def expect_idle(t, pair, seconds=60):
    return R.both(pair, "wait", seconds, **{"for": "idle"})


def smoke(t):
    a, b = players(t, "p1", "p2")
    t.match((a, b), dict(fighters={"p1": "jin", "p2": "king"}, pads=pads(a, b), shot_frame=t.a.shot_frame))
    leave(t, (a, b))


def draw(t):
    """A draw is a result like a win: confirmed, no winner, nobody blamed, both launchers say so."""
    a, b = players(t, "p1", "p2")
    m = t.match((a, b), dict(fighters=PAIR[t.a.game], **IDLE, shot_frame=t.a.shot_frame))
    if m["sides"][a.name]["result"].get("winner") != 0:
        m["problems"].append("the match was no draw")
    if m["server"] and m["server"].get("blame"):
        m["problems"].append(f"the server blames {m['server']['blame']}")
    m["told"] = {}
    for p in (a, b):
        said = p.ask("labels")["labels"]
        m["told"][p.name] = said
        R.say(f"{p.name}: the launcher shows {[x for x in said if 'draw' in x.lower() or 'confirm' in x.lower()]}")
        if "DRAW" not in said or "NO CONTEST" in said:
            m["problems"].append(f"{p.name}: the launcher did not show a draw")
    for x in m["problems"]:
        R.say("   PROBLEM:", x)
    t.match((a, b), dict(pads=pads(b, a, MIXED), shot_frame=t.a.shot_frame), how="rematch")
    leave(t, (a, b))


def flow(t):
    a, b = players(t, "p1", "p2")
    # 1 quick match, P1 wins
    t.match((a, b), dict(fighters={"p1": "jin", "p2": "king"}, pads=pads(a, b), shot_frame=t.a.shot_frame))
    # 2 rematch: both press Rematch, the other one wins
    t.match((a, b), dict(pads=pads(b, a, MIXED), shot_frame=t.a.shot_frame), how="rematch")
    # leave: one presses Leave, both are back in the lobby
    leave(t, (a, b), who=b)
    # 3 next opponent: a third player comes; the one who left stays in the lobby without a game
    c = players(t, "p3")[0]
    t.match((a, c), dict(fighters={"p1": "nina", "p3": "paul"}, pads=pads(c, a),
                         shot_frame=t.a.shot_frame))
    # 4 "Next game": both search again right from the result
    t.match((a, c), dict(pads=pads(a, c, MIXED), shot_frame=t.a.shot_frame), how="next")
    leave(t, (a, c))
    c.ask("logout")
    c.stop()
    # 5 the two from the start again, other fighters
    t.match((a, b), dict(fighters={"p1": "xiaoyu", "p2": "bryan"}, pads=pads(b, a),
                         shot_frame=t.a.shot_frame))
    leave(t, (a, b))
    for p in (a, b):
        p.ask("logout")


def line(t):
    a, b = players(t, "p1", "p2")
    picks = [("hwoarang", "lei"), ("asuka", "feng"), ("steve", "julia")]
    if t.a.game == "tag1":
        picks = [(PAIR["tag1"]["p1"], PAIR["tag1"]["p2"])]
    for i, rtt in enumerate(t.a.rtts or (50, 100, 150)):
        t.set_link(rtt=rtt, loss=t.a.loss)
        f = picks[i % len(picks)]
        win, lose = (a, b) if i % 2 == 0 else (b, a)
        m = t.match((a, b), dict(fighters={"p1": f[0], "p2": f[1]}, pads=pads(win, lose, MIXED),
                                 shot_frame=t.a.shot_frame))
        m["link"] = dict(t.link)
        leave(t, (a, b))
    t.set_link()


# ------------------------------------------------------------------------------------------------ unpleasant cases
def case(t, name, pair, opts, act, after_s=6.0, expect=None, timeout=240):
    """A match that is disturbed `after_s` seconds into the fight by act(m). Then: what each side was told, what the
    server kept, and that both are free again."""
    a, b = pair
    m = t.search(pair, opts)
    m["case"] = name
    R.say(f"case {name}: games started")
    done = {}

    def on_fight(m, status):
        time.sleep(after_s)
        done["at"] = time.time()
        done["frames"] = {k: v.get("frame") for k, v in status.items()}
        done["what"] = act(m)
        R.say(f"case {name}: {done['what']}")

    t.watch(m, pair, max(timeout, t.a.match_timeout), on_fight=on_fight)
    m["disturbed"] = done
    t.collect(m, pair)
    m["server"] = t.server_row(m["games"][0]["match"])
    told = {}
    for p in pair:
        ev = [e for e in p.events() if e["t"] >= (done.get("at") or m["t"]["search"])]
        told[p.name] = {"status": [e["text"] for e in ev if e["kind"] == "status"][-6:],
                        "bars": [e["text"] for e in ev if e["kind"] == "bar" and e["text"]][-3:],
                        "dialogs": [e["text"] for e in ev if e["kind"] == "dialog"][-3:],
                        "notices": [e["ev"] for e in ev if e["kind"] == "event"
                                    and e["ev"].get("t") in ("notice", "match_cancel", "error")][-4:],
                        "seconds_to_result": None}
        res = (m.get("lobby") or {}).get(p.name)
        if res and done.get("at"):
            got = [e for e in ev if e["kind"] == "event" and e["ev"].get("t") in ("match_result", "match_cancel")]
            if got:
                told[p.name]["seconds_to_result"] = round(got[0]["t"] - done["at"], 1)
    m["told"] = told
    problems = m.setdefault("problems", [])
    for p in pair:
        side = m["sides"][p.name]
        r = side.get("result") or {}
        side["end"] = r.get("end")
    # both free again: the rematch bar may be up; leave it, then idle
    for p in pair:
        state = p.ask("state")
        if any(x.startswith("Leave") for x in state["buttons"]):
            p.ask("press", 10, label="Leave")
            break  # the other one's bar goes away with the lobby's message
    try:
        R.both(pair, "wait", 60, **{"for": "idle"})
        m["both_idle"] = True
    except R.Failure as error:
        m["both_idle"] = False
        problems.append(f"not free to search again: {error}")
    if expect:
        expect(m, problems)
    t.cases.append(m)
    row = m.get("server") or {}
    R.say(f"case {name}: ends {[m['sides'][p.name].get('end') for p in pair]}, server {row.get('status')} "
          f"winner {row.get('winner')} reason {row.get('reason')}; told "
          f"{json.dumps({k: (v['status'][-2:], v['seconds_to_result']) for k, v in told.items()})[:600]}")
    for p in problems:
        R.say("   PROBLEM:", p)
    t.save()
    return m


def need_message(*words):
    """Each side must have read a line with one of these words after the disturbance."""
    def check(m, problems):
        for name, told in m["told"].items():
            text = " | ".join(told["status"] + told["bars"]).lower()
            if not any(w in text for w in words):
                problems.append(f"{name}: no clear message ({text[-200:]!r})")
    return check


def cases(t):
    a, b = players(t, "p1", "p2")
    only = set(t.a.only or ("window", "kill", "dead", "after"))
    base = dict(pads={"p1": MIXED, "p2": BUSY})
    if "window" in only:
        case(t, "window closed in the fight", (a, b), dict(IDLE, fighters=PAIR[t.a.game]),    # 0-0 and still no draw
             lambda m: f"WM_CLOSE to {b.name}'s game: {R.close_window(m['games'][1]['pid'])} window(s)",
             expect=need_message("left", "quit", "closed", "forfeit", "won", "lost"))
        t.match((a, b), dict(fighters=PAIR[t.a.game], pads=pads(a, b)))
        leave(t, (a, b))
    if "kill" in only:
        case(t, "game process killed", (a, b), dict(base, fighters={"p1": "yoshimitsu", "p2": "marduk"}),
             lambda m: f"taskkill of {a.name}'s game: exit {R.kill_process(m['games'][0]['pid'])}",
             expect=need_message("left", "quit", "closed", "forfeit", "won", "lost", "connection", "ended"))
        t.match((a, b), dict(fighters={"p1": "anna", "p2": "eddy"}, pads=pads(b, a)))
        leave(t, (a, b))
    if "dead" in only:
        def cut(m):
            t.cut_link(True)

            def back():
                time.sleep(30)
                t.cut_link(False)
            import threading
            threading.Thread(target=back, daemon=True).start()
            return "the line between the games is dead for 30 s"
        case(t, "line dead for 30 s", (a, b), dict(base, fighters={"p1": "raven", "p2": "baek"}), cut,
             expect=need_message("connection", "lost", "timeout", "timed out", "no result", "void", "not count"),
             timeout=300)
        time.sleep(max(0, 32 - (time.time() - t.cases[-1]["disturbed"].get("at", 0))))
        t.match((a, b), dict(fighters={"p1": "bruce", "p2": "wang"}, pads=pads(a, b)))
        leave(t, (a, b))
    for p in (a, b):
        p.ask("logout")


def ten(t):
    """Ten matches: fighters, winners and the line change. Rematches and new searches both occur."""
    a, b = players(t, "p1", "p2")
    table = [  # p1, p2, winner, loser style, rtt, loss, how
        ("jin", "kazuya", a, BUSY, 0, 0, "queue"),
        (None, None, b, MIXED, 0, 0, "rematch"),
        ("paul", "nina", b, BUSY, 30, 1, "queue"),
        ("xiaoyu", "hwoarang", a, MIXED, 50, 2, "queue"),
        (None, None, a, BUSY, 50, 2, "next"),
        ("yoshimitsu", "king", b, MIXED, 80, 2, "queue"),
        ("bryan", "julia", a, BUSY, 100, 2, "queue"),
        ("christie", "steve", b, MIXED, 120, 2, "queue"),
        ("jack5", "asuka", a, MIXED, 150, 2, "queue"),
        ("devil_jin", "ganryu", b, BUSY, 20, 0, "queue"),
    ]
    count = t.a.count or len(table)
    for i, (f1, f2, win, style, rtt, loss, how) in enumerate(table[:count]):
        if how == "queue" and i:
            leave(t, (a, b), who=(a, b)[i % 2])
        t.set_link(rtt=rtt, loss=loss)
        lose = b if win is a else a
        opts = dict(pads=pads(win, lose, style), shot_frame=t.a.shot_frame)
        if f1:
            opts["fighters"] = {"p1": f1, "p2": f2}
        m = t.match((a, b), opts, how=how)
        m["link"] = dict(t.link)
    leave(t, (a, b))
    t.set_link()
    for p in (a, b):
        p.ask("logout")


def oldbuild(t):
    """One player still has an older build of the game. The lobby must keep the two apart and tell both why; then the
    one with the old build leaves and the other one plays a third player. No game runs for the first part."""
    a = t.player("p1")
    b = t.player("p2", old=True)
    for p in (a, b):
        login(t, p)
    case = {"case": "one side has an older build", "problems": [], "pair": ["p1", "p2"]}
    builds = {p.name: [e for e in p.events() if e["kind"] == "ready"][0]["build"] for p in (a, b)}
    case["builds"] = builds
    if builds["p1"] == builds["p2"]:
        case["problems"].append("both folders have the same build: nothing was tested")
    t0 = time.time()
    R.both((a, b), "queue", 30, mode="quick")
    time.sleep(t.a.old_wait)
    told = {}
    for p in (a, b):
        state = p.ask("state")
        ev = [e for e in p.events() if e["t"] >= t0]
        told[p.name] = {"status_now": state["status"], "buttons": state["buttons"], "me": state["me"],
                        "status": [e["text"] for e in ev if e["kind"] == "status"][-5:],
                        "notices": [e["ev"] for e in ev if e["kind"] == "event" and e["ev"].get("t") in
                                    ("notice", "match_found", "error")][-4:],
                        "list": p.ask("players")}
        if any(x.startswith("Accept") for x in state["buttons"]):
            case["problems"].append(f"{p.name}: a match was offered between two different builds")
        text = " | ".join(told[p.name]["status"] + [state["status"]]).lower()
        if "version" not in text and "build" not in text and "update" not in text:
            case["problems"].append(f"{p.name}: nothing tells the player why no opponent is found ({text[-160:]!r})")
    case["told"] = told
    for p in (a, b):
        p.ask("stop_search", 20)
    try:
        R.both((a, b), "wait", 30, **{"for": "idle"})
        case["both_idle"] = True
    except R.Failure as error:
        case["both_idle"] = False
        case["problems"].append(f"not free again: {error}")
    t.cases.append(case)
    R.say("case older build:", json.dumps({k: (v["status_now"], v["status"][-2:], v["list"]) for k, v in told.items()})[:900])
    for p in case["problems"]:
        R.say("   PROBLEM:", p)
    t.save()
    b.ask("logout")
    b.stop()
    if t.a.old_then_match:
        c = players(t, "p3")[0]
        t.match((a, c), dict(fighters={"p1": "lee", "p3": "roger"}, pads=pads(a, c)))
        leave(t, (a, c))


PLANS = {"smoke": smoke, "flow": flow, "draw": draw, "line": line, "cases": cases, "ten": ten, "oldbuild": oldbuild}


def run(t, name):
    PLANS[name](t)
