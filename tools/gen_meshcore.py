#!/usr/bin/env python3
"""MeshCore's companion_radio files (main.cpp, MyMesh.*, DataStore.*), copied into a build folder
with Vesper's few changes. Both boards' builds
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
- A remote admin's CLI command reaches the board's commands with a timestamp of at least 1 (0
  means a local command: the app or the USB console).
- main.cpp: the UI task made there, as up to MeshCore 1.18 (1.19's variants declare it in their
  target.h, which would pull our UI into every file that includes target.h).
- MyMesh::getRecentlyHeard(): MeshCore 1.18's, put back (1.19 removed it; our Ping, Status and
  Discovery pages list the recently heard from it, and it reads MyMesh's private advert_paths).
- T-Deck only (psram_mesh): up to 6 contacts handed to the phone a loop pass (its BLE interface
  sends them from a task of its own: generate_ble).
- T-Deck only (psram_mesh): the_mesh made in PSRAM (tdeck_platform.h maps the_mesh to
  *the_mesh_p): ~97 KB of internal RAM back for Wi-Fi and Bluetooth.

generate(src_dir, out_dir, psram_mesh) -> the folder's files, written only when they change.
"""
import os

FILES = ["DataStore.cpp", "DataStore.h", "main.cpp", "MyMesh.cpp", "MyMesh.h"]
# Copied up to MeshCore 1.18, moved into src/helpers by 1.19: an old copy left in the build folder
# (searched first) would hide the new one, so it's removed.
STALE = ["AbstractUITask.h", "NodePrefs.h"]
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
    # a remote admin's CLI command (from a contact allowed remote CLI) never with timestamp 0: 0
    # means "local" (the app, the USB console) to the board's own commands (the Vesper app's
    # settings, the SF32's console tools), and a packet can carry any timestamp
    t = _once(t, "    if (!handleCommand(text, sender_timestamp, reply)) {",
              "    if (!handleCommand(text, sender_timestamp ? sender_timestamp : 1, reply)) {",
              "MyMesh.cpp remote CLI")
    # MeshCore 1.18's getRecentlyHeard(), which 1.19 removed (see the notes at the top)
    t += ("\n// Vesper (tools/gen_meshcore.py): MeshCore 1.18's, as it was (1.19 removed it)\n"
          "static int vesper_sort_by_recent(const void *a, const void *b) {\n"
          "  return ((AdvertPath *) b)->recv_timestamp - ((AdvertPath *) a)->recv_timestamp;\n"
          "}\n\n"
          "int MyMesh::getRecentlyHeard(AdvertPath dest[], int max_num) {\n"
          "  if (max_num > ADVERT_PATH_TABLE_SIZE) max_num = ADVERT_PATH_TABLE_SIZE;\n"
          "  qsort(advert_paths, ADVERT_PATH_TABLE_SIZE, sizeof(advert_paths[0]), vesper_sort_by_recent);\n\n"
          "  for (int i = 0; i < max_num; i++) {\n"
          "    dest[i] = advert_paths[i];\n"
          "  }\n"
          "  return max_num;\n"
          "}\n")
    return t


def _patch_mymesh_h(t):
    return _once(t, "  void enterCLIRescue() override;\n  void savePrefs() override {",
                 "  void enterCLIRescue() override;\n"
                 "  // Vesper (tools/gen_meshcore.py): pending contact changes saved now (a reboot, a power-off)\n"
                 "  void vesperFlushContacts() { if (dirty_contacts_expiry) { saveContacts(); dirty_contacts_expiry = 0; } }\n"
                 "  // Vesper: MeshCore 1.18's, put back (MyMesh.cpp's end)\n"
                 "  int getRecentlyHeard(AdvertPath dest[], int max_num);\n"
                 "  void savePrefs() override {", "MyMesh.h public section")


def _patch_mymesh_contacts_burst(t):
    # T-Deck only (its BLE interface: isWriteBusy() is "the queue nearly full", see BLE_TX_TASK):
    # up to 6 contacts handed over a pass instead of 1
    return _once(t, "  } else if (_iter_started              // check if our ContactsIterator is 'running'\n"
                    "             && !_serial->isWriteBusy() // don't spam the Serial Interface too quickly!\n  ) {",
                 "  } else for (int vesper_k = 0; vesper_k < 6 && _iter_started && !_serial->isWriteBusy(); vesper_k++) {"
                 "  // (Vesper: several contacts a pass, while the send queue has room)",
                 "MyMesh.cpp contacts iterator")


