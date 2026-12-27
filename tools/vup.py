#!/usr/bin/env python3
"""Vesper update packages (.vup): a firmware image with a signed header, for the Vesper app to send
to a board over Bluetooth (src/vesper/UpdatePackage.h has the format; the board checks it).

  vup.py keygen                 make the release signing key (once): the private key goes to
                                ~/.config/vesper/update-signing.key (mode 600, never in the repo),
                                the public key into src/vesper/UpdateKey.h
  vup.py pack --board tdeck --kind companion --variant pm --elf firmware.elf [--partitions
         partitions.bin --want-partitions normal/partitions.bin] firmware.bin OUT.vup
                                check the image (as the flash scripts do), then sign it
  vup.py show FILE.vup          what a package says, its hash and signature checked

The key: $VESPER_UPDATE_KEY (64 hex characters: CI's secret) or the key file. Needs the
`cryptography` package (tdeck/.tools-venv has it; CI installs it).

The boards it packs for: BOARDS below. A new one: its name (what it says as id=, src/vesper/BoardInfo.h),
its program slot, its builds, and its own checks; the app needs no change.

The checks before signing are the only guard a Bluetooth update has (no PC in between to look
at the build). The T-Deck's are the flash scripts' (tdeck/flash.sh, tdeck-pm/flash.sh) and more:
  - tdeckStorageBegin in it: a firmware from before the LittleFS data partition erases the
    identity (2026-12-04 nearly lost it that way)
  - no debug tools (tdeck_shot_poll, the debug build's mark): never on a normal node
  - the Bluetooth update itself in it (vesper_ble_services): one without could only be undone by USB
  - the battery-saving build (pm): its freeze detector (tdeck_watch_start), and its partition table
    the normal build's (an update writes the program only)
"""
import hashlib
import os
import re
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
KEY_FILE = os.path.expanduser("~/.config/vesper/update-signing.key")
KEY_HEADER = os.path.join(ROOT, "src", "vesper", "UpdateKey.h")
NM = os.environ.get("VUP_NM") or os.path.expanduser("~/.platformio/packages/toolchain-xtensa-esp32s3/bin/xtensa-esp32s3-elf-nm")

MAGIC = b"VUP1"
HEADER_LEN = 184
SIGNED_LEN = 120
DEBUG_MARK = b"VESPER-DEBUG-BUILD-MARK"


def die(msg):
    print("vup.py: " + msg, file=sys.stderr)
    sys.exit(1)


def ed25519():
    try:
        from cryptography.hazmat.primitives.asymmetric import ed25519 as e
        return e
    except ImportError:
        die("needs the cryptography package (tdeck/.tools-venv/bin/python, or pip install cryptography)")


def raw_public(pub):
    from cryptography.hazmat.primitives import serialization as s
    return pub.public_bytes(s.Encoding.Raw, s.PublicFormat.Raw)


def load_key():
    e = ed25519()
    h = os.environ.get("VESPER_UPDATE_KEY", "").strip()
    if not h:
        if not os.path.exists(KEY_FILE):
            die("no signing key: set VESPER_UPDATE_KEY or make one with `vup.py keygen`")
        h = open(KEY_FILE).read().strip()
    if not re.fullmatch(r"[0-9a-fA-F]{64}", h):
        die("the signing key isn't 64 hex characters")  # (never printed)
    return e.Ed25519PrivateKey.from_private_bytes(bytes.fromhex(h))


def board_public_key():  # the one the firmware checks against (src/vesper/UpdateKey.h)
    t = open(KEY_HEADER).read()
    return bytes(int(x, 16) for x in re.findall(r"0x([0-9a-fA-F]{2})", t.split("{", 1)[1].split("}", 1)[0]))


def keygen():
    e = ed25519()
    if os.path.exists(KEY_FILE):
        die(KEY_FILE + " is already there: a new key would stop every node from taking updates "
            "signed with it (delete it by hand first if that's really wanted)")
    k = e.Ed25519PrivateKey.generate()
    from cryptography.hazmat.primitives import serialization as s
    seed = k.private_bytes(s.Encoding.Raw, s.PrivateFormat.Raw, s.NoEncryption())
    os.makedirs(os.path.dirname(KEY_FILE), mode=0o700, exist_ok=True)
    fd = os.open(KEY_FILE, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, "w") as f:
        f.write(seed.hex() + "\n")
    write_header(raw_public(k.public_key()))
    print("Signing key made: " + KEY_FILE + " (private: keep a backup, never commit it)")
    print("Public key written to " + os.path.relpath(KEY_HEADER, ROOT))


def write_header(pub):
    rows = ", ".join("0x%02x" % b for b in pub)
    open(KEY_HEADER, "w").write(
        "#pragma once\n"
        "// Vesper's release signing key, the public half (tools/vup.py keygen made it; the private half\n"
        "// stays with the maintainer and CI's secret, never here). A board takes an update over Bluetooth\n"
        "// only if it's signed with this key (src/vesper/UpdatePackage.h).\n"
        "#include <stdint.h>\n\n"
        "namespace vesper {\n"
        "constexpr uint8_t UPDATE_PUBLIC_KEY[32] = {%s};\n"
        "}  // namespace vesper\n" % rows)


