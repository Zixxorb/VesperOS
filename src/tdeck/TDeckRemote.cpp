// Debug builds only (env tdeck_debug: TDECK_SHOT, SF32_REMOTE_TOUCH): looking at and driving
// the UI from a PC over USB serial (tdeck/remote.py), to check screens without handling the
// T-Deck. Normal builds don't have it (the user's rule: remote control and screenshots stay in
// debug firmware; flash.sh refuses a normal build with it). Lines:
//   shot            -> "SHOT 320 240\n" and the shown frame, RGB565 little endian
//   rt HEX          a remote touch for SF32TouchInput (its sf32_remote_touch codes), queued
//   fakemsg         a pretend direct message (sf32_fake_msg)
//   fakemeet HEX    a pretend nearby Starlit's hello (sf32_fake_meet)
//   tune N          the panel set up again with tuning groups N (TDeckPanel.cpp), to compare
//   sdls PATH       the microSD card: a folder's entries, "SDLS n" then "name size" lines, "END"
//   sdcat PATH      a file on the card, in hex like cat ("SDCAT n"; at most 64 KB)
//   cat PATH        a data file, in hex: "CAT n" then the bytes (UI settings and the like; not
//                   the identity: /identity is refused)
void tdeckBootNote(const char* state);  // TDeckBoard.cpp (why the next start happened)
#ifdef TDECK_SHOT
volatile bool sf32_sd_backup_now = false;
volatile bool tdeck_sd_flush_now = false;  // ui_sdcard.inc: the logs written out now (remote: sdflush)
volatile bool sf32_tidy_dry = true;  // ui_tidy.inc: count only until "tidygo"  // ui_sdcard.inc: a backup now (remote.py sdbackup)
#include <Arduino.h>
#ifdef VESPER_PM
#include <esp_pm.h>
#endif
#include "compat/rtthread.h"
#include <SPIFFS.h>
#include <sys/stat.h>
#include <mbedtls/sha256.h>
#include <Curve25519.h>
#include "TDeckKeys.h"
#include "TDeckGPS.h"
#include "TDeckNetRemote.h"
#include "TDeckWifi.h"
#include "DataStore.h"            // (factoryreset: MeshCore's companion data store)
#include <helpers/MultiSerialInterface.h>
#include <helpers/radiolib/CustomSX1262.h>  // (radiospi: the radio's registers)
#include <SHA256.h>
#include <stdio.h>
#include <SD.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include "sd_diskio.h"
#include "ff.h"
#include "diskio.h"  // (FatFs: disk_initialize)
#include "SF32SDCard.h"

#include "TDeckColor.h"
#include <esp_ota_ops.h>
#include "target.h"
#include <Wire.h>

