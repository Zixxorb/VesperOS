#!/usr/bin/env python3
"""Random fingers, keys, messages and hardware on the simulator, until something breaks.

  tests/sim/fuzz.py [--board tdeck|sf32] [--seeds FIRST-LAST] [--steps N] [--san|--hard] [--out FOLDER]
  tests/sim/fuzz.py --board tdeck --san --replay FOLDER/tdeck-san-7.txt

A seed is always the same run. One that breaks the program leaves its commands in --out: --replay does
them again, from an empty board. Turning off, rebooting and factory reset are part of it: the board
starts again with the files it left. Exit code 1 if anything broke."""
import argparse
import os
import random
import shutil
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
import build
from sim import Crashed, Exited, Sim

NAMES = ["Ridge_Runner", "Maple", "X", "Blue_Ridge_Overlook_Repeater_02", "Émile_🏔", "🦊🦊🦊🦊🦊🦊🦊", "日本語の名前テスト", "%s%n%d", "a" * 31]
TEXTS = ["Hi", "On my way, 20 minutes", "W" * 160, "word " * 32, "🏔" * 40, "é" * 80, "@[Maple] are you there?", "@[" + "x" * 150, "]@[", "%s %n %d",
         "x" * 159 + "é", "a" * 157 + "🦊", "\x01\x02\x7f", "\x80\xbf\xff", "https://example.com/" + "a" * 130, " ", "日本語" * 17]
SETS = {
    "tdeck": {"batt": (2900, 3300, 3500, 3860, 4200, 4400), "usb": (0, 1), "temp": (-20, 31, 85), "gps": (0, 1), "gps_fix": (0, 1), "lat": (0, 90, -90, 40.5),
              "lon": (0, 180, -180, -105.3), "alt": (-400, 0, 8848), "sats_used": (0, 4, 32), "sats_view": (0, 14, 64), "sats_best": (0, 99), "sd": (0, 1),
              "sd_free": (0, 5, 29874), "wifi_near": (0, 1), "wifi_pass_ok": (0, 1), "nets": (0, 1, 4, 8), "phone": (0, 1), "remote_client": (0, 1),
              "noise": (-140, -112, -40), "lora_nets": (0, 1), "tx_fail": (0, 1), "rx_errors": (0, 3, 4000000000), "update": (0, 1), "update_pct": (0, 50, 100),
              "heap": (0, 9000, 94208)},
    "sf32": {"batt": (2900, 3300, 3500, 3860, 4200, 4400), "usb": (0, 1), "charge": (0, 1, 2, 3), "temp": (-20, 31, 85), "held": (0, 1, 2, 3, 4, 5),
             "tilt_x": (-1000, 0, 1000), "tilt_y": (-1000, 0, 1000), "sd": (0, 1), "sd_free": (0, 5, 29874), "phone": (0, 1), "noise": (-140, -112, -40),
             "lora_nets": (0, 1), "tx_fail": (0, 1), "rx_errors": (0, 3, 4000000000), "heap": (0, 9000, 151552)},
}
KEYS = {"tdeck": ["next", "prev", "up", "down", "click", "enter", "back", "home"], "sf32": ["a", "b", "c", "hold", "double", "triple"]}


