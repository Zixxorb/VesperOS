#!/usr/bin/env python3
"""MeshCore's companion_radio files (main.cpp, MyMesh.*, DataStore.*, NodePrefs.h,
AbstractUITask.h), copied into a build folder with Vesper's few changes. Both boards' builds
run it (tdeck/vesper.py, lib/SConscript): MeshCore's own files are never changed, and every
change below must match MeshCore's text exactly once or the build stops rather than guess
(a new MeshCore version: check them).

The changes:
- Contact refreshes saved within 5 minutes of the first one (VESPER_CONTACTS_REFRESH_MS), not
  5 s after the last: each advert heard from a known contact (and a learned path, a message's
  sync time) rewrote the whole contacts file (~49 KB on the T-Deck) 5 s later, a flash write and
  a main-loop pause each time; and MeshCore's timer restarts on each change, so a longer delay
  alone could put the save off for as long as adverts keep coming. Here the first refresh sets
  the time and later ones don't move it. Changes from the app (add, remove, reset path) keep
  MeshCore's 5 s. (LittleFS commits a file at close, so a power cut mid-save keeps the old one.)
  The idea of separate windows for refreshes and edits is from wadamesh (its notes measured
  multi-second stalls from these rewrites); this is our own code.
- MyMesh::vesperFlushContacts(): pending contact changes saved now (before a reboot or
  power-off from Vesper's own menus: MeshCore's own reboot command already does).
- T-Deck only (psram_mesh): the_mesh made in PSRAM (tdeck_platform.h maps the_mesh to
  *the_mesh_p): ~97 KB of internal RAM back for Wi-Fi and Bluetooth.

generate(src_dir, out_dir, psram_mesh) -> the folder's files, written only when they change.
"""
import os

FILES = ["AbstractUITask.h", "DataStore.cpp", "DataStore.h", "main.cpp", "MyMesh.cpp", "MyMesh.h", "NodePrefs.h"]
REFRESH_MS = 300000


def _once(text, old, new, what):
    if text.count(old) != 1:
        raise SystemExit("gen_meshcore.py: MeshCore's %s no longer has this once (%s): check the change" % (what, old[:70]))
    return text.replace(old, new)


def _patch_mymesh_cpp(t):
    helper = (
        "// Vesper (tools/gen_meshcore.py): a contact refreshed (an advert, a path, a sync time) is saved\n"
        "// within VESPER_CONTACTS_REFRESH_MS of the first such change; later ones don't push it back. An\n"
        "// earlier save already due (an edit from the app: 5 s) stays as it is.\n"
        "#define VESPER_CONTACTS_REFRESH_MS %dUL\n"
        "static inline void vesperContactsRefreshed(unsigned long& expiry) {\n"
        "  unsigned long due = millis() + VESPER_CONTACTS_REFRESH_MS;\n"
        "  if (!due) due = 1;\n"
        "  if (!expiry || (long)(due - expiry) < 0) expiry = due;\n"
        "}\n" % REFRESH_MS)
    t = _once(t, '#include "MyMesh.h"\n', '#include "MyMesh.h"\n' + helper, "MyMesh.cpp include")
    t = _once(t, "  if (!is_new) dirty_contacts_expiry = futureMillis(LAZY_CONTACTS_WRITE_DELAY);",
              "  if (!is_new) vesperContactsRefreshed(dirty_contacts_expiry);", "MyMesh.cpp advert refresh")
    t = _once(t, "  _serial->writeFrame(out_frame, 1 + PUB_KEY_SIZE); // NOTE: app may not be connected\n\n"
                 "  dirty_contacts_expiry = futureMillis(LAZY_CONTACTS_WRITE_DELAY);",
              "  _serial->writeFrame(out_frame, 1 + PUB_KEY_SIZE); // NOTE: app may not be connected\n\n"
              "  vesperContactsRefreshed(dirty_contacts_expiry);", "MyMesh.cpp path update")
    t = _once(t, "  // from.sync_since change needs to be persisted\n  dirty_contacts_expiry = futureMillis(LAZY_CONTACTS_WRITE_DELAY);",
              "  // from.sync_since change needs to be persisted\n  vesperContactsRefreshed(dirty_contacts_expiry);",
              "MyMesh.cpp signed message")
    return t


