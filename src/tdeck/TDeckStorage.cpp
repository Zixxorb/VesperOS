// The T-Deck's data partition ("spiffs" in default_16MB.csv: identity, contacts, channels,
// settings): SPIFFS until 2026-11-29, LittleFS since. SPIFFS scans the whole 3.4 MB partition
// the first time it looks for a file (115-200 ms; a missing file ~0.4 s), which showed as pauses
// whenever something was saved; LittleFS finds files in a few ms (the SF32 has used it from the
// start). tdeckStorageBegin() runs first thing at start-up, before MeshCore touches the
// partition, and moves the files over once:
//   LittleFS mounts:  with the marker, done; without it, a move didn't finish: stop.
//   else SPIFFS mounts with files: they're all read into memory (checked: every file whole,
//     the identity there), the partition formatted as LittleFS, the files written back and
//     each read back and compared, then the marker written. Only on USB power (it waits).
//   else SPIFFS mounts empty (a new or factory-reset node: MeshCore's reset formats it as
//     SPIFFS): a fresh LittleFS.
//   else (neither mounts): an erased partition gets a fresh LittleFS; anything else: stop.
// "Stop" never lets MeshCore start: it would make a new identity on an empty partition. The
// screen and serial say why; the PC has the partition's daily copies (board-logs/, flash.sh).
// MeshCore's own start-up calls SPIFFS.begin(true): tdeck_platform.h points that name at
// LittleFS, which is mounted by then. Here, SPIFFS is the old filesystem itself.
#include "VesperConsole.h"  // (console text: paused on the T-Deck while a PC app is linked)
#include <Arduino.h>
#include <SPIFFS.h>
#include <LittleFS.h>
#include <dirent.h>
#include <sys/stat.h>
#include <esp_partition.h>
#undef SPIFFS  // (tdeck_platform.h's name for LittleFS: here the real SPIFFS object)
#include "TDeckStorage.h"

#define MARK      "/.vesper_littlefs"
#define ID_FILE   "/identity/_main.id"
#define ID_SIZE   96
#define MAX_FILES 4096

struct Entry { char path[80]; uint8_t* data; size_t len; };
static Entry* s_files = NULL;
static int s_n = 0;
static size_t s_total = 0;
static const char* s_problem = NULL;

static void freeAll() {
  for (int i = 0; i < s_n; i++) free(s_files[i].data);
  free(s_files);
  s_files = NULL;
  s_n = 0;
  s_total = 0;
}

// every file under /spiffs<dir>, into s_files (PSRAM); false: something couldn't be read whole
static bool collect(const char* dir) {
  char full[96];
  snprintf(full, sizeof(full), "/spiffs%s", dir);
  DIR* d = opendir(full);
  if (!d) { s_problem = "no listing"; return false; }
  struct dirent* e;
  bool ok = true;
  while (ok && (e = readdir(d)) != NULL) {
    char path[80];
    snprintf(path, sizeof(path), "%s/%s", strcmp(dir, "/") == 0 ? "" : dir, e->d_name);
    if (e->d_type == DT_DIR) { ok = collect(path); continue; }
    if (s_n >= MAX_FILES) { s_problem = "too many files"; ok = false; break; }
    snprintf(full, sizeof(full), "/spiffs%s", path);
    FILE* f = fopen(full, "rb");
    if (!f) { s_problem = "a file wouldn't open"; ok = false; break; }
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* data = len > 0 ? (uint8_t*)ps_malloc(len) : NULL;
    if (len < 0 || (len > 0 && !data) || (len > 0 && fread(data, 1, len, f) != (size_t)len)) {
      fclose(f);
      free(data);
      s_problem = "a file wouldn't read whole";
      ok = false;
      break;
    }
    fclose(f);
    Entry& en = s_files[s_n++];
    strncpy(en.path, path, sizeof(en.path) - 1);
    en.path[sizeof(en.path) - 1] = 0;
    en.data = data;
    en.len = len;
    s_total += len;
  }
  closedir(d);
  return ok;
}

