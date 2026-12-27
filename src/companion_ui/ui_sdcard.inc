// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// microSD card (Settings > SD card), both boards (src/platform/SF32SDCard.h). Everything goes
// in one folder, /vesper; Vesper never formats a card or touches anything else on it.
//
// Logs: every event-log line (the device keeps only the last 20; the card keeps them all),
// the battery every minute (time, voltage, %, USB, screen: power tests no longer depend on the
// 15-minute history) and LoRa networks seen by the finder. Lines wait in RAM and go to the card
// every 10 minutes (sooner if a buffer fills, and before powering off), so the card is rarely
// woken. A log over 4 MB becomes .old (the previous .old goes).
//
// Backups: once a day (when the clock is known), the contacts, channels, node settings and
// Vesper's own settings files are copied to /vesper/backup/YYYYMMDD; the last 7 days are kept.
// Never the identity (/identity: the node's private key): anyone holding the card could
// otherwise copy the node. Copied a chunk per loop pass, so the mesh never waits on it.
// Restoring is a PC job (copy the files back with the PC tools).

#include "SF32SDCard.h"
#ifdef VESPER_TDECK
#include "TDeckUpdate.h"  // (an update's backup: ui_update.inc)
#endif
#include <rthw.h>  // (rt_hw_interrupt_disable; the T-Deck: its shim)

#define SD_DIR          "/vesper"
#define SD_EVENTS       "/vesper/events.log"
#define SD_BATT         "/vesper/battery.csv"
#define SD_LORA         "/vesper/lora.csv"
#define SD_COVER        "/vesper/coverage.csv"  // T-Deck Plus: packets heard where (ui_gps.inc)
#define SD_BACKUPS      "/vesper/backup"
#define SD_README       "/vesper/README.txt"
#define SD_KEEP_BACKUPS 7
#define SD_LOG_MAX      (4L * 1024 * 1024)
#define SD_FLUSH_MS     (10UL * 60 * 1000)
#define SD_BATT_MS      60000UL
#define SD_FIRST_MS     8000UL          // first mount this long after boot (the radio is up)
#define SD_BACKUP_AFTER_MS (2UL * 60 * 1000)  // the daily backup: not in the first minutes
#define SD_CHUNK        1024
#define SD_PREFS_FILE   "/sf32_sd"
#define SD_PREFS_MAGIC  0x53445031      // "SDP1"

// the files a backup copies (missing ones are skipped); never /identity
static const char* const SD_BACKUP_FILES[] = {
  "/contacts3", "/contacts3.full", "/channels2", "/new_prefs",
  "/sf32_ui", "/sf32_snd", "/sf32_order", "/sf32_mute", "/sf32_finds", "/sf32_pet",
  "/sf32_hsz", "/sf32_steps", "/sf32_batt", "/sf32_log", "/sf32_sd",
};
#define SD_NUM_BACKUP_FILES (int)(sizeof(SD_BACKUP_FILES) / sizeof(SD_BACKUP_FILES[0]))

struct SdBuf {
  const char* path;
  const char* header;  // the first line of a new file (or NULL)
  char* b;
  uint16_t cap, n;
};
#ifdef VESPER_TDECK  // (the T-Deck: in PSRAM, allocated when the UI starts: its internal RAM is what Wi-Fi needs)
#define SD_BUF_MEM(n) NULL
#else
static char s_sd_ev_b[1536], s_sd_bt_b[1024], s_sd_lr_b[512];
#define SD_BUF_MEM(n) n
#endif
static SdBuf s_sd_bufs[] = {
  {SD_EVENTS, "# time | event | uptime s, battery mV, ... (as Settings > Logs)\n", SD_BUF_MEM(s_sd_ev_b), 1536, 0},
  {SD_BATT, "time,uptime_s,battery_mv,percent,usb,screen\n", SD_BUF_MEM(s_sd_bt_b), 1024, 0},
  {SD_LORA, "time,network,mhz,sf,bw_khz,rssi_dbm\n", SD_BUF_MEM(s_sd_lr_b), 512, 0},
#ifdef VESPER_TDECK
  {SD_COVER, "time,lat,lon,alt_m,hdop,sats,kind,rssi_dbm,snr_db,route,type,hops,heard_from,name\n", NULL, 2048, 0},
#endif
};
enum { SD_BUF_EVENTS, SD_BUF_BATT, SD_BUF_LORA, SD_BUF_COVER };
// the biggest of them: sdFlush copies each through one of this size. (It was 1536: a full coverage log
// wrote up to 512 bytes past it. Found by tests/sim/fuzz.py, 2026-12-27)
#ifdef VESPER_TDECK
#define SD_BUF_MAX 2048
#else
#define SD_BUF_MAX 1536
#endif

