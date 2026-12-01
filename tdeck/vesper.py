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

# MeshCore's companion main.cpp, built from a copy with its one "MyMesh the_mesh(...)" line made a
# PSRAM allocation (tdeck_platform.h: the_mesh is *the_mesh_p everywhere). The copy is made here,
# in the build folder, at each build; MeshCore's own file is never changed. If MeshCore's line ever
# differs, the build stops rather than guess.
MESH_LINE = "MyMesh the_mesh(radio_driver, fast_rng, rtc_clock, tables, store);"
MESH_NEW = ("MyMesh* the_mesh_p = tdeck_make_mesh(radio_driver, fast_rng, rtc_clock, tables, store);"
            "  // (Vesper, T-Deck: in PSRAM; vesper.py)")
main_src = os.path.join(root, "lib", "MeshCore", "examples", "companion_radio", "main.cpp")
gen_dir = os.path.join(env.subst("$PROJECT_DIR"), ".pio", "gen")  # type: ignore
os.makedirs(gen_dir, exist_ok=True)
text = open(main_src).read()
if text.count(MESH_LINE) != 1:
    raise SystemExit("vesper.py: MeshCore's main.cpp no longer has '%s' once: check the PSRAM change" % MESH_LINE)
helper = (
    "#include <new>\n#include <esp_heap_caps.h>\n"
    "template <typename... A> static MyMesh* tdeck_make_mesh(A&... a) {  // PSRAM, else internal RAM as before\n"
    "  void* m = heap_caps_malloc(sizeof(MyMesh), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);\n"
    "  return m ? new (m) MyMesh(a...) : new MyMesh(a...);\n"
    "}\n")
out = text.replace(MESH_LINE, helper + '#line %d "%s"\n' % (text[:text.index(MESH_LINE)].count("\n") + 1, main_src) + MESH_NEW)
out = '#line 1 "%s"\n' % main_src + out
gen_main = os.path.join(gen_dir, "companion_main.cpp")
if not os.path.exists(gen_main) or open(gen_main).read() != out:
    open(gen_main, "w").write(out)
