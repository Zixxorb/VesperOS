// My Nodes' batteries: see NodeBatteries.h.
#include "NodeBatteries.h"

#include <string.h>

namespace vesper {

int NodeBatteries::shown(int total) { return total <= NODES_MAX ? total : NODES_MAX - 1; }

NodeReading* NodeBatteries::reading(const uint8_t* key, bool create) {
  for (auto& r : _r) if (r.state && memcmp(r.key, key, 6) == 0) return &r;
  if (!create) return nullptr;
  NodeReading* slot = nullptr;
  for (auto& r : _r) {
    if (!r.state) { slot = &r; break; }
    if (r.state == NodeReading::ASKING) continue;
    if (!slot || (r.state == NodeReading::NO_REPLY && slot->state != NodeReading::NO_REPLY) || (r.state == slot->state && r.at < slot->at)) slot = &r;
  }
  if (!slot) slot = &_r[0];  // (all asking: the first)
  memset(slot, 0, sizeof(*slot));
  memcpy(slot->key, key, 6);
  slot->temp10 = INT16_MIN;
  return slot;
}

bool NodeBatteries::canAsk(uint32_t now) const {
  // (_last_ask 0: never asked; a request sent at millis() 0 exactly doesn't start the gap)
  return !(_last_ask && now - _last_ask < NODES_ASK_GAP_MS);
}

void NodeBatteries::asked(const uint8_t* key, uint32_t tag, uint32_t est, uint32_t now) {
  _last_ask = now;
  NodeReading* r = reading(key, true);
  r->state = NodeReading::ASKING;
  r->tag = tag;
  r->mv = 0;  // a fresh reading (an answer fills only what's still unknown)
  r->temp10 = INT16_MIN;
  uint32_t wait = est + 2000 > NODES_REPLY_MS ? est + 2000 : NODES_REPLY_MS;
  r->deadline = now + (wait > NODES_REPLY_MAX ? NODES_REPLY_MAX : wait);
}

int NodeBatteries::queue(const uint8_t (*keys)[6], int n) {
  _queued = 0;
  for (int i = 0; i < n && i < NODES_MAX; i++) memcpy(_queue[_queued++], keys[i], 6);
  return _queued;
}

bool NodeBatteries::next(uint32_t now, uint8_t* key) {
  if (!_queued || !canAsk(now)) return false;
  memcpy(key, _queue[0], 6);
  memmove(_queue[0], _queue[1], (size_t)(--_queued) * 6);
  return true;
}

bool NodeBatteries::onResponse(const uint8_t* from, uint32_t tag, const uint8_t* data, uint8_t len, uint32_t now) {
  NodeReading* r = reading(from, false);
  if (!r || (r->state != NodeReading::ASKING && r->state != NodeReading::NO_REPLY) || r->tag != tag) return false;  // (late, after "no reply": still shown)
  r->state = NodeReading::ANSWERED;
  r->at = now;
  // Cayenne LPP: [channel][type][value, big-endian]...; the node's own readings on channel 1
  int i = 0;
  while (i + 2 <= len) {
    uint8_t ch = data[i], type = data[i + 1];
    int size;
    switch (type) {
      case 0: case 1: case 102: case 104: case 120: case 142: size = 1; break;
      case 2: case 3: case 101: case 103: case 115: case 116: case 117: case 121: case 125: case 128: case 132: size = 2; break;
      case 135: size = 3; break;
      case 100: case 118: case 130: case 131: case 133: size = 4; break;
      case 113: case 134: size = 6; break;
      case 136: size = 9; break;
      default: size = -1;  // unknown: stop reading
    }
    if (size < 0 || i + 2 + size > len) break;
    const uint8_t* v = data + i + 2;
    if (ch == NODES_TELEM_SELF && type == 116 && !r->mv) r->mv = (uint16_t)((v[0] << 8 | v[1]) * 10);  // 0.01 V
    if (ch == NODES_TELEM_SELF && type == 103 && r->temp10 == INT16_MIN) r->temp10 = (int16_t)(v[0] << 8 | v[1]);
    i += 2 + size;
  }
  return true;
}

bool NodeBatteries::expire(uint32_t now) {
  bool changed = false;
  for (auto& r : _r)
    if (r.state == NodeReading::ASKING && (int32_t)(now - r.deadline) >= 0) { r.state = NodeReading::NO_REPLY; changed = true; }
  return changed;
}

bool NodeBatteries::waiting() const {
  for (auto& r : _r) if (r.state == NodeReading::ASKING) return true;
  return false;
}

}  // namespace vesper
