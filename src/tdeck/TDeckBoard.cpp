// Based on MeshCore's variants/lilygo_tdeck/TDeckBoard.cpp (MIT, see TDeckBoard.h).
#include "VesperConsole.h"  // (console text: paused on the T-Deck while a PC app is linked)
#include "TDeckBoard.h"
#include <esp_heap_caps.h>
#ifdef VESPER_PM
#include <esp_pm.h>
#include <soc/usb_serial_jtag_reg.h>
#include <soc/soc.h>
#include <hal/wdt_hal.h>    // (the freeze detector: the RTC watchdog)
#include <hal/rwdt_ll.h>
#include <soc/rtc.h>
#include <soc/rtc_cntl_struct.h>
#include <esp_attr.h>
#include <driver/gpio.h>
#include <soc/gpio_periph.h>  // (pins: the pads' registers)
#include <soc/rtc_io_periph.h>
#include <soc/io_mux_reg.h>
#include <soc/gpio_reg.h>
#include <soc/rtc_cntl_reg.h>
#endif
#include "TDeckContacts.h"
#include "TDeckStorage.h"
#include <SPIFFS.h>
#include "SF32RTCClock.h"
extern "C" void vesper_trace(const char* tag);  // the flight recorder (below; empty without the freeze detector)
#include "TDeckDevices.h"
#include "TDeckKeys.h"
#ifdef SF32_COMPANION
#include "TDeckRecovery.h"
#endif
#include "target.h"
#include "SF32TouchInput.h"
#include "TDeckBLE.h"
#include <esp_ota_ops.h>
#include <esp_rom_sys.h>  // (esp_rom_get_reset_reason: "Started" in the log)
#include <esp_sleep.h>

// ---- a firmware update on trial (rollback) ----
// The bootloader (this core's: CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE) boots a newly updated firmware
// as "pending verify", and if it restarts before it's marked good, goes back to the previous one.
// The Arduino core marks every firmware good the moment it starts (initArduino), so a crash a few
// seconds in was never caught. Here it isn't marked at start-up (verifyRollbackLater), but after
// OTA_TRIAL_MS of running (the mesh, the UI loop and the radio going): an update that crashes or
// hangs (the watchdog) before then comes back as the firmware before it, by itself.
// (A USB flash writes boot_app0: no trial, nothing to roll back to.)
#define OTA_TRIAL_MS 60000UL
extern "C" bool verifyRollbackLater() { return true; }

static void otaCheckRolledBack(TDeckBoard& b) {  // at start-up: the last update rolled back? (logged once)
  const esp_partition_t* bad = esp_ota_get_last_invalid_partition();
  if (!bad) return;
  uint8_t sha[32];
  if (esp_partition_get_sha256(bad, sha) != ESP_OK) return;
  uint8_t seen[8] = {};
  File f = SPIFFS.open("/vesper_ota", "r");  // (the rolled-back image's hash, once it's been logged)
  if (f) { f.read(seen, 8); f.close(); }
  if (memcmp(seen, sha, 8) == 0) return;
  b.logEvent("Update rolled back: it crashed", bad->label);
  if (File w = SPIFFS.open("/vesper_ota", "w")) { w.write(sha, 8); w.close(); }
}

static void otaConfirmLoop(TDeckBoard& b) {  // after the trial: an update on trial marked good
  static bool done = false;
  if (done || millis() < OTA_TRIAL_MS) return;
  done = true;
  const esp_partition_t* run = esp_ota_get_running_partition();
  esp_ota_img_states_t st;
  if (run && esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
    esp_ota_mark_app_valid_cancel_rollback();
    b.logEvent("Update confirmed", run->label);
  }
}

#define ON_HOLD_MS 1000  // powered off: the trackball held this long turns it on

// Empty battery: on battery below SF32_BATT_EMPTY_MV for 3 checks 10 s apart, power off (as
// the SF32 does), so the cell isn't run down until the chip browns out and restarts over and
// over (2026-11-22: it went on doing that down to ~2.4 V). Off, the charger still charges it.
// Started again soon after (a resting cell creeps back up), it needs RESTART_BATT_MV for the
// first minute; at the very start one low reading is enough (a power dip restart).
#define LOW_BATT_MV       SF32_BATT_EMPTY_MV
#define RESTART_BATT_MV   (LOW_BATT_MV + 100)
#define RESTART_WINDOW_MS 60000UL
#define BATT_CHECK_MS     10000UL
#define LOW_BATT_CHECKS   3
RTC_DATA_ATTR static bool s_off_empty = false;  // powered off on an empty battery (kept while off)
extern "C" void sf32_before_poweroff(int reason);  // the companion UI (ui_power.inc)

#if defined(VESPER_PM) && defined(TDECK_WATCH)
static void rtc_wdt_stop();  // (the freeze detector's timer, below)
#else
static void rtc_wdt_stop() {}
#endif

// Woken from "off" by the trackball: on only if it's held down a second (a knock in a pocket
// goes back to sleep at once)
static void checkPowerOnHold() {
  if (esp_reset_reason() != ESP_RST_DEEPSLEEP) return;
  rtc_gpio_hold_dis((gpio_num_t)P_LORA_NSS);  // (held high while off: powerOff())
  rtc_gpio_deinit((gpio_num_t)PIN_USER_BTN);   // (the wake pin: a normal pin again)
  if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_EXT0) return;
  pinMode(PIN_USER_BTN, INPUT_PULLUP);
  for (uint32_t t0 = millis(); millis() - t0 < ON_HOLD_MS; delay(10)) {
    if (digitalRead(PIN_USER_BTN) == HIGH) {  // let go too soon: back off
      rtc_gpio_hold_en((gpio_num_t)P_LORA_NSS);
      rtc_gpio_pullup_en((gpio_num_t)PIN_USER_BTN);
      esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_USER_BTN, 0);
      rtc_wdt_stop();
      esp_deep_sleep_start();
    }
  }
}

static bool storageOnUsb() { return board.isExternalPowered(); }
// The storage check's messages ("Storage problem", "Updating storage", "plug in USB"): on USB serial
// and on the screen, which isn't up yet at this point of start-up (MeshCore starts it later): brought
// up here. Without it a T-Deck stopped by the check (a first install over another firmware, say)
// looked dead.
static void storageNote(const char* title, const char* line) {
  VCON_PRINTF("%s: %s\n", title, line);
  static bool up = false, tried = false;
  if (!tried) { tried = true; up = display.begin(); if (up) display.turnOn(); }
  if (!up) return;
  bool problem = strstr(title, "problem") != NULL;
  display.startFrame();
  display.setSquareLayout(true);  // (the full screen: startFrame sets the narrow layout each frame, as the UI knows)
  display.setTextSize(2);
  display.setColor(problem ? UIColor::warning_txt : UIColor::primary_txt);
  display.drawTextCentered(display.width() / 2, 18, title);
  display.setTextSize(1);
  display.setColor(UIColor::primary_txt);
  display.setCursor(8, 46);
  display.printWordWrap(line, display.width() - 16);
  if (problem) {
    display.setColor(UIColor::secondary_txt);
    display.setCursor(8, 92);
    display.printWordWrap("Nothing was changed or started. To start fresh: erase and flash again (FLASHING-TDECK.md).", display.width() - 16);
  }
  display.endFrame();
}