def symbols(elf):
    try:
        out = subprocess.run([NM, elf], capture_output=True, text=True, check=True).stdout
    except (OSError, subprocess.CalledProcessError) as ex:
        die("can't read the build's symbols (%s): %s" % (elf, ex))
    return out  # (all of nm's output: names are C++-mangled, so checked as parts, as flash.sh's grep does)


def check_tdeck(variant, elf, image, partitions, want_partitions):
    syms = symbols(elf)
    if "tdeckStorageBegin" not in syms:
        die("refused: this firmware predates the LittleFS data partition and would erase the identity")
    if "tdeck_shot_poll" in syms or DEBUG_MARK in image:
        die("refused: a debug build (its tools never go on a normal node)")
    if "vesper_ble_services" not in syms:
        die("refused: no Bluetooth update in it (a node with it could only be updated by USB again)")
    if variant == "pm":
        if "tdeck_watch_start" not in syms:
            die("refused: the battery-saving build without its freeze detector")
        if not partitions or not want_partitions:
            die("the battery-saving build: give --partitions and --want-partitions (the normal build's)")
        if open(partitions, "rb").read() != open(want_partitions, "rb").read():
            die("refused: its partition table differs from the normal build's")
    if not image or image[0] != 0xE9:
        die("refused: not an ESP32 program image")


# board: its program slot's size, its builds, and what's checked before anything is signed for it
BOARDS = {
    "tdeck": {"slot": 0x640000, "variants": ("pm", "arduino"), "check": check_tdeck},
}


def name16(s):
    b = s.encode()
    if len(b) > 16:
        die("too long for the header (16 bytes): " + s)
    return b + b"\0" * (16 - len(b))


def version_from_source():
    t = open(os.path.join(ROOT, "src", "platform", "variant.h")).read()
    return re.search(r'#define VESPER_VERSION "([^"]+)"', t).group(1)


def pack(args):
    opts = {}
    rest = []
    i = 0
    while i < len(args):
        if args[i].startswith("--"):
            opts[args[i][2:]] = args[i + 1]
            i += 2
        else:
            rest.append(args[i])
            i += 1
    if len(rest) != 2:
        die("pack: firmware.bin OUT.vup (see the top of tools/vup.py)")
    board, kind, variant = opts.get("board", ""), opts.get("kind", ""), opts.get("variant", "")
    b = BOARDS.get(board)
    if not b or kind != "companion" or variant not in b["variants"]:
        die("pack: --kind companion, and one of: " + "; ".join(
            "--board %s --variant %s" % (k, "|".join(v["variants"])) for k, v in BOARDS.items()))
    if "elf" not in opts:
        die("pack: --elf (the build's firmware.elf, to check it)")
    version = opts.get("version") or version_from_source()
    image = open(rest[0], "rb").read()
    b["check"](variant, opts["elf"], image, opts.get("partitions"), opts.get("want-partitions"))
    if len(image) > b["slot"]:
        die("refused: bigger than the board's program slot")
    key = load_key()
    pub = raw_public(key.public_key())
    if pub != board_public_key():
        die("the signing key isn't the one in src/vesper/UpdateKey.h: boards would refuse it")
    h = (MAGIC + struct.pack("<HH", HEADER_LEN, 1) + name16(board) + name16(kind) + name16(variant)
         + name16(version) + struct.pack("<II", len(image), 0) + hashlib.sha256(image).digest() + pub[:8])
    assert len(h) == SIGNED_LEN
    h += key.sign(h)
    assert len(h) == HEADER_LEN
    with open(rest[1], "wb") as f:
        f.write(h + image)
    print("%s: %s %s (%s) %s, %d bytes, signed" % (rest[1], board, kind, variant, version, len(image)))


def show(path):
    d = open(path, "rb").read()
    if len(d) < HEADER_LEN or d[:4] != MAGIC:
        die("not a Vesper update package")
    h = d[:HEADER_LEN]
    n = lambda o: h[o:o + 16].split(b"\0")[0].decode(errors="replace")
    size, flags = struct.unpack("<II", h[72:80])
    print("board %s, kind %s, build %s, version %s, %d bytes" % (n(8), n(24), n(40), n(56), size))
    img = d[HEADER_LEN:]
    whole = len(img) == size and hashlib.sha256(img).digest() == h[80:112]
    print("image: %s" % ("whole, hash right" if whole else "DAMAGED (size or hash)"))
    e = ed25519()
    pub = board_public_key()
    try:
        e.Ed25519PublicKey.from_public_bytes(pub).verify(h[120:184], h[:SIGNED_LEN])
        ok = h[112:120] == pub[:8]
    except Exception:
        ok = False
    print("signature: %s" % ("Vesper's release key" if ok else "NOT Vesper's release key"))
    sys.exit(0 if ok and whole else 1)


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[:1] == ["keygen"]:
        keygen()
    elif a[:1] == ["pack"]:
        pack(a[1:])
    elif a[:1] == ["show"] and len(a) == 2:
        show(a[1])
    else:
        print(__doc__)
        sys.exit(1)