def _patch_main_ui(t):
    return _once(t, "/* GLOBAL OBJECTS */\n",
                 "/* GLOBAL OBJECTS */\n"
                 "#ifdef DISPLAY_CLASS  // (Vesper, tools/gen_meshcore.py: here, as up to MeshCore 1.18)\n"
                 "  #include \"UITask.h\"\n"
                 "  UITask ui_task(&board, &display);\n"
                 "#endif\n", "main.cpp global objects")


def _patch_main_psram(t):
    line = "MyMesh the_mesh(radio_driver, fast_rng, rtc_clock, tables, store);"
    helper = ("#include <new>\n#include <esp_heap_caps.h>\n"
              "template <typename... A> static MyMesh* tdeck_make_mesh(A&... a) {  // PSRAM, else internal RAM as before\n"
              "  void* m = heap_caps_malloc(sizeof(MyMesh), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);\n"
              "  return m ? new (m) MyMesh(a...) : new MyMesh(a...);\n"
              "}\n")
    return _once(t, line, helper + "MyMesh* the_mesh_p = tdeck_make_mesh(radio_driver, fast_rng, rtc_clock, tables, store);"
                 "  // (Vesper, T-Deck: in PSRAM)", "main.cpp the_mesh")


BLE_TX_TASK = r"""
// Vesper (tools/gen_meshcore.py): frames to the phone sent by a task of their own (vesper_ble_tx),
// vesper_ble_gap_ms apart, not one per pass of the main loop: a full contact download was two loop
// passes a contact (~60 ms: 323 contacts in 19-21 s at a 30 ms gap; with the task 338 in 11.6 s,
// 8.3 s at 20 ms, measured 2026-12-05). The queue holds 8; while
// contacts stream, isWriteBusy() keeps 2 free for anything else (a message, a push).
#include <freertos/task.h>
extern volatile uint16_t vesper_ble_gap_ms;
struct VesperBleFrame { uint8_t len; uint8_t buf[MAX_FRAME_SIZE]; };
struct VesperBleTx { BLECharacteristic** chr; bool* connected; };
static QueueHandle_t vesper_ble_q = NULL;
static TaskHandle_t vesper_ble_task = NULL;
#define VESPER_BLE_QUEUE 8
#define VESPER_BLE_ROOM  2
volatile unsigned long vesper_ble_sent = 0, vesper_ble_dropped = 0;  // (debug: frames sent, frames the queue had no room for)
volatile unsigned long vesper_ble_burst_n = 0, vesper_ble_burst_ms = 0;  // (debug: the last burst, frames less than 3 s apart)
static void vesper_ble_tx(void* p) {
  VesperBleTx* c = (VesperBleTx*)p;
  VesperBleFrame f;
  unsigned long last = 0, burst_at = 0;
  for (;;) {
    if (xQueueReceive(vesper_ble_q, &f, portMAX_DELAY) != pdTRUE) continue;
    if (millis() - last > 3000) { burst_at = millis(); vesper_ble_burst_n = 0; }
    while (millis() - last < vesper_ble_gap_ms) vTaskDelay(1);
    if (!*c->connected) continue;
    (*c->chr)->setValue(f.buf, f.len);
    (*c->chr)->notify();
    last = millis();
    vesper_ble_sent++;
    vesper_ble_burst_n++;
    vesper_ble_burst_ms = last - burst_at;
  }
}
"""


