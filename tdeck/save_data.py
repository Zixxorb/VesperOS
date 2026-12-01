#!/usr/bin/env python3
"""Save the T-Deck's data partition (LittleFS since 2026-11-29, SPIFFS before: identity, contacts,
channels, settings) before a flash. unpack_data.py reads a copy.   save_data.py PORT OUT_DIR

Before every flash (as the SF32's savelogs). Reading all 3.4 MB over the T-Deck's USB takes 12 s
with esptool 5 (tools_env.sh), ~6 minutes with PlatformIO's 4.5.1; either way only what changed
since the newest copy is read: the chip works out MD5s itself
(fast), of each 64 KB piece, then of each 4 KB block in a piece that differs; those blocks are
read, laid over the newest copy, and the result checked against the chip's MD5 of the whole
partition. Unchanged since the newest copy: nothing new is written. No copy yet, or FORCE_SAVE=1:
all of it is read. Exit 0 = saved (or not needed), 1 = not saved.
The copies hold the node's private key: board-logs/ is never committed.
"""
import glob
import hashlib
import os
import sys

try:  # esptool 5 (tools_env.sh's Python): ~300 KB/s reads over the T-Deck's USB
    import esptool  # noqa: E402
    if int(esptool.__version__.split(".")[0]) < 5:
        raise ImportError
except ImportError:  # PlatformIO's 4.5.1: ~10 KB/s (a full read ~6 minutes)
    for m in [k for k in sys.modules if k == "esptool" or k.startswith("esptool.")]:
        del sys.modules[m]
    sys.path.insert(0, os.path.expanduser("~/.platformio/packages/tool-esptoolpy"))
    import esptool  # noqa: E402
FAST = int(esptool.__version__.split(".")[0]) >= 5
RATE = 290000 if FAST else 9500  # bytes a second, read

DATA_OFFSET = 0xC90000  # the "spiffs" partition in default_16MB.csv (it holds LittleFS now)
DATA_SIZE = 0x360000


def newest_copy(logs):
    copies = sorted(glob.glob(os.path.join(logs, "*_tdeck*", "spiffs.bin")))
    return copies[-1] if copies else None


PIECE = 0x10000  # 64 KB: compared first
BLOCK = 0x1000   # 4 KB (LittleFS's block): read when it differs


def md5(b):
    return hashlib.md5(b).hexdigest()


def main():
    port, out = sys.argv[1], sys.argv[2]
    logs = os.path.dirname(os.path.abspath(out))
    last = newest_copy(logs)
    old = open(last, "rb").read() if last else None
    if old is not None and len(old) != DATA_SIZE:
        old = None  # (another size: read it all)
    esp = esptool.cmds.detect_chip(port, 115200)
    esp = esp.run_stub()
    try:
        esp.change_baud(921600)
        on_chip = esp.flash_md5sum(DATA_OFFSET, DATA_SIZE)
        if old is not None and md5(old) == on_chip:
            print(f"Data partition unchanged since {os.path.relpath(last)}: not read again")
            return 0
        if old is None or os.environ.get("FORCE_SAVE"):
            print(f"Saving the whole data partition to {out} (~{DATA_SIZE / RATE:.0f} s)")
            data = esp.read_flash(DATA_OFFSET, DATA_SIZE)
        else:
            data = bytearray(old)
            blocks = []
            for p in range(0, DATA_SIZE, PIECE):
                if esp.flash_md5sum(DATA_OFFSET + p, PIECE) == md5(old[p:p + PIECE]):
                    continue
                for b in range(p, p + PIECE, BLOCK):
                    if esp.flash_md5sum(DATA_OFFSET + b, BLOCK) != md5(old[b:b + BLOCK]):
                        blocks.append(b)
            print(f"Saving the data partition to {out}: {len(blocks)} changed 4 KB blocks since "
                  f"{os.path.relpath(last)} (~{len(blocks) * BLOCK / RATE:.0f} s)")
            for b in blocks:
                data[b:b + BLOCK] = esp.read_flash(DATA_OFFSET + b, BLOCK)
            data = bytes(data)
        if md5(data) != on_chip:
            print("The copy doesn't match the chip's checksum")
            return 1
        os.makedirs(out, exist_ok=True)
        with open(os.path.join(out, "spiffs.bin"), "wb") as f:
            f.write(data)
        with open(os.path.join(out, "spiffs.bin.md5"), "w") as f:
            f.write(on_chip + "  spiffs.bin\n")
        return 0
    finally:
        if hasattr(esptool.cmds, "reset_chip"):
            esptool.cmds.reset_chip(esp, "hard-reset")
        else:
            esp.hard_reset()
        esp._port.close()


if __name__ == "__main__":
    sys.exit(main())