void TDeckBoard::begin() {
#ifdef VESPER_PM
  {  // power management (tdeck-pm): 80-240 MHz by frequency scaling; light sleep: not yet (phase 2, step 2)
    esp_pm_config_esp32s3_t pm = {};
    pm.max_freq_mhz = 240;
    pm.min_freq_mhz = 80;  // (the APB clock stays 80 MHz: the buses' rates don't change)
    pm.light_sleep_enable = false;
    esp_err_t e = esp_pm_configure(&pm);
    VCON_PRINTF("PM configured: %d\n", (int)e);
    _cpu_low = true;  // (no lock held yet: the first setCpuLow(false) takes it)
  }
#endif
  checkPowerOnHold();
  // Allocations over 256 bytes go to the 8 MB PSRAM, not the ~320 KB internal RAM (the
  // framework's default: 4 KB). Bluetooth's and MeshCore's buffers made from here on land
  // there, leaving the internal RAM for what must be in it (Wi-Fi, DMA).
  heap_caps_malloc_extmem_enable(256);

  // The screen, LoRa radio and microSD share one SPI bus: every chip select high (idle)
  // before anything talks on it, or a floating CS lets two chips answer at once.
  pinMode(P_LORA_NSS, OUTPUT);
  digitalWrite(P_LORA_NSS, HIGH);
  pinMode(PIN_TFT_CS, OUTPUT);
  digitalWrite(PIN_TFT_CS, HIGH);
  pinMode(PIN_SD_CS, OUTPUT);
  digitalWrite(PIN_SD_CS, HIGH);

  ESP32Board::begin();  // (I2C on 18/8: keyboard, touch)

  // Peripheral power: keyboard, backlight, microSD, amplifier, trackball
  pinMode(PIN_PERF_POWERON, OUTPUT);
  digitalWrite(PIN_PERF_POWERON, HIGH);

  pinMode(PIN_USER_BTN, INPUT);
  pinMode(P_LORA_MISO, INPUT_PULLUP);

  // (No deep sleep wake check: the radio's DIO1 is GPIO45, which can't wake the S3 from deep
  // sleep, so a received packet never starts it.)

  // Bring-up: give a USB serial monitor up to 2 s to connect, so the boot messages are seen.
  for (uint32_t t = millis(); !Serial && millis() - t < 2000; ) delay(10);

#ifdef SF32_COMPANION
  tdeckRecoveryAtStart();  // (three crashes in a row: the recovery screen, before anything below can crash again)
#endif

  // the data partition: LittleFS, moved over from SPIFFS once (TDeckStorage.cpp); never returns
  // if it can't be made safe, so MeshCore never starts on an empty partition
  _storage = tdeckStorageBegin(storageOnUsb, storageNote);
  { extern void tdeckFsFastInstall(); tdeckFsFastInstall(); }  // (file operations at full CPU speed: TDeckStorage.cpp)
  tdeckTrimContacts();  // before MeshCore loads them (see TDeckContacts.h)
  tdeckKeysBegin();
}

#ifdef TDECK_SHOT
void tdeck_shot_poll();  // TDeckShot.cpp (debug builds)
extern unsigned long tdeck_cpu_switches, tdeck_cpu_switch_max_us;  // (below: the memory report)
void tdeck_radiospi_poll();  // TDeckRemote.cpp (debug radiospi)
void tdeck_sdread_poll();  // TDeckRemote.cpp (debug sdread)
extern "C" void tdeck_mem_report(const char* when, bool startup);  // (below: the memory report)
#endif

#ifdef TDECK_POWER_AB
// Measuring build (env tdeck_power_ab): the power savings (pacing, 80 MHz) are on for an hour,
// off for an hour, and so on from boot; each change goes in the event log (Settings > Logs), so
// the drain of each can be read off the battery history.
static bool savingOff() { return (millis() / 3600000UL) % 2 == 1; }
#else
static inline bool savingOff() { return false; }
#endif

// The main loop's pacing, as the SF32's src/main.cpp does it (the companion UI sets these):
// it runs once per pass of MeshCore's loop, at the end (MeshCore's main.cpp calls board.loop()).
extern volatile bool sf32_ui_animating;
extern volatile uint8_t sf32_ui_wait_ms, sf32_loop_sleep_ms;
extern volatile uint16_t sf32_loop_event_ms;

// Screen off, on battery: wait up to ms for something to happen, in 10 ms naps (each lets the
// CPU idle): a packet coming in or going out (DIO1), the trackball click or a roll. With a phone
// connected only the normal nap: its commands would wait otherwise.
static void waitForEvents(uint32_t ms) {
  if (bluetooth_connected()) ms = sf32_loop_sleep_ms;
  for (uint32_t t0 = millis(); millis() - t0 < ms; ) {
    if (digitalRead(P_LORA_DIO_1) == HIGH || digitalRead(PIN_USER_BTN) == LOW || tdeckKeysPending()) return;
    delay(10);
  }
}

// The clock across a restart (2026-12-20). ESP-IDF keeps the time in two RTC registers (the boot
// time) plus a running total in RTC no-init memory (esp_clk.c: s_esp_rtc_time_us), which it never
// checks. A different firmware lays that memory out differently (the debug build has more in it),
// so after a flash it can read what the last firmware left there as time: 2029 for ~40 s after
// the debug flash on 12-20, 2084 after a flash on 12-13, taken as a real time until Wi-Fi set it.
// Which firmware ran last is kept here too (its ELF's SHA-256, in the same memory): a different one
// (or random bytes, after power was lost) means the time isn't to be trusted: SF32RTCClock::begin
// starts it as "not known", for Wi-Fi, the phone or GPS to set (Wi-Fi does it within ~30 s).
#define FW_MAGIC 0x46574944UL  // "FWID"
RTC_NOINIT_ATTR static uint32_t s_fw_magic;
RTC_NOINIT_ATTR static uint8_t s_fw_sha[8];
bool tdeck_firmware_changed() {
  static int changed = -1;  // (worked out once, at the first call: start-up)
  if (changed < 0) {
    const esp_app_desc_t* app = esp_ota_get_app_description();
    changed = s_fw_magic != FW_MAGIC || memcmp(s_fw_sha, app->app_elf_sha256, sizeof(s_fw_sha)) != 0;
    memcpy(s_fw_sha, app->app_elf_sha256, sizeof(s_fw_sha));
    s_fw_magic = FW_MAGIC;
  }
  return changed;
}

