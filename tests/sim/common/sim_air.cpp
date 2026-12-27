// Made-up nodes on the air (sim_air.h). The script's commands:
//
//   node KIND NAME [LAT LON]     a node (chat, repeater, room, sensor), heard now; _ for a space
//   advert NAME [HOPS]           it says hello again
//   dm NAME TEXT                 a direct message from it
//   chan CHANNEL NAME TEXT       a message on a channel this board has (Public, or one added)
//   signal RSSI SNR              how the packets after this arrive
//   answers 0|1                  whether nodes acknowledge direct messages (1: yes)
//
// Every packet is built and encrypted by MeshCore itself, as a node of that name would.
#include "sim_air.h"
#include "sim.h"
#include <Mesh.h>
#include <MyMesh.h>
#include <helpers/AdvertDataHelpers.h>
#include <helpers/SimpleMeshTables.h>
#include <helpers/StaticPoolPacketManager.h>
#include <deque>
#include <string>
#include <vector>

extern MyMesh the_mesh;

struct AirPacket { std::vector<uint8_t> raw; float rssi, snr; uint64_t at; };
static std::deque<AirPacket> s_air;
static float s_rssi = -92, s_snr = 7.5f;
static bool s_answers = true;

int simAirReceive(uint8_t* bytes, int size, float* rssi, float* snr) {
  if (s_air.empty() || simNowUs() < s_air.front().at) return 0;
  AirPacket p = s_air.front();
  s_air.pop_front();
  if ((int)p.raw.size() > size) return 0;
  memcpy(bytes, p.raw.data(), p.raw.size());
  *rssi = p.rssi;
  *snr = p.snr;
  return (int)p.raw.size();
}
bool simAirBusy() { return !s_air.empty() && simNowUs() + 200000 >= s_air.front().at; }

// MeshCore's packet building, without a radio of its own: only create...() is used
class NoRadio : public mesh::Radio {
public:
  int recvRaw(uint8_t*, int) override { return 0; }
  uint32_t getEstAirtimeFor(int) override { return 100; }
  float packetScore(float, int) override { return 0; }
  bool startSendRaw(const uint8_t*, int) override { return false; }
  bool isSendComplete() override { return true; }
  void onSendFinished() override {}
  bool isInRecvMode() const override { return true; }
};
class NodeMillis : public mesh::MillisecondClock { unsigned long getMillis() override { return millis(); } };
class NodeClock : public mesh::RTCClock {
public:
  uint32_t getCurrentTime() override { return simClock(); }
  void setCurrentTime(uint32_t) override {}
};
class NodeRNG : public mesh::RNG {  // the same nodes (their keys) every run, whatever the board's seed
  uint32_t _s = 0x5eed;
public:
  void random(uint8_t* dest, size_t sz) override { while (sz--) { _s = _s * 1664525u + 1013904223u; *dest++ = (uint8_t)(_s >> 24); } }
};
static NoRadio no_radio;
static NodeMillis node_millis;
static NodeClock node_clock;
static NodeRNG node_rng;
class Nodes : public mesh::Mesh {
public:
  Nodes(mesh::PacketManager& mgr, mesh::MeshTables& tables) : mesh::Mesh(no_radio, node_millis, node_rng, node_clock, mgr, tables) {}
  void done(mesh::Packet* p) { releasePacket(p); }
};
static Nodes& nodes() {
  static StaticPoolPacketManager mgr(16);
  static SimpleMeshTables tables;
  static Nodes n(mgr, tables);
  return n;
}

struct Node { std::string name; uint8_t type; bool loc; double lat, lon; mesh::LocalIdentity id; };
static std::deque<Node> s_nodes;
static Node* find(const std::string& name) {
  for (Node& n : s_nodes) if (n.name == name) return &n;
  return nullptr;
}

static void toAir(mesh::Packet* p, int hops, uint32_t after_ms = 0) {
  if (!p) return;
  p->header = (p->header & ~PH_ROUTE_MASK) | ROUTE_TYPE_FLOOD;
  p->setPathHashSizeAndCount(1, (uint8_t)hops);
  for (int i = 0; i < hops; i++) p->path[i] = (uint8_t)(0x31 + i * 0x17);  // (repeaters it came through)
  uint8_t raw[MAX_TRANS_UNIT + 1];
  int len = p->writeTo(raw);
  nodes().done(p);
  uint64_t at = simNowUs() + (uint64_t)(after_ms + 60) * 1000;
  if (!s_air.empty() && at < s_air.back().at + 300000) at = s_air.back().at + 300000;  // (one at a time)
  s_air.push_back({std::vector<uint8_t>(raw, raw + len), s_rssi, s_snr, at});
}
static void advert(const Node& n, int hops) {
  uint8_t data[MAX_ADVERT_DATA_SIZE];
  AdvertDataBuilder b = n.loc ? AdvertDataBuilder(n.type, n.name.c_str(), n.lat, n.lon) : AdvertDataBuilder(n.type, n.name.c_str());
  uint8_t len = b.encodeTo(data);
  toAir(nodes().createAdvert(n.id, data, len), hops);
}