static const Entry* find(const char* path) {
  for (int i = 0; i < s_n; i++) if (strcmp(s_files[i].path, path) == 0) return &s_files[i];
  return NULL;
}

// read all of SPIFFS (mounted); false: stop (s_problem says why)
static bool readAll() {
  s_files = (Entry*)ps_malloc(sizeof(Entry) * MAX_FILES);
  if (!s_files) { s_problem = "no memory"; return false; }
  s_n = 0;
  s_total = 0;
  if (!collect("/")) return false;
  return true;
}

static void mkdirs(const char* path) {  // the folders a file's path needs
  char p[80];
  strncpy(p, path, sizeof(p) - 1);
  p[sizeof(p) - 1] = 0;
  for (char* s = strchr(p + 1, '/'); s; s = strchr(s + 1, '/')) {
    *s = 0;
    if (!LittleFS.exists(p)) LittleFS.mkdir(p);
    *s = '/';
  }
}

// every file onto LittleFS (mounted), each read back and compared
static bool writeAll() {
  const size_t CHECK = 4096;
  uint8_t* check = (uint8_t*)ps_malloc(CHECK);  // (only for the move: not kept in internal RAM)
  if (!check) return false;
  bool ok = true;
  for (int i = 0; i < s_n && ok; i++) {
    const Entry& en = s_files[i];
    mkdirs(en.path);
    File f = LittleFS.open(en.path, "w");
    if (!f) { ok = false; break; }
    size_t w = en.len ? f.write(en.data, en.len) : 0;
    f.close();
    if (w != en.len) { ok = false; break; }
    f = LittleFS.open(en.path, "r");
    if (!f || (size_t)f.size() != en.len) { ok = false; break; }
    for (size_t off = 0; off < en.len && ok; off += CHECK) {
      size_t n = en.len - off < CHECK ? en.len - off : CHECK;
      if (f.read(check, n) != n || memcmp(check, en.data + off, n) != 0) ok = false;
    }
    f.close();
  }
  free(check);
  return ok;
}

static bool erased() {  // the partition's start never written (a new board)
  const esp_partition_t* p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, "spiffs");
  if (!p) return false;
  uint32_t buf[64];  // (on the stack: only ever used once)
  for (uint32_t off = 0; off < 64 * 1024; off += sizeof(buf)) {
    if (esp_partition_read(p, off, buf, sizeof(buf)) != ESP_OK) return false;
    for (uint32_t w : buf) if (w != 0xFFFFFFFF) return false;
  }
  return true;
}

static bool freshLittleFS() {
  if (!LittleFS.format() || !LittleFS.begin(false)) return false;
  File m = LittleFS.open(MARK, "w");
  if (!m) return false;
  m.print("littlefs 1\n");
  m.close();
  return true;
}

#ifdef TDECK_SHOT
void tdeck_shot_poll();  // TDeckRemote.cpp: screenshots over USB (debug builds)
#endif
static void stop(const char* why, TDeckStorageNote note) {
  for (;;) {  // never on to MeshCore (see the top)
    VCON_PRINTF("STORAGE STOPPED: %s. Nothing was started; the PC has copies (board-logs/).\n", why);
    if (note) note("Storage problem", why);
    for (int i = 0; i < 300; i++) {  // 3 s (debug builds: screenshots answered meanwhile)
#ifdef TDECK_SHOT
      tdeck_shot_poll();
#endif
      delay(10);
    }
  }
}

