#!/usr/bin/env python3
"""How far the T-Deck's clock is from the PC's (debug firmware over USB: the `clock` command).

  clockcheck.py [N] [--every MIN]

Asks N times (default 40) and keeps the quickest round trip: the board's time is compared with
the middle of that round trip, so the error is at most half of it (over USB, ~1 ms). With
--every, repeats every MIN minutes (Ctrl-C to stop) and prints the drift between readings.

The PC's own clock is the reference: run chrony or systemd-timesyncd, and see the PC's own
offset (printed when chronyc or timedatectl shows it). Over Wi-Fi: wremote.py clock (rougher).
Also printed: where the board's time came from, the GPS sentence delay it learned (from fresh
NTP), its last error against the GPS, and how many GPS corrections it made."""
import glob, os, re, subprocess, sys, time

import serial


def measure(ask, n=40):
    """ask() sends `clock` and returns the CLOCK line; -> (offset s, half round trip s, line)"""
    best = None
    for _ in range(n):
        t0 = time.time()
        line = ask()
        t1 = time.time()
        m = re.match(r"CLOCK (\d+)\.(\d{6})", line or "")
        if not m:
            continue
        board = int(m.group(1)) + int(m.group(2)) / 1e6
        rtt = t1 - t0
        if best is None or rtt < best[1] * 2:
            best = (board - (t0 + t1) / 2, rtt / 2, line)
    return best


def pc_offset():
    for cmd in (["chronyc", "tracking"], ["timedatectl", "timesync-status"]):
        try:
            out = subprocess.run(cmd, capture_output=True, text=True, timeout=3).stdout
        except Exception:
            continue
        for l in out.splitlines():
            if l.strip().startswith(("System time", "Offset:")):
                return f"{cmd[0]}: {l.strip()}"
    return "PC sync status unknown (no chronyc / timedatectl answer)"


def report(best, prev):
    if not best:
        print("no answer: is it the debug firmware (tdeck_debug / tdeck_pm_debug)?")
        return prev
    off, half, line = best
    extra = " ".join(line.split()[2:])
    msg = f"{time.strftime('%H:%M:%S')}  board {'ahead' if off >= 0 else 'behind'} by {abs(off) * 1000:.1f} ms (+/- {half * 1000:.1f})"
    if prev:
        hours = (time.time() - prev[0]) / 3600
        if hours > 0.01:
            msg += f"  drift {(off - prev[1]) * 1000 / hours:+.1f} ms/h"
    print(msg)
    print("   ", extra)
    return (time.time(), off)


def main():
    args = sys.argv[1:]
    every = None
    if "--every" in args:
        i = args.index("--every")
        every = float(args[i + 1])
        del args[i:i + 2]
    n = int(args[0]) if args else 40
    ports = glob.glob("/dev/serial/by-id/usb-Espressif*")
    if len(ports) != 1:
        sys.exit("T-Deck not found (or more than one Espressif board)")
    s = serial.Serial(os.path.realpath(ports[0]), 115200, timeout=1)

    def ask():
        s.reset_input_buffer()
        s.write(b"clock\n")
        end = time.time() + 1
        while time.time() < end:
            l = s.readline().decode("ascii", "replace").strip()
            if l.startswith("CLOCK "):
                return l
        return None

    print(pc_offset())
    prev = report(measure(ask, n), None)
    while every:
        time.sleep(every * 60)
        prev = report(measure(ask, n), prev)


if __name__ == "__main__":
    main()
