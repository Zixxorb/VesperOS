// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Heard repeats, and resending (Settings > Resend): what's ours, what counts as a repeat and when
// a resend is due are Vesper's logic (src/vesper/HeardRepeats, with its tests); here, the board's
// side: decoding what the radio sends and hears (MeshCore's packets) and the resend itself. The
// radio driver hands over every packet sent and received (SF32SX1262Radio::raw_tap); this runs in
// the main loop with the mesh.

#include "../vesper/HeardRepeats.h"

static_assert(ECHO_HASH_SIZE == MAX_HASH_SIZE, "a followed message is known by its packet hash");
static_assert(ECHO_MAX_BYTES == MAX_TRANS_UNIT, "a followed message's bytes: a whole packet");

static constexpr int ECHO_TAGS = 3;  // ECHO_TAG_BOT, + our messages (ECHO_TAG_MSG: ui_messages.inc; the SF32: the phone's, 2026-12-20)
static_assert(ECHO_TAGS <= ECHO_TAGS_MAX, "HeardRepeats keeps this many results");

static uint32_t echoAirtime(int len) { return radio_driver.getEstAirtimeFor(len); }
static HeardRepeats::Resend echoResend(const uint8_t* bytes, int len) {
  mesh::Packet* pkt = the_mesh.obtainNewPacket();
  if (pkt == NULL) return HeardRepeats::NO_PACKET;  // the pool's full: next time round
  if (!pkt->readFrom(bytes, len)) { the_mesh.releasePacket(pkt); return HeardRepeats::BAD_BYTES; }
  the_mesh.sendPacket(pkt, 1, 0);
  return HeardRepeats::RESENT;
}

class EchoTracker {
  HeardRepeats _r{ECHO_TAGS};

public:
  // the next channel message sent is this one (the bot's reply)
  void tagNext(uint8_t tag) { _r.tagNext(tag, millis()); }
  void untag(uint8_t tag) { _r.untag(tag); }  // (that one didn't go)
  bool takeResult(uint8_t tag, uint8_t& echoes, uint8_t& tries) { return _r.takeResult(tag, echoes, tries); }
  uint32_t resentCount() const { return _r.resentCount(); }

  void onRaw(bool tx, const uint8_t* bytes, int len) {
    if (len <= 0 || len > MAX_TRANS_UNIT) return;
    // only channel messages matter: tell from the header byte before decoding the whole packet
    if (((bytes[0] >> PH_TYPE_SHIFT) & PH_TYPE_MASK) != PAYLOAD_TYPE_GRP_TXT) return;
    if (!tx && !_r.following()) return;  // a repeat only matters while something of ours is being followed
    mesh::Packet p;
    if (!p.readFrom(bytes, len)) return;
    if (p.getPayloadType() != PAYLOAD_TYPE_GRP_TXT || !p.isRouteFlood()) return;
    uint8_t h[MAX_HASH_SIZE];
    p.calculatePacketHash(h);
    unsigned long now = millis();
    if (tx) _r.onSent(h, p.getPathHashCount(), bytes, len, now);
    else _r.onHeard(h, p.getPathHashCount(), now);
  }

  void loop(uint8_t resend_max) { _r.loop(millis(), resend_max, echoAirtime, echoResend); }
};
static EchoTracker echo_tracker;
static void echoRawTap(bool tx, const uint8_t* bytes, int len) { echo_tracker.onRaw(tx, bytes, len); }