def _patch_mymesh_h(t):
    return _once(t, "public:\n  void savePrefs() {",
                 "public:\n"
                 "  // Vesper (tools/gen_meshcore.py): pending contact changes saved now (a reboot, a power-off)\n"
                 "  void vesperFlushContacts() { if (dirty_contacts_expiry) { saveContacts(); dirty_contacts_expiry = 0; } }\n"
                 "  void savePrefs() {", "MyMesh.h public section")


def _patch_main_psram(t):
    line = "MyMesh the_mesh(radio_driver, fast_rng, rtc_clock, tables, store);"
    helper = ("#include <new>\n#include <esp_heap_caps.h>\n"
              "template <typename... A> static MyMesh* tdeck_make_mesh(A&... a) {  // PSRAM, else internal RAM as before\n"
              "  void* m = heap_caps_malloc(sizeof(MyMesh), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);\n"
              "  return m ? new (m) MyMesh(a...) : new MyMesh(a...);\n"
              "}\n")
    return _once(t, line, helper + "MyMesh* the_mesh_p = tdeck_make_mesh(radio_driver, fast_rng, rtc_clock, tables, store);"
                 "  // (Vesper, T-Deck: in PSRAM)", "main.cpp the_mesh")


def generate_ble(src_file, out_dir):
    """MeshCore's ESP32 SerialBLEInterface.cpp (the T-Deck) with its gap between notifications
    (BLE_WRITE_MIN_INTERVAL, 60 ms) the variable vesper_ble_gap_ms (60 unless changed: TDeckBLE.cpp;
    the debug build's `blegap N`), to measure the phone sync at other gaps."""
    t = open(src_file).read()
    t = _once(t, '#include "SerialBLEInterface.h"', '#include <helpers/esp32/SerialBLEInterface.h>', "SerialBLEInterface.cpp include")
    t = _once(t, "#define  BLE_WRITE_MIN_INTERVAL   60",
              "extern volatile uint16_t vesper_ble_gap_ms;  // (Vesper, tools/gen_meshcore.py: 60 unless changed)\n"
              "#define  BLE_WRITE_MIN_INTERVAL   vesper_ble_gap_ms", "SerialBLEInterface.cpp gap")
    os.makedirs(out_dir, exist_ok=True)
    out = os.path.join(out_dir, "SerialBLEInterface.cpp")
    if not os.path.exists(out) or open(out).read() != t:
        with open(out, "w") as f:
            f.write(t)


def generate(src_dir, out_dir, psram_mesh=False):
    os.makedirs(out_dir, exist_ok=True)
    for name in FILES:
        src = os.path.join(src_dir, name)
        t = open(src).read()
        if name == "MyMesh.cpp":
            t = _patch_mymesh_cpp(t)
        elif name == "MyMesh.h":
            t = _patch_mymesh_h(t)
        elif name == "main.cpp" and psram_mesh:
            t = _patch_main_psram(t)
        if name.endswith(".cpp"):
            t = '#line 1 "%s"\n' % src + t if name not in ("MyMesh.cpp", "main.cpp") else t  # (errors in unchanged files: MeshCore's lines)
        out = os.path.join(out_dir, name)
        if not os.path.exists(out) or open(out).read() != t:
            with open(out, "w") as f:
                f.write(t)
    return [os.path.join(out_dir, n) for n in FILES]


if __name__ == "__main__":
    import sys
    generate(sys.argv[1], sys.argv[2], len(sys.argv) > 3 and sys.argv[3] == "psram")
