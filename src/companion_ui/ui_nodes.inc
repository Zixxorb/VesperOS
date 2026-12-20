// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// My Nodes (the Nodes page): the contacts starred as favourites in the app, with when each
// was last heard (its last advert), how far away (hops) and, only when asked (tap its row),
// its battery. The requests' gap and timeout, the "Check batteries" queue and the readings are
// Vesper's logic (src/vesper/NodeBatteries, with its tests); here, the board's side: the starred
// contacts, the requests themselves and the replies.
//
// The request goes out with MeshCore's own sendRequest(); the reply carries a tag the
// companion code doesn't know, so it comes to us through onUnhandledResponse() (and
// isn't pushed to the phone).

#include "../vesper/NodeBatteries.h"

static_assert(NODES_TELEM_SELF == TELEM_CHANNEL_SELF, "the node's own readings: MeshCore's telemetry channel");

class MyNodes {
  NodeBatteries _b;

public:
  // the starred contacts, in contact order (up to NODES_MAX); returns how many there are in all
  int favourites(ContactInfo* out, int max) {
    int n = 0, total = 0;
    ContactInfo c;
    // (MeshCore's iterator: getContactByIdx() counts its reserved anonymous slots, getNumContacts() doesn't)
    ContactsIterator it = the_mesh.startContactsIterator();
    while (it.hasNext(&the_mesh, c)) {
      if (!(c.flags & 1)) continue;  // flags bit 0: favourite
      if (n < max) out[n++] = c;
      total++;
    }
    return total;
  }

  NodeReading* reading(const uint8_t* pub_key, bool create) { return _b.reading(pub_key, create); }

  // ask one node for its battery; false: too soon after the last one, or it couldn't be sent
  bool ask(const ContactInfo& c) {
    if (!_b.canAsk(millis())) return false;
    uint32_t tag, est;
    if (the_mesh.sendRequest(c, REQ_TYPE_GET_TELEMETRY_DATA, tag, est) == MSG_SEND_FAILED) return false;
    _b.asked(c.id.pub_key, tag, est, millis());
    return true;
  }

  // Nodes page menu, "Check batteries": every row on the page asked in turn (one request each,
  // NODES_ASK_GAP_MS apart, as single taps would be: the mesh isn't flooded). Returns how many.
  int checkAll() {
    ContactInfo fav[NODES_MAX];
    uint8_t keys[NODES_MAX][6];
    int shown = NodeBatteries::shown(favourites(fav, NODES_MAX));  // (as drawn)
    for (int i = 0; i < shown; i++) memcpy(keys[i], fav[i].id.pub_key, 6);
    return _b.queue(keys, shown);
  }
  // (the UI loop) the next one, when its turn comes; true when one went out
  bool tick() {
    uint8_t key[6];
    if (!_b.next(millis(), key)) return false;
    ContactInfo* c = the_mesh.lookupContactByPubKey(key, 6);
    return c && ask(*c);  // (tried once either way: no retrying)
  }

  // a reply (onUnhandledResponse): true if it was ours
  bool onResponse(const ContactInfo& from, uint32_t tag, const uint8_t* data, uint8_t len) {
    return _b.onResponse(from.id.pub_key, tag, data, len, rtc_clock.getCurrentTime());
  }

  // requests that got no answer in time
  bool expire() { return _b.expire(millis()); }
  bool waiting() const { return _b.waiting(); }
};

static MyNodes my_nodes;