static struct {
  uint32_t magic;
  uint8_t logs, backups;
  uint16_t _pad;
  uint32_t last_backup_day;  // local day number (days since 1970) of the last backup
} s_sd_prefs = {SD_PREFS_MAGIC, 1, 1, 0, 0};

// the buffers are filled from any thread (Bluetooth callbacks log events too): a real lock
#ifdef VESPER_TDECK
static portMUX_TYPE s_sd_mux = portMUX_INITIALIZER_UNLOCKED;
#define SD_LOCK()   portENTER_CRITICAL(&s_sd_mux)
#define SD_UNLOCK() portEXIT_CRITICAL(&s_sd_mux)
#else
#define SD_LOCK()   rt_base_t sd_lvl = rt_hw_interrupt_disable()
#define SD_UNLOCK() rt_hw_interrupt_enable(sd_lvl)
#endif

static UITask* s_sd_ui = NULL;
static volatile bool s_sd_flush_wanted = false;
static uint32_t s_sd_dropped = 0;
static bool s_sd_tried = false, s_sd_failed = false;
static unsigned long s_sd_flushed_at = 0, s_sd_batt_at = 0;
static struct { bool on; int file; long off; char dir[40]; } s_sd_backup = {};

static void sdLoadPrefs() {
  File f = InternalFS.open(SD_PREFS_FILE, "r");
  if (f) {
    decltype(s_sd_prefs) p;
    if (f.read((uint8_t*)&p, sizeof(p)) == (int)sizeof(p) && p.magic == SD_PREFS_MAGIC) s_sd_prefs = p;
    f.close();
  }
}
static void sdSavePrefs() {
  if (File f = InternalFS.open(SD_PREFS_FILE, "w", true)) {
    f.write((const uint8_t*)&s_sd_prefs, sizeof(s_sd_prefs));
    f.close();
  }
}

// "2026-11-28 14:05:09" local, or "+12345s" (uptime) while the time isn't known
static void sdTimeText(uint32_t utc, char* out, size_t n, bool seconds = true) {
  if (s_sd_ui && utc >= 1735689600UL && rtc_clock.timeKnown()) {
    time_t t = (time_t)(utc + s_sd_ui->localOffsetSecs(utc));
    struct tm tmv;
    gmtime_r(&t, &tmv);
    strftime(out, n, seconds ? "%Y-%m-%d %H:%M:%S" : "%Y-%m-%d %H:%M", &tmv);
  } else {
    snprintf(out, n, "+%lus", (unsigned long)(millis() / 1000));
  }
}

// a line for one of the logs (any thread: only RAM here; the main loop writes it)
static void sdQueue(int which, const char* line) {
  if (!s_sd_prefs.logs || s_sd_failed) return;
  SdBuf& b = s_sd_bufs[which];
  if (!b.b) return;  // (T-Deck: not allocated yet)
  size_t len = strlen(line);
  SD_LOCK();
  if (b.n + len <= b.cap) {
    memcpy(b.b + b.n, line, len);
    b.n += len;
    if (b.n > b.cap * 3 / 4) s_sd_flush_wanted = true;
  } else {
    s_sd_dropped++;
    s_sd_flush_wanted = true;
  }
  SD_UNLOCK();
}