#ifdef TDECK_WATCH
extern "C" volatile const char* g_where;
#endif
#ifdef TDECK_SHOT
extern "C" { unsigned long tdeck_prof[5] = {0, 0, 0, 0, 0}; }  // (debug: FRAMET: touch, keys, the remote's serial, the wait, the board in all)
#endif
#if defined(VESPER_PM) && defined(TDECK_WATCH)
static void froze_report(TDeckBoard* b);  // (the freeze detector, below)
#endif
void TDeckBoard::loop() {
#ifdef TDECK_SHOT
  unsigned long pr0 = micros();
#endif
#ifdef TDECK_WATCH
  g_where = "board";
#endif
  if (!_boot_done) {  // the filesystem is mounted by now (MeshCore's setup())
    _boot_done = true;
    if (_rtc) _rtc->afterSetup();
#if defined(VESPER_PM) && defined(TDECK_WATCH)
    froze_report(this);  // (the freeze detector's note, if it restarted the chip)
#endif
    checkBootLog();  // why it started (Settings > Logs: "Started. Before: ...")
    if (_storage.moved) {  // the data partition moved to LittleFS just now (TDeckStorage.cpp)
      char extra[48];
      snprintf(extra, sizeof(extra), "%d files, %u KB, %lu s", _storage.files, (unsigned)(_storage.bytes / 1024), _storage.ms / 1000);
      logEvent("Storage moved to LittleFS", extra);
    } else if (_storage.fresh) {
      logEvent("Storage: new LittleFS");
    }
    checkBattery(true);
    otaCheckRolledBack(*this);
#ifdef SF32_COMPANION
    if (tdeckRecoveryShown()) logEvent("Recovery screen shown");
#endif
  }
  otaConfirmLoop(*this);
#ifdef SF32_COMPANION
  tdeckRecoveryLoop();
#endif
#ifdef TDECK_CRASH_TEST  // (a test build: crashes this many ms in. Under a minute an update to it should roll back;
  // later, three crashes should open the recovery screen)
  if (millis() > TDECK_CRASH_TEST) { VCON_PRINTLN("CRASH TEST: abort"); Serial.flush(); abort(); }
#endif
  if (millis() - _batt_check_at >= BATT_CHECK_MS) checkBattery(false);
  {  // internal RAM running short (Wi-Fi drops packets under ~10 KB: 2026-11-30): once per start, in
     // the event log, with the lowest seen (Settings > Logs; the remote's `log`)
    static bool warned = false;
    static unsigned long checked_at = 0;
    if (!warned && millis() - checked_at > 30000) {
      checked_at = millis();
      size_t low = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
      if (low < 16 * 1024) {
        warned = true;
        char extra[24];
        snprintf(extra, sizeof(extra), "lowest %u KB", (unsigned)(low / 1024));
        logEvent("Low memory", extra);
      }
    }
  }
  // the touch chip and the keyboard are asked over I2C only while the screen is on (or taps
  // wake it): with it off, nothing they say is used
  bool screen = !_display || _display->isOn() || touch_input.tapWake();
#ifdef TDECK_SHOT
  unsigned long pr1 = micros();
#endif
  if (screen) tdeck_touch_poll();
#ifdef TDECK_SHOT
  unsigned long pr2 = micros();
#endif
  tdeckKeysActive(screen);
#ifdef TDECK_SHOT
  unsigned long pr3 = micros();
  tdeck_shot_poll();
  tdeck_radiospi_poll();
  tdeck_sdread_poll();
  { static bool reported = false; if (!reported && millis() > 30000) { reported = true; tdeck_mem_report("30 s after start-up", true); } }
  unsigned long pr4 = micros();
  tdeck_prof[0] += pr2 - pr1; tdeck_prof[1] += pr3 - pr2; tdeck_prof[2] += pr4 - pr3;
#endif
#ifdef TDECK_POWER_AB
  static int phase = -1;
  if (phase != (int)savingOff()) {
    phase = savingOff();
    logEvent(phase ? "A/B: savings off" : "A/B: savings on");
    if (phase) setCpuLow(false);
  }
  if (phase) return;  // (no pacing: the loop runs flat out, as before)
#endif
#ifdef TDECK_WATCH
  g_where = "board: the loop's wait";
#endif
  if (sf32_ui_animating) delay(sf32_ui_wait_ms);  // mid-animation: back for its next frame
  else if (sf32_loop_event_ms) waitForEvents(sf32_loop_event_ms);
  else delay(sf32_loop_sleep_ms);  // 4 ms with the screen in use, else 25: the CPU idles meanwhile
#ifdef TDECK_WATCH
  g_where = "MeshCore's loop, interfaces (after the board)";
#endif
#ifdef TDECK_SHOT
  tdeck_prof[3] += micros() - pr4; tdeck_prof[4] += micros() - pr0;
#endif
}

// USB power (TDeckBoard.h): a PC talking to it, or the supply rail above any cell's voltage.
// 4.30 V on, 4.25 V off (a weak USB port sags under load); read at most once a second.
#define RAIL_USB_ON_MV  4300
#define RAIL_USB_OFF_MV 4250
bool TDeckBoard::isExternalPowered() {
  if (HWCDC::isPlugged()) return true;
  if (!_rail_at || millis() - _rail_at >= 1000) {
    _rail_at = millis() | 1;
    uint16_t mv = getBattMilliVolts();
    bool usb = mv >= (_rail_usb ? RAIL_USB_OFF_MV : RAIL_USB_ON_MV);
    if (usb != _rail_usb) vesper_trace(usb ? "usb in" : "usb out");
    _rail_usb = usb;
  }
  return _rail_usb;
}

void TDeckBoard::checkBattery(bool at_start) {
  _batt_check_at = millis();
  bool after_empty = s_off_empty && esp_reset_reason() == ESP_RST_DEEPSLEEP && millis() < RESTART_WINDOW_MS;
  uint16_t limit = after_empty || esp_reset_reason() == ESP_RST_BROWNOUT ? RESTART_BATT_MV : LOW_BATT_MV;
  uint16_t mv = getBattMilliVolts();
  if (isExternalPowered() || mv == 0 || mv >= limit) { _low_batt_count = 0; return; }
  // a normal start: the first 45 s sag (Wi-Fi joining; 2026-12-10 ~110 mV): not counted, so a
  // ~40 % cell can't be taken for empty (after an empty power-off or a power dip: counted at once)
  // (under 3.2 V no sag explains it: empty)
  if (!after_empty && esp_reset_reason() != ESP_RST_BROWNOUT && millis() < 45000UL && mv >= 3200) { _low_batt_count = 0; return; }
  if (at_start && esp_reset_reason() == ESP_RST_BROWNOUT) _low_batt_count = LOW_BATT_CHECKS;  // (it just browned out)
  else if (++_low_batt_count < LOW_BATT_CHECKS) return;
  char extra[24];
  snprintf(extra, sizeof(extra), "%u mV", (unsigned)mv);
  logEvent("Power off: battery empty", extra);
  sf32_before_poweroff(1);  // the UI saves its data and says so
  setPowerOffReason("battery empty");
  powerOff();
}

// ---- why it last stopped (/sf32_boot, as the SF32's) ----
// "running" while up; a deliberate power-off / reboot writes its reason first. Until 2026-12-10
// only a crash, a watchdog and a power dip were logged: that day it restarted by itself on
// battery, untouched, with nothing in the log. Now every start is logged, with the chip's own
// reset codes (esp_reset_reason, the ROM's per core, the wake cause) for anything unexpected.
#define BOOT_FILE "/sf32_boot"

void tdeckBootNote(const char* state) {
  File f = SPIFFS.open(BOOT_FILE, "w");
  if (f) f.write((const uint8_t*)state, strlen(state));
}

void TDeckBoard::reboot() {
  tdeckBootNote("reboot");
  ESP32Board::reboot();
}

