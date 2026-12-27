// The board's parts (target.h), and the shared code's small extras that a board provides.
#include "target.h"

TDeckBoard board;
TDeckRadio radio_driver;
SF32RTCClock rtc_clock;
TDeckGPS sensors;
DISPLAY_CLASS display;
MomentaryButton user_btn(PIN_USER_BTN, 1000, true);  // (active low)
MomentaryButton analog_btn(PIN_USER_BTN_ANA, 1000, 2000);

bool radio_init() {
  rtc_clock.begin();
  board.setRTC(&rtc_clock);
  board.setDisplay(&display);
  return true;
}
mesh::LocalIdentity radio_new_identity() {
  class ScriptRNG : public mesh::RNG {  // from the script's seed: the same identity every run
    void random(uint8_t* dest, size_t sz) override { while (sz--) *dest++ = (uint8_t)(::random() >> 8); }
  } rng;
  return mesh::LocalIdentity(&rng);
}

// ---- the main loop's pacing (src/main.cpp on the SF32, TDeckStubs.cpp on the T-Deck) ----
volatile bool sf32_ui_animating = false;
volatile uint8_t sf32_ui_wait_ms = 1;
volatile uint8_t sf32_loop_sleep_ms = 4;
volatile uint16_t sf32_loop_event_ms = 0;
extern "C" volatile uint32_t sf32_radio_tx = 0, sf32_radio_rx = 0;
extern "C" void sf32_button_wake_arm(void) {}
extern "C" void sf32_cpu_full_speed() { board.setCpuLow(false); }
extern "C" void sf32_pm_event(int) {}
extern "C" void sf32_wake_loop(void) {}
extern "C" { extern const char sf32_build_date[]; const char sf32_build_date[] = "1 Jan 2026"; }  // (fixed: the same pictures any day)
bool tdeck_firmware_changed() { return false; }
volatile bool tdeck_console_paused = false;

#include "../../../src/tdeck/TDeckColor.cpp"  // the panel's colour table: the real one (build.py's list has no src/tdeck)
