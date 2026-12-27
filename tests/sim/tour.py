#!/usr/bin/env python3
"""Opens every menu the simulator can reach by tapping, and lists text that doesn't fit.

  tests/sim/tour.py [--board tdeck|sf32] [--out FOLDER] [--depth N] [--glass] [--san|--hard]

Each screen is reached again from power on (the clock's menu first), then each thing on it is tapped
once, and once more while only its value changes. Saves a picture of every different screen and
prints: text cut short, text past the edge, a row whose name and value touch, anything that stopped
the program. Taps everything, power off and factory reset included: it's all made up here.
Fails (exit code 1) if the program broke anywhere, or a screen couldn't be reached again."""
import argparse
import os
import re
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
import build
from sim import Crashed, Exited, Sim

START = """wait 5000
node repeater Summit_Relay 40.05 -105.32
node chat Ridge_Runner 40.01 -105.29
node room Trail_Talk
node repeater Blue_Ridge_Overlook_Repeater_02 40.09 -105.21
wait 2500
dm Ridge_Runner Anyone up at the lookout tonight?
wait 6000
key home
wait 8000""".splitlines()
RIGHT = {"tdeck": 168, "sf32": 126}  # (logical) the last column a name or value may reach


def start(board, mode=False, glass=False):
    s = Sim(board, san=mode)
    for line in START:
        s.do(line)
    if title(s.texts()) == "Pages":  # a new board's tutorial (its steps: Settings > System > About > Tutorial)
        s.tap_on("Skip")
    def menu(): s.drag(s.w // 2, s.h * 5 // 6, s.w // 2, s.h // 4)
    if glass:
        menu()
        for t in ("Settings", "Display", "Theme", "Style"):
            s.tap_on(t)
        s.key("home")
        s.wait(500)
    menu()
    return s


def shape(texts):  # what makes a screen "the same one": its words without numbers
    return tuple(sorted({re.sub(r"[-\d.:]+", "0", t["text"]) for t in texts if t["y"] > 12} | {title(texts)}))


def title(texts):
    return next((t["text"] for t in texts if t["y"] < 8 and t["x"] < 10), "?")


def problems(texts, right):
    out = []
    for t in texts:
        if t["cut"]:
            out.append(f'cut short: "{t["text"]}"')
        elif t["seen"] and t["x"] + t["w"] > right:
            out.append(f'past the edge by {t["x"] + t["w"] - right}: "{t["text"]}"')
        for u in texts:
            if u is not t and u["y"] == t["y"] and t["x"] < u["x"] < t["x"] + t["w"] and t["y"] > 12:
                out.append(f'touching: "{t["text"]}" and "{u["text"]}"')
    return out


def visit(job):
    """(path, what's on the screen, [(tapped, what's then on the screen or why it stopped)])"""
    board, path, picture, mode, glass = job
    def reach():
        s = start(board, mode, glass)
        for p in path:
            s.tap_on(p)
        return s
    try:
        s = reach()
    except Crashed as e:
        return path, None, [("", f"BROKE: {e}")]
    except (Exited, LookupError, ValueError) as e:
        return path, None, [("", f"LOST: couldn't get back here: {e}")]
    here = s.texts(True)
    if picture:
        s.shot(picture)
    names, found = [], []
    for t in here:
        if t["y"] > 12 and t["text"] not in names and re.search(r"[A-Za-z]{2}", t["text"]):
            names.append(t["text"])
    fresh = True
    for n in names[:40]:
        try:
            if not fresh:
                s.close()
                s = reach()
            fresh = False
            s.tap_on(n)
            now = s.texts(True)
            fresh = shape(now) == shape(here)
            found.append((n, now))
            for _ in range(14):  # a row that steps through values: all of them
                if title(now) != title(here) or shape(now) == shape(here):
                    break
                left = {t["text"] for t in now}
                if n not in left:
                    break
                s.tap_on(n)
                now = s.texts(True)
                found.append((n, now))
        except Crashed as e:
            found.append((n, f"BROKE: {e}"))
        except Exited as e:
            found.append((n, f"stopped: {e}"))
        except (LookupError, ValueError) as e:
            found.append((n, None))
    s.close()
    return path, here, found


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--board", default="tdeck", choices=["tdeck", "sf32"])
    a.add_argument("--out", default=str(build.WORK / "tour"))
    a.add_argument("--depth", type=int, default=12)
    a.add_argument("--glass", action="store_true")
    a.add_argument("--san", action="store_true")
    a.add_argument("--hard", action="store_true")
    a = a.parse_args()
    mode = "hard" if a.hard else a.san
    build.once(a.board, mode)
    os.makedirs(a.out, exist_ok=True)
    seen, wrong, stops, layer, count, taps, missed = set(), {}, {}, [()], 0, 0, []
    with ProcessPoolExecutor(build.JOBS) as ex:
        for depth in range(a.depth):
            jobs = [(a.board, p, str(Path(a.out) / (re.sub(r"\W+", "-", "_".join(("menu",) + p)) + ".png")), mode, a.glass) for p in layer]
            layer = []
            for path, here, found in ex.map(visit, jobs):
                count += 1
                if here:
                    seen.add(shape(here))
                for name, now in [("", here)] + found:
                    where = " > ".join(path + ((name,) if name else ()))
                    taps += 1
                    if now is None and name:
                        missed.append(where)
                    if isinstance(now, str):
                        stops.setdefault(now, where)
                    if not isinstance(now, list):
                        continue
                    for w in problems(now, RIGHT[a.board]):
                        wrong.setdefault((title(now), w), where)
                    if name and shape(now) not in seen and title(now) != title(here):
                        seen.add(shape(now))
                        layer.append(path + (name,))
            print(f"depth {depth}: {len(jobs)} screens, {len(layer)} new behind them", flush=True)
            if not layer:
                break
    print(f"\n{count} screens, pictures in {a.out}\n\nText that doesn't fit:")
    for (t, w), where in sorted(wrong.items()):
        print(f"  [{t}] {w}   ({where})")
    print("\nStopped the program:")
    for w, where in stops.items():
        print(f"  {w}   ({where})")
    print(f"\n{taps} taps; {len(missed)} things were gone before they could be tapped" + "".join(f"\n  {m}" for m in missed[:12]))
    if layer:
        print(f"{len(layer)} more screens lie deeper (--depth)")
    return 1 if any(w.startswith(("BROKE", "LOST")) for w in stops) else 0


if __name__ == "__main__":
    sys.exit(main())
