// The SF32's other devices as they'd answer (SimDevices.h): Bluetooth, the motion sensor, the
// console that carries the USB app link, the random numbers and the speaker. No radio, no serial
// port and no sound of this PC's is used.
#include "target.h"
#include "sim.h"
#include "sim_app.h"
#include "SimDevices.h"
#include "SF32HardwareRNG.h"
#include "SF32SerialBLEInterface.h"
#include "SF32Sound.h"

// ---- the motion sensor and the USB app link: the real src/platform code ----
extern "C" {
#include "bhi260ap.h"
int rt_bhi260ap_init(void) { return RT_EOK; }
struct bhy2_data_xyz_float bhi260ap_get_acc_sensor_data(void) {  // (SF32Motion.cpp: what the sensor reads each way up)
  static const struct bhy2_data_xyz_float HELD[6] = {{-1, 0, 0}, {0, 1, 0}, {1, 0, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
  struct bhy2_data_xyz_float a = HELD[constrain(sim_dev.held, 0, 5)];
  a.x += sim_dev.tilt_x / 1000.0f;
  a.y += sim_dev.tilt_y / 1000.0f;
  return a;
}
void log_pause(rt_bool_t) {}
}
#include "../../../src/platform/SF32Motion.cpp"
#include "../../../src/platform/SF32UsbInterface.cpp"

// ---- random numbers: from the script's seed, so the same identity and packets every run ----
bool SF32HardwareRNG::begin() { return true; }
void SF32HardwareRNG::random(uint8_t* dest, size_t sz) { while (sz--) *dest++ = (uint8_t)(::random() >> 8); }

// ---- Bluetooth: one phone, already paired, there while sim_dev.phone says so (common/sim_app.h: its
// frames). As the real one: at most four replies waiting, one every 60 ms. ----
static VesperPhoneTap s_phone_tap = nullptr;
void sf32WatchPhone(VesperPhoneTap tap) { s_phone_tap = tap; }

SF32SerialBLEInterface::SF32SerialBLEInterface() { _dev_name[0] = 0; }
void SF32SerialBLEInterface::begin(const char*, char* name, uint32_t pin_code) {
  _pin_code = pin_code;
  if (strcmp(name, "@@MAC") == 0) strcpy(name, "020000C0FFEE");  // (made up: a "locally administered" address)
  _ready = true;
  if (!sim_dev.phone) openPairing(5UL * 60 * 1000);  // (no phone paired yet)
}
void SF32SerialBLEInterface::enable() { _enabled = true; }
void SF32SerialBLEInterface::disable() { _enabled = _connected = false; _send_len = 0; }
bool SF32SerialBLEInterface::forgetBonds() {
  sim_dev.phone = false;
  openPairing(2UL * 60 * 1000);
  return true;
}
void SF32SerialBLEInterface::setSlowAdvertising(bool) {}
bool SF32SerialBLEInterface::isWriteBusy() const { return millis() - _last_write < 60; }
size_t SF32SerialBLEInterface::writeFrame(const uint8_t src[], size_t len) {
  if (s_phone_tap && len) s_phone_tap(src, len, false);
  if (len == 0 || len > MAX_FRAME_SIZE || !_connected || _send_len >= QUEUE_SIZE) return 0;
  _send_queue[_send_len].len = (uint8_t)len;
  memcpy(_send_queue[_send_len++].buf, src, len);
  return len;
}
size_t SF32SerialBLEInterface::checkRecvFrame(uint8_t dest[]) {
  const bool on = _enabled && sim_dev.phone;
  if (on && !_connected) { _pair_until = 0; _conn_intv = 24; }  // (30 ms)
  _connected = on;
  if (!on) { _send_len = 0; _conn_intv = 0; return 0; }
  if (_send_len > 0 && !isWriteBusy()) {
    simAppSend(_send_queue[0].buf, _send_queue[0].len);
    _last_write = millis();
    _send_len--;
    for (int i = 0; i < _send_len; i++) _send_queue[i] = _send_queue[i + 1];
  }
  const size_t n = simAppTake(dest);
  if (s_phone_tap && n) s_phone_tap(dest, n, true);
  return n;
}

// ---- the speaker: the real recipes (their names, and how long each lasts), only told to simSound() ----
#define SAMPLE_RATE 16000
#define CHUNK 320
#define SOUND_LOCK()
#define SOUND_UNLOCK()
SF32Sound sound;
#include "SF32SoundSynth.inc"

__attribute__((weak)) void simSound(const char*) {}
static unsigned long s_until = 0;  // the sound playing now ends
static bool s_tap_kind = false, s_open = false;

void SF32Sound::chime(Chime kind, Volume vol) {
  static const char* const NAMES[CHIME_N] = {"direct", "channel", "test", "custom", "click", "pop", "tick", "swish", "startup",
    "thump", "bubble", "chirp", "type", "advert", "connect", "disconnect", "plug", "unplug", "low battery", "bot", "visit",
    "menu open", "menu close"};
  if (vol == VOL_OFF || kind >= CHIME_N || (playing() && !(s_tap_kind && !isTapKind(kind)))) return;
  if (!s_snd_set) setTheme(0, 0, 0);
  unsigned long ms = 0;
  for (const Tone& t : s_snd[kind]) { if (!t.hz) break; ms += t.ms; }
  s_tap_kind = isTapKind(kind);
  s_until = millis() + (ms ? ms : 40);  // (taps are made without a recipe: about 40 ms)
  simSound(NAMES[kind]);
}
void SF32Sound::tone(uint16_t hz, uint16_t ms, Volume vol, uint8_t count) {
  if (vol == VOL_OFF || (playing() && !s_tap_kind)) return;
  s_tap_kind = false;
  s_until = millis() + (unsigned long)ms * (count > 1 ? 3 : 1);  // (the SF32's: two beeps at most)
  char what[40];
  snprintf(what, sizeof(what), "tone %u Hz %u ms x%u", hz, ms, count);
  simSound(what);
}
void SF32Sound::keepOpen(bool on, Volume vol) { s_open = on && vol != VOL_OFF; }
void SF32Sound::powerSave(bool) {}
bool SF32Sound::ready() { return s_open; }
bool SF32Sound::playing() { return (long)(s_until - millis()) > 0; }
bool SF32Sound::running() { return s_open || playing(); }