void simAirSent(const uint8_t* bytes, int len) {
  mesh::Packet p;
  if (!s_answers || !p.readFrom(bytes, (uint8_t)len) || p.getPayloadType() != PAYLOAD_TYPE_TXT_MSG) return;
  for (const Node& n : s_nodes) {  // for this node, readable with its key: its ack (BaseChatMesh's)
    if (n.id.pub_key[0] != p.payload[0]) continue;
    uint8_t secret[PUB_KEY_SIZE], data[MAX_PACKET_PAYLOAD + 1];
    n.id.calcSharedSecret(secret, the_mesh.self_id);
    int got = mesh::Utils::MACThenDecrypt(secret, data, &p.payload[2], p.payload_len - 2);
    if (got <= 5) continue;
    data[got] = 0;
    uint32_t ack;
    mesh::Utils::sha256((uint8_t*)&ack, 4, data, 5 + strlen((char*)&data[5]), the_mesh.self_id.pub_key, PUB_KEY_SIZE);
    toAir(nodes().createAck(ack), 0, 900);
    return;
  }
}

static std::string word(char*& s) {  // the next word, _ as a space
  while (*s == ' ') s++;
  std::string w;
  for (; *s && *s != ' '; s++) w += *s == '_' ? ' ' : *s;
  while (*s == ' ') s++;
  return w;
}

bool simAirCommand(const char* cmd, char* args) {
  if (!strcmp(cmd, "node")) {
    std::string kind = word(args), name = word(args);
    Node n = {name, ADV_TYPE_CHAT, false, 0, 0, {}};
    if (kind == "repeater") n.type = ADV_TYPE_REPEATER;
    else if (kind == "room") n.type = ADV_TYPE_ROOM;
    else if (kind == "sensor") n.type = ADV_TYPE_SENSOR;
    else if (kind != "chat") return false;
    n.loc = sscanf(args, "%lf %lf", &n.lat, &n.lon) == 2;
    if (name.empty() || name.size() > 31 || find(name)) return false;
    do n.id = mesh::LocalIdentity(&node_rng); while (n.id.pub_key[0] == 0 || n.id.pub_key[0] == 0xFF);  // (reserved)
    s_nodes.push_back(n);
    advert(s_nodes.back(), 0);
  } else if (!strcmp(cmd, "advert")) {
    Node* n = find(word(args));
    if (!n) return false;
    advert(*n, atoi(args));
  } else if (!strcmp(cmd, "dm")) {
    Node* n = find(word(args));
    if (!n || !*args) return false;
    uint8_t secret[PUB_KEY_SIZE], data[5 + 161];
    uint32_t t = simClock();
    memcpy(data, &t, 4);
    data[4] = 0;
    int len = snprintf((char*)&data[5], 161, "%s", args);
    if (len > 160) len = 160;
    n->id.calcSharedSecret(secret, the_mesh.self_id);
    nodes().self_id = n->id;
    toAir(nodes().createDatagram(PAYLOAD_TYPE_TXT_MSG, the_mesh.self_id, secret, data, 5 + len), 1);
  } else if (!strcmp(cmd, "chan")) {
    std::string chan = word(args), name = word(args);
    ChannelDetails cd;
    for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
      if (!the_mesh.getChannel(i, cd) || chan != cd.name) continue;
      uint8_t data[5 + 161];
      uint32_t t = simClock();
      memcpy(data, &t, 4);
      data[4] = 0;
      int len = snprintf((char*)&data[5], 161, "%s: %s", name.c_str(), args);
      if (len > 160) len = 160;
      toAir(nodes().createGroupDatagram(PAYLOAD_TYPE_GRP_TXT, cd.channel, data, 5 + len), 2);
      return true;
    }
    return false;
  } else if (!strcmp(cmd, "signal")) return sscanf(args, "%f %f", &s_rssi, &s_snr) == 2;
  else if (!strcmp(cmd, "answers")) s_answers = atoi(args) != 0;
  else return false;
  return true;
}
