// Starlits meeting: see StarlitMeeting.h.
#include "StarlitMeeting.h"

#include <stdio.h>
#include <string.h>

#include "TodayFinds.h"  // (copyName: MeshCore's StrHelper::strncpy)

namespace vesper {

void meetMessage(MeetMsg& m, uint8_t type, const uint8_t* key, uint32_t seed, uint8_t mood, const char* name, uint32_t nonce) {
  memset(&m, 0, sizeof(m));  // (the name's unused bytes go on the air: zeros)
  memcpy(m.magic, "STL1", 4);
  m.type = type;
  memcpy(m.key, key, 6);
  m.seed = seed;
  m.mood = mood;
  copyName(m.name, name, sizeof(m.name));
  m.nonce = nonce;
}

bool meetCheck(const uint8_t* data, int len, int rssi, const uint8_t* self_key, MeetMsg& m) {
  if (len < MEET_MIN_LEN) return false;
  memset(&m, 0, sizeof(m));
  memcpy(&m, data, len < (int)sizeof(m) ? len : sizeof(m));
  if (memcmp(m.magic, "STL1", 4) != 0 || (m.type != MEET_TYPE_HELLO && m.type != MEET_TYPE_ANSWER)) return false;
  if (memcmp(m.key, self_key, 6) == 0) return false;  // our own, heard back
  if (rssi < MEET_NEAR_RSSI) return false;           // too far to count as meeting
  m.name[sizeof(m.name) - 1] = 0;
  return true;
}

bool StarlitMeeting::helloDue(uint32_t now_ms) const {
  return !(_last_hello && now_ms - _last_hello < MEET_HELLO_GAP_MS);
}

void StarlitMeeting::helloSent(uint32_t now_ms) { _last_hello = now_ms | 1; }  // (0: never)

bool StarlitMeeting::answerDue(const MeetMsg& m, bool answer_allowed, uint32_t now_ms) const {
  return m.type == MEET_TYPE_HELLO && answer_allowed && (!_last_answer || now_ms - _last_answer >= MEET_ANSWER_GAP_MS);
}

void StarlitMeeting::answerSent(uint32_t now_ms) { _last_answer = now_ms | 1; }

void StarlitMeeting::arrived(const MeetMsg& m, int rssi, uint32_t now_ms) {
  _v.on = true;
  _v.shown = false;
  _v.at = now_ms;
  _v.seed = m.seed ? m.seed : 1;
  _v.rssi = (int8_t)(rssi < -127 ? -127 : rssi);
  copyName(_v.name, m.name[0] ? m.name : "a Starlit", sizeof(_v.name));
}

// once an hour per friend: true if this meeting counts. Eight friends remembered; a new one takes
// an empty place (the last one free), else the one met longest ago (by the time's raw value).
bool StarlitMeeting::counts(const uint8_t* key, uint32_t now_ms) {
  int slot = 0;
  for (int i = 0; i < 8; i++) {
    if (_seen[i].at && memcmp(_seen[i].key, key, 6) == 0) {
      if (now_ms - _seen[i].at < MEET_REWARD_MS) return false;
      slot = i;
      break;
    }
    if (!_seen[i].at || _seen[i].at < _seen[slot].at) slot = i;
  }
  memcpy(_seen[slot].key, key, 6);
  _seen[slot].at = now_ms | 1;
  _met++;
  return true;
}

const char* StarlitMeeting::line(int rssi) {
  snprintf(_line, sizeof(_line), "Met %s's Starlit (%d dBm)", _v.name, rssi);
  return _line;
}

bool StarlitMeeting::visiting(uint32_t now_ms, bool& arriving) {
  arriving = false;
  if (!_v.on) return false;
  if (!_v.shown) {
    if (now_ms - _v.at > MEET_WAIT_MS) { _v.on = false; return false; }
    _v.shown = true;
    _v.shown_at = now_ms;
    arriving = true;
  }
  if (now_ms - _v.shown_at > MEET_SHOW_MS) { _v.on = false; return false; }
  return true;
}

}  // namespace vesper
