# Pre-build: what the SF32 build gets from src/platform/variant.h and SConscript, for the T-Deck.
# VESPER_VERSION from src/platform/variant.h (one place for the version: the release workflow
# checks it), and the build date (SOURCE_DATE_EPOCH if set) as FIRMWARE_BUILD_DATE.
import os
import re
import time

Import("env")  # type: ignore

root = os.path.join(env.subst("$PROJECT_DIR"), "..")  # type: ignore
variant = open(os.path.join(root, "src", "platform", "variant.h")).read()
version = re.search(r'#define VESPER_VERSION "([^"]+)"', variant).group(1)
t = time.localtime(int(os.environ["SOURCE_DATE_EPOCH"])) if os.environ.get("SOURCE_DATE_EPOCH") else time.localtime()
date = "%d %s %d" % (t.tm_mday, "Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec".split()[t.tm_mon - 1], t.tm_year)
env.Append(CPPDEFINES=[("VESPER_VERSION", env.StringifyMacro(version)),  # type: ignore
                       ("FIRMWARE_BUILD_DATE", env.StringifyMacro(date))])

# Files from beyond ../src (MeshCore's own, the generated companion files in .pio/gen) compile into
# folders shared by every environment (.pio/build/lib, .pio/build/tdeck), while each one's build
# records them as its own. So after building another kind (the repeater after the companion) the
# next build reused objects compiled with the other's settings: a companion failed to link,
# 2026-12-19 (MeshCore's BaseChatMesh without its channels); a mismatch that still linked would
# have gone unnoticed, flashed and all. When the environment changes, those shared folders go
# (rebuilt in a minute). The environments' own folders stay.
import shutil  # noqa: E402

_build_root = env.subst("$PROJECT_BUILD_DIR")  # type: ignore
_stamp = os.path.join(_build_root, ".vesper_last_env")
_last = open(_stamp).read().strip() if os.path.exists(_stamp) else None
if _last != env["PIOENV"]:  # type: ignore
    _envs = set(env.GetProjectConfig().envs())  # type: ignore
    if os.path.isdir(_build_root):
        for _d in os.listdir(_build_root):
            _p = os.path.join(_build_root, _d)
            if os.path.isdir(_p) and _d not in _envs:
                print("vesper.py: %s (built for %s before): cleared" % (_p, _last or "another environment"))
                shutil.rmtree(_p)
    os.makedirs(_build_root, exist_ok=True)
    with open(_stamp, "w") as _f:
        _f.write(env["PIOENV"])  # type: ignore

# Every C++ file gets src/tdeck/tdeck_platform.h first (like the SF32's sf32_platform.h). An
# absolute path: libraries compile from other folders. (A list item: SCons quotes the spaces.)
env.Append(CXXFLAGS=["-include", os.path.realpath(os.path.join(root, "src", "tdeck", "tdeck_platform.h"))])  # type: ignore

# MeshCore's companion files, built from copies with Vesper's changes (tools/gen_meshcore.py: the
# contact-save timing, vesperFlushContacts, the_mesh in PSRAM) in .pio/gen, searched first
# (platformio.ini: -I .pio/gen). MeshCore's own files are never changed.
import sys
sys.path.insert(0, os.path.join(root, "tools"))
import gen_meshcore  # noqa: E402
# The phone's frames sent by a task of their own (and several contacts a loop pass): passed the
# phone test 2026-12-05 (338 contacts, all arrived, at 30 / 20 / 15 ms)
ble_task = True
gen_meshcore.generate(os.path.join(root, "lib", "MeshCore", "examples", "companion_radio"),
                      os.path.join(env.subst("$PROJECT_DIR"), ".pio", "gen"), psram_mesh=True, ble_task=ble_task)  # type: ignore
if env["PIOENV"] == "tdeck_pm":  # type: ignore  (the ESP-IDF build's light sleep: its radio check needs MeshCore's setFlag)
    gen_meshcore.generate_radiolib(os.path.join(root, "lib", "MeshCore", "src", "helpers", "radiolib", "RadioLibWrappers.cpp"),
                                   os.path.join(env.subst("$PROJECT_DIR"), ".pio", "gen"))  # type: ignore
gen_meshcore.generate_ble(os.path.join(root, "lib", "MeshCore", "src", "helpers", "esp32", "SerialBLEInterface.cpp"),
                          os.path.join(env.subst("$PROJECT_DIR"), ".pio", "gen"), tx_task=ble_task)  # type: ignore

# The drawing code compiled for speed (-O2; the framework builds everything -Os, for size): the
# Starlit's shapes, the UI that calls them and the panel's send. (Measured 2026-12-04: debug PETPRIM.)
SPEED_FILES = ("*/platform/SF32Display.cpp", "*/companion_ui/UITask.cpp", "*/tdeck/TDeckPanel.cpp")


def _for_speed(benv, node):  # (the environment the file is built with: library paths included)
    return benv.Object(node, CCFLAGS=benv["CCFLAGS"] + ["-O2", "-fno-gcse"])  # (later than -Os: it wins. -fno-gcse: without it GCC 8.4 crashes on some float code here, "insn does not satisfy its constraints")


if not os.environ.get("VESPER_SIZE_ONLY"):  # (VESPER_SIZE_ONLY=1 ./build.sh: everything -Os, to compare)
    for _pat in SPEED_FILES:
        env.AddBuildMiddleware(_for_speed, _pat)  # type: ignore
