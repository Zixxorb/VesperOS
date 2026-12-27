#!/usr/bin/env python3
"""Reach the T-Deck over Wi-Fi (normal firmware; Settings > Wi-Fi > Remote access on).
The T-Deck shows its Address and Key there; the key changes each time it's switched on.

  wremote.py IP KEY STEP...      (or VESPER_IP / VESPER_KEY in the environment, then STEP...)

Steps, in order:
  shot FILE.png          screenshot
  wake / wakehard        screen on (as a key press); wakehard also sets the panel up again
  info                   what the board says it is, its build and version
  clock                  how far its clock is from the PC's (clockcheck.py's way, over Wi-Fi:
                         rougher, a few ms)
  tap X Y                tap at panel pixel X,Y (320x240)
  up|down|left|right     swipe;   press: a button press (wakes the screen)
  hold X Y MS            finger held still, then lifted;  drag X0 Y X1 MS;  vdrag X Y0 Y1 MS
  key NAME               enter, back, up, down, left, right, next, prev (trackball / keyboard)
  type TEXT              characters into an open text field
  ls                     the data files
  log                    the event log (Settings > Logs, all 20)
  cat /FILE [OUT]        a data file (not /identity, not /sf32_wifi): to OUT, or hex on screen
  sdls /PATH, sdcat /PATH [OUT]   the microSD card
  backup                 every data file it gives (no identity, Wi-Fi passwords or saved adverts) into
                         ../board-logs/DATE_tdeck_wifi_backup
  ota FIRMWARE.bin       update the firmware: backup first, refuses a debug build (checks the
                         .elf beside it and the T-Deck checks again), restarts into it
  reboot
  recovery               restarts into the recovery screen (left alone it starts normally after 2 minutes)
  .                      wait 1.2 s
e.g. wremote.py 192.168.1.42 ABCD-EFGH-JKLM press . shot menu.png"""
import hashlib, hmac, os, socket, struct, subprocess, sys, time
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305
from cryptography.hazmat.primitives.asymmetric.x25519 import X25519PrivateKey, X25519PublicKey
from cryptography.hazmat.primitives import serialization

PORT = 7337
HERE = os.path.dirname(os.path.abspath(__file__))
KEYS = {"enter": 13, "back": 27, "up": 0xB5, "down": 0xB6, "left": 0xB4, "right": 0xB7, "next": 0xF1, "prev": 0xF2}
SWIPES = {"up": 2, "down": 3, "left": 4, "right": 5, "press": 6}


class Session:
    def __init__(self, ip, key):
        k = key.replace("-", "").replace(" ", "").upper().encode()
        if len(k) != 12:
            sys.exit("the key is 12 characters, as the T-Deck shows it (ABCD-EFGH-JKLM)")
        self.s = socket.create_connection((ip, PORT), timeout=10)
        hello = self.recv_exact(53)
        if hello[:5] != b"VSPR2":
            sys.exit("not a Vesper T-Deck (or an older firmware)")
        sn, sp = hello[5:21], hello[21:53]
        cn, eph = os.urandom(16), X25519PrivateKey.generate()  # this connection's one-time key
        cp = eph.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)
        self.s.sendall(cn + cp + hmac.new(k, b"auth" + sn + cn + sp + cp, hashlib.sha256).digest())
        shared = eph.exchange(X25519PublicKey.from_public_bytes(sp))
        self.aead = ChaCha20Poly1305(hmac.new(k, b"sess" + sn + cn + shared, hashlib.sha256).digest())
        self.tx = self.rx = 0
        try:
            first = self.frame()
        except (ConnectionError, socket.timeout):
            sys.exit("refused: wrong key? (5 wrong keys turn remote access off)")
        print(first.decode())

    def recv_exact(self, n):
        b = b""
        while len(b) < n:
            c = self.s.recv(n - len(b))
            if not c:
                raise ConnectionError("closed")
            b += c
        return b

    def send(self, data):
        if isinstance(data, str):
            data = data.encode()
        ct = self.aead.encrypt(b"\0" * 4 + struct.pack("<Q", self.tx), data, None)
        self.tx += 1
        self.s.sendall(struct.pack("<H", len(ct)) + ct)

    def frame(self):
        n = struct.unpack("<H", self.recv_exact(2))[0]
        ct = self.recv_exact(n)
        pt = self.aead.decrypt(b"\x01" + b"\0" * 3 + struct.pack("<Q", self.rx), ct, None)
        self.rx += 1
        return pt

    def text(self):
        return self.frame().decode("utf-8", "replace")

    def ask(self, cmd):
        self.send(cmd)
        return self.text()

    def lines(self, cmd):
        self.send(cmd)
        return self.text_until_end()

    def text_until_end(self):
        out = []
        while True:
            t = self.text()
            if t == "END":
                return out
            out.append(t)

    def file(self, cmd):  # "CAT n" / "SDCAT n", the bytes, "END"
        self.send(cmd)
        head = self.text()
        if head.startswith("ERR"):
            return None, head
        n, data = int(head.split()[1]), b""
        while True:
            f = self.frame()
            if f == b"END" and len(data) >= max(n, 0):
                return (data if n >= 0 else None), head
            data += f


