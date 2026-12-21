// Vesper's logic, apart from the screens: a firmware update over Bluetooth (UpdatePackage.h).
#include "UpdatePackage.h"

#include <string.h>

namespace vesper {

const char* updateResultText(UpdateResult r) {
  switch (r) {
    case UPD_OK: return "ok";
    case UPD_BAD_HEADER: return "not a Vesper update";
    case UPD_WRONG_BOARD: return "for another board";
    case UPD_WRONG_KIND: return "for another kind of firmware";
    case UPD_WRONG_VARIANT: return "for another build of this board";
    case UPD_TOO_BIG: return "the wrong size";
    case UPD_WRONG_KEY: return "signed with another key";
    case UPD_BAD_SIGNATURE: return "signature doesn't match";
    case UPD_NOT_STARTED: return "no update going";
    case UPD_INCOMPLETE: return "not all of it came";
    case UPD_BAD_HASH: return "damaged on the way";
    default: return "?";
  }
}

static uint32_t le32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t le16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static void name(char* out, const uint8_t* p) {  // a 16-byte field: ended by a 0 or full
  memcpy(out, p, UPD_NAME_LEN);
  out[UPD_NAME_LEN] = 0;
}

bool updateParseHeader(const uint8_t* b, size_t n, UpdateHeader& h) {
  if (!b || n < (size_t)UPD_HEADER_LEN) return false;
  if (le32(b) != UPD_MAGIC || le16(b + 4) != UPD_HEADER_LEN || le16(b + 6) != UPD_FORMAT) return false;
  name(h.board, b + 8);
  name(h.kind, b + 24);
  name(h.variant, b + 40);
  name(h.version, b + 56);
  h.size = le32(b + 72);
  h.flags = le32(b + 76);
  memcpy(h.sha256, b + 80, 32);
  memcpy(h.key_id, b + 112, 8);
  memcpy(h.sig, b + 120, UPD_SIG_LEN);
  return true;
}

UpdateResult updateCheckHeader(const uint8_t* b, size_t n, const UpdateTarget& t, UpdateHeader& h) {
  if (!updateParseHeader(b, n, h)) return UPD_BAD_HEADER;
  if (strcmp(h.board, t.board) != 0) return UPD_WRONG_BOARD;
  if (strcmp(h.kind, t.kind) != 0) return UPD_WRONG_KIND;
  if (strcmp(h.variant, t.variant) != 0) return UPD_WRONG_VARIANT;
  if (h.size == 0 || h.size > t.max_size) return UPD_TOO_BIG;
  if (!t.key || memcmp(h.key_id, t.key, 8) != 0) return UPD_WRONG_KEY;
  if (!t.verify || !t.verify(h.sig, b, UPD_SIGNED_LEN, t.key)) return UPD_BAD_SIGNATURE;
  return UPD_OK;
}

UpdateResult UpdateTransfer::begin(const uint8_t* hdr, size_t n, const UpdateTarget& t) {
  UpdateHeader h;
  UpdateResult r = updateCheckHeader(hdr, n, t, h);
  if (r != UPD_OK) return r;  // (one going carries on: a wrong package doesn't end it)
  _resumed = _active && memcmp(h.sha256, _h.sha256, 32) == 0 && h.size == _h.size;
  if (!_resumed) {
    _h = h;
    _got = 0;
    _active = true;
  }
  _acked = _got;
  _nak_sent = false;
  return UPD_OK;
}

bool UpdateTransfer::take(uint32_t offset, size_t n, size_t& skip, size_t& write) {
  skip = write = 0;
  if (!_active) return false;
  if (offset > _got) return false;  // (a piece went missing before this one)
  uint64_t end = (uint64_t)offset + n;
  if (end <= _got) return true;     // (had it already: sent again)
  skip = _got - offset;
  uint64_t room = _h.size - _got;
  write = (size_t)(end - _got > room ? room : end - _got);
  _got += write;
  _nak_sent = false;
  return true;
}

bool UpdateTransfer::nakDue() {
  if (!_active || _nak_sent) return false;
  _nak_sent = true;
  return true;
}

bool UpdateTransfer::ackDue() {
  if (!_active || _got == _acked) return false;
  if (_got - _acked < UPD_ACK_BYTES && _got != _h.size) return false;
  _acked = _got;
  return true;
}

UpdateResult UpdateTransfer::finish(const uint8_t sha[32]) {
  if (!_active) return UPD_NOT_STARTED;
  bool all = _got == _h.size;
  _active = false;
  _resumed = false;
  if (!all) return UPD_INCOMPLETE;
  if (!sha || memcmp(sha, _h.sha256, 32) != 0) return UPD_BAD_HASH;
  return UPD_OK;
}

}  // namespace vesper
