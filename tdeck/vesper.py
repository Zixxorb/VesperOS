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

# Every C++ file gets src/tdeck/tdeck_platform.h first (like the SF32's sf32_platform.h). An
# absolute path: libraries compile from other folders. (A list item: SCons quotes the spaces.)
env.Append(CXXFLAGS=["-include", os.path.realpath(os.path.join(root, "src", "tdeck", "tdeck_platform.h"))])  # type: ignore

# MeshCore's companion files, built from copies with Vesper's changes (tools/gen_meshcore.py: the
# contact-save timing, vesperFlushContacts, the_mesh in PSRAM) in .pio/gen, searched first
# (platformio.ini: -I .pio/gen). MeshCore's own files are never changed.
import sys
sys.path.insert(0, os.path.join(root, "tools"))
import gen_meshcore  # noqa: E402
# The phone's frames sent by a task of their own (and several contacts a loop pass): the debug
# build only, until it has passed the phone test (2026-12-04)
ble_task = env["PIOENV"] == "tdeck_debug"  # type: ignore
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
