// The LilyGo T-Deck board: power, battery, startup. Based on MeshCore's
// variants/lilygo_tdeck/TDeckBoard (MIT, Copyright (c) 2025 Scott Powell / rippleradios.com;
// see licenses/MeshCore-LICENSE.txt). It also has the SF32 board's interface (SF32Board.h),
// which the shared companion UI uses: the T-Deck's own answers where it has them (no charger
// chip, no power manager), so `SF32Board` names this class here.
#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <helpers/ESP32Board.h>
#include "TDeckStorage.h"

#define PIN_VBAT_READ 4  // battery through a 1:2 divider

// On battery below this the UI shows 0 %, and the T-Deck powers off (SF32Board.h's name)
#define SF32_BATT_EMPTY_MV 3400

class SF32RTCClock;
class DisplayDriver;

class TDeckBoard : public ESP32Board {
public:
  void begin();
  void loop() override;
  // Off: deep sleep with the peripherals unpowered; on again: hold the trackball down 1 s
  void powerOff() override;

  uint16_t getBattMilliVolts() override {
    uint32_t mv = 0;
    for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_VBAT_READ);
    return (uint16_t)(mv * 2 / 8);
  }
  bool batteryPresent() const { return true; }

  const char* getManufacturerName() const override { return "LilyGo T-Deck"; }

  // ---- the SF32 board's interface (see SF32Board.h) ----
  void setCpuLow(bool low);  // 80 MHz instead of 240 (the UI: screen and sound off a while)
#ifdef VESPER_PM
  void setLightSleep(bool allowed);  // (tdeck-pm) light sleep between loop passes: the screen off a while, on battery
#endif
  bool cpuLow() const { return _cpu_low; }
  uint32_t cpuMHz() const { return getCpuFrequencyMhz(); }
  int chipTempC();
  enum AwakeReason : uint8_t { AWAKE_BOOT = 1, AWAKE_SCREEN = 2, AWAKE_AUDIO = 4, AWAKE_USER = 8, AWAKE_USB = 16, AWAKE_UPDATE = 32 };
  void holdAwake(uint8_t reason, bool hold) { _awake = hold ? (_awake | reason) : (_awake & ~reason); }
  uint8_t awakeMask() const { return _awake; }  // (the freeze note)
  bool railUsb() const { return _rail_usb; }    // the last USB reading, without reading again
  uint32_t knownTime() const;                   // the clock, 0 while not known
#ifdef VESPER_PM
  bool sleepSupported() const { return true; }   // (Settings > Battery > Sleep)
#else
  bool sleepSupported() const { return false; }  // (Arduino's ready-made ESP-IDF can't)
#endif
  uint32_t takeSleepStats(uint32_t* sleeps) { if (sleeps) *sleeps = 0; return 0; }
  // USB power. The T-Deck has no charger chip to ask, and its battery pin (GPIO4) doesn't read
  // the cell: it reads the supply rail after the power path (LilyGo's schematic: RD2/RD3 on
  // BAT, fed by VBUS through a 1N5819, or by the battery through Q5 when there's no USB). On
  // USB that's ~4.4-4.6 V, above any Li-ion cell (4.2 V), so a reading over 4.3 V means USB
  // power: a phone charger too, not only a PC talking to it. (While on USB the cell's own
  // voltage can't be read at all; the UI estimates the charge then.)
  bool isExternalPowered() override;
  void setChargeLimit(uint16_t) {}
  uint8_t chargeState() const { return 0; }
  bool isChargerActive() override { return false; }
  void setRTC(SF32RTCClock* rtc) { _rtc = rtc; }
  const char* lastStop() const { return _last_stop; }  // why it last stopped (as the SF32's)
  void reboot() override;  // (notes "reboot" first, so the next start says so)
  void setPowerOffReason(const char* r) { _poweroff_reason = r; }
  static const int LOG_SNAP_LEN = 96;
  void logEvent(const char* text, const char* extra = NULL);
  int readLog(uint32_t* times, char (*texts)[48], int max, char (*snaps)[LOG_SNAP_LEN] = NULL);
  void setDisplay(DisplayDriver* d) { _display = d; }
  typedef bool (*CommandHook)(const char* command, uint32_t sender_timestamp, char* reply);
  void setCommandHook(CommandHook hook) { _command_hook = hook; }
  CommandHook commandHook() const { return _command_hook; }
  // MeshCore's CLI (USB console, the app's CMD_RUN_CLI_COMMAND, remote admins): the hook sees it first
  bool handleCommand(const char* command, uint32_t sender_timestamp, char* reply) override {
    return _command_hook && _command_hook(command, sender_timestamp, reply);
  }

private:
  bool _cpu_low = false, _boot_done = false;
  TDeckStorageResult _storage = {};  // the data partition at start-up (logged once the clock is up)
  uint8_t _low_batt_count = 0;
  bool _rail_usb = false;            // the last supply reading said USB (isExternalPowered)
  unsigned long _rail_at = 0;        // when (read at most once a second)
  unsigned long _batt_check_at = 0;
  void checkBattery(bool at_start);
  uint8_t _awake = 0;
  const char* _poweroff_reason = "command";
  char _last_stop[40] = "";
  void checkBootLog();
  SF32RTCClock* _rtc = nullptr;
  DisplayDriver* _display = nullptr;
  CommandHook _command_hook = nullptr;
};
using SF32Board = TDeckBoard;

// "Started. Before: ..." (Settings > Logs): a deliberate stop writes its reason first
// (TDeckBoard.cpp); the remote's restarts (an update, "reboot") call this before ESP.restart()
void tdeckBootNote(const char* state);

extern "C" void sf32_cpu_full_speed();
#define SF32_PM_EV_RADIO_IRQ  0  // (sf32_pm_event: the SF32's battery stats)
#define SF32_PM_EV_TOUCH_IRQ  1
extern "C" void sf32_pm_event(int k);
extern "C" void sf32_wake_loop(void);
