// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Starlits meeting: when two Vesper boards are near each other, their Starlits greet. The hello's
// format, when a hello or an answer may go, checking one heard, the visit and the rewards' timing
// are Vesper's logic (src/vesper/StarlitMeeting, with its tests); here, the board's side: who we
// are (key, name, the Starlit's seed and mood), sending (zero-hop), the pet, today's finds.

#include "../vesper/StarlitMeeting.h"

class StarlitMeet {
  StarlitMeeting _m;

  bool send(uint8_t type, uint32_t delay_ms) {
    MeetMsg m;
    uint32_t seed = pet.stats().seed;
    uint8_t mood = (uint8_t)pet.mood();
    uint32_t nonce = the_mesh.getRNG()->nextInt(1, 0x7FFFFFFF) ^ millis();
    meetMessage(m, type, the_mesh.self_id.pub_key, seed, mood, the_mesh.getNodeName(), nonce);
    mesh::Packet* pkt = the_mesh.createRawData((const uint8_t*)&m, sizeof(m));
    if (!pkt) return false;
    the_mesh.sendZeroHop(pkt, delay_ms);
    return true;
  }

public:
  // the Starlit page was opened: say hello (not in low power mode; at most once a minute)
  void hello() {
    if (!_m.helloDue(millis())) return;
    if (send(MEET_TYPE_HELLO, 0)) _m.helloSent(millis());
  }
  // a raw packet from the mesh (UITask::onRawDataRecv): ours if it starts "STL1".
  // Returns a log line when a meeting counts (else NULL).
  const char* onRaw(const uint8_t* data, int len, int rssi, bool answer_allowed) {
    MeetMsg m;
    if (!meetCheck(data, len, rssi, the_mesh.self_id.pub_key, m)) return NULL;
    unsigned long now = millis();
    if (_m.answerDue(m, answer_allowed, now)) {
      if (send(MEET_TYPE_ANSWER, StarlitMeeting::answerDelay(now))) _m.answerSent(now);
    }
    _m.arrived(m, rssi, now);
    if (!_m.counts(m.key, millis())) return NULL;  // (the time again: after the answer went)
    pet.meet();
    today_finds.met(_m.visitName());
    return _m.line(rssi);
  }
  // the visit to show on the page now (false: none): starts when first drawn
  bool visiting() {
    bool arriving;
    bool on = _m.visiting(millis(), arriving);
    if (arriving) pet.greet();  // a happy wiggle as it arrives
    return on;
  }
  unsigned long visitAge() const { return _m.visitAge(millis()); }
  uint32_t visitSeed() const { return _m.visitSeed(); }
  const char* visitName() const { return _m.visitName(); }
};
static StarlitMeet starlit_meet;

#ifdef SF32_REMOTE_TOUCH
// debug builds: write a seed here (tools/sf32_debug_uart.py mem_write32) to fake a nearby
// Starlit's hello, so a meeting can be tried with one board
volatile uint32_t sf32_fake_meet = 0;
volatile uint32_t sf32_fake_msg = 0;  // non-zero: a pretend direct message (UITask::loop)
char sf32_fake_text[160] = "";        // its text, if set (T-Deck remote: fakemsg HEX); else the usual one
#endif
