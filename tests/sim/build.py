#!/usr/bin/env python3
"""Builds the PC simulator: Vesper's real screens and MeshCore's real code as one 32-bit Linux
program per board, with stand-ins for the hardware (README.md here).

  tests/sim/build.py [tdeck|sf32] [--san|--hard]    -> the program's path (its last line)

--san: with AddressSanitizer and UndefinedBehaviorSanitizer (slower; finds memory mistakes).
--hard: what those can't see: text too long for its field inside a struct or class stops the program,
and variables nobody set start as rubbish (so what they'd change is wrong every time, not now and then).
Work files go to $SIM_DIR (default: ~/.cache/vesper-sim), nothing into the project."""
import argparse
import hashlib
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
MC = ROOT / "lib" / "MeshCore"
WORK = Path(os.environ.get("SIM_DIR", Path.home() / ".cache" / "vesper-sim"))
JOBS = int(os.environ.get("J", max(2, (os.cpu_count() or 4) // 2)))

# What the firmware must not reach on the PC. Files: only through sim_files.cpp's wrappers.
WRAP = ["open64", "stat64", "opendir", "readdir64", "mkdir", "unlink", "rmdir", "rename", "statfs64",
        "time", "gettimeofday", "settimeofday"]
# The display's calls for a scrolling list, noted on the way (sim_text.cpp), so its rows are found on the screen.
WRAP += ["_ZN11SF32Display" + n for n in ("10beginLayerEib", "11resumeLayerEv", "8endLayerEv", "9clearRowsEii",
                                          "12composeLayerEiiiii", "14composeSpritesEiiiii", "11composeListEiii",
                                          "13setCursorFineEfi")]
FORBIDDEN = set("""open openat openat64 creat creat64 fopen fopen64 freopen remove truncate truncate64 stat lstat lstat64
  symlink link chmod chown readdir scandir nftw nftw64 statfs system popen fork vfork execl execlp execv execvp execve posix_spawn
  kill reboot socket connect bind listen sendto sendmsg send recv clock_gettime clock_settime usleep nanosleep sleep
  mmap mmap64 ioctl dlopen pthread_create""".split())

MESHCORE = """src/Packet.cpp src/Dispatcher.cpp src/Mesh.cpp src/Utils.cpp src/Identity.cpp
  src/helpers/AdvertDataHelpers.cpp src/helpers/ClientACL.cpp src/helpers/CommonCLI.cpp src/helpers/CommonGpsPrefs.cpp
  src/helpers/CommonRadioPrefs.cpp src/helpers/ConfigSerializer.cpp src/helpers/DynamicConfigSerializer.cpp
  src/helpers/IdentityStore.cpp src/helpers/RegionMap.cpp src/helpers/StaticPoolPacketManager.cpp
  src/helpers/TransportKeyStore.cpp src/helpers/TxtDataHelpers.cpp src/helpers/ui/MomentaryButton.cpp
  src/helpers/BaseChatMesh.cpp src/helpers/ArduinoSerialInterface.cpp""".split()  # (lib/SConscript's list)


def version():
    return re.search(r'#define VESPER_VERSION "([^"]+)"', (ROOT / "src/platform/variant.h").read_text()).group(1)


def sources(board, gen):
    s = [MC / f for f in MESHCORE]
    s += sorted((MC / "lib/ed25519").glob("*.c"))
    s += sorted((ROOT / "lib/Crypto").glob("*.cpp")) + sorted((ROOT / "lib/CayenneLPP").glob("*.cpp"))
    s += [gen / f for f in ("main.cpp", "MyMesh.cpp", "DataStore.cpp")]
    s += [ROOT / "src/companion_ui/UITask.cpp"] + sorted((ROOT / "src/vesper").glob("*.cpp"))
    s += sorted((ROOT / "src/qrcodegen").glob("*.c")) + sorted((ROOT / "src/qrcodegen").glob("*.cpp"))
    s += [ROOT / "src/platform" / f for f in ("SF32Display.cpp", "SF32TouchInput.cpp", "SF32RTCClock.cpp")]
    s += [ROOT / "src/arduino" / f for f in ("Arduino.cpp", "FS.cpp")]
    s += sorted((HERE / "common").glob("*.cpp")) + sorted((HERE / board).glob("*.cpp"))
    return s


def flags(board, gen, san):
    inc = [HERE / board, HERE / board / "compat", HERE / "common", HERE / "common/compat", gen]
    if board == "tdeck":
        inc += [ROOT / "src/tdeck", ROOT / "src/platform"]
    else:
        inc += [ROOT / "src/platform"]
    inc += [ROOT / "src/companion_ui", ROOT / "src/arduino", MC / "examples/companion_radio", MC / "src",
            MC / "lib/ed25519", ROOT / "lib/Crypto", ROOT / "lib/CayenneLPP", ROOT / "lib/base64"]
    # As the boards: 32-bit, char unsigned (MeshCore's KEY_ codes are above 0x7F)
    f = ["-m32", "-funsigned-char", "-D_FILE_OFFSET_BITS=64", "-g", "-O2" if san in ("hard", "zero") else "-O1", "-w", "-MMD", "-ffunction-sections", "-fdata-sections"]
    # (no vptr check: it wants MeshCore's LocationProvider, which nothing here implements, to be linked)
    f += ["-fsanitize=address,undefined", "-fno-sanitize=vptr", "-fno-sanitize-recover=undefined", "-fno-omit-frame-pointer"] if san is True else []
    f += ["-U_FORTIFY_SOURCE"]  # (some Linuxes turn it on by themselves; it hides mistakes from --san)
    f += ["-D_FORTIFY_SOURCE=3", "-fstack-protector-strong", "-D_GLIBCXX_ASSERTIONS",
          "-ftrivial-auto-var-init=" + ("pattern" if san == "hard" else "zero")] if san in ("hard", "zero") else []  # (zero: checks.py compares them)
    f += ["-D" + d for d in ("SF32_COMPANION", "RP2040_PLATFORM", "VESPER_SIM", "NDEBUG", "ED25519_NO_SEED", f'VESPER_VERSION="{version()}"')]
    if board == "tdeck":
        f += ["-DVESPER_TDECK", "-DVESPER_PM"]
    f += [x for i in inc for x in ("-I", str(i))]
    return f


def pre(board):  # (force-included into C++: what a board's build gives every file)
    return ["-include", str(HERE / board / "sim_board.h")]


def compile_one(cc_cache, src, out, cmd):
    """Compiles when the source, a header it used or the command changed."""
    stamp = hashlib.sha256("\0".join(cmd).encode()).hexdigest()
    dep, key = out.with_suffix(".d"), out.with_suffix(".key")
    if out.exists() and dep.exists() and key.exists() and key.read_text() == stamp:
        files = re.split(r"(?<!\\)\s+", dep.read_text().split(":", 1)[1].replace("\\\n", " ").strip())
        t = out.stat().st_mtime
        try:
            if all(Path(f.replace("\\ ", " ")).stat().st_mtime <= t for f in files if f):
                return None
        except FileNotFoundError:
            pass
    r = subprocess.run(cc_cache + cmd + ["-c", str(src), "-o", str(out)], capture_output=True, text=True)
    if r.returncode:
        return f"{src}:\n{r.stderr[:6000]}"
    key.write_text(stamp)
    return None


def check_calls(objs):
    """Stops if the firmware's own objects call something on the PC that isn't stood in for."""
    bad = []
    r = subprocess.run(["nm", "-A", "-u", *map(str, objs)], capture_output=True, text=True, check=True)
    for line in r.stdout.splitlines():
        obj, name = line.rsplit(None, 2)[0], line.split()[-1].split("@")[0]
        if name in FORBIDDEN:
            bad.append(f"  {name}: {Path(obj.split(':')[0]).name}")
    if bad:
        raise SystemExit("the firmware calls something real on the PC (stand in for it first):\n" + "\n".join(bad))


def build(board="tdeck", san=False, quiet=False):
    out = WORK / (board + ("-san" if san is True else "-" + san if san else ""))
    if f"{board} {san}" in os.environ.get("SIM_BUILT", "").split(","):
        return out / "sim"  # (checks.py, fuzz.py and tour.py: built once, at their start)
    obj, gen = out / "obj", out / "gen"
    obj.mkdir(parents=True, exist_ok=True)
    if not MC.exists():
        raise SystemExit("MeshCore isn't in lib/MeshCore: run ./setup.sh first")
    sys.path.insert(0, str(ROOT / "tools"))
    sys.dont_write_bytecode = True
    import gen_meshcore
    gen_meshcore.generate(str(MC / "examples/companion_radio"), str(gen))
    base = flags(board, gen, san)
    # (its cache in the work folder too, not in the user's ~/.cache/ccache; for this process only)
    os.environ.update(CCACHE_DIR=str(WORK / "ccache"), CCACHE_TEMPDIR=str(WORK / "ccache/tmp"))
    ccache = ["ccache"] if subprocess.run(["which", "ccache"], capture_output=True).returncode == 0 else []
    jobs = []
    for s in sources(board, gen):
        o = obj / (hashlib.md5(str(s).encode()).hexdigest()[:8] + "_" + s.stem + ".o")
        cmd = ["gcc", "-std=gnu11"] + base if s.suffix == ".c" else ["g++", "-std=gnu++17"] + base + pre(board)
        if san is True and "ed25519" in s.parts:  # (its carries shift negative numbers left: how that code is written everywhere)
            cmd = cmd + ["-fno-sanitize=shift-base"]
        if "CayenneLPP" in s.parts:
            cmd = ["g++", "-std=gnu++17", "-include", "cstdint"] + base
        jobs.append((s, o, cmd))
    with ThreadPoolExecutor(JOBS) as ex:
        errors = [e for e in ex.map(lambda j: compile_one(ccache, *j), jobs) if e]
    if errors:
        raise SystemExit("\n".join(errors[:6]) + (f"\n... and {len(errors) - 6} more files" if len(errors) > 6 else ""))
    check_calls([o for s, o, _ in jobs if HERE / "common" not in s.parents])
    exe = out / "sim"
    if not exe.exists() or any(o.stat().st_mtime > exe.stat().st_mtime for _, o, _ in jobs):
        link = ["g++", "-m32", "-Wl,--gc-sections"] + (["-fsanitize=address,undefined"] if san is True else [])
        link += [f"-Wl,--wrap={w}" for w in WRAP] + [str(o) for _, o, _ in jobs] + ["-o", str(exe)]
        r = subprocess.run(link, capture_output=True, text=True)
        if r.returncode:
            miss = sorted(set(re.findall(r"undefined reference to `([^']+)'", r.stderr)))
            raise SystemExit("link:\n" + ("\n".join("  missing " + m for m in miss) or r.stderr[-4000:]))
    if not quiet:
        print(exe)
    return exe


def once(board, san):
    """builds it, and leaves it at that for this program and the ones it starts"""
    exe = build(board, san, quiet=True)
    os.environ["SIM_BUILT"] = os.environ.get("SIM_BUILT", "") + f",{board} {san}"
    return exe


if __name__ == "__main__":
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("board", nargs="?", default="tdeck", choices=["tdeck", "sf32"])
    a.add_argument("--san", action="store_true")
    a.add_argument("--hard", action="store_true")
    a = a.parse_args()
    build(a.board, "hard" if a.hard else a.san)