def generate_ble(src_file, out_dir, tx_task=False):
    """MeshCore's ESP32 SerialBLEInterface.cpp (the T-Deck) with its gap between notifications
    (BLE_WRITE_MIN_INTERVAL, 60 ms) the variable vesper_ble_gap_ms (20 unless changed: TDeckBLE.cpp;
    the debug build's `blegap N`), and its frames to the phone sent by a task of their own
    (BLE_TX_TASK above), not from the main loop."""
    t = open(src_file).read()
    # the name phones see: 20 bytes at most, cut on a character boundary. "MeshCore-" + a long node
    # name (About > Name takes 31) didn't fit the advert: phones listed the board as "ESP32"
    # (MeshCore issue 1769). The mesh name itself is untouched.
    t = _once(t, '  sprintf(dev_name, "%s%s", prefix, name);\n',
              '  sprintf(dev_name, "%s%s", prefix, name);\n'
              '  if (strlen(dev_name) > 20) {  // (Vesper: the advert holds 20, MeshCore issue 1769)\n'
              '    int k = 20;\n'
              '    while (k > 0 && (dev_name[k] & 0xC0) == 0x80) k--;\n'
              '    dev_name[k] = 0;\n'
              '  }\n', "SerialBLEInterface.cpp name cap")
    # the Vesper app's firmware update over Bluetooth (src/tdeck/TDeckUpdate.cpp): its own service on
    # the server MeshCore makes (one server only: createServer makes a new one each call)
    t = _once(t, '  pServer->getAdvertising()->addServiceUUID(SERVICE_UUID);\n}',
              '  pServer->getAdvertising()->addServiceUUID(SERVICE_UUID);\n'
              '  vesper_ble_services(pServer);  // (Vesper: the firmware update service, TDeckUpdate.cpp)\n}',
              "SerialBLEInterface.cpp update service")
    t = _once(t, '#include "SerialBLEInterface.h"',
              '#include "SerialBLEInterface.h"\nvoid vesper_ble_services(BLEServer* server);  // (Vesper: TDeckUpdate.cpp)',
              "SerialBLEInterface.cpp update service declared")
    if not tx_task:  # (the sender task: the debug build only until it's passed the phone test)
        t = _once(t, '#include "SerialBLEInterface.h"', '#include <helpers/esp32/SerialBLEInterface.h>', "SerialBLEInterface.cpp include")
        t = _once(t, "#define  BLE_WRITE_MIN_INTERVAL   60",
                  "extern volatile uint16_t vesper_ble_gap_ms;  // (Vesper, tools/gen_meshcore.py: 60 unless changed)\n"
                  "#define  BLE_WRITE_MIN_INTERVAL   vesper_ble_gap_ms", "SerialBLEInterface.cpp gap")
        t += "\nvolatile unsigned long vesper_ble_sent = 0, vesper_ble_dropped = 0, vesper_ble_burst_n = 0, vesper_ble_burst_ms = 0;  // (Vesper: the debug counters, unused here)\n"
        _write(out_dir, "SerialBLEInterface.cpp", t)
        return
    t = _once(t, '#include "SerialBLEInterface.h"', '#include <helpers/esp32/SerialBLEInterface.h>\n' + BLE_TX_TASK, "SerialBLEInterface.cpp include")
    t = _once(t, '    if (send_queue_len >= FRAME_QUEUE_SIZE) {\n      BLE_DEBUG_PRINTLN("writeFrame(), send_queue is full!");\n      return 0;\n    }\n\n'
                 '    send_queue[send_queue_len].len = len;  // add to send queue\n    memcpy(send_queue[send_queue_len].buf, src, len);\n    send_queue_len++;\n\n    return len;\n',
              '    if (!vesper_ble_q) {  // (Vesper: the sender task, made with the first frame)\n'
              '      static VesperBleTx ctx;\n'
              '      ctx.chr = &pTxCharacteristic;\n'
              '      ctx.connected = &deviceConnected;\n'
              '      vesper_ble_q = xQueueCreate(VESPER_BLE_QUEUE, sizeof(VesperBleFrame));\n'
              '      if (vesper_ble_q) xTaskCreatePinnedToCore(vesper_ble_tx, "bletx", 3072, &ctx, 2, &vesper_ble_task, 1);\n'
              '    }\n'
              '    VesperBleFrame f;\n'
              '    f.len = len;\n'
              '    memcpy(f.buf, src, len);\n'
              '    if (!vesper_ble_q || xQueueSend(vesper_ble_q, &f, 0) != pdTRUE) {\n'
              '      vesper_ble_dropped++;\n'
              '      BLE_DEBUG_PRINTLN("writeFrame(), send queue full!");\n'
              '      return 0;\n'
              '    }\n'
              '    return len;\n', "SerialBLEInterface.cpp writeFrame")
    t = _once(t, '  if (send_queue_len > 0   // first, check send queue\n    && millis() >= _last_write + BLE_WRITE_MIN_INTERVAL    // space the writes apart\n  ) {\n'
                 '    _last_write = millis();\n    pTxCharacteristic->setValue(send_queue[0].buf, send_queue[0].len);\n    pTxCharacteristic->notify();\n\n'
                 '    BLE_DEBUG_PRINTLN("writeBytes: sz=%d, hdr=%d", (uint32_t)send_queue[0].len, (uint32_t) send_queue[0].buf[0]);\n\n'
                 '    send_queue_len--;\n    for (int i = 0; i < send_queue_len; i++) {   // delete top item from queue\n      send_queue[i] = send_queue[i + 1];\n    }\n  }\n\n',
              '  // (Vesper: frames are sent by vesper_ble_tx, not here)\n\n', "SerialBLEInterface.cpp checkRecvFrame send")
    t = _once(t, '  return millis() < _last_write + BLE_WRITE_MIN_INTERVAL;',
              '  return vesper_ble_q && uxQueueSpacesAvailable(vesper_ble_q) <= VESPER_BLE_ROOM;  // (Vesper: the queue nearly full)',
              "SerialBLEInterface.cpp isWriteBusy")
    t = _once(t, '  send_queue_len = 0;\n}', '  send_queue_len = 0;\n  if (vesper_ble_q) xQueueReset(vesper_ble_q);  // (Vesper)\n}', "SerialBLEInterface.cpp clearBuffers")
    t = _once(t, "#define  BLE_WRITE_MIN_INTERVAL   60",
              "extern volatile uint16_t vesper_ble_gap_ms;  // (Vesper, tools/gen_meshcore.py: 60 unless changed)\n"
              "#define  BLE_WRITE_MIN_INTERVAL   vesper_ble_gap_ms", "SerialBLEInterface.cpp gap")
    _write(out_dir, "SerialBLEInterface.cpp", t)


