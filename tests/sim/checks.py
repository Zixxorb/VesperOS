#!/usr/bin/env python3
"""What a tour of the menus doesn't reach, tried on the simulator: the tutorials, Mesh SOS, long and odd
messages, full text fields, the hardware's bad days, every look, and damaged files.

  tests/sim/checks.py [--board tdeck|sf32|both] [--san|--hard] [--out FOLDER] [NAME ...]

Each check starts from an empty board (made-up data only). NAME: only those starting with it. Exit code
1 if one failed or the program broke; the pictures are in --out."""
import argparse
import os
import random
import shutil
import sys
import tempfile
import traceback
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
import build
from sim import Exited, Sim

CHECKS = {}
# where settings are in the settings file, /sf32_ui (src/vesper/UiPrefs.h)
AT = dict(theme=8, clock24=6, aod=19, clock_face=28, rotation=37, glass=38, glass_theme=39, glass_bg=40, low_power=50,
          sos_press=55, wall_on=57, starlit_seen=62, tour_due=63)
STEPS = ["Pages", "Menus", "Hold", "Going back", "Mesh SOS", "Set up"]  # Vesper's tutorial
STARLIT = ["Your Starlit", "Say hello", "Its needs", "Friends"]


def check(*boards):
    def add(f):
        CHECKS[f.__name__] = (f, boards or ("tdeck", "sf32"))
        return f
    return add