// SF32Board / TDeckBoard::logEvent's line ("utc|text<US>snapshot\n"), for the card too
static void sdEventLine(const char* line);
// a rare event (a crash, a rollback, storage): onto the card soon, not at the next 10-minute
// write (a restart in between lost it); routine ones (sf32_sd_routine) wait for that
extern "C" void sf32_sd_event(const char* line) {
  sdEventLine(line);
  s_sd_flush_wanted = true;
}
static void sdEventLine(const char* line) {
  const char* bar = strchr(line, '|');
  if (!bar) return;
  char when[24], out[220];
  sdTimeText((uint32_t)strtoul(line, NULL, 10), when, sizeof(when));
  size_t n = snprintf(out, sizeof(out), "%s | ", when);
  for (const char* p = bar + 1; *p && n < sizeof(out) - 4; p++) {  // (the snapshot separator: " | ")
    if (*p == '\x1f') { memcpy(out + n, " | ", 3); n += 3; }
    else out[n++] = *p;
  }
  out[n] = 0;
  if (n == 0 || out[n - 1] != '\n') { if (n < sizeof(out) - 1) { out[n++] = '\n'; out[n] = 0; } }
  sdQueue(SD_BUF_EVENTS, out);
}

// a routine event (the phone connecting, USB, a remote session): the card's log only. The flash's
// event log (20 lines; the T-Deck's 40) is rewritten whole for each event and would lose the rare ones among them.
extern "C" void sf32_sd_routine(const char* text) {
  char line[96];
  snprintf(line, sizeof(line), "%lu|%s\x1f\n", (unsigned long)(rtc_clock.timeKnown() ? rtc_clock.getCurrentTime() : 0), text);
  sdEventLine(line);
}

// the LoRa networks finder heard one (ui_lora.inc)
static void sdLoraSeen(const char* name, uint32_t hz, uint8_t sf, float bw_khz, int rssi) {
  char when[24], line[96];
  sdTimeText(rtc_clock.getCurrentTime(), when, sizeof(when));
  snprintf(line, sizeof(line), "%s,%s,%lu.%03lu,%u,%u,%d\n", when, name, (unsigned long)(hz / 1000000),
           (unsigned long)((hz / 1000) % 1000), sf, (unsigned)(bw_khz + 0.5f), rssi);
  sdQueue(SD_BUF_LORA, line);
}

// the buffers onto the card (main loop)
static void sdFlush() {
  s_sd_flush_wanted = false;
  s_sd_flushed_at = millis();
  if (!sdcard::mounted()) return;
#ifdef VESPER_TDECK
  static char* tmp = NULL;
  if (!tmp) tmp = (char*)malloc(SD_BUF_MAX);
  if (!tmp) return;
#else
  static char tmp[SD_BUF_MAX];
#endif
  for (SdBuf& b : s_sd_bufs) {
    if (!b.b || b.n == 0) continue;
    uint16_t n;
    {
      SD_LOCK();
      n = b.n < SD_BUF_MAX ? b.n : SD_BUF_MAX;
      memcpy(tmp, b.b, n);
      b.n = 0;
      SD_UNLOCK();
    }
    long sz = sdcard::size(b.path);
    if (sz > SD_LOG_MAX) {  // rotate
      char old[48];
      snprintf(old, sizeof(old), "%s.old", b.path);
      sdcard::remove(old);
      sdcard::rename(b.path, old);
      sz = -1;
    }
    bool ok = true;
    if (sz <= 0 && b.header) ok = sdcard::append(b.path, b.header, strlen(b.header));
    if (ok) ok = sdcard::append(b.path, tmp, n);
    if (!ok) {  // the card's gone (taken out?): stop until asked again (Settings > SD card)
      sdcard::unmount();
      s_sd_failed = true;
      return;
    }
  }
}

static void sdWriteReadme() {
  if (sdcard::size(SD_README) > 0) return;
  static const char txt[] =
    "Vesper's folder on this card (VesperOS).\n\n"
    "events.log   every event-log line (the device itself keeps the last 20)\n"
    "battery.csv  the battery once a minute: time, uptime, mV, %, USB, screen on\n"
    "lora.csv     LoRa networks the finder heard (Radio page > LoRa networks)\n"
    "backup/      a copy of the contacts, channels and settings each day, the last 7 days\n\n"
    "Backups never include the node's identity (its private key, /identity on the device),\n"
    "so a lost card can't be used to copy the node. Keep your own copy of the identity\n"
    "(the app's export) if you want to be able to restore it.\n";
  sdcard::append(SD_README, txt, sizeof(txt) - 1);
}