def _write(out_dir, name, t):  # (only when it changes: no needless rebuilds)
    os.makedirs(out_dir, exist_ok=True)
    out = os.path.join(out_dir, name)
    if not os.path.exists(out) or open(out).read() != t:
        with open(out, "w") as f:
            f.write(t)


def generate_radiolib(src_file, out_dir):
    """MeshCore's RadioLibWrappers.cpp with setFlag() not static (tdeck-pm only: its light sleep).
    MeshCore notices a received packet from the radio's DIO1 rising edge (setFlag, an interrupt);
    an edge that comes while the chip is in light sleep may be missed, so the T-Deck's radio
    wrapper checks DIO1 after each wake and calls setFlag() itself (src/tdeck/TDeckRadio.h)."""
    t = open(src_file).read()
    t = _once(t, '#include "RadioLibWrappers.h"', '#include <helpers/radiolib/RadioLibWrappers.h>', "RadioLibWrappers.cpp include")
    t = _once(t, "static\n#if defined(ESP8266) || defined(ESP32)\n  ICACHE_RAM_ATTR\n#endif\nvoid setFlag(void) {",
              "#if defined(ESP8266) || defined(ESP32)\n  ICACHE_RAM_ATTR\n#endif\nvoid setFlag(void) {  // (Vesper, tools/gen_meshcore.py: not static, for TDeckRadio's light-sleep check)",
              "RadioLibWrappers.cpp setFlag")
    _write(out_dir, "RadioLibWrappers.cpp", t)


def generate(src_dir, out_dir, psram_mesh=False, ble_task=False):
    os.makedirs(out_dir, exist_ok=True)
    for name in STALE:
        if os.path.exists(os.path.join(out_dir, name)):
            os.remove(os.path.join(out_dir, name))
    for name in FILES:
        src = os.path.join(src_dir, name)
        t = open(src).read()
        if name == "MyMesh.cpp":
            t = _patch_mymesh_cpp(t)
            if ble_task:  # (the T-Deck with its BLE sender task: generate_ble)
                t = _patch_mymesh_contacts_burst(t)
        elif name == "MyMesh.h":
            t = _patch_mymesh_h(t)
        elif name == "main.cpp":
            t = _patch_main_ui(t)
            if psram_mesh:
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