void TDeckBoard::checkBootLog() {
  char prev[32] = "";
  if (File f = SPIFFS.open(BOOT_FILE, "r")) {
    int n = f.read((uint8_t*)prev, sizeof(prev) - 1);
    prev[n > 0 ? n : 0] = 0;
  }
  esp_reset_reason_t r = esp_reset_reason();
  const char* why;
  switch (r) {
    case ESP_RST_PANIC: why = "crash"; break;
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: why = "watchdog"; break;
    case ESP_RST_BROWNOUT: why = "power dip"; break;
    case ESP_RST_POWERON: why = "power lost"; break;  // (or the power switch)
    case ESP_RST_SW: why = "unexpected software restart"; break;
    default: why = "unexpected reset"; break;  // (ESP-IDF 4.4 counts a reset over USB here: r0 tells)
  }
  if (r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT || r == ESP_RST_BROWNOUT)
    snprintf(_last_stop, sizeof(_last_stop), "%s", why);  // (whatever the file says: it was running)
  else if (prev[0] == 0) strcpy(_last_stop, "none yet (first start)");
  else if (strncmp(prev, "off:", 4) == 0) snprintf(_last_stop, sizeof(_last_stop), "power off (%s)", prev + 4);
  else if (strcmp(prev, "reboot") == 0) strcpy(_last_stop, "normal reboot");
  else if (strcmp(prev, "update") == 0) strcpy(_last_stop, "update");
  else snprintf(_last_stop, sizeof(_last_stop), "%s", why);
  tdeckBootNote("running");
  char ev[64];
  snprintf(ev, sizeof(ev), "Started. Before: %s", _last_stop);
  char extra[48];  // the chip's own codes: esp_reset_reason, the ROM's reset reason per core, wake cause
  snprintf(extra, sizeof(extra), "rst=%d,r0=%d,r1=%d,wake=%d", (int)r, (int)esp_rom_get_reset_reason(0),
           (int)esp_rom_get_reset_reason(1), (int)esp_sleep_get_wakeup_cause());
  logEvent(ev, extra);
}

void TDeckBoard::powerOff() {
  s_off_empty = strcmp(_poweroff_reason, "battery empty") == 0;
  {
    char state[32];
    snprintf(state, sizeof(state), "off:%s", _poweroff_reason);
    tdeckBootNote(state);
  }
#ifdef DISPLAY_CLASS
  display.turnOff();
#endif
  radio_driver.powerOff();
  digitalWrite(P_LORA_NSS, HIGH);
  rtc_gpio_hold_en((gpio_num_t)P_LORA_NSS);  // (the radio stays deselected, asleep)
  // the peripherals' power (keyboard, touch, backlight, trackball sensors, microSD, amplifier)
  // off: their pins first to inputs, so nothing feeds them through a pin meanwhile
  extern void tdeck_sound_off();
  tdeck_sound_off();  // (the speaker's I2S pins too)
  for (int pin : {PIN_TFT_CS, PIN_SD_CS, 11 /* TFT DC */, 42 /* backlight */}) pinMode(pin, INPUT);
  digitalWrite(PIN_PERF_POWERON, LOW);
  Serial.flush();
  delay(100);
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  rtc_gpio_pullup_en((gpio_num_t)PIN_USER_BTN);  // the trackball click: pressed = low
  esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_USER_BTN, 0);
  // the freeze detector's timer counts asleep too: left on, it started the board again 32 s after
  // every power-off (2026-12-25: an empty one about 115 times in 3 h, down to 2.5 V)
  rtc_wdt_stop();
  esp_deep_sleep_start();
}

void TDeckBoard::setCpuLow(bool low) {
  if (savingOff()) low = false;
  if (low == _cpu_low) return;
  _cpu_low = low;
#ifdef TDECK_SHOT
  unsigned long c0 = micros();
#endif
#ifdef VESPER_PM
  // (the ESP-IDF build with power management, tdeck-pm: its frequency scaling decides the clock;
  // 240 MHz is a lock held while wanted, 80 MHz its floor. Arduino's setCpuFrequencyMhz would set
  // the clock behind its back.)
  static esp_pm_lock_handle_t full = nullptr;
  if (!full) esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "vesper_full", &full);
  if (full) { if (low) esp_pm_lock_release(full); else esp_pm_lock_acquire(full); }
#else
  setCpuFrequencyMhz(low ? 80 : 240);
#endif
#ifdef TDECK_SHOT
  tdeck_cpu_switches++;
  unsigned long us = micros() - c0;
  if (us > tdeck_cpu_switch_max_us) tdeck_cpu_switch_max_us = us;
#endif  // (80: the lowest that keeps Bluetooth and the APB clock)
}

#ifdef VESPER_PM
// Light sleep (tdeck-pm, phase 2): with it allowed, ESP-IDF's power management sleeps the chip
// whenever every task is waiting (tickless idle): between the main loop's passes (25 ms naps with
// the screen off), Bluetooth keeping its timing on the main crystal (modem sleep). Only on battery
// (USB would drop: debug sleeponusb 1 for a test) and not while the GPS module is awake
// (TDeckGPS holds a lock: its serial port can't receive asleep). The radio's packets wait in the
// radio: TDeckRadio::recvRaw checks DIO1 after each wake, in case its edge came while asleep.
extern "C" {
volatile bool tdeck_sleep_on_usb = false; volatile unsigned long tdeck_sleep_on_usb_until = 0;  // (debug: sleeponusb N s)
extern volatile bool tdeck_wifi_on;  // TDeckWifi.cpp: never asleep with Wi-Fi on
char tdeck_sleep_stats[80] = "";  // (debug pmlocks: the time asleep, as of light sleep's last switch-off)
}
static unsigned long s_awake_until = 0;  // after a sleep test: kept awake a minute, USB coming back
static int s_sleep_cur = -1;              // light sleep allowed now (setLightSleep; -1 not set yet)
static unsigned long s_sleep_switch_ms = 0;  // when it last switched (the freeze note)

// USB after light sleep: the USB port's clock stops while asleep, the PC gives up on it, and with its
// D+ pull-up never let go the PC doesn't look again (the T-Deck stayed off USB until replugged).
// Letting go of D+ for a moment looks like a fresh plug-in.
static void usb_replug() {
  SET_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG, USB_SERIAL_JTAG_PAD_PULL_OVERRIDE);
  CLEAR_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG, USB_SERIAL_JTAG_DP_PULLUP);
  delay(20);
  SET_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG, USB_SERIAL_JTAG_DP_PULLUP);
  CLEAR_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG, USB_SERIAL_JTAG_PAD_PULL_OVERRIDE);
}

#ifdef TDECK_SHOT
static void sleep_stats_snapshot() {  // the SLEEP row of ESP-IDF's mode table (only shown while sleep is on)
  static char out[1024];
  FILE* f = fmemopen(out, sizeof(out) - 1, "w");
  if (!f) return;
  esp_pm_dump_locks(f); fclose(f); out[sizeof(out) - 1] = 0;
  const char* p = strstr(out, "\nSLEEP");
  if (!p) return;
  p++;
  size_t n = strcspn(p, "\n");
  if (n >= sizeof(tdeck_sleep_stats)) n = sizeof(tdeck_sleep_stats) - 1;
  memcpy(tdeck_sleep_stats, p, n); tdeck_sleep_stats[n] = 0;
}

