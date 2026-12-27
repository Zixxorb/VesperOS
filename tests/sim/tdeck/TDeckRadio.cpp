// The radio (TDeckRadio.h).
#include "TDeckRadio.h"
#include "sim_air.h"

int TDeckRadio::jitter(int n) {  // its own numbers: a noise reading must not change what MeshCore draws
  _rnd = _rnd * 1664525u + 1013904223u;
  return (int)((_rnd >> 16) % (unsigned)n);
}

int TDeckRadio::recvRaw(uint8_t* bytes, int sz) {
  if (_sending) return 0;
  int n = simAirReceive(bytes, sz, &_rssi, &_snr);
  if (n <= 0) return 0;
  _recv++;
  if (raw_tap) raw_tap(false, bytes, n);
  return n;
}
bool TDeckRadio::isReceiving() { return !_sending && simAirBusy(); }

bool TDeckRadio::startSendRaw(const uint8_t* bytes, int len) {
  if (sim_dev.tx_fail) return false;
  if (raw_tap) raw_tap(true, bytes, len);
  _sending = true;
  _sent++;
  _tx_until = millis() + getEstAirtimeFor(len);
  simAirSent(bytes, len);
  return true;
}

// LoRa's airtime (Semtech's formula: explicit header, CRC on), with MeshCore's preamble lengths
uint32_t TDeckRadio::getEstAirtimeFor(int len) {
  const float sym = (float)(1u << _sf) / _bw;  // ms
  const int slow = sym >= 16 ? 1 : 0;          // (low data rate optimisation)
  const int bits = 8 * len - 4 * _sf + 28 + 16, per = 4 * (_sf - 2 * slow);
  const int payload = 8 + (bits > 0 ? (bits + per - 1) / per * _cr : 0);
  return (uint32_t)(((_sf <= 8 ? 32 : 16) + 4.25f + payload) * sym + 0.5f);
}
float TDeckRadio::packetScore(float snr, int packet_len) {  // (as MeshCore's RadioLibWrapper)
  static const float LOWEST[] = {-7.5f, -10, -12.5f, -15, -17.5f, -20};
  if (_sf < 7 || _sf > 12 || snr < LOWEST[_sf - 7]) return 0;
  return constrain((snr - LOWEST[_sf - 7]) / 10 * (1 - packet_len / 256.0f), 0.0f, 1.0f);
}

// ---- the band scan and the LoRa networks screen: someone else's network at 906.875 MHz ----
#define OTHER_HZ 906875000u
int TDeckRadio::sampleNoise(int samples, int* lo, int* hi) {
  const uint32_t hz = frequencyHz(), off = hz > OTHER_HZ ? hz - OTHER_HZ : OTHER_HZ - hz;
  const int base = sim_dev.lora_nets && off <= 125000 ? -88 : sim_dev.noise;
  int mn = 0, mx = -200, sum = 0;
  delay(5);
  for (int i = 0; i < samples; i++) {
    const int v = base + jitter(6) - 2;
    mn = min(mn, v);
    mx = max(mx, v);
    sum += v;
    delay(2);
  }
  if (lo) *lo = mn;
  if (hi) *hi = mx;
  return samples ? sum / samples : 0;
}
int TDeckRadio::cadProbe(uint32_t hz, float bw_khz, uint8_t sf, bool invert_iq, int* rssi) {
  if (sf < 5 || sf > 12) return -1;
  _probe_hz = hz;
  delay(1 + (unsigned long)(4 * (float)(1u << sf) / bw_khz));  // (about four symbols)
  if (!sim_dev.lora_nets || invert_iq || hz != OTHER_HZ || sf != 11 || jitter(3)) return 0;
  if (rssi) *rssi = -88 - jitter(8);
  return 1;
}