static bool sdMountNow() {
  s_sd_tried = true;
  s_sd_failed = false;
  if (!sdcard::mount()) return false;
  sdcard::mkdir(SD_DIR);
  sdcard::mkdir(SD_BACKUPS);
  sdWriteReadme();
  uint32_t total = 0, free_mb = 0;
  const char* type = "";
  sdcard::info(&total, &free_mb, &type);
  char extra[40];
  snprintf(extra, sizeof(extra), "%s,%lu MB,%lu free", type, (unsigned long)total, (unsigned long)free_mb);
  board.logEvent("SD card mounted", extra);
  return true;
}

static uint32_t sdToday() {
  uint32_t utc = rtc_clock.getCurrentTime();
  if (!s_sd_ui || utc < 1735689600UL || utc >= 0x7FF00000UL || !rtc_clock.timeKnown()) return 0;  // (from 2038 on: a wrong clock, and past a 32-bit time_t)
  return (uint32_t)((int32_t)utc + s_sd_ui->localOffsetSecs(utc)) / 86400;
}

static void sdStartBackup() {
  if (!sdcard::mounted() || s_sd_backup.on) return;
  uint32_t day = sdToday();
  char name[16];
  if (day) {
    time_t t = (time_t)day * 86400;
    struct tm tmv;
    gmtime_r(&t, &tmv);
    strftime(name, sizeof(name), "%Y%m%d", &tmv);
  } else {
    strcpy(name, "undated");
  }
  snprintf(s_sd_backup.dir, sizeof(s_sd_backup.dir), SD_BACKUPS "/%s", name);
  sdcard::mkdir(s_sd_backup.dir);
  s_sd_backup.on = true;
  VTRACE("sd backup");
  s_sd_backup.file = 0;
  s_sd_backup.off = 0;
}

// the oldest dated backups beyond the last 7 go
static void sdPruneBackups() {
  char names[24][16];
  int n = sdcard::listDirs(SD_BACKUPS, names, 24);
  int dated = 0;
  for (int i = 0; i < n; i++) if (names[i][0] >= '0' && names[i][0] <= '9') dated++;
  while (dated > SD_KEEP_BACKUPS) {
    int oldest = -1;
    for (int i = 0; i < n; i++) {
      if (!names[i][0] || names[i][0] < '0' || names[i][0] > '9') continue;
      if (oldest < 0 || strcmp(names[i], names[oldest]) < 0) oldest = i;
    }
    if (oldest < 0) break;
    char p[48];
    snprintf(p, sizeof(p), SD_BACKUPS "/%s", names[oldest]);
    sdcard::removeDir(p);
    names[oldest][0] = 0;
    dated--;
  }
}

