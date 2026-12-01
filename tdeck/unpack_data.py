#!/usr/bin/env python3
"""Unpack a saved copy of the T-Deck's data partition (board-logs/*/spiffs.bin, flash.sh) into a
folder:   unpack_data.py spiffs.bin OUT_DIR

LittleFS since 2026-11-29 (src/tdeck/TDeckStorage.cpp): read with littlefs-python (in the
tools' Python: tdeck/.tools-venv/bin/python unpack_data.py ..., made by flash.sh / tools_env.sh;
PlatformIO's mklittlefs is too old for the T-Deck's LittleFS).
Older copies are SPIFFS: PlatformIO's mkspiffs. The copies hold the node's private key
(/identity): keep OUT_DIR out of anything shared."""
import os
import subprocess
import sys

BLOCK = 4096


def main():
    img_path, out = sys.argv[1], sys.argv[2]
    img = open(img_path, "rb").read()
    os.makedirs(out, exist_ok=True)
    try:
        from littlefs import LittleFS
        fs = LittleFS(block_size=BLOCK, block_count=len(img) // BLOCK, mount=False)
        fs.context.buffer = bytearray(img)
        fs.mount()
        n = 0
        for root, _dirs, files in fs.walk("/"):
            for f in files:
                p = root.rstrip("/") + "/" + f
                with fs.open(p, "rb") as fh:
                    data = fh.read()
                dst = os.path.join(out, p.lstrip("/"))
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                open(dst, "wb").write(data)
                n += 1
        print(f"LittleFS: {n} files to {out}")
        return 0
    except ImportError:
        print("littlefs-python isn't installed (pip install littlefs-python): trying SPIFFS only")
    except Exception as e:  # not LittleFS: an older SPIFFS copy
        print(f"not LittleFS ({e}): trying SPIFFS")
    mkspiffs = os.path.expanduser("~/.platformio/packages/tool-mkspiffs/mkspiffs_espressif32_arduino")
    r = subprocess.run([mkspiffs, "-u", out, "-b", str(BLOCK), "-p", "256", "-s", str(len(img)), img_path],
                       capture_output=True, text=True)
    print("SPIFFS:", "unpacked" if r.returncode == 0 else "failed: " + r.stderr.strip())
    return r.returncode


if __name__ == "__main__":
    sys.exit(main())
