// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Ping a repeater or room server (node card > Ping): a MeshCore trace out along the route to it
// and back. When a ping may start, the trace's path and its result are Vesper's logic
// (src/vesper/TracePing, with its tests); here, the board's side: the route (the contact's stored
// path if it has one, else the path its latest advert came in by: MeshCore keeps the last 16),
// the trace's random tag, sending it, and the trace coming back. Only repeaters and room servers
// pass a trace on, so chat nodes can't be pinged. Nothing is sent until Ping is tapped.

#include "../vesper/TracePing.h"

// (the card reads state, n, path, hs, snr and rtt_ms straight from it, as NodePing's own)
class NodePing : public TracePing {
public:
  static bool pingable(const ContactInfo& c) { return c.type == ADV_TYPE_REPEATER || c.type == ADV_TYPE_ROOM; }

  // The route to it, nearest hop first (false: none known). hs_out: bytes per hash used.
  static bool route(const ContactInfo& c, uint8_t* out, int& hops, uint8_t& hs_out) {
    if (c.out_path_len != OUT_PATH_UNKNOWN) return routeFrom(c.out_path, c.out_path_len, false, out, hops, hs_out);
    static AdvertPath recent[16];  // (static: ~1.7 KB, off the UI stack)
    int nr = the_mesh.getRecentlyHeard(recent, 16);
    for (int i = 0; i < nr; i++) {
      if (recent[i].recv_timestamp && memcmp(recent[i].pubkey_prefix, c.id.pub_key, sizeof(recent[i].pubkey_prefix)) == 0) {
        static uint8_t adv[MAX_PATH_SIZE];
        memcpy(adv, recent[i].path, sizeof(adv));
        return routeFrom(adv, recent[i].path_len, true, out, hops, hs_out);  // (an advert's path runs from it to us)
      }
    }
    return false;
  }

  // false: too soon, still waiting, no route, or it couldn't be sent (why: in *why)
  bool start(const ContactInfo& c, const char** why) {
    if (!mayStart(millis(), why)) return false;
    uint8_t r[PING_MAX_HOPS * 2];
    int hops;
    uint8_t h;
    if (!route(c, r, hops, h)) { *why = "No route to it yet"; return false; }
    int k = layPath(r, hops, h, c.id.pub_key);
    uint32_t t;
    the_mesh.getRNG()->random((uint8_t*)&t, sizeof(t));
    mesh::Packet* pkt = the_mesh.createTrace(t, 0, traceFlags(h));
    if (!pkt) { *why = "Couldn't send (busy)"; return false; }
    the_mesh.sendDirect(pkt, path, k * h);
    sent(c.id.pub_key, h, k, t, millis());
    return true;
  }

  // the trace came back (onTraceRecv): true if it was ours
  bool onTrace(uint32_t t, uint8_t flags, const uint8_t* snrs, uint8_t path_len, float final_snr) {
    return TracePing::onTrace(t, flags, snrs, path_len, final_snr, millis());
  }
  bool expire() { return TracePing::expire(millis()); }  // true when it just ran out
  unsigned long waited() const { return TracePing::waited(millis()); }
};
static NodePing node_ping;

void UITask::onTraceRecv(mesh::Packet* pkt, uint32_t tag, uint32_t auth_code, uint8_t flags,
                         const uint8_t* path_snrs, const uint8_t* path_hashes, uint8_t path_len) {
  if (node_ping.onTrace(tag, flags, path_snrs, path_len, pkt->getSNR())) _next_refresh = 0;
}