TDeckStorageResult tdeckStorageBegin(bool (*on_usb)(), TDeckStorageNote note) {
  TDeckStorageResult r = {};
#ifdef TDECK_STORAGE_STOP_TEST  // (a test build: the stop screen, before anything is read or written)
  stop("test: what a stop looks like (nothing is wrong)", note);
#endif
  if (LittleFS.begin(false)) {
    if (LittleFS.exists(MARK)) return r;
    stop("LittleFS without its marker: a move that didn't finish", note);
  }
  if (!SPIFFS.begin(false)) {
    if (erased() && freshLittleFS()) { r.fresh = true; return r; }
    stop("the data partition can't be read", note);
  }
  unsigned long t0 = millis();
  if (!readAll()) stop(s_problem, note);
  if (s_n == 0) {  // new or factory-reset: nothing to keep
    freeAll();
    SPIFFS.end();
    if (!freshLittleFS()) stop("formatting failed", note);
    r.fresh = true;
    return r;
  }
  const Entry* id = find(ID_FILE);
  if (!id || id->len != ID_SIZE) stop("the identity isn't there whole: not moving anything", note);
  if (on_usb && !on_usb()) {
    if (note) note("Updating storage", "plug in USB to continue");
    while (!on_usb()) delay(500);
  }
  if (note) note("Updating storage", "don't unplug (a minute)");
  SPIFFS.end();
  bool ok = false;
  for (int attempt = 0; attempt < 3 && !ok; attempt++) {
    ok = LittleFS.format() && LittleFS.begin(false) && writeAll();
    if (!ok) LittleFS.end();
  }
  if (!ok) stop("writing the files back failed (they're still in memory: keep it powered)", note);
  File m = LittleFS.open(MARK, "w");
  if (!m || m.print("littlefs 1\n") == 0) stop("the marker couldn't be written", note);
  m.close();
  r.moved = true;
  r.files = s_n;
  r.bytes = s_total;
  r.ms = millis() - t0;
  freeAll();
#ifdef TDECK_SHOT
  // debug: hold here until "c" on serial, so the PC can read the partition as the move left it
  // (nothing else has written to it yet) and compare it file by file with the copy from before
  LittleFS.end();
  while (Serial.available()) Serial.read();
  for (unsigned long t = 0;; t++) {
    if (t % 20 == 0) VCON_PRINTF("STORAGE MOVED: %d files, %u bytes, %lu ms; send c to go on\n", r.files, (unsigned)r.bytes, r.ms);
    if (Serial.available() && Serial.read() == 'c') break;
    delay(100);
  }
  if (!LittleFS.begin(false)) stop("LittleFS didn't mount again", note);
#endif
  return r;
}

#ifdef TDECK_SHOT
// debug (remote.py fsdry, on SPIFFS firmware): what a move would take, nothing written
void tdeckStorageDryRun() {
  bool was = SPIFFS.begin(false);
  unsigned long t0 = millis();
  bool ok = was && readAll();
  VCON_PRINTF("FSDRY mounted %d read %s: %d files, %u bytes, %lu ms%s%s\n", was, ok ? "ok" : "FAILED", s_n,
                (unsigned)s_total, millis() - t0, s_problem ? ", " : "", s_problem ? s_problem : "");
  const Entry* id = find(ID_FILE);
  VCON_PRINTF("FSDRY identity %s, %u bytes\n", id ? "there" : "MISSING", id ? (unsigned)id->len : 0);
  int bl = 0;
  for (int i = 0; i < s_n; i++) {
    if (strncmp(s_files[i].path, "/bl/", 4) == 0) { bl++; continue; }
    VCON_PRINTF("FSDRY %s %u\n", s_files[i].path, (unsigned)s_files[i].len);
  }
  VCON_PRINTF("FSDRY /bl/: %d files\nEND\n", bl);
  freeAll();
}
#endif

