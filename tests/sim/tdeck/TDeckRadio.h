// PC simulator: the T-Deck's radio, the same interface as src/tdeck/TDeckRadio.h (and the parts of
// MeshCore's RadioLib wrapper that the companion uses). What it hears comes from the made-up nodes
// (common/sim_air.cpp); a send takes as long as it would on the air.
#pragma once
#include <Arduino.h>
#include <Mesh.h>
#include "SimDevices.h"

class TDeckRadio : public mesh::Radio {
public:
  void begin() override {}
  int recvRaw(uint8_t* bytes, int sz) override;
  uint32_t getEstAirtimeFor(int len_bytes) override;
  float packetScore(float snr, int packet_len) override;
  bool startSendRaw(const uint8_t* bytes, int len) override;
  bool isSendComplete() override { return (long)(millis() - _tx_until) >= 0; }
  void onSendFinished() override { _sending = false; }
  int getNoiseFloor() const override { return sim_dev.noise; }
  bool isInRecvMode() const override { return !_sending; }
  bool isReceiving() override;
  float getLastRSSI() const override { return _rssi; }
  float getLastSNR() const override { return _snr; }

  void setParams(float freq, float bw, uint8_t sf, uint8_t cr) { _freq = freq; _bw = bw; _sf = sf; _cr = cr; }
  void setTxPower(int8_t) {}
  uint32_t getRngSeed() { return (uint32_t)::random(); }  // (the script's seed: the same run every time)
  float getCurrentRSSI() { return (float)(sim_dev.noise + jitter(4)); }
  uint8_t getSpreadingFactor() const { return _sf; }
  float getBandwidth() const { return _bw; }
  void powerOff() {}
  bool setRxBoostedGainMode(bool en) { _boost = en; return true; }
  bool getRxBoostedGainMode() const { return _boost; }
  bool supportsRxBoostedGain() const { return true; }
  void setLowPowerGain(bool) {}
  void configSideDetectors(uint8_t, float, uint8_t) {}
  uint32_t getPacketsRecv() const { return _recv; }
  uint32_t getPacketsRecvErrors() const { return sim_dev.rx_errors; }
  uint32_t getPacketsSent() const { return _sent; }
  void resetStats() { _recv = _sent = sim_dev.rx_errors = 0; }

  void (*raw_tap)(bool tx, const uint8_t* bytes, int len) = nullptr;  // every packet, sent or received

  int sampleNoise(int samples, int* lo = nullptr, int* hi = nullptr);
  uint32_t frequencyHz() const { return _probe_hz ? _probe_hz : homeHz(); }
  void setFrequencyHz(uint32_t hz) { _probe_hz = hz == homeHz() ? 0 : hz; }
  int cadProbe(uint32_t hz, float bw_khz, uint8_t sf, bool invert_iq, int* rssi);
  void restoreParams() { _probe_hz = 0; }

private:
  uint32_t homeHz() const { return (uint32_t)(_freq * 1000000.0f + 0.5f); }
  int jitter(int n);
  float _freq = LORA_FREQ, _bw = LORA_BW;
  uint8_t _sf = LORA_SF, _cr = LORA_CR;
  bool _boost = false, _sending = false;
  unsigned long _tx_until = 0;
  float _rssi = 0, _snr = 0;
  uint32_t _recv = 0, _sent = 0, _probe_hz = 0, _rnd = 1;
};