class Board:
    """One check's board: its files, its simulator, and how a person uses it. x, y are logical (128 high)."""

    def __init__(self, name, mode, out):
        self.name, self.mode, self.out = name, mode, out
        self.tdeck = name.startswith("tdeck")
        self.nodes = []
        self.home = Path(tempfile.mkdtemp(prefix="vesper-check-"))
        self.data = self.home / "board"
        self.s = None

    def on(self, **settings):
        """(re)started, with these settings changed in its file first"""
        self.off()
        if settings:
            self.set(**settings)
        self.s = Sim(self.name.split("-")[0], self.data, san=self.mode)
        self.wait(5000)
        for n in self.nodes:  # (they're on the air again)
            self.do("node " + n)
        self.wide = round(self.s.w * 128 / self.s.h)
        return self

    def off(self):
        if self.s:
            self.s.close()
        self.s = None

    def ready(self, **settings):
        """past the tutorials"""
        self.on()
        if self.title() == "Pages":
            self.skip()
        return self.on(tour_due=0, starlit_seen=1, **settings)

    def prefs(self): return (self.data / "sf32_ui").read_bytes()

    def set(self, **settings):
        b = bytearray(self.prefs())
        for k, v in settings.items():
            b[AT[k]] = v
        (self.data / "sf32_ui").write_bytes(b)

    def do(self, line): return self.s.do(line)
    def wait(self, ms): self.s.wait(ms)
    def at(self, x, y): return int(x * self.s.h / 128), int(y * self.s.h / 128)
    def tap(self, x, y): self.s.tap(*self.at(x, y))
    def on_text(self, t): self.s.tap_on(t)
    def next(self): self.tap(self.wide - 20, 118)
    def skip(self): self.tap(20, 118)
    def swipe(self, way, ms=250):
        w, h = self.s.w, self.s.h
        a = {"left": (w * 5 // 6, h // 2, w // 6, h // 2), "right": (w // 3, h // 2, w * 9 // 10, h // 2), "up": (w // 2, h * 5 // 6, w // 2, h // 4),
             "down": (w // 2, h // 5, w // 2, h * 4 // 5), "edge": (3, h // 2, w * 4 // 5, h // 2)}[way]
        self.s.drag(*a, ms=ms)

    def node(self, n):
        self.nodes.append(n)
        self.do("node " + n)
        self.wait(1200)

    def key(self, name, then=700): self.s.key(name, then)
    def press(self, times=1, gap=90):
        """the real button: the trackball's, or A"""
        for _ in range(times):
            if self.tdeck:
                self.do("press 0 80")
                self.wait(gap)
            elif gap < 300 and times < 4:
                self.do("key " + ("a", "double", "triple")[times - 1])
                break
            else:
                self.do("key a")
                self.wait(gap)
        self.wait(1200)

    def title(self): return (self.s.texts() or [{"text": "?"}])[0]["text"]
    def words(self): return " ".join(t["text"] for t in self.s.texts(True))
    def shot(self, name):
        p = self.out / f"{self.name}-{name}.png"
        self.s.shot(p)
        return p.read_bytes()

    def menu(self, *path):
        self.key("home")
        self.swipe("up")
        for t in path:
            self.on_text(t)

    def pages(self, name=None):
        """every page once, from the clock (or to the one with this title)"""
        self.key("home")
        for i in range(24):
            if self.title() == name:
                return i
            before = self.words()
            self.swipe("left")
            if self.words() == before and not name:
                break
        if name:
            raise AssertionError(f"no page {name}")

    def log(self): return (self.data / "sf32_log").read_bytes() if (self.data / "sf32_log").exists() else b""


def same(got, want, what=""):
    assert got == want, f"{what}: {got!r}, not {want!r}"


def has(b, *words):
    for w in words:
        assert w in b.words(), f"no {w!r} in {b.words()[:160]!r}"


# ---- Vesper's tutorial (ui_tour.inc) ----

@check()
def tutorial_by_touch(b):
    b.on()
    same(b.title(), "Pages", "a new board's first screen")
    same(b.prefs()[63], 1, "still due")
    for w in ("left", "right", "edge"):
        b.swipe(w)
        same(b.title(), "Pages", w)
    b.next()
    for w in ("up", "down"):
        b.swipe(w)
        same(b.title(), "Menus", w)
    b.next()
    before = b.shot("tutorial-hold")
    b.tap(b.wide / 2, 54)
    has(b, "Hold it")
    b.wait(1500)
    b.s.hold(*b.at(b.wide / 2, 54), 900)
    b.wait(1500)
    assert b.shot("tutorial-held") != before, "the hold did nothing"
    b.next()
    for ms in (250, 900):
        b.swipe("edge", ms)
        same(b.title(), "Going back", "a swipe from the edge")
    b.swipe("right")
    same(b.title(), "Hold", "a swipe right")
    b.swipe("left")
    b.next()
    same(b.title(), "Mesh SOS")
    b.next()
    b.skip()
    b.swipe("left")
    same(b.title(), "Set up", "its last step stays")
    b.on_text("Time zone")
    assert b.title() != "Set up"
    b.swipe("edge")
    same(b.title(), "Set up", "back from the time zone")
    b.on_text("Pair phone")
    b.wait(1200)
    has(b, "PIN")
    b.on_text("Name")
    if b.tdeck:
        same(b.title(), "Name")
        b.swipe("edge")
        same(b.title(), "Set up", "back from the name")
    else:
        has(b, "Vesper app")
        b.wait(2200)
    b.next()
    assert b.title() not in STEPS
    same(b.prefs()[63], 0, "done")
    b.on()
    assert b.title() not in STEPS, "again after a restart"


@check("tdeck")
def tutorial_by_keys(b):
    b.on()
    for k in ("next", "next", "prev", "prev"):
        b.key(k, 120)
    b.wait(500)
    same(b.title(), "Pages", "rolls")
    b.key("enter")
    b.key("up")
    b.key("down")
    same(b.title(), "Menus", "rolls up and down")
    for _ in range(12):
        b.key("next", 60)
    b.wait(500)
    same(b.title(), "Hold", "a long roll")
    b.press()
    b.key("back")
    b.key("home")
    same(b.title(), "Going back", "Backspace")
    b.press()
    b.key("enter")
    b.on_text("Name")
    b.key("home")
    assert b.title() not in STEPS + ["Name"], "Home while typing"


@check()
def tutorial_sos_never_starts(b):
    b.on()
    for name in STEPS:
        b.press(3)
        same(b.title(), name, "three presses")
        b.wait(1500)
        if name == "Mesh SOS":
            for times, gap in ((1, 90), (2, 90), (3, 700), (7, 400)):  # too few, too slow: still here
                b.press(times, gap)
                same(b.title(), name, f"{times} presses, {gap} ms apart")
                b.wait(1500)
        if name != "Set up":
            b.next()
    same(b.prefs()[63], 1, "still due")
    same(b.log().count(b"SOS countdown"), 0, "SOS countdowns")
    b.next()
    b.wait(500)
    b.press(3)  # (and on the clock they do)
    has(b, "SOS", "Cancel")
    b.press()


@check()
def tutorial_when_not_new(b):
    b.on()
    b.skip()
    same(b.prefs()[63], 0, "skipped")
    b.menu("Settings", "System", "About", "Tutorial")
    same(b.title(), "Pages")
    b.skip()
    has(b, "Credits")
    b.on_text("Tutorial")
    b.key("home", 1200)
    assert "Credits" not in b.words() and b.title() not in STEPS, "Home from it"
    # a file from before it (60 bytes, and 64 with nothing there): not shown, nothing else changed
    for size in (60, 64):
        b.off()
        old = b.prefs()[:60]
        (b.data / "sf32_ui").write_bytes(old + bytes(size - 60))
        b.on()
        b.wait(1500)
        assert b.title() not in STEPS, f"on a board in use ({size} bytes)"
        same(b.prefs()[:60], old, "its settings")


@check()
def tutorial_left_alone(b):
    b.on()
    b.next()
    b.wait(20000)
    b.key("home", 1500)
    same(b.title(), "Menus", "woken soon")
    b.wait(350000)
    b.key("home", 2500)
    same(b.title(), "Pages", "woken late")
    same(b.prefs()[63], 1, "still due")


# ---- the Starlit's (ui_tutorial.inc) ----

@check()
def starlit_tutorial(b):
    b.on()
    b.skip()
    b.key("home")
    for _ in range(24):
        if b.title() in ("Starlit", "Your Starlit"):
            break
        b.swipe("left")
    b.wait(1200)
    same(b.title(), STARLIT[0], "the first time there")
    b.next()
    x, y = b.wide / 2, 50
    b.tap(x, y)
    b.wait(1200)
    b.s.drag(*b.at(x - 15, 45), *b.at(x + 18, 60), 500)
    b.wait(1700)
    b.s.hold(*b.at(x, y), 800)
    b.wait(2500)
    same(b.title(), STARLIT[1], "touching it")
    for name in STARLIT[2:]:
        b.next()
        same(b.title(), name)
        b.shot("starlit-" + name.split()[-1].lower())
    b.next()
    same(b.title(), "Starlit", "done")
    same(b.prefs()[62], 1, "seen")
    b.on()
    b.pages("Starlit")
    b.wait(1500)
    same(b.title(), "Starlit", "not again")


@check("tdeck")
def starlit_tutorial_rolled_past(b):
    b.on()
    b.skip()
    for _ in range(14):
        b.key("next", 250)
    b.wait(800)
    same(b.prefs()[62], 0, "seen")


# ---- Mesh SOS ----

@check()
def sos_to_the_end(b):
    b.ready()
    b.press(3)
    has(b, "SOS", "Cancel")
    b.shot("sos-countdown")
    b.wait(7000)
    has(b, "SOS sent", "1 of 6")
    b.shot("sos-sent")
    b.key("home")
    b.pages()  # (its chip on every page)
    b.wait(6 * 300000)
    b.press()
    b.wait(500)
    has(b, "SOS finished", "6 of 6")


@check()
def sos_cancelled_and_stopped(b):
    b.ready()
    b.press(3)
    b.press()
    has(b, "SOS cancelled")
    b.wait(3000)
    b.press(3)
    b.wait(7000)
    b.s.hold(*b.at(b.wide / 2, 107), 1300)
    has(b, "SOS stopped")


@check()
def sos_that_cant_send(b):
    b.ready()
    b.do("set tx_fail 1")
    b.press(3)
    b.wait(90000)
    b.do("set tx_fail 0")
    b.wait(120000)
    b.press()
    assert "SOS" in b.words()


@check()
def sos_with_no_channel_free(b):
    b.ready()
    b.do("set phone 1")
    b.do("app 01" + "00" * 7 + b"Check".hex())
    b.wait(500)
    for i in range(1, 40):  # the app's "set channel": every slot
        b.do("app " + (bytes([32, i]) + f"Channel {i}".encode().ljust(32, b"\0") + bytes([i]) * 16).hex())
        b.wait(150)
    b.press(3)
    b.wait(7000)
    b.shot("sos-no-channel")
    has(b, "SOS not sent", "channel list full")
    b.press()


# ---- messages ----

LONG = "Blue_Ridge_Overlook_Repeater_02"
ODD = ["W" * 160, "word " * 31, "🏔" * 40, "é" * 80, "x" * 159 + "é", "a" * 157 + "🦊", "@[" + "x" * 150, "]@[ @[]", "%s%s%n%d", ".", "日本語" * 17, "\x01\x7f\x80"]


@check()
def messages_long_and_odd(b):
    b.ready()
    for n in (LONG, "Émile_🏔", "🦊🦊🦊🦊🦊🦊🦊", "%s%n%d"):
        b.node(f"chat {n}")
    b.wait(2500)
    for i, t in enumerate(ODD):
        b.do(f"dm {(LONG, 'Émile_🏔', '🦊🦊🦊🦊🦊🦊🦊', '%s%n%d')[i % 4]} {t}")
        b.wait(1500)
        b.shot("message-odd")
        if i % 3 == 0:
            b.do(f"chan Public {LONG} {t}")
            b.wait(1500)
    for i in range(45):  # more than anything waiting for them holds
        b.do(f"dm {LONG} Number {i}, still on the ridge")
        b.wait(400)
    b.wait(20000)
    b.key("home")
    b.swipe("right")  # the conversations
    b.shot("messages")
    b.tap(b.wide / 2, 40)
    b.wait(500)
    for w in ("down", "down", "down", "up", "up"):
        b.swipe(w)
    b.shot("conversation")
    b.on()  # (from the saved history)
    b.swipe("right")
    b.tap(b.wide / 2, 60)


@check()
def messages_while_it_moves(b):
    b.ready()
    b.node(f"chat {LONG}")
    b.key("home")
    r = random.Random(3)
    for i in range(60):  # one arrives in the middle of each
        b.do(f"dm {LONG} {r.choice(ODD)}")
        b.s.drag(*[r.randrange(b.s.w if k % 2 == 0 else b.s.h) for k in range(4)], r.choice((120, 400, 1500)), then=100)
        if i % 9 == 8:
            b.key("home")


@check("tdeck")
def text_fields_full(b):
    b.ready()
    b.node("chat Maple")
    for path in (("Settings", "System", "About", "Name"), ("Settings", "Messages", "Spam filter", "Blocked", "Add name"), ("Settings", "Messages", "Spam filter", "Words", "Add word"),
                 ("Settings", "Connections", "Wi-Fi", "Networks", "Add network", "Other (type it)"), ("Settings", "Connections", "Bluetooth", "Name")):
        for text in ("W" * 300, "a b " * 60, "%s%n" * 30):
            b.menu(*path)
            b.do("type " + text)
            b.wait(600)
            b.shot("field-" + path[-1].split()[0].lower())
            b.key("enter")
            b.wait(2600)
            if b.title() == "Password":
                b.do("type " + text)
                b.shot("field-password")
                b.key("enter")
            b.key("home")
    b.key("home")
    b.do("dm Maple Hello")
    b.wait(2000)
    b.key("home")
    b.swipe("right")
    b.tap(b.wide / 2, 40)
    b.key("enter")
    try:
        b.do("type " + "Q" * 400)
        b.wait(500)
        b.shot("reply-full")
        b.key("enter")
    except ValueError:
        raise AssertionError(f"no reply field: {b.words()[:120]}")
    b.wait(5000)


# ---- the hardware's bad days ----

@check()
def battery_all_the_way(b):
    b.ready()
    for mv in (4400, 4200, 3860, 3600, 3450, 3300, 3000, 2500):
        b.do(f"set batt {mv}")
        for usb in (1, 0):
            b.do(f"set usb {usb}")
            try:
                b.wait(40000)
                b.key("home")
                b.pages("Battery")
                b.shot(f"battery-{mv}")
            except Exited:
                assert mv <= (3300 if b.tdeck else 3500) and not usb, f"it switched off at {mv} mV"
                return
            except AssertionError:
                if mv > 3500:
                    raise


@check()
def cards_networks_updates(b):
    b.ready()
    b.do("node chat Maple 40.01 -105.29")
    for line in ["sd 0", "sd 1", "sd_free 0", "phone 1", "noise -40", "lora_nets 0", "rx_errors 4000000000", "temp 85", "temp -20"] + \
                (["gps_fix 1", "lat -89.99999", "lon -179.99999", "alt 8848", "sats_view 64", "nets 0", "nets 8", "wifi_near 0", "update 1", "update_pct 100", "gps 0"] if b.tdeck else
                 ["held 1", "held 2", "held 4", "held 5", "held 0", "charge 3", "tilt_x 1000", "tilt_y -1000"]):
        b.do("set " + line)
        b.wait(2500)
        b.key("home")
        b.pages()


@check()
def finger_down_while_starting(b):
    """a touch from before the touch device was opened: later ones still lift when they lift"""
    b.ready()
    b.off()
    b.s = Sim(b.name.split("-")[0], b.data, san=b.mode)
    b.s.drag(2, 199, b.s.w * 4 // 5, 199, 250)
    b.wait(5000)
    b.menu("Settings")
    b.s.drag(*b.at(b.wide / 2, 110), *b.at(b.wide / 2, 60), 200)
    b.wait(6000)
    picture = b.out / f"{b.name}-finger.png"
    before = b.s.shot(picture)[2]
    b.wait(60000)
    drawn = b.s.shot(picture)[2] - before
    assert drawn < 200, f"still drawing after the finger lifted: {drawn} pictures in a minute"
    b.wait(600000)
    assert not b.s.shot(picture)[0], "the screen never turned off"


@check()
def clocks_out_of_range(b):
    """the board's clock, and senders' clocks, at the ends of what 32 bits hold"""
    b.ready()
    b.node("chat Maple")
    for t in (0, 1, 946684800, 1735689600, 2147483000, 2147483647, 2147483648, 4294967000):
        b.do(f"clock {t}")
        b.wait(1500)
        b.do("dm Maple Hello")
        b.wait(1500)
        b.pages()
        b.key("home")
        b.swipe("right")
        b.tap(b.wide / 2, 60 if b.tdeck else 40)
        b.wait(1000)
        b.do("set sd 1")
        b.wait(1000)
        b.menu("Settings")
        b.wait(1000)


@check("tdeck")
def logs_fill_the_card(b):
    """the logs kept for the SD card, each filled until it's written: the coverage log and the events"""
    b.ready()
    for line in ("sd 1", "gps_fix 1", "lat 40.01", "lon -105.29"):
        b.do("set " + line)
    b.wait(12000)
    b.menu("Settings", "Connections", "GPS", "Coverage log")
    has(b, "On:")
    b.key("home")
    b.do(f"node chat {LONG} 40.01 -105.29")
    for i in range(150):
        b.do("set gps_fix 1")
        b.do(f"dm {LONG} Number {i}")
        b.do(f"set phone {i % 2}")
        b.wait(700)
    b.wait(700000)
    b.menu("Settings", "Connections", "GPS")
    rows = int(b.words().split("On: ")[1].split()[0])
    assert rows > 100, f"only {rows} rows logged: it never got full"


@check()
def radio_settings_every_value(b):
    """the radio editor: each value from end to end, every preset applied (so it's also the saved one)"""
    b.ready()
    cells = dict(preset=(b.wide / 2, 36), freq=(b.wide / 2, 60), bw=(20, 87), sf=(b.wide / 2, 87), cr=(b.wide - 20, 87), tx=(30, 112))
    minus, plus, done = (30, 87), (b.wide - 30, 87), (b.wide - 30, 110)
    b.menu("Settings", "Radio", "Edit radio")
    for name, at in cells.items():
        b.tap(*at)
        b.wait(700)
        for way in (plus, minus):
            for _ in range(26):
                b.tap(*way)
                b.wait(60)
        if name == "freq":
            b.tap(30, 110)  # its step
        has(b, "saved:")
        b.tap(*done)
        b.wait(500)
    b.key("home")
    has(b, "Unsaved")
    b.shot("radio-unsaved")
    b.on_text("Discard")
    b.wait(500)
    seen = set()
    for _ in range(4):  # one preset on each time, applied, and the value screen opened again
        b.menu("Settings", "Radio", "Edit radio")
        b.tap(*cells["preset"])
        b.wait(700)
        seen.add(b.words().split("saved: ")[1])
        b.tap(*plus)
        b.wait(300)
        b.tap(*done)
        b.wait(500)
        b.on_text(next(t["text"] for t in b.s.texts() if t["text"].startswith("Apply")))  # "Apply 2 changes"
        b.wait(700)
        b.shot("radio-apply")
        b.on_text("Apply")
        b.wait(1500)
    assert len(seen) == 3, f"presets applied: {seen}"


# ---- every look ----

def looks(b, ways):
    b.ready()
    b.node("chat Maple")
    for name, settings in ways:
        b.on(**settings)
        b.shot("look-" + name)
        b.do("dm Maple Hello from the park")
        b.wait(900)
        b.pages()
        b.swipe("down")
        b.shot("look-" + name + "-quick")
        b.key("home")
        b.swipe("up")


@check()
def looks_normal(b): looks(b, [(f"theme{t}", dict(theme=t, glass=0, wall_on=t % 2, glass_bg=t % 6)) for t in range(18)])


@check()
def looks_glass(b): looks(b, [(f"glass{t}", dict(glass=1, glass_theme=t, wall_on=1, glass_bg=t % 6)) for t in range(18)])


@check()
def looks_faces(b):
    b.ready()
    for face in range(12):
        for glass in (0, 1):
            for h24 in (0, 1):
                b.on(clock_face=face, glass=glass, clock24=h24, low_power=h24)
                b.shot(f"face{face}-{glass}")
                for t in (0, 946684800, 1798761599):
                    b.do(f"clock {t}")
                    b.wait(1200)


@check("sf32")
def looks_turned(b):
    """every rotation, the always-on clock, and each place the layout is moved to against burn-in"""
    b.ready()
    for turn in range(5):
        b.on(rotation=turn, aod=1, glass=turn % 2)
        b.pages()
        b.wait(30000)  # (always-on)
        b.shot(f"turned{turn}-aod")
        for _ in range(8):
            b.wait(400000)
            b.key("home", 300)
            b.press(3)
            b.shot(f"turned{turn}-sos")
            b.press()
            b.pages()


# ---- damaged files ----

@check()
def files_damaged(b):
    b.ready()
    for n in ("Maple", LONG):
        b.do(f"node chat {n} 40.01 -105.29")
        b.wait(1500)
        b.do(f"dm {n} Hello")
        b.wait(1500)
        b.do(f"chan Public {n} Hello all")
        b.wait(1500)
    b.press(3)
    b.wait(7000)
    b.wait(120000)
    b.off()
    whole = b.home / "whole"
    shutil.copytree(b.data, whole)
    r = random.Random(5)
    files = sorted(p.relative_to(whole) for p in whole.rglob("*") if p.is_file() and p.name != ".vesper-sim")
    assert len(files) > 6, files
    for how in ("empty", "short", "rubbish", "flipped", "long"):
        for group in [[f] for f in files] + [files]:
            shutil.rmtree(b.data)
            shutil.copytree(whole, b.data)
            for f in group:
                d = bytearray((whole / f).read_bytes())
                if how == "empty":
                    d = b""
                elif how == "short":
                    d = d[:r.randrange(len(d) + 1)]
                elif how == "rubbish":
                    d = bytes(r.randrange(256) for _ in range(len(d)))
                elif how == "long":
                    d = d + bytes(r.randrange(256) for _ in range(700))
                else:
                    for _ in range(1 + len(d) // 40):
                        if d:
                            d[r.randrange(len(d))] ^= 1 << r.randrange(8)
                (b.data / f).write_bytes(d)
            try:
                b.on()
                b.skip() if b.title() == "Pages" else None
                b.pages()
                b.swipe("right")
                b.key("home")
                b.off()
            except Exited as e:
                raise AssertionError(f"{how}: {', '.join(map(str, group)) if len(group) < 4 else 'every file'}: {e}")


# ---- variables nobody set ----

@check()
def same_whatever_was_in_memory(b):
    """the same script on two builds, one whose unset variables start as rubbish, one as zero: the same
    pictures, or something shown depends on one"""
    shots = []
    for mode in ("zero", "hard"):
        c = Board(b.name + "-" + mode, mode, b.out)
        try:
            c.ready()
            c.do("node chat Maple 40.01 -105.29")
            c.do("node repeater Summit 40.05 -105.32")
            c.wait(4000)
            c.do("dm Maple Hello from the park")
            c.wait(9000)
            got = [("clock", c.shot("same-0"))]
            c.key("home")
            for i in range(1, 16):
                c.swipe("left")
                got.append((c.title(), c.shot(f"same-{i}")))
            for path in (("Settings",), ("Settings", "Display"), ("Settings", "Battery", "Usage"), ("Settings", "System", "About", "Device")):
                c.menu(*path)
                got.append((path[-1], c.shot("same-" + path[-1].lower())))
            shots.append(got)
        finally:
            c.off()
            shutil.rmtree(c.home)
    for (name, one), (_, two) in zip(*shots):
        assert one == two, f"{name} is drawn differently"


def run(job):
    name, board, mode, out = job
    b = Board(board, mode, out)
    try:
        CHECKS[name][0](b)
        return name, board, None
    except (AssertionError, LookupError, ValueError, Exited) as e:
        line = next((f.lineno for f in reversed(traceback.extract_tb(e.__traceback__)) if f.name == name), "?")
        return name, board, f"line {line}: {type(e).__name__}: {e}"
    finally:
        b.off()
        shutil.rmtree(b.home, ignore_errors=True)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("names", nargs="*")
    a.add_argument("--board", default="both", choices=["tdeck", "sf32", "both"])
    a.add_argument("--san", action="store_true")
    a.add_argument("--hard", action="store_true")
    a.add_argument("--out", default=str(build.WORK / "checks"))
    a = a.parse_args()
    mode = "hard" if a.hard else a.san
    boards = ["tdeck", "sf32"] if a.board == "both" else [a.board]
    names = [n for n in CHECKS if not a.names or n.startswith(tuple(a.names))]
    for b in boards:
        for m in {mode} | ({"zero", "hard"} if "same_whatever_was_in_memory" in names else set()):
            build.once(b, m)
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    bad = 0
    with ProcessPoolExecutor(build.JOBS) as ex:
        for name, board, why in ex.map(run, [(n, b, mode, out) for n in names for b in boards if b in CHECKS[n][1]]):
            print(f"{'ok  ' if not why else 'BAD '} {board:5} {name}" + (f": {why}" if why else ""), flush=True)
            bad += bool(why)
    print(f"{bad} failed" if bad else "all passed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
