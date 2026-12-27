// The radio (src/platform/SF32SX1262Radio.h): packets come from and go to the made-up nodes
// (common/sim_air.h). No chip is played: what the driver would read from one is made up here.
#include "SF32SX1262Radio.h"
#include "SimDevices.h"
#include "sim_air.h"
#include <Arduino.h>

enum { IDLE, RX, SENDING };  // _state
static uint32_t s_tx_until = 0;

static int jitter(int n) {  // its own numbers: a noise reading must not change what MeshCore draws
  static uint32_t r = 1;
  r = r * 1664525u + 1013904223u;
  return (int)((r >> 16) % (unsigned)n);
}

int16_t SF32SX1262Radio::init(float freq_mhz, float bw_khz, uint8_t sf, uint8_t cr, int8_t) {
  setParams(freq_mhz, bw_khz, sf, cr);
  return RADIOLIB_ERR_NONE;
}
void SF32SX1262Radio::begin() { _state = IDLE; }
void SF32SX1262Radio::setParams(float freq_mhz, float bw_khz, uint8_t sf, uint8_t cr) {
  _radio.config.frequency_hz = (uint32_t)(freq_mhz * 1000000.0 + 0.5);
  _bw_khz = bw_khz;
  _sf = sf;
  _cr = cr;
}
void SF32SX1262Radio::setTxPower(int8_t) {}
void SF32SX1262Radio::powerOff() {}
bool SF32SX1262Radio::setRxBoostedGainMode(bool enable) { _rx_boost = enable; return true; }
void SF32SX1262Radio::setRegulatorLDO(bool) {}
void SF32SX1262Radio::setFrequencyHz(uint32_t hz) { _radio.config.frequency_hz = hz; }

// ---- packets ----
int SF32SX1262Radio::recvRaw(uint8_t* bytes, int sz) {
  if (_state == SENDING) return 0;
  _state = RX;
  const int n = simAirReceive(bytes, sz, &_last_rssi, &_last_snr);
  if (n <= 0) return 0;
  n_recv++;
  if (raw_tap) raw_tap(false, bytes, n);
  return n;
}
bool SF32SX1262Radio::isInRecvMode() const { return _state == RX; }
bool SF32SX1262Radio::isReceivingPacket() { return _state != SENDING && simAirBusy(); }
bool SF32SX1262Radio::isChannelActive() { return false; }

bool SF32SX1262Radio::startSendRaw(const uint8_t* bytes, int len) {
  if (sim_dev.tx_fail) return false;
  _board->onBeforeTransmit();
  _state = SENDING;
  s_tx_until = millis() + getEstAirtimeFor(len);
  if (raw_tap) raw_tap(true, bytes, len);
  simAirSent(bytes, len);
  return true;
}
bool SF32SX1262Radio::isSendComplete() {
  if (_state != SENDING || (int32_t)(millis() - s_tx_until) < 0) return false;
  _state = IDLE;
  n_sent++;
  return true;
}
void SF32SX1262Radio::onSendFinished() {
  _board->onAfterTransmit();
  _state = IDLE;
}

// LoRa's time on air (the real one's sums, with the bandwidth it was given)
uint32_t SF32SX1262Radio::getTimeOnAirMicros(int len) const {
  const uint32_t sym_us = (uint32_t)(1000.0f * (1 << _sf) / _bw_khz + 0.5f);
  const bool slow = sym_us >= 16000, low = _sf < 7;
  const int per = 4 * (slow ? _sf - 2 : _sf), bits = 8 * len + 16 - 4 * _sf + (low ? 0 : 8) + 20;
  const int blocks = bits > 0 ? (bits + per - 1) / per : 0;
  const uint32_t x4 = ((_sf <= 8 ? 32 : 16) + 8) * 4 + (low ? 25 : 17) + blocks * _cr * 4;
  return (uint32_t)((uint64_t)sym_us * x4 / 4);
}
uint32_t SF32SX1262Radio::getEstAirtimeFor(int len) { return getTimeOnAirMicros(len) / 1000; }
float SF32SX1262Radio::packetScore(float snr, int len) {
  static const float LOWEST[] = {-7.5f, -10, -12.5f, -15, -17.5f, -20};
  if (_sf < 7 || _sf > 12 || snr < LOWEST[_sf - 7]) return 0;
  return constrain((snr - LOWEST[_sf - 7]) / 10 * (1 - len / 256.0f), 0.0f, 1.0f);
}

// ---- noise ----
void SF32SX1262Radio::loop() {
  _noise_floor = (int16_t)sim_dev.noise;
  n_recv_errors = sim_dev.rx_errors;
}
void SF32SX1262Radio::triggerNoiseFloorCalibrate(int threshold) { _threshold = threshold; }
void SF32SX1262Radio::resetAGC() {}
void SF32SX1262Radio::randomBytes(uint8_t* dest, size_t len) { while (len--) *dest++ = (uint8_t)(::random() >> 8); }  // from the script's seed
uint32_t SF32SX1262Radio::getRngSeed() {
  uint32_t seed;
  randomBytes((uint8_t*)&seed, sizeof(seed));
  return seed & 0x7FFFFFFF;
}

// ---- the band scan and the LoRa networks screen: someone else's network at 906.875 MHz ----
#define OTHER_HZ 906875000u
float SF32SX1262Radio::getCurrentRSSI() {
  const uint32_t hz = frequencyHz(), off = hz > OTHER_HZ ? hz - OTHER_HZ : OTHER_HZ - hz;
  return (float)((sim_dev.lora_nets && off <= 125000 ? -88 : sim_dev.noise) + jitter(6) - 2);
}
int SF32SX1262Radio::sampleNoise(int samples, int* lo, int* hi) {
  int mn = 0, mx = -200, sum = 0;
  delay(5);
  for (int i = 0; i < samples; i++) {
    const int v = (int)getCurrentRSSI();
    mn = min(mn, v);
    mx = max(mx, v);
    sum += v;
    delay(2);
  }
  if (lo) *lo = mn;
  if (hi) *hi = mx;
  return samples ? sum / samples : 0;
}
int SF32SX1262Radio::cadProbe(uint32_t hz, float bw_khz, uint8_t sf, bool invert_iq, int* rssi) {
  if (sf < 5 || sf > 12) return -1;
  if (!_probed) { _home_hz = _radio.config.frequency_hz; _probed = true; }
  _radio.config.frequency_hz = hz;
  delay(1 + (unsigned long)(4 * (float)(1u << sf) / bw_khz));  // (about four symbols)
  if (!sim_dev.lora_nets || invert_iq || hz != OTHER_HZ || sf != 11 || jitter(3)) return 0;
  if (rssi) *rssi = -88 - jitter(8);
  return 1;
}
void SF32SX1262Radio::restoreParams() {
  if (!_probed) return;
  _probed = false;
  _radio.config.frequency_hz = _home_hz;
}