// `pins`: every pad's setup (debug). Taken again each time light sleep switches on, so `pins asleep`
// shows the pads as the chip went to sleep with the screen off. (Light sleep keeps the pads as they
// are unless a pad's SLP_SEL is set: then its separate sleep setup takes over.)
static const char* pin_name(int n) {
  switch (n) {
    case 0: return "BTN"; case 1: return "BALL_L"; case 2: return "BALL_R"; case 3: return "BALL_U";
    case 4: return "VBAT"; case 5: return "I2S_WS"; case 6: return "I2S_DO"; case 7: return "I2S_BCK";
    case 8: return "SCL"; case 9: return "LORA_CS"; case 10: return "PWR_ON"; case 11: return "TFT_DC";
    case 12: return "TFT_CS"; case 13: return "LORA_BSY"; case 14: return "MIC_DIN"; case 15: return "BALL_D";
    case 16: return "TP_INT"; case 17: return "LORA_RST"; case 18: return "SDA"; case 19: return "USB_D-";
    case 20: return "USB_D+"; case 21: return "MIC_WS"; case 38: return "MISO"; case 39: return "SD_CS";
    case 40: return "SCLK"; case 41: return "MOSI"; case 42: return "TFT_BL"; case 43: return "GPS_TX";
    case 44: return "GPS_RX"; case 45: return "LORA_IRQ"; case 46: return "KB_INT"; case 47: return "MIC_SCK";
    case 48: return "MIC_MCK";
    default: return (n >= 26 && n <= 37) ? "flash/ram" : "";
  }
}
static int pins_dump(char* out, size_t cap) {
  size_t k = snprintf(out, cap, "gpio name      fn  sig out oe in ie pu pd slp rtc hold\n");
  for (int n = 0; n <= 48 && k < cap; n++) {
    if (!GPIO_IS_VALID_GPIO(n)) continue;
    uint32_t mux = REG_READ(GPIO_PIN_MUX_REG[n]);
    uint32_t sig = REG_READ(GPIO_FUNC0_OUT_SEL_CFG_REG + 4 * n) & 0x1FF;
    int out_ = n < 32 ? (REG_READ(GPIO_OUT_REG) >> n) & 1 : (REG_READ(GPIO_OUT1_REG) >> (n - 32)) & 1;
    int oe = n < 32 ? (REG_READ(GPIO_ENABLE_REG) >> n) & 1 : (REG_READ(GPIO_ENABLE1_REG) >> (n - 32)) & 1;
    int in = n < 32 ? (REG_READ(GPIO_IN_REG) >> n) & 1 : (REG_READ(GPIO_IN1_REG) >> (n - 32)) & 1;
    int rtc = 0, hold = 0;
    int ri = rtc_io_num_map[n];
    if (ri >= 0) {
      const rtc_io_desc_t& d = rtc_io_desc[ri];
      rtc = d.mux && (REG_READ(d.reg) & d.mux) ? 1 : 0;
      hold = d.hold && (REG_READ(RTC_CNTL_PAD_HOLD_REG) & d.hold) ? 1 : 0;
    }
    k += snprintf(out + k, cap - k, "%4d %-9s %2u %4u %3d %2d %2d %2d %2d %2d %3d %3d %4d\n", n, pin_name(n),
                  (unsigned)((mux >> MCU_SEL_S) & MCU_SEL_V), (unsigned)sig, out_, oe, in,
                  (mux & FUN_IE) ? 1 : 0, (mux & FUN_PU) ? 1 : 0, (mux & FUN_PD) ? 1 : 0,
                  (mux & SLP_SEL) ? 1 : 0, rtc, hold);
  }
  if (k < cap) k += snprintf(out + k, cap - k, "digital pad hold reg 0x%08x\n",
                             (unsigned)REG_READ(RTC_CNTL_DIG_PAD_HOLD_REG));
  return (int)k;
}
static char s_pins_asleep[2600];
static unsigned long s_pins_asleep_at = 0;
extern "C" void tdeck_pins_print(bool asleep) {
  if (asleep) {
    if (!s_pins_asleep_at) { VCON_PRINTLN("PINS asleep: none yet"); return; }
    VCON_PRINTF("PINS as light sleep switched on, %lu s ago\n%s", (millis() - s_pins_asleep_at) / 1000,
                  s_pins_asleep);
  } else {
    static char now[2600];
    pins_dump(now, sizeof(now));
    VCON_PRINTF("PINS now\n%s", now);
  }
  VCON_PRINTLN("END");
}
#endif

// Inputs nothing drives with the screen off (`pins asleep`, 2026-12-08): a floating input can
// leak. The mic codec's pins (unused: pull-downs) and the shared SPI bus's MISO (every chip
// select high: a pull-up, as SD cards want). Set each time sleep switches on (SPI/SD restarts
// may set the pads up again).
static void tie_floating_pins() {
  static const gpio_num_t down[] = {GPIO_NUM_14, GPIO_NUM_47, GPIO_NUM_48};
  for (gpio_num_t g : down) { gpio_pullup_dis(g); gpio_pulldown_en(g); }
  gpio_pulldown_dis((gpio_num_t)P_LORA_MISO); gpio_pullup_en((gpio_num_t)P_LORA_MISO);
}

void TDeckBoard::setLightSleep(bool allowed) {
  int& cur = s_sleep_cur;
  if (tdeck_sleep_on_usb && (long)(millis() - tdeck_sleep_on_usb_until) > 0) {  // the test's time is up:
    tdeck_sleep_on_usb = false;                                              // awake a minute for USB
    s_awake_until = millis() + 60000UL;  // (USB unseen while asleep: on a full cell it looks like battery)
  }
  bool hold = (long)(s_awake_until - millis()) > 0;
  bool want = allowed && !hold && !tdeck_wifi_on && (!isExternalPowered() || tdeck_sleep_on_usb);
  if ((int)want == cur) return;
  bool was = cur == 1;
  cur = want;
  vesper_trace(want ? "sleep on" : "sleep off");
  s_sleep_switch_ms = millis();
  if (want) tie_floating_pins();
#ifdef TDECK_SHOT
  if (was) sleep_stats_snapshot();
  if (want) { pins_dump(s_pins_asleep, sizeof(s_pins_asleep)); s_pins_asleep_at = millis() | 1; }
#endif
  esp_pm_config_esp32s3_t pm = {};
  pm.max_freq_mhz = 240;
  pm.min_freq_mhz = 80;
  pm.light_sleep_enable = want;
  esp_pm_configure(&pm);
  // (on USB: back on it. Always, linked or not: 2026-12-06 the PC's setup failed halfway as the chip
  // fell asleep ("can't set config", error -71), the link counted as up, and USB stayed dead)
  if (was && (hold || isExternalPowered())) usb_replug();
}
#endif

// SF32Display calls this before using the panel: back to full speed to draw
extern "C" void sf32_cpu_full_speed() { board.setCpuLow(false); }