extern "C" uint16_t* volatile sf32_shown_fb;  // SF32Display.cpp: the frame on the panel
void tdeck_panel_retune(uint8_t groups);  // TDeckPanel.cpp
#ifdef SF32_REMOTE_TOUCH
extern "C" volatile uint32_t sf32_remote_touch;  // SF32TouchInput.cpp: taken (zeroed) by the UI
extern volatile uint32_t sf32_fake_msg, sf32_fake_meet;  // ui_meet.inc
extern char sf32_fake_text[];
extern "C" volatile bool tdeck_bus_share;  // TDeckPanel.cpp (busshare 0/1)
extern "C" volatile bool sf32_frame_log;   // UITask.cpp (framelog 0/1)
extern "C" { volatile int sf32_glass_force = -1; }  // (UITask.cpp: glasstest)
extern "C" void tdeck_mem_report(const char* when, bool startup);  // TDeckBoard.cpp (mem)
#ifdef VESPER_PM
extern "C" volatile bool tdeck_sleep_on_usb;  // TDeckBoard.cpp (sleeponusb)
extern "C" char tdeck_sleep_stats[];  // TDeckBoard.cpp (pmlocks: the time asleep)
extern "C" volatile unsigned long tdeck_sleep_on_usb_until;
extern "C" volatile const char* g_where;  // TDeckBoard.cpp (freezetest)
extern "C" void tdeck_watch_suspend();  // TDeckBoard.cpp (freezetest chip)
extern "C" void tdeck_trace_print();  // TDeckBoard.cpp (trace: the freeze recorder)
extern "C" void tdeck_pins_print(bool asleep);  // TDeckBoard.cpp (pins)
#endif
// debug radiospi N: the bus shared right? N reads of the radio's LoRa sync word (0x0740, two bytes:
// it doesn't change), 40 a pass of the main loop (MeshCore's own thread, so nothing of its is
// interleaved), while the screen keeps going on core 0. Reads only: nothing is sent.
extern CustomSX1262 radio;  // target.cpp
static volatile int s_rspi_left = 0;
static int s_rspi_done = 0, s_rspi_bad = 0, s_rspi_err = 0;
static uint8_t s_rspi_ref[2];
static unsigned long s_rspi_t0 = 0;
// debug sdread N: the card's sector 0 read N times (low level: no file system, no writes), one a
// pass of the main loop while the screen goes on: does the card read right alongside the screen?
static int s_sdr_left = 0, s_sdr_done = 0, s_sdr_bad = 0, s_sdr_fail = 0;
static uint8_t s_sdr_pd = 0xFF;
static uint32_t s_sdr_ref = 0;
static unsigned long s_sdr_t0 = 0;
static unsigned long s_wifisync_at = 0;  // debug wifisync N: a sync N s from now (unplugged, asleep)
extern "C" volatile uint8_t vesper_wake_req;  // UITask.cpp: "wake" (1) / "wake hard" (2)
#ifdef VESPER_PM
// debug sleepcycle N (tdeck-pm): the 2026-12-12 freeze's steps over and over, on USB: the screen woken
// (as the remote's wake), left to time out, light sleep back on, asleep 5-60 s, again. Half the
// cycles write the microSD logs out just as sleep comes back (the freeze was "at: sd"). The count
// lives in RTC memory: after a watchdog restart "sleepcycle" still says how many it got through.
#define SLEEPCYCLE_MAGIC 0x53435931UL
RTC_NOINIT_ATTR static uint32_t s_sc_magic, s_sc_done, s_sc_left;
static unsigned long s_sc_at = 0;  // the next step's time
static uint8_t s_sc_step = 0;      // 0 wake, 1 waiting for the screen to go off, 2 asleep
static void sleepcycle_poll() {
  if (s_sc_magic != SLEEPCYCLE_MAGIC) { s_sc_magic = SLEEPCYCLE_MAGIC; s_sc_done = s_sc_left = 0; }
  if (!s_sc_left) return;
  if (!s_sc_at) { s_sc_left = 0; return; }  // (a restart in the middle: stopped, the count kept)
  unsigned long now = millis();
  tdeck_sleep_on_usb = true;
  tdeck_sleep_on_usb_until = now + 600000UL;
  if ((long)(now - s_sc_at) < 0) return;
  switch (s_sc_step) {
    case 0:
      vesper_wake_req = 1;
      s_sc_step = 1;
      s_sc_at = now + 1000;
      break;
    case 1:
      if (display.isOn()) { s_sc_at = now + 200; break; }
      if (esp_random() & 1) tdeck_sd_flush_now = true;  // (sleep comes back 5 s after the screen goes off)
      s_sc_step = 2;
      s_sc_at = now + 5000 + 5000 + esp_random() % 55000;
      break;
    default:
      s_sc_done++;
      s_sc_left--;
      s_sc_step = 0;
      s_sc_at = s_sc_left ? now : 0;
      if (!s_sc_left) tdeck_sleep_on_usb_until = now;  // (done: awake again, USB back)
      break;
  }
}
#endif
void tdeck_sdread_poll() {
  if (s_wifisync_at && (long)(millis() - s_wifisync_at) >= 0) { s_wifisync_at = 0; tdeck_wifi::syncNow(); }
#ifdef VESPER_PM
  sleepcycle_poll();
#endif
  if (s_sdr_left <= 0) return;
  static uint8_t sec[512];
  if (s_sdr_pd == 0xFF) {
    s_sdr_pd = sdcard_init(PIN_SD_CS, &tdeck_spi, 20000000);
    if (s_sdr_pd == 0xFF || disk_initialize(s_sdr_pd) != 0) { Serial.println("SDREAD the card doesn't answer"); s_sdr_left = 0; if (s_sdr_pd != 0xFF) sdcard_uninit(s_sdr_pd); s_sdr_pd = 0xFF; return; }
  }
  if (!sd_read_raw(s_sdr_pd, sec, 0)) s_sdr_fail++;
  else {
    uint32_t h = 2166136261u;
    for (int i = 0; i < 512; i++) h = (h ^ sec[i]) * 16777619u;
    if (s_sdr_done == 0) s_sdr_ref = h;
    else if (h != s_sdr_ref) s_sdr_bad++;
    if (s_sdr_done == 0) Serial.printf("SDREAD first read: sig %02x%02x\n", sec[510], sec[511]);
  }
  s_sdr_done++;
  if (--s_sdr_left == 0) {
    sdcard_uninit(s_sdr_pd); s_sdr_pd = 0xFF;
    Serial.printf("SDREAD %d reads in %lu ms: %d different, %d failed\n", s_sdr_done, millis() - s_sdr_t0, s_sdr_bad, s_sdr_fail);
  }
}
void tdeck_radiospi_poll() {
  if (s_rspi_left <= 0) return;
  for (int k = 0; k < 40 && s_rspi_left > 0; k++, s_rspi_left--) {
    uint8_t b[2] = {0, 0};
    if (radio.readRegister(0x0740, b, 2) != 0) s_rspi_err++;
    else if (s_rspi_done == 0) { s_rspi_ref[0] = b[0]; s_rspi_ref[1] = b[1]; }
    else if (b[0] != s_rspi_ref[0] || b[1] != s_rspi_ref[1]) s_rspi_bad++;
    s_rspi_done++;
  }
  if (s_rspi_left == 0)
    Serial.printf("RADIOSPI %d reads in %lu ms: %d wrong, %d errors (sync word %02X%02X)\n", s_rspi_done, millis() - s_rspi_t0,
                  s_rspi_bad, s_rspi_err, s_rspi_ref[0], s_rspi_ref[1]);
}
extern "C" volatile int sf32_pet_roll;  // ui_events.inc: petroll N  // (fakemsg HEX's text: ui_meet.inc)
static uint32_t s_rt[32];
static int s_rt_head = 0, s_rt_n = 0;
#endif

// Debug builds carry this: remote access refuses to install a firmware that has it
// (TDeckNetRemote.cpp), so debug tools never reach the T-Deck over Wi-Fi.
extern "C" __attribute__((used)) const char tdeck_debug_build_mark[] = "VESPER-DEBUG-BUILD-MARK";


