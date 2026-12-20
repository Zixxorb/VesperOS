// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Signal tester (the Signal page) and finder (Signal menu > Finder): its rounds, history, lock,
// warmer / colder and the 30 min auto stop are Vesper's logic (src/vesper/SignalTest, with its
// tests); here, the board's side: the pings (a zero-hop discovery request, like the Discover
// page), the radio's reading of each reply, the repeaters' names, the beeps (pitch follows the
// signal), today's finds, and the graph.

#include "../vesper/SignalTest.h"

static_assert(SIG_DISCOVER_REQ == CTL_TYPE_NODE_DISCOVER_REQ, "the ping is MeshCore's discovery request");

// the radio's reading of the reply just heard: SNR, then RSSI
static SignalTest::Heard signalHeard() {
  float snr = radio_driver.getLastSNR();
  return {snr, (int)radio_driver.getLastRSSI()};
}
// a repeater's name: the contact's, if it is one
static bool signalName(const uint8_t* prefix, char* name, size_t n) {
  ContactInfo* c = the_mesh.lookupContactByPubKey(prefix, 8);
  if (c) StrHelper::strncpy(name, c->name, n);
  return c != NULL;
}

class SignalTester : public SignalTest {
public:
  void start() { SignalTest::start(millis()); }
  void startFinder() { SignalTest::startFinder(millis()); }
  int secsToNextPing() const { return SignalTest::secsToNextPing(millis()); }

  // true when the page should redraw
  bool loop(uint8_t interval_idx, SF32Sound::Volume vol) {
    switch (step(millis(), interval_idx)) {
      case STOPPED: return true;
      case ROUND_DONE: finishRound(vol); return true;
      case PING_DUE: ping(); return true;
      default: return false;
    }
  }

  void onResponse(const mesh::Packet* packet) {
    SignalTest::onResponse(&packet->payload[2], &packet->payload[6], (int8_t)packet->payload[1], signalHeard);
  }

private:
  void ping() {
    uint8_t tag[4], cmd[SIG_PING_LEN];
    the_mesh.getRNG()->random(tag, 4);
    pingBytes(cmd, tag);
    mesh::Packet* req = the_mesh.createControlData(cmd, sizeof(cmd));
    if (req) the_mesh.sendZeroHop(req);
    pinged(req ? tag : NULL, millis());  // (not sent: no round, the next one an interval on)
  }

  void finishRound(SF32Sound::Volume vol) {
    Round r = endRound(signalName);
    if (r.got && r.finder) today_finds.finder(lock_name, r.rssi);  // the strongest reply today, for the Starlit's finds
    else if (r.got) today_finds.link(last_name, r.link);           // the best link today, for the Starlit's finds
    sound.tone(r.hz, r.ms, vol, r.beeps);
  }
};

static SignalTester signal_tester;

static ColorVal signalColor(float db) {
  return db >= 0 ? THEME_GOOD : db >= -8 ? THEME_ACCENT : UIColor::warning_txt;
}

// recent pings as bars: -20 dB at the bottom, +12 dB at the top; no reply = a red tick
static void drawSignalGraph(DisplayDriver& d, int x, int y, int w, int h) {
  d.setColor(THEME_DIM);
  int zero = y + h - (20 * h) / 32;  // 0 dB line
  d.fillRect(x, zero, w, 1);
  int bw = w / SIG_HIST;
  int x0 = x + w - bw * signal_tester.hist_n;
  for (int i = 0; i < signal_tester.hist_n; i++) {
    int bx = x0 + i * bw;
    int8_t q = signal_tester.hist[i];
    if (q == SIG_NONE) {
      d.setColor(THEME_RED);
      d.fillRect(bx, y + h - 2, bw > 1 ? bw - 1 : 1, 2);
      continue;
    }
    float db = q / 4.0f;
    int bh = (int)lroundf((constrain(db, -20.0f, 12.0f) + 20.0f) * h / 32.0f);
    if (bh < 1) bh = 1;
    d.setColor(signalColor(db));
    d.fillRect(bx, y + h - bh, bw > 1 ? bw - 1 : 1, bh);
  }
}