extern "C" void sf32_pm_event(int) {}  // (battery stats: the SF32's power manager)
extern "C" void sf32_wake_loop(void) {}  // (the loop doesn't wait for events here yet)

int TDeckBoard::chipTempC() {
  static int t = 0;
  static unsigned long at = 0;
  if (!at || millis() - at > 30000) {
    t = (int)lroundf(temperatureRead());
    at = millis() | 1;
  }
  return t;
}

// ---- event log (Settings > Logs): the SF32's format and file, the last 20 as the SF32's (40 until
// 2026-12-10: the user's choice to match; the microSD card's events.log keeps them all) ----
#define LOG_FILE "/sf32_log"
#define LOG_MAX  20
#define LOG_LINE 160
#define LOG_SEP  '\x1f'

extern "C" __attribute__((weak)) void sf32_sd_event(const char* line) { (void)line; }  // (ui_sdcard.inc)

#ifdef TDECK_WATCH
// where the main loop is stuck (breadcrumbs; a watcher task: prints them in debug builds, and
// with light sleep (tdeck-pm, any build) the freeze detector)
extern "C" volatile const char* g_where = "start";
extern "C" volatile uint32_t g_loops = 0;
// a long job in the main loop still moving (the remote's file list, say): counts as a pass, so
// the freeze detector (FREEZE_S) only fires on a loop that's really stuck
extern "C" void tdeck_alive() { g_loops++; }
#ifdef VESPER_PM
// The freeze detector (tdeck-pm): 2026-12-05 the board froze on battery, asleep, with nothing in the
// event log (the task watchdog doesn't watch the main loop, and its clock stops in light sleep).
// - the main loop stuck FREEZE_S: the watcher notes where (g_where) and crashes on purpose: a
//   restart, the core dump in flash, "Froze" in the event log on the way back up
// - the watcher itself not running (the whole chip stuck, asleep or not): the RTC watchdog, fed by
//   the watcher each second and counting asleep too, restarts the chip after RTC_WDT_S
// The note survives both restarts (RTC memory: kept unless power is lost).
#define FREEZE_S    60
#define RTC_WDT_S   30  // (90 until 2026-12-12: a frozen node back in ~35 s, not ~100)
#define FROZE_MAGIC 0x465A4E31UL
RTC_NOINIT_ATTR static uint32_t s_froze_magic;
RTC_NOINIT_ATTR static uint32_t s_froze_by;  // 0 nothing yet (the hardware timer if restarted), 1 the watcher
RTC_NOINIT_ATTR static char s_froze_where[48];
// the state at the watcher's last pass (2026-12-12: a whole-chip freeze "at: sd" around waking the
// screen and plugging USB in, on battery overnight; which state it died in wasn't known):
RTC_NOINIT_ATTR static uint32_t s_froze_t;      // the clock (0: not known), else
RTC_NOINIT_ATTR static uint32_t s_froze_up_s;   // seconds since start-up
RTC_NOINIT_ATTR static uint32_t s_froze_state;  // bit 0 light sleep allowed, 1 USB, 8..15 awake reasons
RTC_NOINIT_ATTR static uint32_t s_froze_sw_s;   // seconds since light sleep last switched
// The flight recorder: the last TRACE_N things the board did (vesper_trace: light sleep on/off, the
// screen, USB, microSD writes, radio sends, Wi-Fi), each with its uptime, in RTC memory: after a
// freeze's restart they go to /sf32_froze (2026-12-12: the freeze test couldn't make it happen, so
// real use has to show what led up to one).
#define TRACE_N     24
#define TRACE_MAGIC 0x54524331UL
struct TraceEntry { uint32_t ms; char tag[12]; };
RTC_NOINIT_ATTR static uint32_t s_trace_magic, s_trace_head;
RTC_NOINIT_ATTR static TraceEntry s_trace[TRACE_N];
static portMUX_TYPE s_trace_mux = portMUX_INITIALIZER_UNLOCKED;
static bool s_trace_ready = false;  // (set once the last run's entries have been read)
extern "C" void vesper_trace(const char* tag) {
  if (!s_trace_ready) return;
  uint32_t ms = millis();
  portENTER_CRITICAL(&s_trace_mux);
  TraceEntry& e = s_trace[s_trace_head % TRACE_N];
  e.ms = ms;
  strncpy(e.tag, tag, sizeof(e.tag) - 1);
  e.tag[sizeof(e.tag) - 1] = 0;
  s_trace_head = (s_trace_head + 1) % TRACE_N;
  portEXIT_CRITICAL(&s_trace_mux);
}
#ifdef TDECK_SHOT
extern "C" void tdeck_trace_print() {  // (debug: trace)
  Serial.printf("TRACE ready=%d magic=%d head=%lu up=%lus\n", (int)s_trace_ready, (int)(s_trace_magic == TRACE_MAGIC),
                (unsigned long)s_trace_head, (unsigned long)(millis() / 1000));
  for (int i = 0; i < TRACE_N; i++) {
    const TraceEntry& e = s_trace[(s_trace_head + i) % TRACE_N];
    if (e.ms) Serial.printf("TRACE %lu %.11s\n", (unsigned long)e.ms, e.tag);
  }
}
#endif
// the entries before a freeze, oldest first, as seconds before the watcher's last pass
static void trace_save(const char* what, const char* extra) {
  if (s_trace_magic != TRACE_MAGIC || s_trace_head >= TRACE_N) return;
  File f = SPIFFS.open("/sf32_froze", "w");
  if (!f) return;
  f.printf("%s, %s\nlast %u things before it (s before the last check, then what):\n", what, extra, TRACE_N);
  for (int i = 0; i < TRACE_N; i++) {
    const TraceEntry& e = s_trace[(s_trace_head + i) % TRACE_N];
    if (!e.ms || e.ms > s_froze_up_s * 1000UL + 2000UL) continue;  // (empty, or garbage)
    char tag[sizeof(e.tag)];
    memcpy(tag, e.tag, sizeof(tag)); tag[sizeof(tag) - 1] = 0;
    for (char* c = tag; *c; c++) if (*c < 32 || *c > 126) *c = '?';
    f.printf("-%.1f %s\n", ((long)(s_froze_up_s * 1000UL) - (long)e.ms) / 1000.0f, tag);
  }
  f.close();
}
static void rtc_wdt_start() {
  wdt_hal_context_t w = {}; w.inst = WDT_RWDT; w.rwdt_dev = &RTCCNTL;
  wdt_hal_init(&w, WDT_RWDT, 0, false);
  wdt_hal_write_protect_disable(&w);
  wdt_hal_config_stage(&w, WDT_STAGE0, (uint32_t)((uint64_t)RTC_WDT_S * rtc_clk_slow_freq_get_hz()), WDT_STAGE_ACTION_RESET_SYSTEM);
  // (and if that restart doesn't take, 2 s on (10 until 2026-12-12): a full one, RTC too. It didn't
  // take on 2026-12-06 nor on 2026-12-12's real freeze (r0=16); a deliberate freezetest's does (r0=9). 2026-12-06 the system reset
  // alone left a chip asleep with its CPU powered down dead until the power switch; the note is
  // lost with a full one: a watchdog restart with no note)
  wdt_hal_config_stage(&w, WDT_STAGE1, (uint32_t)(2ULL * rtc_clk_slow_freq_get_hz()), WDT_STAGE_ACTION_RESET_RTC);
  rwdt_ll_set_pause_in_sleep_en(&RTCCNTL, false);  // (counting in light sleep too)
  wdt_hal_enable(&w);
  wdt_hal_write_protect_enable(&w);
}
static void rtc_wdt_stop() {  // (a power-off: nothing to watch)
  wdt_hal_context_t w = {}; w.inst = WDT_RWDT; w.rwdt_dev = &RTCCNTL;
  wdt_hal_deinit(&w);
}
static void rtc_wdt_feed_now() {
  wdt_hal_context_t w = {}; w.inst = WDT_RWDT; w.rwdt_dev = &RTCCNTL;
  wdt_hal_write_protect_disable(&w);
  wdt_hal_feed(&w);
  wdt_hal_write_protect_enable(&w);
}
// on the way back up: the note in the event log (TDeckBoard::loop, once the filesystem is up)
static volatile bool s_note_read = false;  // the watcher leaves the last run's note alone until this
static void froze_report(TDeckBoard* b) {
  esp_reset_reason_t r = esp_reset_reason();
  if (s_froze_magic == FROZE_MAGIC) {
    s_froze_where[sizeof(s_froze_where) - 1] = 0;
    const char* what = NULL;
    if (r == ESP_RST_PANIC && s_froze_by == 1) what = "Froze: main loop stuck";
    else if (r == ESP_RST_WDT) what = "Froze: whole chip (RTC watchdog)";
    else if (r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT) what = "Crashed: main loop was";
    if (what) {
      char extra[96], when[16];
      if (s_froze_t) snprintf(when, sizeof(when), "t=%lu", (unsigned long)s_froze_t);
      else snprintf(when, sizeof(when), "up=%lus", (unsigned long)s_froze_up_s);
      snprintf(extra, sizeof(extra), "at: %s; %s sl=%u usb=%u aw=%02x sw=%lus", s_froze_where, when,
               (unsigned)(s_froze_state & 1), (unsigned)((s_froze_state >> 1) & 1),
               (unsigned)((s_froze_state >> 8) & 0xFF), (unsigned long)s_froze_sw_s);
      b->logEvent(what, extra);
      trace_save(what, extra);
    }
  }
  s_froze_magic = 0;
  memset(s_trace, 0, sizeof(s_trace));
  s_trace_head = 0;
  s_trace_magic = TRACE_MAGIC;
  s_trace_ready = true;
  s_note_read = true;
}
#endif
static void watch_task(void*) {
  uint32_t seen = 0;
  unsigned long same_since = millis();
#ifdef VESPER_PM
  rtc_wdt_start();
#endif
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(1000));
#ifdef VESPER_PM
    rtc_wdt_feed_now();
    // (not before the last run's note has been read: the watcher starts first, and overwrote the
    // note's time while the report was still being written, 2026-12-12)
    if (s_note_read) {
      strlcpy(s_froze_where, (const char*)g_where, sizeof(s_froze_where));
      s_froze_t = board.knownTime();
      s_froze_up_s = millis() / 1000;
      s_froze_state = (s_sleep_cur == 1 ? 1u : 0u) | (board.railUsb() ? 2u : 0u) | ((uint32_t)board.awakeMask() << 8);
      s_froze_sw_s = s_sleep_switch_ms ? (millis() - s_sleep_switch_ms) / 1000 : 0;
      s_froze_by = 0;
      s_froze_magic = FROZE_MAGIC;
    }