// one chunk of the backup (main loop)
#ifdef VESPER_TDECK
// (T-Deck: 4 KB a pass with both files kept open, ~10-20 ms a pass. Reopening and seeking for
// each 1 KB chunk took ~400 ms a pass: the first backup after midnight, 2026-11-29, made the
// screen near unresponsive for ~100 s. The log entry says how long it took.)
#define SD_BACKUP_STEP 4096
static void sdBackupStep() {
  static uint8_t* chunk = NULL;
  static unsigned long started = 0, longest = 0;
  static uint32_t bytes = 0;
  if (!chunk) chunk = (uint8_t*)malloc(SD_BACKUP_STEP);
  if (!chunk) return;
  if (s_sd_backup.file == 0 && s_sd_backup.off == 0) { started = millis(); longest = 0; bytes = 0; }
  unsigned long t0 = millis();
  while (s_sd_backup.file < SD_NUM_BACKUP_FILES) {
    const char* src = SD_BACKUP_FILES[s_sd_backup.file];
    char dst[64];
    snprintf(dst, sizeof(dst), "%s%s", s_sd_backup.dir, src);
    int n = sdcard::copyStep(src, dst, chunk, SD_BACKUP_STEP);
    if (n < 0) {
#ifdef TDECK_SHOT
      VCON_PRINTF("SD backup failed at %s (+%lu): card let go\n", src, (unsigned long)s_sd_backup.off);  // (debug)
#endif
      s_sd_backup.on = false; sdcard::unmount(); s_sd_failed = true; return;
    }
    if (n == 0) { s_sd_backup.file++; s_sd_backup.off = 0; continue; }
    s_sd_backup.off += n;
    bytes += n;
    if (millis() - t0 > longest) longest = millis() - t0;
    return;  // one chunk per pass
  }
  s_sd_backup.on = false;
  sdPruneBackups();
  VTRACE("sd backed up");
  uint32_t day = sdToday();
  if (day) { s_sd_prefs.last_backup_day = day; sdSavePrefs(); }
  char extra[48];
  snprintf(extra, sizeof(extra), "%lu KB in %lu ms, step %lu ms", (unsigned long)(bytes / 1024),
           (unsigned long)(millis() - started), longest);
  board.logEvent("SD card: backup saved", extra);
}
#else
static void sdBackupStep() {
  static uint8_t chunk[SD_CHUNK];
  while (s_sd_backup.file < SD_NUM_BACKUP_FILES) {
    const char* src = SD_BACKUP_FILES[s_sd_backup.file];
    File f = InternalFS.open(src, "r");
    int n = 0;
    if (f) {
      if (s_sd_backup.off == 0 || f.seek(s_sd_backup.off)) n = f.read(chunk, SD_CHUNK);
      f.close();
    }
    if (n <= 0) {  // missing or done: the next file
      s_sd_backup.file++;
      s_sd_backup.off = 0;
      continue;
    }
    char dst[64];
    snprintf(dst, sizeof(dst), "%s%s", s_sd_backup.dir, src);
    bool ok = s_sd_backup.off == 0 ? sdcard::write(dst, chunk, n) : sdcard::append(dst, chunk, n);
    if (!ok) { s_sd_backup.on = false; sdcard::unmount(); s_sd_failed = true; return; }
    s_sd_backup.off += n;
    return;  // one chunk per pass
  }
  s_sd_backup.on = false;
  sdPruneBackups();
  VTRACE("sd backed up");
  uint32_t day = sdToday();
  if (day) { s_sd_prefs.last_backup_day = day; sdSavePrefs(); }
  board.logEvent("SD card: backup saved");
}
#endif

// before powering off: everything onto the card, then let go of it
static void sdShutdown() {
  if (!sdcard::mounted()) return;
  sdFlush();
  sdcard::unmount();
}

