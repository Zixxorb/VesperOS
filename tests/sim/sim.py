#!/usr/bin/env python3
"""Vesper on the PC: runs the simulator (README.md here) and saves its screen.

  tests/sim/sim.py [--board tdeck|sf32] [--data FOLDER] [--time UNIX] [--seed N] [SCRIPT]

SCRIPT: a file of commands (sim_main.cpp lists them), or none: from the keyboard. "shot NAME" saves
NAME.png in --out. From Python: with Sim("tdeck") as s: s.wait(4000); s.shot("clock.png").

The board's files are a folder. Without --data it's a new empty one each run, deleted afterwards; with
it, one this program made before (it holds a .vesper-sim file) or a new name. Any other folder is
refused, so the firmware's delete and format menus can only ever reach their own files."""
import argparse
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import zlib
from pathlib import Path

import build

MARK = ".vesper-sim"
# (leaks: the program ends without tidying up, on purpose)
SAN = {"ASAN_OPTIONS": "detect_leaks=0:strict_string_checks=1:detect_stack_use_after_return=1", "UBSAN_OPTIONS": "print_stacktrace=1"}


def png(path, w, h, rgb565):
    rows = bytearray()
    px = struct.unpack(f"<{w * h}H", rgb565)
    for y in range(h):
        rows.append(0)
        for p in px[y * w:(y + 1) * w]:
            r, g, b = p >> 11, (p >> 5) & 63, p & 31
            rows += bytes((r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    Path(path).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                           chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b""))


class Exited(Exception):
    """The board restarted or powered off (its reason)."""


class Crashed(Exited):
    """The program broke: a memory mistake (--san), a crash, or no answer in time. `where`: the firmware's line,
    or the command it was on."""

    def __init__(self, what, where, log):
        super().__init__(f"{what} at {where}")
        self.what, self.where, self.log = what, where, log


def why(log, code):
    """(what went wrong, the first line of the project's own code it went through) from what the program printed"""
    m = re.search(r"ERROR: AddressSanitizer: (\S+)", log) or re.search(r"runtime error: (.+)", log)
    what = m.group(1) if m else re.search(r"\*\*\* (.+?) \*\*\*|$", log).group(1) or f"stopped by itself (code {code})"
    at = re.search(r"(\S*/)?(\w[\w.]*\.(?:cpp|c|h|inc)):(\d+):\d+: runtime error", log)
    if at:
        return what, f"{at.group(2)}:{at.group(3)}"
    frames = re.findall(r"^\s+#\d+ \S+ in (.+?) (/.+?):(\d+)", log, re.M)
    ours = [(f, p, n) for f, p, n in frames if str(build.ROOT) in p or "/gen/" in p]
    return what, next((f"{Path(p).name}:{n} ({f.split('(')[0]})" for f, p, n in ours), "")