static void shot() {
  if (!sf32_shown_fb) return;
  // " off": the screen is off, so this is the last frame shown, not what's there now
  Serial.printf("SHOT %d %d%s\n", LCD_HOR_RES_MAX, LCD_VER_RES_MAX, display.isOn() ? "" : " off");
  const uint8_t* p = (const uint8_t*)sf32_shown_fb;
  size_t left = LCD_HOR_RES_MAX * LCD_VER_RES_MAX * 2;
  while (left) {
    size_t k = Serial.write(p, left > 4096 ? 4096 : left);
    p += k;
    left -= k;
    if (!k) delay(1);
  }
  Serial.flush();
}

extern "C" void tdeck_panel_verify(uint32_t hz, int rounds);  // TDeckPanel.cpp (debug)
extern "C" void tdeck_panel_set_hz(uint32_t hz);
extern "C" void tdeck_panel_compare();
void tdeck_shot_poll() {
  if (Serial.available() == -1234) Serial.print(tdeck_debug_build_mark);  // (never true: keeps the mark in the image)
#ifdef SF32_REMOTE_TOUCH
  if (s_rt_n && sf32_remote_touch == 0) {  // the last one is taken: the next
    sf32_remote_touch = s_rt[s_rt_head];
    s_rt_head = (s_rt_head + 1) % 32;
    s_rt_n--;
  }
#endif
  static char line[330];  // (long enough for fakemsg HEX: ~160 bytes of text)
  static int n = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\n') { if (n < (int)sizeof(line) - 1) line[n++] = c; continue; }
    line[n] = 0;
    n = 0;
    if (strcmp(line, "shot") == 0) shot();
    else if (strcmp(line, "clock") == 0) {  // the time to the microsecond (tdeck/clockcheck.py)
      char c[200];
      tdeck_clock_line(c, sizeof(c));
      Serial.println(c);
    }
    else if (strcmp(line, "wake") == 0 || strcmp(line, "wake hard") == 0) {  // the screen on (UITask.cpp)
      Serial.printf("WAKE screen was %s%s\n", display.isOn() ? "on" : "off", line[4] ? ", panel set up again" : "");
      vesper_wake_req = line[4] ? 2 : 1;
    }
    else if (strncmp(line, "hwslide ", 8) == 0) {  // sideways slides by the panel's scrolling (1) or the old way (0)
      extern volatile bool tdeck_hw_slide;
      tdeck_hw_slide = atoi(line + 8) != 0;
      Serial.println("OK");
    } else if (strncmp(line, "scrollsign ", 11) == 0) {  // which way the panel's scroll moves (1 / -1)
      extern volatile int tdeck_scroll_sign;
      tdeck_scroll_sign = atoi(line + 11) < 0 ? -1 : 1;
      Serial.println("OK");
    }
    else if (strncmp(line, "scrolltest ", 11) == 0) { extern void tdeck_panel_scroll_test(int); tdeck_panel_scroll_test(atoi(line + 11)); Serial.println("OK"); }
    else if (strncmp(line, "madctl ", 7) == 0) { extern void tdeck_panel_madctl(uint8_t); tdeck_panel_madctl((uint8_t)strtoul(line + 7, NULL, 0)); Serial.println("OK"); }
    // (railtest / railclean, 2026-11-29: the rail doesn't go dead, the battery pin read ~0.7 V
    // with it off: parts stay half-powered through shared lines, and the microSD card never
    // mounts again until the T-Deck restarts. Why the rail cut wasn't adopted.)
    else if (strncmp(line, "railtest ", 9) == 0) {
      // the peripheral rail (GPIO10: keyboard, trackball sensors, SD, mic, backlight driver,
      // I2C pull-ups) cut for N s with its pins let go, then restored: does it really go off, is
      // the battery pin switched with it, does the radio's SPI still read, what comes back
      int secs = atoi(line + 9);
      if (secs < 1 || secs > 120) secs = 10;
      extern TDeckRadio radio_driver;
      extern void tdeck_sound_off();
      auto bat = []() { uint32_t mv = 0; for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(4); return (int)(mv * 2 / 8); };
      Serial.printf("RAIL before: bat %d mV, rssi %d\n", bat(), (int)radio_driver.getCurrentRSSI());
      sdcard::unmount();
      tdeck_sound_off();
      const uint8_t ball[4] = {3, 2, 15, 1};
      for (uint8_t p : ball) { detachInterrupt(digitalPinToInterrupt(p)); pinMode(p, INPUT); }
      Wire.end();
      for (int p : {18, 8, PIN_SD_CS, 46}) pinMode(p, INPUT);
      digitalWrite(PIN_PERF_POWERON, LOW);
      for (int t = 0; t < secs * 2; t++) {
        delay(500);
        if (t % 2 == 1) Serial.printf("RAIL off %ds: bat %d mV, rssi %d, sda %d scl %d\n", (t + 1) / 2, bat(),
                                      (int)radio_driver.getCurrentRSSI(), digitalRead(18), digitalRead(8));
      }
      digitalWrite(PIN_PERF_POWERON, HIGH);
      delay(20);
      Wire.begin(18, 8);
      pinMode(PIN_SD_CS, OUTPUT);
      digitalWrite(PIN_SD_CS, HIGH);
      tdeckKeysBegin();
      Serial.printf("RAIL on: bat %d mV, rssi %d\n", bat(), (int)radio_driver.getCurrentRSSI());
      for (int t = 0; t < 6; t++) {  // the keyboard's chip boots again
        delay(500);
        Wire.beginTransmission(0x55);
        uint8_t kb = Wire.endTransmission();
        Wire.beginTransmission(0x5D);
        uint8_t tp = Wire.endTransmission();
        Wire.beginTransmission(0x14);
        uint8_t tp2 = Wire.endTransmission();
        Serial.printf("RAIL +%dms: keyboard %s, touch %s\n", (t + 1) * 500, kb == 0 ? "answers" : "no", (tp == 0 || tp2 == 0) ? "answers" : "no");
      }
      Serial.printf("RAIL sd remount %s\nEND\n", sdcard::mount() ? "ok" : "FAILED");
    }
    else if (strncmp(line, "railclean ", 10) == 0) {
      // the rail off with the SPI bus let go and its lines (SCK 40, MOSI 41, MISO 38, SD CS 39) held
      // low, the I2C lines low too: nothing can feed the unpowered chips (an SD card half-powered
      // through the bus doesn't reset). N s, then everything back.
      int secs = atoi(line + 10);
      if (secs < 1 || secs > 30) secs = 2;
      extern SPIClass tdeck_spi;
      extern void tdeck_sound_off();
      sdcard::unmount();
      tdeck_sound_off();
      const uint8_t ball[4] = {3, 2, 15, 1};
      for (uint8_t p : ball) { detachInterrupt(digitalPinToInterrupt(p)); pinMode(p, INPUT); }
      Wire.end();
      tdeck_spi.end();
      for (int p : {40, 41, 38, PIN_SD_CS, 18, 8}) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
      pinMode(46, INPUT);
      digitalWrite(PIN_PERF_POWERON, LOW);
      delay(secs * 1000);
      for (int p : {38, 18, 8}) pinMode(p, INPUT);
      pinMode(PIN_SD_CS, OUTPUT);
      digitalWrite(PIN_SD_CS, HIGH);
      digitalWrite(PIN_PERF_POWERON, HIGH);
      delay(50);
      tdeck_spi.begin(40, 38, 41);
      Wire.begin(18, 8);
      tdeckKeysBegin();
      delay(6000);  // (as long as start-up gives it, near enough)
      for (int w = 0; w < 2; w++) {
        delay(500);
        bool ok = sdcard::mount();
        Serial.printf("RAIL clean +%dms: sd remount %s\n", (w + 1) * 500, ok ? "ok" : "FAILED");
        if (ok) break;
      }
      Serial.println("END");
    }
    else if (strcmp(line, "sdcycle") == 0) {  // unmount and mount again, no power change
      sdcard::unmount();
      delay(200);
      Serial.printf("SDCYCLE remount %s\nEND\n", sdcard::mount() ? "ok" : "FAILED");
    }
    else if (strncmp(line, "i2cr ", 5) == 0) {  // "i2cr ADDR REG [N]" (hex): read N registers (8-bit addresses)
      unsigned a = 0, r = 0, n = 1;
      sscanf(line + 5, "%x %x %x", &a, &r, &n);
      for (unsigned k = 0; k < n && k < 64; k++) {
        Wire.beginTransmission((uint8_t)a);
        Wire.write((uint8_t)(r + k));
        uint8_t e = Wire.endTransmission(false);
        int v = (e == 0 && Wire.requestFrom((int)a, 1) == 1) ? Wire.read() : -1;
        Serial.printf("I2CR %02x.%02x = %d (0x%02x)\n", a, r + k, v, v & 0xFF);
      }
      Serial.println("END");
    }
    else if (strcmp(line, "wremote") == 0 || strncmp(line, "wremote ", 8) == 0) {
      // the Wi-Fi remote from USB (the user's OK, 2026-11-30): "wremote 1" / "wremote 0", then
      // "wremote" for its address and key (debug firmware only, like everything here)
      if (line[7] == ' ') tdeck_remote::setOn(line[8] == '1');
      Serial.printf("WREMOTE on %d ip %s key %s wifi %d rssi %d ch %d sleep %d client %d\n", tdeck_remote::on(), WiFi.localIP().toString().c_str(),
                    tdeck_remote::on() ? tdeck_remote::key() : "-", (int)WiFi.status(), (int)WiFi.RSSI(), (int)WiFi.channel(),
                    (int)WiFi.getSleep(), (int)tdeck_remote::clientConnected());
      Serial.printf("HEAP internal free %u, largest %u, lowest ever %u; psram free %u\n",
                    (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                    (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
      Serial.println("END");
    }
    else if (strcmp(line, "factoryreset yes") == 0) {
      // the phone app's Factory reset (MyMesh.cpp, CMD_FACTORY_RESET), step for step: the links
      // off, MeshCore's formatFileSystem() (the data partition as SPIFFS, and NVS), 1 s, reboot.
      // To test what the next start makes of it (TDeckStorage: a fresh LittleFS).
      extern MultiSerialInterface interface_manager;
      extern DataStore store;
      interface_manager.disable();
      bool ok = store.formatFileSystem();
      Serial.printf("FACTORYRESET format %s\n", ok ? "ok" : "FAILED");
      Serial.flush();
      delay(1000);
      board.reboot();
    }
    else if (strncmp(line, "fsopen /", 8) == 0) {  // how long opening a data file takes (5 tries)
      for (int k = 0; k < 5; k++) {
        unsigned long t0 = micros();
        File f = SPIFFS.open(line + 7, "r");
        unsigned long t1 = micros();
        bool ok = (bool)f;
        if (f) f.close();
        Serial.printf("FSOPEN %s %s %lu us\n", line + 7, ok ? "ok" : "missing", t1 - t0);
      }
      Serial.println("END");
    }
    else if (strcmp(line, "otastate") == 0) {  // the running slot, its rollback state, the last rolled-back one
      const esp_partition_t* run = esp_ota_get_running_partition();
      esp_ota_img_states_t st = ESP_OTA_IMG_UNDEFINED;
      esp_err_t e = run ? esp_ota_get_state_partition(run, &st) : ESP_FAIL;
      const esp_partition_t* bad = esp_ota_get_last_invalid_partition();
      Serial.printf("OTASTATE running %s state %d (err %d; 0 new, 1 pending verify, 2 valid, 3 invalid, 4 aborted, -1 undefined) last invalid %s\n",
                    run ? run->label : "?", (int)st, (int)e, bad ? bad->label : "none");
      Serial.println("END");
    }
    else if (strcmp(line, "otatest") == 0) {  // boot the other slot as an update on trial (what an OTA does at its end)
      const esp_partition_t* next = esp_ota_get_next_update_partition(NULL);
      esp_err_t e = next ? esp_ota_set_boot_partition(next) : ESP_FAIL;
      Serial.printf("OTATEST boot %s: err %d; restarting\n", next ? next->label : "?", (int)e);
      Serial.flush();
      if (e == ESP_OK) { delay(200); tdeckBootNote("update"); ESP.restart(); }
    }
    else if (strncmp(line, "gpsfake ", 8) == 0) { sensors.fakeFix(line[8] == '1'); Serial.println("OK"); }
    else if (strcmp(line, "sdflush") == 0) { tdeck_sd_flush_now = true; Serial.println("OK"); }
    else if (strncmp(line, "sdrm /", 6) == 0) { Serial.println(sdcard::remove(line + 5) ? "OK" : "ERR"); }
    else if (strncmp(line, "gpson ", 6) == 0) { sensors.setEnabled(line[6] == '1'); Serial.println("OK"); }
    else if (strcmp(line, "gps") == 0) {  // the GPS's state (TDeckGPS), never its position
      Serial.printf("GPS detected %d on %d awake %d adv %d fix %d type %d used %d heard %d best %d view %d hdop %.1f age %lu ms bytes %u good %u bad %u clock_set %lu ms ago\n",
                    sensors.isGPSDetected(), sensors.enabled(), sensors.awake(), sensors.advertPosition(), sensors.hasFix(),
                    sensors.fixType(), sensors.satsUsed(), sensors.satsHeard(), sensors.bestSignal(), sensors.satsInView(), sensors.hdop(), sensors.fixAgeMs(),
                    (unsigned)sensors.bytesIn(), (unsigned)sensors.sentences(), (unsigned)sensors.badSentences(),
                    sensors.clockSetAt() ? millis() - sensors.clockSetAt() : 0);
      Serial.println("END");
    }
    else if (strcmp(line, "i2cscan") == 0) {  // what answers on the I2C bus (the mic codec ES7210: 0x40?)
      for (uint8_t a = 1; a < 127; a++) { Wire.beginTransmission(a); if (Wire.endTransmission() == 0) Serial.printf("I2C 0x%02x\n", a); }
      Serial.println("END");
    }
    else if (strncmp(line, "type ", 5) == 0) {  // characters into an open text field (as wremote.py type)
      for (const char* c = line + 5; *c; c++) tdeckKeysInjectChar(*c);
      Serial.println("OK");
    } else if (strncmp(line, "key ", 4) == 0) {  // a key / trackball code in hex (wremote.py KEYS)
      tdeckKeysInject((char)strtoul(line + 4, NULL, 16));
      Serial.println("OK");
    }
    else if (strcmp(line, "cryptotest") == 0) {  // the Wi-Fi remote's crypto on fixed inputs (wremote.py: compare)
      uint8_t priv[32], pub[32], priv2[32], pub2[32], shared[32], mac[32];
      for (int i = 0; i < 32; i++) { priv[i] = i + 1; priv2[i] = 0x40 + i; }
      priv[0] &= 0xF8; priv[31] = (priv[31] & 0x7F) | 0x40;
      priv2[0] &= 0xF8; priv2[31] = (priv2[31] & 0x7F) | 0x40;
      uint8_t p1[32]; memcpy(p1, priv, 32);
      Curve25519::eval(pub, p1, NULL);
      uint8_t p2[32]; memcpy(p2, priv2, 32);
      Curve25519::eval(pub2, p2, NULL);
      memcpy(p1, priv, 32);
      bool good = Curve25519::eval(shared, p1, pub2);
      SHA256 h;
      const uint8_t k[12] = {'7','5','6','9','R','V','F','E','7','2','F','4'};
      const char* msg = "auth-test-message";
      h.resetHMAC(k, 12); h.update(msg, strlen(msg)); h.finalizeHMAC(k, 12, mac, 32);
      auto hex = [](const char* name, const uint8_t* b) { Serial.printf("CT %s ", name); for (int i = 0; i < 32; i++) Serial.printf("%02x", b[i]); Serial.println(); };
      hex("pub", pub); hex("pub2", pub2); hex("shared", shared); hex("hmac", mac);
      Serial.printf("CT good %d\nEND\n", good);
    }
    else if (strcmp(line, "idhash") == 0) {  // the identity file's SHA-256 only (never its contents): did it survive?
      File f = SPIFFS.open("/identity/_main.id", "r");
      uint8_t buf[128], h[32];
      size_t n = f ? f.read(buf, sizeof(buf)) : 0;
      if (f) f.close();
      mbedtls_sha256(buf, n, h, 0);
      Serial.printf("IDHASH %u ", (unsigned)n);
      for (uint8_t b : h) Serial.printf("%02x", b);
      Serial.println();
    }
    else if (strcmp(line, "fsdry") == 0) { extern void tdeckStorageDryRun(); tdeckStorageDryRun(); }
    else if (strcmp(line, "fsbench") == 0) {  // where opening a data file spends its time
      for (const char* f : {"/contacts3", "/sf32_ui", "/sf32_snd"}) {
        char full[48]; snprintf(full, sizeof(full), "/littlefs%s", f);
        struct stat st; unsigned long t0 = micros();
        int r1 = stat(full, &st); unsigned long t1 = micros();
        FILE* fp = fopen(full, "r"); unsigned long t2 = micros(); if (fp) fclose(fp);
        unsigned long t3 = micros(); bool ex = SPIFFS.exists(f); unsigned long t4 = micros();
        File af = SPIFFS.open(f, "r"); unsigned long t5 = micros(); bool ok = (bool)af; af.close();
        Serial.printf("FS %s: stat %d %lu us, fopen %s %lu us, exists %d %lu us, SPIFFS.open %d %lu us\n", f, r1, t1 - t0,
                      fp ? "ok" : "no", t2 - t1, ex, t4 - t3, ok, t5 - t4);
      }
      Serial.println("END");
    }
    else if (strcmp(line, "tidygo") == 0) { sf32_tidy_dry = false; extern void sf32_tidy_restart(); sf32_tidy_restart(); Serial.println("OK"); }
    else if (strcmp(line, "sdbackup") == 0) { sf32_sd_backup_now = true; Serial.println("OK"); }
    else if (strcmp(line, "scantest") == 0) { extern void tdeck_panel_scan_test(); tdeck_panel_scan_test(); }
    else if (strncmp(line, "logtest ", 8) == 0) { board.logEvent(line + 8); Serial.println("OK"); }  // an event-log line (debug)
    else if (strncmp(line, "pverify ", 8) == 0) {  // pverify HZ ROUNDS: the panel read back after writes at HZ
      unsigned long hz = 0; int n = 10;
      sscanf(line + 8, "%lu %d", &hz, &n);
      tdeck_panel_verify(hz, n);
    }
    else if (strcmp(line, "pcompare") == 0) tdeck_panel_compare();  // the panel's memory vs the shown frame
    else if (strncmp(line, "framelog ", 9) == 0) { sf32_frame_log = atoi(line + 9) != 0; Serial.printf("FRAMELOG %d\n", (int)sf32_frame_log); }  // frame times every 2 s
    else if (strcmp(line, "fsstats") == 0) { extern void tdeckFsStats(); tdeckFsStats(); }  // file opens since the last fsstats: count, time
    else if (strncmp(line, "gpsubx ", 7) == 0) {  // gpsubx CLS ID [payload bytes], hex: a UBX message to the GPS (answers: GPSUBX lines)
      uint8_t b[64]; int n = 0;
      for (char* q = (char*)line + 7; *q && n < 64; ) { char* e; long v = strtol(q, &e, 16); if (e == q) break; b[n++] = (uint8_t)v; q = e; }
      if (n >= 2) { extern TDeckGPS sensors; sensors.ubxSend(b[0], b[1], b + 2, n - 2); Serial.println("OK"); }
    }
    else if (strncmp(line, "sdread ", 7) == 0) { s_sdr_done = s_sdr_bad = s_sdr_fail = 0; s_sdr_t0 = millis(); s_sdr_left = atoi(line + 7); }
    else if (strncmp(line, "radiospi ", 9) == 0) { s_rspi_done = s_rspi_bad = s_rspi_err = 0; s_rspi_t0 = millis(); s_rspi_left = atoi(line + 9); }
#ifdef VESPER_PM
    else if (strncmp(line, "sleeponusb ", 11) == 0) {  // sleeponusb N: light sleep allowed on USB for N seconds (USB may drop meanwhile), 0: off
      long n = atol(line + 11);
      tdeck_sleep_on_usb_until = millis() + (unsigned long)(n > 0 ? n : 0) * 1000UL;
      tdeck_sleep_on_usb = n > 0;
      Serial.printf("SLEEPONUSB %ld s\n", n);
    }
    else if (strcmp(line, "sleepcycle") == 0 || strncmp(line, "sleepcycle ", 11) == 0) {  // sleepcycle N: the freeze test, N cycles (0 stops); alone: the count
      if (line[10]) {
        long n = atol(line + 11);
        s_sc_left = n > 0 ? (uint32_t)n : 0;
        if (n > 0) { s_sc_done = 0; s_sc_step = 0; s_sc_at = millis() | 1; }
        else { s_sc_at = 0; tdeck_sleep_on_usb_until = millis(); }
      }
      Serial.printf("SLEEPCYCLE done=%lu left=%lu up=%lus\n", (unsigned long)s_sc_done, (unsigned long)s_sc_left,
                    (unsigned long)(millis() / 1000));
    }
    else if (strcmp(line, "wifisync") == 0) { tdeck_wifi::syncNow(); Serial.println("OK"); }
    else if (strncmp(line, "wifisync ", 9) == 0) {  // wifisync N: the sync N s from now (unplug meanwhile: it starts asleep, on battery)
      long n = atol(line + 9);
      s_wifisync_at = n > 0 ? (millis() + (unsigned long)n * 1000UL) | 1 : 0;
      Serial.printf("WIFISYNC in %ld s\n", n);
    }  // a Wi-Fi clock sync now (with sleeponusb: never asleep with Wi-Fi on)
    else if (strcmp(line, "freezetest loop") == 0) {  // the freeze detector: the main loop stuck (restart after 60 s)
      Serial.println("OK: main loop stuck from now");
      g_where = "freezetest";
      for (;;) delay(100);
    }
    else if (strcmp(line, "trace") == 0) tdeck_trace_print();  // the freeze recorder now
    else if (strcmp(line, "freezetest chip") == 0) {  // the freeze detector: the watcher stopped (RTC watchdog after 90 s)
      tdeck_watch_suspend();
      Serial.println("OK: watcher stopped");
    }
    else if (strcmp(line, "pins") == 0) tdeck_pins_print(false);  // every pad now
    else if (strcmp(line, "pins asleep") == 0) tdeck_pins_print(true);  // as light sleep last switched on
    else if (strcmp(line, "pmlocks") == 0) {  // power management: who holds what, time in each mode (tdeck-pm)
      static char out[2048];
      FILE* f = fmemopen(out, sizeof(out) - 1, "w");
      if (f) { esp_pm_dump_locks(f); fclose(f); out[sizeof(out) - 1] = 0; }
      Serial.printf("PMLOCKS\n%s\n", f ? out : "(no buffer)");
      Serial.printf("asleep, as of sleep's last switch-off: %s\n", tdeck_sleep_stats[0] ? tdeck_sleep_stats : "(none yet)");
      Serial.printf("supply: %u mV, USB link %d, counted as USB power %d\n", (unsigned)board.getBattMilliVolts(),
                    (int)HWCDC::isPlugged(), (int)board.isExternalPowered());
      Serial.println("END");
    }
#endif
    else if (strcmp(line, "mem") == 0) tdeck_mem_report("now", false);  // the memory report (TDeckBoard.cpp)
    else if (strncmp(line, "glasstest ", 10) == 0) { sf32_glass_force = atoi(line + 10); Serial.printf("GLASSTEST %d\n", (int)sf32_glass_force); }  // Glass on/off without saving (-1: as set)
    else if (strncmp(line, "busshare ", 9) == 0) {  // busshare 0/1: the bus given up during a frame's send (TDeckPanel.cpp)
      tdeck_bus_share = atoi(line + 9) != 0;
      Serial.printf("BUSSHARE %d\n", (int)tdeck_bus_share);
    }
    else if (strncmp(line, "fullsync ", 9) == 0) {  // fullsync 1|0: the app's contacts downloads all full ones (timing)
      extern volatile bool vesper_full_sync;
      vesper_full_sync = line[9] == '1';
      Serial.printf("FULLSYNC %d\n", (int)vesper_full_sync);
    }
    else if (strncmp(line, "blegap ", 7) == 0) {  // blegap N: ms between notifications to the phone (MeshCore's 60)
      extern volatile uint16_t vesper_ble_gap_ms;
      int g = atoi(line + 7);
      if (g >= 5 && g <= 200) vesper_ble_gap_ms = (uint16_t)g;
      Serial.printf("BLEGAP %u ms\n", (unsigned)vesper_ble_gap_ms);
    }
    else if (strncmp(line, "spihz ", 6) == 0) {  // spihz HZ: the panel's SPI clock from now on (until restart)
      tdeck_panel_set_hz(strtoul(line + 6, NULL, 10));
      Serial.println("OK");
    }
    else if (strcmp(line, "plogon") == 0) { extern void tdeck_panel_log_start(); tdeck_panel_log_start(); Serial.println("OK"); }
    else if (strcmp(line, "plog") == 0) {
      extern void tdeck_panel_log_dump();
      extern uint16_t* volatile sf32_shown_fb;
      Serial.printf("SHOWN %lx\n", (unsigned long)sf32_shown_fb);
      tdeck_panel_log_dump();
    }
    else if (strcmp(line, "anim") == 0) {  // the last slide: how long, how many frames (SF32Display.cpp)
      extern volatile uint32_t sf32_anim_ms, sf32_anim_frames, sf32_drag_sends;
      Serial.printf("ANIM %u ms %u frames %u drag\n", (unsigned)sf32_anim_ms, (unsigned)sf32_anim_frames, (unsigned)sf32_drag_sends);
    }
    else if (strncmp(line, "color", 5) == 0) {  // "color" or "color N": the colour preset
      extern void tdeck_panel_resend();
      if (line[5] == ' ') { tdeckColorSet(atoi(line + 6)); tdeck_panel_resend(); }
      Serial.printf("OK color %d lut %p\n", tdeckColorPreset(), tdeck_color_lut);
    }
    else if (strncmp(line, "tune ", 5) == 0) { tdeck_panel_retune(atoi(line + 5)); Serial.println("OK"); }
    else if (strcmp(line, "wifitest") == 0) {  // Wi-Fi next to Bluetooth: internal memory before / during / after a scan
      auto heap = [](const char* when) {
        Serial.printf("WIFITEST %s: free %u min %u largest %u psram %u\n", when,
                      (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                      (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
      };
      heap("before");
      unsigned long t0 = millis();
      bool on = WiFi.mode(WIFI_STA);
      Serial.printf("WIFITEST mode STA %d in %lu ms\n", on, millis() - t0);
      heap("wifi on");
      WiFi.scanNetworks(true);
      int n = WIFI_SCAN_RUNNING;
      for (t0 = millis(); millis() - t0 < 8000 && (n = WiFi.scanComplete()) == WIFI_SCAN_RUNNING; ) delay(50);
      int best = -127;
      for (int i = 0; i < n; i++) if (WiFi.RSSI(i) > best) best = WiFi.RSSI(i);
      Serial.printf("WIFITEST scan: %d networks, strongest %d dBm, %lu ms\n", n, best, millis() - t0);
      heap("after scan");
      WiFi.scanDelete();
      WiFi.mode(WIFI_OFF);
      delay(200);
      heap("wifi off");
      Serial.println("END");
    }
    else if (strcmp(line, "sdtry") == 0) {  // a mount attempt by hand, with what the card says
      extern SPIClass tdeck_spi;
      if (sdcard::mounted()) sdcard::unmount();
      for (uint32_t hz : {20000000UL, 4000000UL, 400000UL}) {
        bool ok = SD.begin(PIN_SD_CS, tdeck_spi, hz, "/sd", 4, false);
        Serial.printf("SDTRY %lu Hz: begin %d type %d size %llu MB\n", (unsigned long)hz, ok, (int)SD.cardType(),
                      (unsigned long long)(SD.cardSize() >> 20));
        SD.end();
      }
      // below the file system: does the card answer, and what's on it
      uint8_t pd = sdcard_init(PIN_SD_CS, &tdeck_spi, 4000000);
      if (pd == 0xFF) Serial.println("SDTRY low level: no answer from the card");
      else {
        Serial.printf("SDTRY disk_initialize: %d\n", (int)disk_initialize(pd));
        Serial.printf("SDTRY low level: type %d, %lu sectors (%lu MB)\n", (int)sdcard_type(pd),
                      (unsigned long)sdcard_num_sectors(pd), (unsigned long)(sdcard_num_sectors(pd) / 2048));
        static uint8_t sec[512];
        if (sd_read_raw(pd, sec, 0)) {
          uint32_t lba = sec[0x1C6] | sec[0x1C7] << 8 | sec[0x1C8] << 16 | (uint32_t)sec[0x1C9] << 24;
          Serial.printf("SDTRY sector 0: sig %02x%02x, partition 1 type 0x%02x at %lu; starts '%.8s'\n", sec[510], sec[511],
                        sec[0x1C2], (unsigned long)lba, (const char*)sec + 3);
          if (lba && sd_read_raw(pd, sec, lba)) Serial.printf("SDTRY partition 1 starts '%.8s' / '%.8s'\n", (const char*)sec + 3, (const char*)sec + 82);
        } else Serial.println("SDTRY sector 0: read failed");
        sdcard_uninit(pd);
      }
      Serial.printf("SDTRY mount() %d\n", sdcard::mount());
      Serial.println("END");
    }
    else if (strncmp(line, "sdls /", 6) == 0) {
      File d = sdcard::mounted() ? SD.open(line + 5) : File();
      Serial.printf("SDLS %d\n", d ? 1 : -1);
      if (d && d.isDirectory())
        for (File e = d.openNextFile(); e; e = d.openNextFile()) Serial.printf("%s%s %u\n", e.name(), e.isDirectory() ? "/" : "", (unsigned)e.size());
      Serial.println("END");
    }
    else if (strncmp(line, "sdcat /", 7) == 0) {
      File f = sdcard::mounted() ? SD.open(line + 6, FILE_READ) : File();
      Serial.printf("SDCAT %d\n", f ? (int)f.size() : -1);
      for (int k = 0; f && f.available() && k < 65536; k++) Serial.printf("%02x", f.read());
      Serial.println();
    }
    else if (strncmp(line, "cat /", 5) == 0) {  // (not the identity nor the Wi-Fi passwords: TDeckNetRemote's check)
      char path[96];
      File f;
      if (tdeck_remote::safePath(line + 4, path, sizeof(path))) f = SPIFFS.open(path, "r");
      Serial.printf("CAT %d\n", f ? (int)f.size() : -1);
      while (f && f.available()) Serial.printf("%02x", f.read());
      Serial.println();
    }
#ifdef SF32_REMOTE_TOUCH
    else if (strncmp(line, "rt ", 3) == 0 && s_rt_n < 32) {
      s_rt[(s_rt_head + s_rt_n) % 32] = strtoul(line + 3, NULL, 16);
      s_rt_n++;
      Serial.println("OK");
    } else if (strcmp(line, "fakemsg") == 0) { sf32_fake_msg = 1; Serial.println("OK"); }
    else if (strcmp(line, "evreset") == 0) { sf32_pet_roll = -2; Serial.println("EVRESET"); }  // the Starlit's journal cleared
    else if (strcmp(line, "evmimic") == 0) { sf32_pet_roll = -3; Serial.println("EVMIMIC"); }  // the next free roll: the mimic
    else if (strncmp(line, "petev ", 6) == 0) {  // petev K [1]: a roll now that comes up event K (0-9; 1: shiny)
      int k = 0, sh = 0;
      sscanf(line + 6, "%d %d", &k, &sh);
      sf32_pet_roll = 1000 + (k < 0 || k > 9 ? 0 : k) * 2 + (sh ? 1 : 0);
      Serial.printf("PETEV %d %d\n", k, sh);
    }
    else if (strncmp(line, "petroll ", 8) == 0) {  // petroll N: the Starlit's next roll now, landing on N (0: random)
      int n = atoi(line + 8);
      sf32_pet_roll = n < 0 || n > 20 ? 0 : n;
      Serial.printf("PETROLL %d\n", sf32_pet_roll);
    }
    else if (strncmp(line, "fakemsg ", 8) == 0) {  // fakemsg HEX: a pretend message with this UTF-8 text (emoji tests)
      int n = 0;
      for (const char* h = line + 8; h[0] && h[1] && n < 159; h += 2) { char b[3] = {h[0], h[1], 0}; sf32_fake_text[n++] = (char)strtoul(b, NULL, 16); }
      sf32_fake_text[n] = 0;
      sf32_fake_msg = 1;
      Serial.println("OK");
    }
    else if (strncmp(line, "fakemeet ", 9) == 0) { sf32_fake_meet = strtoul(line + 9, NULL, 16); Serial.println("OK"); }
#endif
  }
}
#endif