def something(r, board, s):
    """the next command(s)"""
    x, y = r.randrange(s.w), r.randrange(s.h)
    k = r.random()
    if k < .30:  # something with a name on it
        t = [t for t in s.texts() if t.get("tap")]
        if t:
            x, y = r.choice(t)["tap"]
        return [f"tap {x} {y}"]
    if k < .36:
        return [f"tap {x} {y}"]
    if k < .41:
        return [f"hold {x} {y} {r.choice((300, 600, 1100, 1600))}"]
    if k < .46:  # a swipe up or down: the menus
        a, b = s.h * 5 // 6, s.h // 5
        if r.random() < .3:
            a, b = b, a
        return [f"drag {s.w // 2} {a} {s.w // 2} {b} 250"]
    if k < .54:  # sideways, some from the edge
        a, b = r.choice(((s.w * 5 // 6, s.w // 6), (s.w // 6, s.w * 5 // 6), (2, s.w * 4 // 5), (s.w - 2, s.w // 5)))
        return [f"drag {a} {y} {b} {y} {r.choice((60, 250, 900))}"]
    if k < .60:
        return [f"drag {x} {y} {r.randrange(s.w)} {r.randrange(s.h)} {r.choice((30, 120, 400, 1500))}"]
    if k < .74:
        return [f"key {r.choice(KEYS[board])}"] * r.choice((1, 1, 2, 3, 8))
    if k < .77 and board == "tdeck":
        return ["press 0 80"] * r.choice((1, 2, 3)) if r.random() < .4 else ["type " + "".join(r.choice("abc XYZ09.-#@%~") for _ in range(r.choice((1, 5, 40, 200))))]
    if k < .81:
        kind = r.choice(("chat", "repeater", "room", "sensor"))
        where = r.choice(("", " 40.01 -105.29", " 90 180", " -90 -180", " 0 0"))
        return [f"node {kind} {r.choice(NAMES)}{r.choice(('', '', str(r.randrange(400))))}{where}"]
    if k < .88:
        return [f"dm {r.choice(NAMES)} {r.choice(TEXTS)}"] * r.choice((1, 1, 1, 12))
    if k < .92:
        return [f"chan Public {r.choice(NAMES)} {r.choice(TEXTS)}"] * r.choice((1, 1, 1, 12))
    if k < .93:
        return [f"signal {r.choice((-140, -90, -20))} {r.choice((-20, 0, 12.5))}", f"answers {r.randrange(2)}"]
    if k < .98:
        n = r.choice(list(SETS[board]))
        return [f"set {n} {r.choice(SETS[board][n])}"]
    if k < .985:
        return [f"clock {r.choice((0, 1, 946684800, 1781518140, 1798761599, 2147483647, 4294967295))}"]
    # the phone app: a command with anything after it (not 1.. as they come: some only reboot)
    return ["app " + bytes([r.choice((1, 2, 3, 4, 5, 6, 7, 8, 10, 14, 16, 22, 25, 31, 32, 38, 40, 56))] + [r.randrange(256) for _ in range(r.choice((0, 1, 8, 40, 170)))]).hex()]


def pause(r):
    return r.choice((0, 20, 90, 300, 300, 700, 700, 1500, 4000)) if r.random() < .985 else r.choice((20000, 70000, 400000, 3700000))


def run(job):
    board, mode, seed, steps, out, script = job
    r = random.Random(seed)
    data = Path(tempfile.mkdtemp(prefix="vesper-fuzz-"))
    done, starts, refused = [], 0, 0
    s = None
    try:
        s = Sim(board, data / "board", san=mode, seed=seed + 1, patience=90)
        starts = 1

        def do(line):
            nonlocal s, starts, refused
            done.append(line)
            try:
                if line == "restart":
                    raise Exited("restart")
                s.do(line)
            except ValueError:
                refused += 1
            except Crashed:
                raise
            except Exited:
                s.close()
                s = Sim(board, data / "board", san=mode, seed=seed + 1, patience=90)
                starts += 1
        if script:
            for line in script:
                do(line)
        else:
            do("wait 5000")
            if r.random() < .8:  # past a new board's tutorial
                s.tap_on("Skip")
                done.append("tap %d %d" % (int(20 * s.h / 128), int(118 * s.h / 128)))
                done.append("wait 900")
            for _ in range(steps):
                for line in something(r, board, s):
                    do(line)
                    if line.split()[0] in ("key", "press"):
                        do(f"wait {r.choice((60, 100, 300))}")
                do(f"wait {pause(r)}")
                if r.random() < .003:
                    do("restart")
        return seed, None, len(done), starts, refused
    except Crashed as e:
        name = Path(out) / f"{board}-{'hard' if mode == 'hard' else 'san' if mode else 'plain'}-{seed}.txt"
        if not script:
            name.write_text("\n".join(done) + "\n", errors="surrogatepass")
            name.with_suffix(".log").write_text(e.log)
        return seed, str(e), len(done), starts, refused
    finally:
        if s:
            s.close()
        shutil.rmtree(data)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--board", default="tdeck", choices=["tdeck", "sf32"])
    a.add_argument("--seeds", default="1-8")
    a.add_argument("--steps", type=int, default=400)
    a.add_argument("--san", action="store_true")
    a.add_argument("--hard", action="store_true")
    a.add_argument("--out", default=str(build.WORK / "fuzz"))
    a.add_argument("--replay")
    a = a.parse_args()
    mode = "hard" if a.hard else a.san
    build.once(a.board, mode)
    os.makedirs(a.out, exist_ok=True)
    script = Path(a.replay).read_text().split("\n")[:-1] if a.replay else None
    first, last = (map(int, a.seeds.split("-")) if "-" in a.seeds else [int(a.seeds)] * 2) if not script else (0, 0)
    broke = {}
    total = [0, 0, 0]
    with ProcessPoolExecutor(build.JOBS) as ex:
        for seed, why, n, starts, refused in ex.map(run, [(a.board, mode, k, a.steps, a.out, script) for k in range(first, last + 1)]):
            total = [total[0] + n, total[1] + starts, total[2] + refused]
            if why:
                broke.setdefault(why.split(" at '")[0], []).append((n, seed))
    print(f"{a.board}: seeds {first}-{last}, {total[0]} commands ({total[2]} refused), {total[1]} starts, {sum(map(len, broke.values()))} broke")
    for why, seeds in broke.items():
        print(f"  {why}: " + ", ".join(f"seed {k} after {n}" for n, k in sorted(seeds)[:6]))
    return 1 if broke else 0


if __name__ == "__main__":
    sys.exit(main())