// ---- file operations at full CPU speed ----
// LittleFS is CPU-bound (checksums over its metadata as it walks a directory): an open took
// 15-45 ms at 240 MHz and ~3x that at 80 MHz (the screen off, or a still page: measured
// 2026-12-04, 130-150 ms), the main loop (the radio's handling too) waiting all the while. The
// file system object hands every open to its implementation: one put in its place (same mount
// point) puts the CPU at 240 first (~0.2 ms; the UI lowers it again once things are still).
// MeshCore's own files included. Debug builds also time each open (fsstats).
#include <vfs_api.h>
extern "C" void sf32_cpu_full_speed();  // TDeckBoard.cpp
static TaskHandle_t s_main_task = nullptr;  // (only the main loop changes the CPU's speed: the UI lowers it from there)
static inline void fullSpeed() { if (xTaskGetCurrentTaskHandle() == s_main_task) sf32_cpu_full_speed(); }
#ifdef TDECK_SHOT
struct FsStat { char path[40]; uint32_t n, us, max; };
static FsStat s_fs[48];
static int s_fsn = 0;
static unsigned long s_fs_since = 0;
static void fsNote(const char* path, uint32_t us) {
  int i = 0;
  for (; i < s_fsn; i++) if (strncmp(s_fs[i].path, path, sizeof(s_fs[i].path) - 1) == 0) break;
  if (i == s_fsn) {
    if (s_fsn == (int)(sizeof(s_fs) / sizeof(s_fs[0]))) i = s_fsn - 1;  // (full: the last slot takes the rest)
    else { s_fsn++; strncpy(s_fs[i].path, path, sizeof(s_fs[i].path) - 1); s_fs[i].path[sizeof(s_fs[i].path) - 1] = 0; s_fs[i].n = s_fs[i].us = s_fs[i].max = 0; }
  }
  s_fs[i].n++; s_fs[i].us += us; if (us > s_fs[i].max) s_fs[i].max = us;
}
void tdeckFsStats() {
  for (int a = 0; a < s_fsn; a++) for (int b = a + 1; b < s_fsn; b++) if (s_fs[b].us > s_fs[a].us) { FsStat x = s_fs[a]; s_fs[a] = s_fs[b]; s_fs[b] = x; }
  VCON_PRINTF("FSSTATS %lu s\n", (millis() - s_fs_since) / 1000);
  for (int i = 0; i < s_fsn; i++)
    VCON_PRINTF("FSSTATS %-38s %4lu opens, %6lu ms, longest %4lu ms\n", s_fs[i].path, (unsigned long)s_fs[i].n, (unsigned long)(s_fs[i].us / 1000), (unsigned long)(s_fs[i].max / 1000));
  VCON_PRINTLN("END");
  s_fsn = 0; s_fs_since = millis();
}
#define FS_TIME_START uint32_t fs_t0 = micros()
#define FS_TIME_END(p) fsNote(p, micros() - fs_t0)
#else
#define FS_TIME_START
#define FS_TIME_END(p)
#endif
class FastVFS : public VFSImpl {
 public:
  FileImplPtr open(const char* path, const char* mode, const bool create) override {
    fullSpeed();
    FS_TIME_START;
    FileImplPtr r = VFSImpl::open(path, mode, create);
    FS_TIME_END(path);
    return r;
  }
  bool exists(const char* path) override {
    fullSpeed();
    FS_TIME_START;
    bool r = VFSImpl::exists(path);
    FS_TIME_END(path);
    return r;
  }
  bool rename(const char* from, const char* to) override { fullSpeed(); return VFSImpl::rename(from, to); }
  bool remove(const char* path) override { fullSpeed(); return VFSImpl::remove(path); }
  bool mkdir(const char* path) override { fullSpeed(); return VFSImpl::mkdir(path); }
  bool rmdir(const char* path) override { fullSpeed(); return VFSImpl::rmdir(path); }
};
struct FsImplSwap : fs::FS {  // (fs::FS keeps its implementation protected)
  static FSImplPtr get(fs::FS& f) { return static_cast<FsImplSwap&>(f)._impl; }
  static void put(fs::FS& f, FSImplPtr p) { static_cast<FsImplSwap&>(f)._impl = p; }
};
// after LittleFS is mounted (TDeckBoard, right after tdeckStorageBegin)
void tdeckFsFastInstall() {
  FSImplPtr old = FsImplSwap::get(LittleFS);
  if (!old || !old->mountpoint()) return;
  s_main_task = xTaskGetCurrentTaskHandle();  // (called from setup: the main loop's task)
  auto f = std::make_shared<FastVFS>();
  f->mountpoint(old->mountpoint());
  FsImplSwap::put(LittleFS, f);
#ifdef TDECK_SHOT
  s_fs_since = millis();
#endif
}
