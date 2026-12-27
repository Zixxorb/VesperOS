// The T-Deck's other devices as they'd answer (SimDevices.h): Bluetooth, the firmware update, the USB
// app link, the motion sensor it doesn't have, the microSD card and the speaker. No radio, no file
// and no sound of this PC's is used.
#include "target.h"
#include "sim.h"
#include "SF32Motion.h"
#include "SF32SDCard.h"
#include "SF32Sound.h"
#include "SF32UsbInterface.h"
#include "TDeckUpdate.h"
#include <helpers/rp2040/SerialBLEInterface.h>
#include <map>
#include <set>
#include <string>

// ---- Bluetooth ----
extern SerialBLEInterface bluetooth_interface;  // (MeshCore's main.cpp)
TDeckBLE tdeck_ble;
static TDeckPhoneTap s_tap = nullptr;

void SerialBLEInterface::begin(const char*, char* name, uint32_t) {
  if (strcmp(name, "@@MAC") == 0) strcpy(name, "020000C0FFEE");  // (made up: a "locally administered" address)
}
bool SerialBLEInterface::isConnected() const { return _enabled && sim_dev.phone; }
size_t SerialBLEInterface::writeFrame(const uint8_t src[], size_t len) {
  if (!isConnected()) return 0;
  if (s_tap) s_tap(src, len, false);
  simAppSend(src, len);
  return len;
}
bool TDeckBLE::forgetBonds() {
  if (!bluetooth_interface.isEnabled()) return false;
  sim_dev.phone = false;
  return true;
}
void TDeckBLE::loop() {}
bool bluetooth_connected() { return bluetooth_interface.isConnected(); }
void tdeckWatchPhone(TDeckPhoneTap tap) { s_tap = tap; }

// ---- a firmware update: only its screens (the end of one leaves the simulator) ----
TDeckUpdateState tdeckUpdateState() { return (TDeckUpdateState)constrain(sim_dev.update, 0, 2); }
uint8_t tdeckUpdatePercent() { return (uint8_t)(sim_dev.update == 2 ? 100 : sim_dev.update_pct); }
const char* tdeckUpdateVersion() { return sim_dev.update_ver; }
const char* tdeckUpdateVariant() { return "pm"; }
vesper::BoardInfo tdeckBoardInfo() { return {"tdeck", "T-Deck", "companion", "pm", VESPER_VERSION, 0x640000, "esp32s3"}; }
void tdeckUpdateRestarting() { tdeckBootNote("update"); }

// ---- the USB app link: nobody on it ----
SF32UsbInterface usb_app_interface;
void SF32UsbInterface::enable() { _enabled = true; }
void SF32UsbInterface::disable() { _enabled = false; }
void SF32UsbInterface::loop() {}
size_t SF32UsbInterface::writeFrame(const uint8_t[], size_t len) { return _enabled ? len : 0; }
size_t SF32UsbInterface::checkRecvFrame(uint8_t[]) { return 0; }
void SF32UsbInterface::setConnected(bool c) { _connected = c; }

// ---- motion: the T-Deck has none ----
SF32Motion motion;
void SF32Motion::begin() {}
void SF32Motion::poll() {}
bool SF32Motion::takePickup() { return false; }
void SF32Motion::setActive(bool on) { _active = on; }

// ---- the microSD card: files in memory, gone when the simulator ends ----
namespace sdcard {
static std::map<std::string, std::string> s_files;
static std::set<std::string> s_dirs;
static bool s_mounted = false;

bool mount() { return s_mounted = sim_dev.sd; }
bool mounted() { return s_mounted && sim_dev.sd; }  // (taken out: noticed at once)
void unmount() { s_mounted = false; }
bool info(uint32_t* total_mb, uint32_t* free_mb, const char** type) {
  if (!mounted()) return false;
  *total_mb = sim_dev.sd_total;
  *free_mb = sim_dev.sd_free;
  *type = sim_dev.sd_type;
  return true;
}
bool append(const char* path, const void* data, size_t n) {
  if (mounted()) s_files[path].append((const char*)data, n);
  return mounted();
}
bool write(const char* path, const void* data, size_t n) {
  if (mounted()) s_files[path].assign((const char*)data, n);
  return mounted();
}
long size(const char* path) { return mounted() && s_files.count(path) ? (long)s_files[path].size() : -1; }
bool mkdir(const char* path) {
  if (mounted()) s_dirs.insert(path);
  return mounted();
}
bool remove(const char* path) { return mounted() && s_files.erase(path) > 0; }
bool removeDir(const char* path) {
  if (!mounted()) return false;
  const std::string in = std::string(path) + "/";
  for (auto f = s_files.begin(); f != s_files.end();) f = f->first.compare(0, in.size(), in) == 0 ? s_files.erase(f) : std::next(f);
  return s_dirs.erase(path) > 0;
}
bool rename(const char* from, const char* to) {
  if (!mounted() || !s_files.count(from) || s_files.count(to)) return false;
  s_files[to] = s_files[from];
  s_files.erase(from);
  return true;
}
int listDirs(const char* path, char (*names)[16], int max) {
  int n = 0;
  const std::string in = std::string(path) + "/";
  if (mounted()) for (const std::string& d : s_dirs) {
    if (n >= max || d.compare(0, in.size(), in) != 0) continue;
    const std::string name = d.substr(in.size());
    if (name.size() <= 15 && name.find('/') == std::string::npos) strcpy(names[n++], name.c_str());
  }
  return n;
}
int copyStep(const char* src, const char* dst, uint8_t* buf, int cap) {
  static File in;
  static std::string cur;
  if (!mounted()) { in.close(); cur.clear(); return -1; }
  if (cur != src) {
    in = InternalFS.open(src, "r");
    if (!in) { cur.clear(); return 0; }
    cur = src;
    s_files[dst].clear();
  }
  const int n = (int)in.read(buf, cap);
  if (n <= 0) { in.close(); cur.clear(); return 0; }
  s_files[dst].append((const char*)buf, n);
  return n;
}
}  // namespace sdcard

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
  if (vol == VOL_OFF || playing()) return;
  s_tap_kind = false;
  s_until = millis() + (unsigned long)ms * (2 * count - 1);
  char what[40];
  snprintf(what, sizeof(what), "tone %u Hz %u ms x%u", hz, ms, count);
  simSound(what);
}
void SF32Sound::keepOpen(bool on, Volume) { s_open = on; }
void SF32Sound::powerSave(bool) {}
bool SF32Sound::ready() { return true; }
bool SF32Sound::playing() { return (long)(s_until - millis()) > 0; }
bool SF32Sound::running() { return s_open || playing(); }
