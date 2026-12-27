// PC simulator: the T-Deck's board, the same interface as src/tdeck/TDeckBoard.h (this one is found
// first), with SimDevices.h's answers instead of the hardware's. The event log and the reason of the
// last stop are the real ones' files, so Settings > Logs shows what the firmware wrote.
#pragma once
#include <Arduino.h>
#include <MeshCore.h>
#include "SimDevices.h"

#define SF32_BATT_EMPTY_MV 3400  // (0 % in the UI, and the T-Deck powers off)

class SF32RTCClock;
class DisplayDriver;
class KeyValueStore;

class TDeckBoard : public mesh::MainBoard {
public:
  void begin() {}
  void loop() override;  // (no waiting here: common/sim_main.cpp moves the time)
  void powerOff() override;
  void reboot() override;
  uint16_t getBattMilliVolts() override { return (uint16_t)(sim_dev.usb ? sim_dev.usb_mv : sim_dev.batt); }
  bool batteryPresent() const { return true; }
  const char* getManufacturerName() const override { return "LilyGo T-Deck"; }
  float getMCUTemperature() override { return (float)sim_dev.temp; }
  uint8_t getStartupReason() const override { return BD_STARTUP_NORMAL; }
  void attachDynamicPrefs(KeyValueStore*) {}
  void setInhibitSleep(bool) {}

  void setCpuLow(bool low) { _cpu_low = low; }
  void setLightSleep(bool) {}
  bool cpuLow() const { return _cpu_low; }
  uint32_t cpuMHz() const { return _cpu_low ? 80 : 240; }
  int chipTempC() { return sim_dev.temp; }
  enum AwakeReason : uint8_t { AWAKE_BOOT = 1, AWAKE_SCREEN = 2, AWAKE_AUDIO = 4, AWAKE_USER = 8, AWAKE_USB = 16, AWAKE_UPDATE = 32 };
  void holdAwake(uint8_t reason, bool hold) { _awake = hold ? (_awake | reason) : (_awake & ~reason); }
  uint8_t awakeMask() const { return _awake; }
  bool railUsb() const { return sim_dev.usb; }
  uint32_t knownTime() const;
  bool sleepSupported() const { return true; }
  uint32_t takeSleepStats(uint32_t* sleeps);
  bool isExternalPowered() override { return sim_dev.usb; }
  void setChargeLimit(uint16_t) {}
  uint8_t chargeState() const { return 0; }
  bool isChargerActive() override { return false; }
  void setRTC(SF32RTCClock* rtc) { _rtc = rtc; }
  const char* lastStop() const { return _last_stop; }
  void setPowerOffReason(const char* r) { _poweroff_reason = r; }
  static const int LOG_SNAP_LEN = 96;
  void logEvent(const char* text, const char* extra = NULL);
  int readLog(uint32_t* times, char (*texts)[48], int max, char (*snaps)[LOG_SNAP_LEN] = NULL);
  void setDisplay(DisplayDriver*) {}
  typedef bool (*CommandHook)(const char* command, uint32_t sender_timestamp, char* reply);
  void setCommandHook(CommandHook hook) { _command_hook = hook; }
  CommandHook commandHook() const { return _command_hook; }
  bool handleCommand(const char* command, uint32_t sender_timestamp, char* reply) override {
    return _command_hook && _command_hook(command, sender_timestamp, reply);
  }

private:
  void checkBootLog();
  void checkBattery();
  bool _cpu_low = false, _boot_done = false;
  uint8_t _awake = 0, _low_batt_count = 0;
  unsigned long _batt_check_at = 0;
  const char* _poweroff_reason = "command";
  char _last_stop[40] = "";
  SF32RTCClock* _rtc = nullptr;
  CommandHook _command_hook = nullptr;
};
using SF32Board = TDeckBoard;

void tdeckBootNote(const char* state);

extern "C" void sf32_cpu_full_speed();
#define SF32_PM_EV_RADIO_IRQ  0
#define SF32_PM_EV_TOUCH_IRQ  1
extern "C" void sf32_pm_event(int k);
extern "C" void sf32_wake_loop(void);