class Sim:
    def __init__(self, board="tdeck", data=None, clock=1781518140, seed=1, san=False, log=None, patience=120):
        exe = build.build(board, san, quiet=True)
        self._temp = data is None
        self.data = Path(data) if data else Path(tempfile.mkdtemp(prefix="vesper-sim-"))
        if self.data.exists() and any(self.data.iterdir()) and not (self.data / MARK).exists():
            raise SystemExit(f"{self.data} has other files in it: name a new folder")
        self.data.mkdir(parents=True, exist_ok=True)
        (self.data / MARK).touch()
        self._log = open(log, "w+b") if log else tempfile.TemporaryFile()
        self._last = "start"
        self._patience = patience  # seconds (the PC's) for one answer: after that it's stuck
        self.p = subprocess.Popen([str(exe), str(self.data), str(clock), str(seed)], stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, stderr=self._log, text=True, env={**os.environ, **SAN})
        self.w, self.h = map(int, self._answer()[0].split()[1:3])

    def _answer(self):
        """(the answer after "ok", the lines before it)"""
        lines = []
        stuck = threading.Timer(self._patience, self.p.kill)
        stuck.start()
        try:
            return self._read(lines)
        finally:
            stuck.cancel()

    def _read(self, lines):
        for line in self.p.stdout:
            line = line.rstrip("\n")
            if line == "ok" or line.startswith("ok "):
                return line[3:], lines
            if line.startswith("error "):
                raise ValueError(line[6:])
            if line.startswith("exit "):
                raise Exited(line[5:])
            lines.append(line)
        code = self.p.wait()
        self._log.seek(0)
        log = self._log.read().decode(errors="replace")
        what, where = ("no answer in time", "") if code == -9 else why(log, code)
        raise Crashed(what, where or f"'{self._last}'", log[-20000:])

    def do(self, line):
        self._last = line
        try:
            self.p.stdin.write(line + "\n")
            self.p.stdin.flush()
        except BrokenPipeError:
            pass  # (it stopped: _answer says why)
        return self._answer()

    def wait(self, ms): self.do(f"wait {ms}")
    def tap(self, x, y, then=500): self.do(f"tap {x} {y}"); self.wait(then)
    def hold(self, x, y, ms=1000, then=500): self.do(f"hold {x} {y} {ms}"); self.wait(then)
    def drag(self, x0, y0, x1, y1, ms=250, then=700): self.do(f"drag {x0} {y0} {x1} {y1} {ms}"); self.wait(then)
    def key(self, name, then=700): self.do(f"key {name}"); self.wait(then)

    def texts(self, all=False):
        """What's on the screen: [{"text", "x", "y", "w", "size", "cut", "tap"}]; all: a list's rows out of view too."""
        t = [json.loads(x) for x in self.do("texts")[1]]
        return t if all else [x for x in t if x["seen"]]

    def tap_on(self, text, then=900):
        """Taps the row or button with this text, scrolling its list to it first."""
        for _ in range(30):
            t = [x for x in self.texts(True) if x["text"] == text]
            seen = [x for x in t if x["seen"]]
            if seen:
                return self.tap(*seen[-1]["tap"], then)
            if not t:
                break
            x, y = self.w // 2, self.h // 2
            self.drag(x, y, x, y + (self.h // 5 if t[0]["y"] < 60 else -self.h // 5), 300, 900)
        raise LookupError(f'"{text}" is not on the screen: ' + ", ".join(x["text"] for x in self.texts(True)))

    def shot(self, path):
        """The screen as a PNG; returns (on, brightness %, sends, rows sent)."""
        with tempfile.NamedTemporaryFile() as f:
            state = tuple(map(int, self.do(f"shot {f.name}")[0].split()))
            png(path, self.w, self.h, Path(f.name).read_bytes())
        return state

    def close(self):
        if self.p.poll() is None:
            try:
                self.p.stdin.close()
            except BrokenPipeError:
                pass
            try:
                self.p.wait(5)
            except subprocess.TimeoutExpired:
                self.p.kill()
        if self._temp and (self.data / MARK).exists():
            shutil.rmtree(self.data)

    def __enter__(self): return self
    def __exit__(self, *_): self.close()


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("script", nargs="?")
    a.add_argument("--board", default="tdeck", choices=["tdeck", "sf32"])
    a.add_argument("--data")
    a.add_argument("--time", type=int, default=1781518140)
    a.add_argument("--seed", type=int, default=1)
    a.add_argument("--san", action="store_true", help="find memory mistakes")
    a.add_argument("--hard", action="store_true", help="the other checks: build.py")
    a.add_argument("--out", default=".")
    a.add_argument("--log", help="what the firmware prints, to this file")
    a = a.parse_args()
    lines = open(a.script) if a.script else sys.stdin
    with Sim(a.board, a.data, a.time, a.seed, "hard" if a.hard else a.san, a.log) as s:
        for line in lines:
            line = line.strip()
            if not line or line.startswith("#"):  # (a comment has its own line: messages can hold a #)
                continue
            try:
                if line.startswith("shot "):
                    name = os.path.join(a.out, line[5:].strip() + ".png")
                    s.shot(name)
                    print(name)
                else:
                    answer, extra = s.do(line)
                    print("\n".join(extra + ([answer] if answer else [])))
            except ValueError as e:
                print("error:", e)
            except Exited as e:
                print("the board stopped:", e)
                return


if __name__ == "__main__":
    main()