void UITask::sdLoop() {
  unsigned long now = millis();
  if (!s_sd_ui) {
    s_sd_ui = this;
    sdLoadPrefs();
#ifdef VESPER_TDECK
    for (SdBuf& b : s_sd_bufs) b.b = (char*)malloc(b.cap);  // (over 256 bytes: PSRAM)
#endif
  }
  if (!s_sd_tried) {
    if (now < SD_FIRST_MS) return;
    sdMountNow();
  }
  if (!sdcard::mounted()) return;
  if (s_sd_prefs.logs && now - s_sd_batt_at >= SD_BATT_MS) {
    s_sd_batt_at = now;
    char when[24], line[80];
    sdTimeText(rtc_clock.getCurrentTime(), when, sizeof(when), false);
    uint16_t mv = getBattMilliVolts();
    snprintf(line, sizeof(line), "%s,%lu,%u,%d,%d,%d\n", when, now / 1000, mv, sf32ShownPercent(mv),
             board.isExternalPowered() ? 1 : 0, _display && _display->isOn() ? 1 : 0);
    sdQueue(SD_BUF_BATT, line);
  }
#ifdef TDECK_SHOT
  extern volatile bool tdeck_sd_flush_now;  // debug: write the logs out now (remote.py)
  if (tdeck_sd_flush_now) { tdeck_sd_flush_now = false; s_sd_flush_wanted = true; }
#endif
  if (s_sd_flush_wanted || now - s_sd_flushed_at >= SD_FLUSH_MS) { VTRACE("sd write"); sdFlush(); VTRACE("sd written"); }
#ifdef TDECK_SHOT
  extern volatile bool sf32_sd_backup_now;  // debug: remote.py sdbackup
  if (sf32_sd_backup_now && !s_sd_backup.on) { sf32_sd_backup_now = false; sdStartBackup(); }
#endif
#ifdef VESPER_TDECK
  // T-Deck: only while the screen is off (3 s on): opening a file on the data partition takes
  // 0.1-1.6 s each with ~1100 files on it (measured 2026-11-29), so a backup with the screen on
  // froze touch for seconds at a time. It waits, and pauses when the screen comes on.
  static unsigned long screen_off_at = 0;
  bool screen_on = _display && _display->isOn();
  if (screen_on) screen_off_at = 0;
  else if (!screen_off_at) screen_off_at = now | 1;
  if (s_sd_backup.on) { if ((!screen_on && now - screen_off_at >= 3000) || tdeckUpdateState() == TDU_INSTALLED) sdBackupStep(); }  // (an update's backup: finished before its restart, ui_update.inc)
#else
  if (s_sd_backup.on) sdBackupStep();
#endif
  else if (s_sd_prefs.backups && now > SD_BACKUP_AFTER_MS) {
    uint32_t day = sdToday();
    if (day && day != s_sd_prefs.last_backup_day) sdStartBackup();
  }
}

void UITask::buildSdMenu(MenuScreen& m) {
  char tmp[24];
  static unsigned long tried_at = 0;  // the page opened with no card: look for one (a card put in since start-up)
  if (!sdcard::mounted() && (!tried_at || millis() - tried_at > 5000)) {
    tried_at = millis() | 1;
    sdMountNow();
  }
  m.begin("SD card");
  uint32_t total = 0, free_mb = 0;
  const char* type = "";
  if (sdcard::info(&total, &free_mb, &type)) {
    if (total >= 2048) sprintf(tmp, "%lu/%lu GB free", (unsigned long)(free_mb / 1024), (unsigned long)(total / 1024));
    else sprintf(tmp, "%lu/%lu MB free", (unsigned long)free_mb, (unsigned long)total);
    m.add("Card", ACT_INFO, tmp);
  } else {
    m.add("Card: none", ACT_SD_RETRY, "Retry");  // (not FAT/exFAT shows here too)
  }
  m.addSwitch("Logs", ACT_SD_LOGS, s_sd_prefs.logs);
  m.addSwitch("Daily backup", ACT_SD_BACKUPS, s_sd_prefs.backups);
  if (sdcard::mounted()) {
    if (s_sd_backup.on) strcpy(tmp, "saving...");
    else if (s_sd_prefs.last_backup_day) {
      time_t t = (time_t)(s_sd_prefs.last_backup_day * 86400UL);
      struct tm tmv;
      gmtime_r(&t, &tmv);
      strftime(tmp, sizeof(tmp), "last %m-%d", &tmv);
    } else strcpy(tmp, "");
    m.add("Back up now", ACT_SD_BACKUP_NOW, tmp);
  }
  m.add("Back", ACT_MENU_BACK);
}

// a row of Settings > SD card; true if the menu should be rebuilt
bool UITask::sdAction(MenuAct act) {
  switch (act) {
    case ACT_SD_RETRY:
      showAlert(sdMountNow() ? "SD card found" : "No SD card (FAT/exFAT)", 1500);
      return true;
    case ACT_SD_LOGS:
      s_sd_prefs.logs ^= 1;
      if (!s_sd_prefs.logs) sdFlush();  // (what's waiting still goes)
      sdSavePrefs();
      return true;
    case ACT_SD_BACKUPS:
      s_sd_prefs.backups ^= 1;
      sdSavePrefs();
      return true;
    case ACT_SD_BACKUP_NOW:
      if (s_sd_backup.on) return false;
      sdStartBackup();
      showAlert("Backing up...", 1200);
      return true;
    default: break;
  }
  return false;
}