#endif
    if (g_loops != seen) { seen = g_loops; same_since = millis(); continue; }
    unsigned long s = (millis() - same_since) / 1000;
#ifdef TDECK_SHOT
    if (s >= 3) VCON_PRINTF("WATCH main loop stuck %lu s at: %s\n", s, (const char*)g_where);
#endif
#ifdef VESPER_PM
    if (s >= FREEZE_S) { s_froze_by = 1; Serial.flush(); abort(); }
#endif
  }
}
static TaskHandle_t s_watch = NULL;
extern "C" void tdeck_watch_start() { xTaskCreatePinnedToCore(watch_task, "watch", 2048, NULL, 1, &s_watch, 0); }
#if defined(VESPER_PM) && defined(TDECK_SHOT)
extern "C" void tdeck_watch_suspend() { if (s_watch) vTaskSuspend(s_watch); }  // (debug: freezetest chip)
#endif
#endif  // TDECK_WATCH
#if !(defined(VESPER_PM) && defined(TDECK_WATCH))
extern "C" void vesper_trace(const char*) {}
#endif
#ifdef TDECK_SHOT
// debug: free internal RAM at a moment (Wi-Fi needs ~40 KB of it; seen 2026-11-30: 6 KB left)
// debug: the memory report (remote.py mem; once by itself 30 s after start-up, the figure the
// release notes quote): internal RAM (what Wi-Fi and Bluetooth need), the DMA-capable part of it,
// PSRAM, and the stacks' closest calls so far (bytes never used: near 0 = about to overflow)
extern "C" TaskHandle_t tdeck_panel_task();  // TDeckPanel.cpp
unsigned long tdeck_cpu_switches = 0, tdeck_cpu_switch_max_us = 0;  // (the memory report: CPU speed changes)
static unsigned s_mem_boot[3] = {0, 0, 0};    // internal free, largest, PSRAM free: 30 s after start-up
extern "C" void tdeck_mem_report(const char* when, bool startup) {
  const unsigned in_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL), in_big = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
  const unsigned ps_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
  static const char* const RST[] = {"unknown", "power-on", "external pin", "software", "crash (panic)", "interrupt watchdog",
                                     "task watchdog", "other watchdog", "deep sleep", "brownout", "SDIO", "USB", "JTAG"};
  int rr = (int)esp_reset_reason();
  VCON_PRINTF("MEM %s (%lu s up; the last restart: %s)\n", when, millis() / 1000, rr >= 0 && rr < (int)(sizeof(RST) / sizeof(RST[0])) ? RST[rr] : "?");
  VCON_PRINTF("MEM internal: free %u KB, largest block %u KB, lowest ever %u KB (of %u KB)\n", in_free / 1024, in_big / 1024,
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024, (unsigned)heap_caps_get_total_size(MALLOC_CAP_INTERNAL) / 1024);
  VCON_PRINTF("MEM DMA-capable: free %u KB, largest block %u KB\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA) / 1024,
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA) / 1024);
  VCON_PRINTF("MEM PSRAM: free %u KB, largest block %u KB, lowest ever %u KB (of %u KB)\n", ps_free / 1024,
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) / 1024, (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM) / 1024,
                (unsigned)heap_caps_get_total_size(MALLOC_CAP_SPIRAM) / 1024);
  TaskHandle_t panel = tdeck_panel_task();
  VCON_PRINTF("MEM stacks never used: main loop %u B, panel sender %u B\n", (unsigned)uxTaskGetStackHighWaterMark(NULL),
                panel ? (unsigned)uxTaskGetStackHighWaterMark(panel) : 0);
  { extern volatile unsigned long vesper_ble_sent, vesper_ble_dropped, vesper_ble_burst_n, vesper_ble_burst_ms;  // (the generated SerialBLEInterface.cpp)
    VCON_PRINTF("MEM Bluetooth frames to the phone: %lu sent, %lu dropped (queue full); the last burst %lu frames in %lu ms\n",
                  vesper_ble_sent, vesper_ble_dropped, vesper_ble_burst_n, vesper_ble_burst_ms); }
  VCON_PRINTF("MEM CPU now %lu MHz; %lu speed changes so far, the longest %lu us\n", (unsigned long)getCpuFrequencyMhz(), tdeck_cpu_switches, tdeck_cpu_switch_max_us);
  if (startup) { s_mem_boot[0] = in_free; s_mem_boot[1] = in_big; s_mem_boot[2] = ps_free; }
  else if (s_mem_boot[0]) VCON_PRINTF("MEM at start-up (30 s): internal free %u KB, largest %u KB, PSRAM free %u KB\n", s_mem_boot[0] / 1024, s_mem_boot[1] / 1024, s_mem_boot[2] / 1024);
  VCON_PRINTLN("END");
}
extern "C" void tdeck_heap_log(const char* stage) {
  VCON_PRINTF("HEAPLOG %-14s internal free %6u largest %6u lowest %6u\n", stage,
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
}
#endif

// Each event is appended (one small write: ~300 ms when the whole file was rewritten each time,
// measured 2026-12-01, on the main loop); past LOG_TRIM_AT bytes the file is rewritten once with
// the newest LOG_MAX - 1 lines. readLog reads the file's end.
#define LOG_TRIM_AT (2 * LOG_MAX * LOG_LINE / 3 * 2)  // (~2x LOG_MAX lines of ~110 bytes)
// Never rewritten from a read that failed: the old code wrote back only the new line whenever the
// file couldn't be read, and the log lost everything before it (seen 2026-12-01, a debug boot at
// 02:50; the history was in that morning's backups). Unreadable: the line is just appended.
static bool logTrim(const char* line) {  // the newest LOG_MAX - 1 lines and `line`, rewritten
  static char* buf = (char*)ps_malloc(LOG_MAX * LOG_LINE);  // (PSRAM: internal RAM is Wi-Fi's)
  if (!buf) return false;
  int n = -1;
  size_t expect = 0;
  if (File f = SPIFFS.open(LOG_FILE, "r")) {
    size_t sz = f.size(), want = LOG_MAX * LOG_LINE - 1;
    if (sz > want) f.seek(sz - want);
    expect = sz > want ? want : sz;
    n = f.read((uint8_t*)buf, want);
  }
  if (n < 0 || (size_t)n != expect || n == 0) return false;  // (not read whole: leave the file be)
  buf[n] = 0;
  int lines = 0;
  for (int i = 0; i < n; i++) if (buf[i] == '\n') lines++;
  char* start = buf;
  while (lines >= LOG_MAX) {  // keep LOG_MAX - 1, then add one
    char* nl = strchr(start, '\n');
    if (!nl) break;
    start = nl + 1;
    lines--;
  }
  if (File f = SPIFFS.open(LOG_FILE, "w")) {
    f.write((const uint8_t*)start, strlen(start));
    f.write((const uint8_t*)line, strlen(line));
    return true;
  }
  return false;
}

uint32_t TDeckBoard::knownTime() const { return (_rtc && _rtc->timeKnown()) ? _rtc->getCurrentTime() : 0; }

void TDeckBoard::logEvent(const char* text, const char* extra) {
#ifdef TDECK_SHOT
  VCON_PRINTF("EVENT %s%s%s\n", text, extra && *extra ? ": " : "", extra ? extra : "");  // (debug: the event log on USB too)
#endif
  uint32_t t = (_rtc && _rtc->timeKnown()) ? _rtc->getCurrentTime() : 0;
  char clean[48];
  snprintf(clean, sizeof(clean), "%s", text);
  for (char* p = clean; *p; p++) if (*p == '\n' || *p == '\r' || *p == LOG_SEP) *p = ' ';
  char line[LOG_LINE];  // the snapshot: uptime s, battery mV, -1, -1 (no charger), chip deg C, free heap, min free heap, MHz
  snprintf(line, sizeof(line), "%lu|%s%c%lu,%u,-1,-1,%d,%lu,%lu,%lu%s%s\n", (unsigned long)t, clean, LOG_SEP,
           (unsigned long)(millis() / 1000), (unsigned)getBattMilliVolts(), chipTempC(),
           (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getMinFreeHeap(), (unsigned long)cpuMHz(),
           extra ? "," : "", extra ? extra : "");
  { size_t n = strlen(line); if (n && line[n - 1] != '\n') line[n - 1] = '\n'; }  // (cut short: still one line)
  bool done = false;
  for (int attempt = 0; attempt < 2 && !done; attempt++) {  // (an open that fails: once more, a moment later)
    if (attempt) delay(20);
    if (File f = SPIFFS.open(LOG_FILE, "a")) {
      if (f.size() + strlen(line) > LOG_TRIM_AT) { f.close(); done = logTrim(line); }  // (grown: the newest kept)
      if (!done) {
        File g = f ? f : SPIFFS.open(LOG_FILE, "a");
        if (g) { g.write((const uint8_t*)line, strlen(line)); done = true; }
      }
    }
  }
  sf32_sd_event(line);
}

int TDeckBoard::readLog(uint32_t* times, char (*texts)[48], int max, char (*snaps)[LOG_SNAP_LEN]) {
  // (in PSRAM: 3.2 KB of internal RAM each was part of what left Wi-Fi short, 2026-11-30)
  static char* buf = (char*)ps_malloc(LOG_MAX * LOG_LINE);
  if (!buf) return 0;
  int n = 0;
  bool cut = false;
  if (File f = SPIFFS.open(LOG_FILE, "r")) {  // (its end: the file holds up to ~2x LOG_MAX lines)
    size_t sz = f.size(), want = LOG_MAX * LOG_LINE - 1;
    if (sz > want) { f.seek(sz - want); cut = true; }
    n = f.read((uint8_t*)buf, want);
    if (n < 0) n = 0;
  }
  buf[n] = 0;
  char* first = buf;
  if (cut) { char* nl = strchr(buf, '\n'); first = nl ? nl + 1 : buf + n; }  // (a part line at the cut: not shown)
  int count = 0;  // newest first: walk the lines backwards
  char* end = buf + n;
  while (end > first && count < max) {
    if (end[-1] == '\n') end--;
    char* line = end;
    while (line > first && line[-1] != '\n') line--;
    if (end > line) {
      char tmp[LOG_LINE];
      int len = end - line < LOG_LINE - 1 ? end - line : LOG_LINE - 1;
      memcpy(tmp, line, len);
      tmp[len] = 0;
      char* sep = strchr(tmp, LOG_SEP);
      if (sep) *sep = 0;
      char* bar = strchr(tmp, '|');
      times[count] = bar ? strtoul(tmp, NULL, 10) : 0;
      snprintf(texts[count], 48, "%s", bar ? bar + 1 : tmp);
      if (snaps) snprintf(snaps[count], LOG_SNAP_LEN, "%s", sep ? sep + 1 : "");
      count++;
    }
    end = line;
  }
  return count;
}