def shot(sess, out):
    from PIL import Image
    sess.send("shot")
    head = sess.text().split()
    w, h, n = map(int, head[1:4])
    if "off" in head[4:]:
        print("note: the screen is off: this is the last frame shown, not what's there now")
    data = b""
    while len(data) < n:
        data += sess.frame()
    if sess.text() != "END":
        sys.exit("screenshot: bad end")
    px = []
    for i in range(0, n, 2):
        v = data[i] | data[i + 1] << 8
        px.append((((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31))
    im = Image.new("RGB", (w, h))
    im.putdata(px)
    im.save(out)
    print("saved", out)


def rt(sess, v, wait=0.0):
    if sess.ask("rt %x" % v) != "OK":
        sys.exit("touch refused")
    time.sleep(wait)


def path(sess, x0, y0, x1, y1, ms):
    steps = max(max(abs(x1 - x0), abs(y1 - y0)) // 12, 1)
    rt(sess, (7 << 24) | (x0 << 12) | y0, ms / 1000.0 / steps)
    for k in range(1, steps + 1):
        rt(sess, (9 << 24) | ((x0 + (x1 - x0) * k // steps) << 12) | (y0 + (y1 - y0) * k // steps), ms / 1000.0 / steps)
    rt(sess, 8 << 24, 0.3)


def backup(sess):
    out = os.path.join(HERE, "..", "board-logs", time.strftime("%Y-%m-%d_%H%M") + "_tdeck_wifi_backup")
    os.makedirs(out, exist_ok=True)
    # without /bl/ (saved adverts: hundreds of tiny files that come back as nodes are heard); firmware
    # from before 1.6.0-beta.2 can't leave them out of the list, which takes it over a minute
    first = sess.ask("ls data")
    listing = sess.lines("ls") if first.startswith("ERR") else [] if first == "END" else [first] + sess.text_until_end()
    names = [l.rsplit(" ", 1)[0] for l in listing if not l.startswith("/bl/")]
    saved = 0
    for name in names:
        data, head = sess.file("cat " + name)
        if data is None:
            continue  # (refused: the identity, the Wi-Fi passwords)
        dst = os.path.join(out, name.lstrip("/"))
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        open(dst, "wb").write(data)
        saved += 1
    print(f"backup: {saved} files to {os.path.relpath(out)}")
    return saved > 0


def ota(sess, binpath):
    elf = os.path.join(os.path.dirname(binpath), "firmware.elf")
    nm = os.path.expanduser("~/.platformio/packages/toolchain-xtensa-esp32s3/bin/xtensa-esp32s3-elf-nm")
    if not os.path.exists(elf):
        sys.exit("no firmware.elf beside the .bin: can't check it isn't a debug build")
    syms = subprocess.run([nm, elf], capture_output=True, text=True).stdout
    if "tdeck_shot_poll" in syms or "tdeck_debug_build_mark" in syms:
        sys.exit("refused: that's a debug build (debug tools never go over Wi-Fi)")
    if "tdeckStorageBegin" not in syms:  # (LittleFS data partition since 2026-11-29)
        sys.exit("refused: that firmware predates the LittleFS data partition and would erase the identity")
    if not backup(sess):
        sys.exit("backup failed: not updating")
    img = open(binpath, "rb").read()
    r = sess.ask("ota %d %s" % (len(img), hashlib.sha256(img).hexdigest()))
    if r != "OK send":
        sys.exit("update refused: " + r)
    for off in range(0, len(img), 4096):
        sess.send(img[off:off + 4096])
        print(f"\r{off * 100 // len(img)}%", end="", flush=True)
    print("\r100%")
    sess.s.settimeout(90)  # (through a relay some of it is still on its way: 10 s could miss the answer)
    print(sess.text())


def main():
    args = sys.argv[1:]
    ip, key = os.environ.get("VESPER_IP"), os.environ.get("VESPER_KEY")
    if len(args) >= 2 and args[0].count(".") == 3:
        ip, key, args = args[0], args[1], args[2:]
    if not ip or not key or not args:
        sys.exit(__doc__)
    sess = Session(ip, key)
    i = 0
    while i < len(args):
        a = args[i]
        if a == ".":
            time.sleep(1.2); i += 1
        elif a == "shot":
            shot(sess, args[i + 1]); i += 2
        elif a == "clock":
            sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
            import clockcheck
            print(clockcheck.pc_offset())
            clockcheck.report(clockcheck.measure(lambda: sess.ask("clock"), 20), None); i += 1
        elif a in ("wake", "wakehard"):
            sess.send("wake hard" if a == "wakehard" else "wake"); print(sess.text()); time.sleep(0.6); i += 1
        elif a == "tap":
            x, y = int(args[i + 1]), int(args[i + 2]); i += 3
            rt(sess, (1 << 24) | (x << 12) | y, 0.4)
        elif a == "hold":
            x, y, ms = map(int, args[i + 1:i + 4]); i += 4
            rt(sess, (7 << 24) | (x << 12) | y, ms / 1000.0)
            rt(sess, 8 << 24, 0.3)
        elif a == "drag":
            x0, y, x1, ms = map(int, args[i + 1:i + 5]); i += 5
            path(sess, x0, y, x1, y, ms)
        elif a == "vdrag":
            x, y0, y1, ms = map(int, args[i + 1:i + 5]); i += 5
            path(sess, x, y0, x, y1, ms)
        elif a in SWIPES:
            rt(sess, SWIPES[a] << 24, 0.4); i += 1
        elif a == "key":
            print(sess.ask("key %x" % KEYS[args[i + 1]])); i += 2
        elif a == "type":
            print(sess.ask("type " + args[i + 1])); i += 2
        elif a == "ls":
            print("\n".join(sess.lines("ls"))); i += 1
        elif a == "info":
            print(sess.ask("info")); i += 1
        elif a == "log":
            data, head = sess.file("cat /sf32_log")
            for line in (data or b"").decode("utf-8", "replace").splitlines():
                t, _, rest = line.partition("|")
                when = time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(int(t))) if t.isdigit() and int(t) > 0 else "(no time)"
                print(when, rest.replace("\x1f", " | "))
            i += 1
        elif a in ("cat", "sdcat"):
            data, head = sess.file("%s %s" % (a, args[i + 1]))
            out = args[i + 2] if i + 2 < len(args) and not args[i + 2].startswith("/") and args[i + 2] not in SWIPES else None
            if data is None:
                print(head)
            elif out:
                open(out, "wb").write(data); print("saved", out); i += 1
            else:
                sys.stdout.write(data.decode("utf-8", "replace") if a == "sdcat" else data.hex() + "\n")
            i += 2
        elif a == "sdls":
            print("\n".join(sess.lines("sdls " + args[i + 1]))); i += 2
        elif a == "backup":
            backup(sess); i += 1
        elif a == "ota":
            ota(sess, args[i + 1]); return
        elif a in ("reboot", "recovery"):
            print(sess.ask(a)); return
        else:
            sys.exit(f"unknown step: {a}")
    try:
        sess.ask("bye")
    except Exception:
        pass


if __name__ == "__main__":
    main()
