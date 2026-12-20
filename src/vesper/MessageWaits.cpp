// The message history's messages coming and going: see MessageWaits.h.
#include "MessageWaits.h"

#include <stdio.h>
#include <string.h>

#include "Text.h"

namespace vesper {

bool parsePhoneSend(const uint8_t* f, size_t len, PhoneSend& s) {
  bool dm = f[0] == 2 && len >= 14 && f[1] == 0, chan = f[0] == 3 && len >= 8 && f[1] == 0;
  if (!dm && !chan) return false;
  s.dm = dm;
  s.idx = f[2];
  memcpy(&s.ts, f + 3, 4);
  s.key = dm ? f + 7 : nullptr;
  s.text = f + (dm ? 13 : 7);
  int n = (int)len - (dm ? 13 : 7);
  if (n > MSG_TEXT_MAX) n = MSG_TEXT_MAX;
  s.n = n;
  return true;
}

PhoneReply parsePhoneReply(const uint8_t* f, size_t len, uint32_t& ack, uint32_t& est) {
  if (f[0] == 6 && len >= 10) {
    memcpy(&ack, f + 2, 4);
    memcpy(&est, f + 6, 4);
    return REPLY_SENT;
  }
  if (f[0] == 1) return REPLY_ERR;
  return REPLY_OTHER;
}

// conversations given up for new ones (MessageStore::find, full): the waits, the repeats count
// and the phone's last send pointing at them let go (2026-12-20: they read, and a DM wait
// retried, the new conversation's record)
void MessageWaits::sync() {
  uint64_t m = _st->takeEvicted();
  if (!m) return;
  for (auto& p : _p) if (p.used && p.ci >= 0 && ((m >> p.ci) & 1)) p.used = false;
  if (_echo_ci >= 0 && ((m >> _echo_ci) & 1)) _echo_ci = -1;  // (its result, if one comes: not taken; the next follow starts fresh)
  if (_phone.waiting && _phone.ci >= 0 && ((m >> _phone.ci) & 1)) _phone.waiting = false;
}

int MessageWaits::append(int ci, const ConvRec& r) {
  sync();
  int recno = _st->append(ci, r);
  int sci, drop;
  if (_st->takeShift(sci, drop)) shift(sci, drop);
  return recno;
}

void MessageWaits::shift(int ci, int drop) {  // a trim moved the records down
  for (auto& p : _p) if (p.used && p.ci == ci) { p.recno -= drop; if (p.recno < 0) p.used = false; }
  if (_echo_ci == ci) { _echo_recno -= drop; if (_echo_recno < 0) _echo_ci = -1; }
}

PendingDM* MessageWaits::slot() {
  for (auto& q : _p) if (!q.used) return &q;
  PendingDM* p = &_p[0];  // (all waiting: the oldest gives up)
  for (auto& q : _p) if (q.due < p->due) p = &q;
  return p;
}

void MessageWaits::received(int ci, uint32_t now, const char* sender, const char* text) {
  ConvRec r = {};
  r.ts = now;
  r.status = MS_IN;
  snprintf(r.sender, sizeof(r.sender), "%s", sender ? sender : "");
  utf8Trim(r.sender);  // (cut to fit: never half a character)
  snprintf(r.text, sizeof(r.text), "%s", text);
  utf8Trim(r.text);
  append(ci, r);
}

ConvRec MessageWaits::sending(uint32_t ts, const char* text) {
  ConvRec r = {};
  r.ts = ts;
  r.out = 1;
  r.status = MS_SENDING;
  snprintf(r.text, sizeof(r.text), "%s", text);
  return r;
}

int MessageWaits::channelSent(int ci, ConvRec& r, bool ok) {
  r.status = ok ? MS_SENT : MS_FAILED;
  int recno = append(ci, r);
  if (ok) { _echo_ci = ci; _echo_recno = recno; }
  return recno;
}

bool MessageWaits::sendDirect(int ci, ConvRec& r) {
  bool c = _h->dmContact(ci);
  int recno = append(ci, r);
  PendingDM* p = slot();
  *p = {};
  p->ci = ci;
  p->recno = recno;
  p->ts = r.ts;
  bool ok = false;
  if (c && recno >= 0 && _h->dmSend(*p, r.text)) {
    p->used = true;
    ok = true;
    r.status = MS_SENT;
  } else {
    r.status = MS_FAILED;
  }
  if (recno >= 0) _st->write(ci, recno, r);
  _st->changed();
  return ok;
}

void MessageWaits::attemptSent(PendingDM& p, uint32_t ack, uint32_t est_timeout, uint32_t now_ms) {
  p.acks[p.attempt % 4] = ack;
  p.due = now_ms + (est_timeout ? est_timeout : 10000) + 2000;
}

bool MessageWaits::ack(uint32_t ack_crc, int& ci) {
  sync();
  for (auto& p : _p) {
    if (!p.used) continue;
    for (int a = 0; a < 4; a++) {
      if (p.acks[a] && p.acks[a] == ack_crc) {
        ConvRec r;
        if (_st->read(p.ci, p.recno, r)) { r.status = MS_DELIVERED; r.attempt = p.attempt; _st->write(p.ci, p.recno, r); }
        p.used = false;
        ci = p.ci;
        return true;
      }
    }
  }
  return false;
}

uint64_t MessageWaits::loop(uint32_t now_ms) {
  sync();
  uint64_t changed = 0;
  for (auto& p : _p) {
    if (!p.used || (int32_t)(now_ms - p.due) < 0) continue;
    ConvRec r;
    if (!_st->read(p.ci, p.recno, r)) { p.used = false; continue; }
    bool c = _h->dmContact(p.ci);
    if (!p.phone && p.attempt + 1 < MSG_RETRIES && c) {
      p.attempt++;
      if (!_h->dmSend(p, r.text)) p.due = now_ms + 2000;  // (couldn't go now: soon again)
      r.attempt = p.attempt;
      _st->write(p.ci, p.recno, r);
    } else {
      r.status = MS_NO_REPLY;
      _st->write(p.ci, p.recno, r);
      p.used = false;
      changed |= (uint64_t)1 << p.ci;
    }
  }
  uint8_t heard;
  if (_echo_ci >= 0 && _h->echoResult(heard)) {
    ConvRec r;
    if (_st->read(_echo_ci, _echo_recno, r)) { r.heard = heard; _st->write(_echo_ci, _echo_recno, r); }
    changed |= (uint64_t)1 << _echo_ci;
    _echo_ci = -1;
  }
  return changed;
}

// a message already kept with this timestamp, sent by the phone (its retry after the wait ended)
int MessageWaits::phoneRec(int ci, uint32_t ts) {
  const Conv* cv = _st->convs();
  ConvRec r;
  for (int i = cv[ci].count - 1; i >= 0 && i >= (int)cv[ci].count - 8; i--)
    if (_st->read(ci, i, r) && r.out == 2 && r.ts == ts) return i;
  return -1;
}

int MessageWaits::phoneFrame(const uint8_t* f, size_t len, bool from_phone) {
  sync();
  if (!from_phone) {  // the reply to the phone's command is the next frame written
    if (!_phone.waiting) return -1;
    _phone.waiting = false;
    ConvRec r;
    if (_phone.ci < 0 || !_st->convs() || !_st->read(_phone.ci, _phone.recno, r)) return -1;
    uint32_t ack = 0, est = 0;
    PhoneReply reply = parsePhoneReply(f, len, ack, est);
    if (reply == REPLY_SENT && !_phone.chan && _phone.pend >= 0) {  // the ack to watch for
      PendingDM& p = _p[_phone.pend];
      p.acks[p.attempt % 4] = ack;
      p.due = _h->nowMs() + (est ? est : 10000) + PHONE_GRACE_MS;
      p.used = true;
      if (r.status != MS_DELIVERED) r.status = MS_SENT;
    } else if (reply == REPLY_ERR) {  // it didn't go
      if (_phone.chan) { _h->echoCancel(); if (_echo_ci == _phone.ci) _echo_ci = -1; }
      else if (_phone.pend >= 0) _p[_phone.pend].used = false;
      if (r.status != MS_DELIVERED) r.status = MS_FAILED;
    } else {
      return -1;
    }
    _st->write(_phone.ci, _phone.recno, r);
    return _phone.ci;
  }
  _phone.waiting = false;
  PhoneSend s;
  if (!parsePhoneSend(f, len, s)) return -1;
  _st->load();
  const Conv* cv = _st->convs();
  if (!cv) return -1;
  if (s.n <= 0) return -1;
  ConvRec r = {};
  r.ts = s.ts;
  r.out = 2;
  memcpy(r.text, s.text, s.n);
  r.text[s.n] = 0;
  int ci;
  if (s.dm) {
    const char* name = _h->contactName(s.key);
    if (!name) return -1;
    uint8_t attempt = s.idx;
    for (int i = 0; i < DM_WAITS; i++) {  // a retry of one being watched
      PendingDM& p = _p[i];
      if (p.used && p.phone && p.ts == s.ts && memcmp(cv[p.ci].key, s.key, 6) == 0) {
        p.attempt = attempt;
        _phone = {true, (int8_t)i, p.ci, p.recno, false};
        return -1;
      }
    }
    ci = _st->find(false, s.key, name, true);
    sync();
    if (ci < 0) return -1;
    int recno = phoneRec(ci, s.ts);
    r.status = MS_SENDING;
    r.attempt = attempt;
    if (recno < 0) recno = append(ci, r);
    else _st->write(ci, recno, r);
    if (recno < 0) return -1;
    PendingDM* p = slot();
    *p = {};
    p->ci = ci;
    p->recno = recno;
    p->ts = s.ts;
    p->attempt = attempt;
    p->phone = true;
    p->due = _h->nowMs() + 60000;  // (until the reply says how long)
    p->used = true;
    _phone = {true, (int8_t)(p - _p), (int8_t)ci, (int16_t)recno, false};
  } else {
    uint8_t key[6];
    const char* name = _h->channel(s.idx, key);
    if (!name) return -1;
    ci = _st->find(true, key, name, true);
    sync();
    if (ci < 0) return -1;
    r.status = MS_SENT;
    int recno = append(ci, r);
    if (recno < 0) return -1;
    _h->echoFollow();  // (MeshCore sends it right after this: its repeats counted)
    _echo_ci = ci;
    _echo_recno = recno;
    _phone = {true, -1, (int8_t)ci, (int16_t)recno, true};
  }
  _st->changed();
  return ci;
}

}  // namespace vesper
