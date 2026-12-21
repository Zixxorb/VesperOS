#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): a firmware update sent by
// the Vesper app over Bluetooth (2026-12-21; the T-Deck first). The app sends one file, a package:
// a header saying what it is (board, kind, build variant, version, size, SHA-256), signed with
// Vesper's release key (Ed25519), then the firmware image. The board checks the header before
// anything is written, takes the image in order (each piece with its offset, so a lost piece is
// asked for again and a dropped link carries on where it stopped), and checks the image's SHA-256
// against the signed one before it's installed. Nothing here writes flash: the board does
// (src/tdeck/TDeckUpdate.cpp), told what to write.
//
// The package, byte for byte (little-endian; tools/vup.py makes it):
//   0   "VUP1"                magic
//   4   u16 header length     (UPD_HEADER_LEN)
//   6   u16 format            (1)
//   8   board[16]             "tdeck" (as "vesper info" says board=)
//   24  kind[16]              "companion"
//   40  variant[16]           the build: "pm" (tdeck-pm/) or "arduino" (tdeck/)
//   56  version[16]           "1.6.0"
//   72  u32 image size
//   76  u32 flags             (0)
//   80  sha256[32]            the image's
//   112 key id[8]             the first 8 bytes of the public key it's signed for
//   120 signature[64]         Ed25519, over bytes 0..119
//   184 the image
// Names are text ended by a 0 (or filling all 16 bytes).

#include <stddef.h>
#include <stdint.h>

namespace vesper {

constexpr uint32_t UPD_MAGIC = 0x31505556;  // "VUP1"
constexpr uint16_t UPD_FORMAT = 1;
constexpr int UPD_HEADER_LEN = 184;
constexpr int UPD_SIGNED_LEN = 120;   // what the signature covers
constexpr int UPD_NAME_LEN = 16;
constexpr int UPD_KEY_LEN = 32;       // an Ed25519 public key
constexpr int UPD_SIG_LEN = 64;
constexpr uint32_t UPD_ACK_BYTES = 4096;  // the board says how far it's got every this many bytes

enum UpdateResult : uint8_t {
  UPD_OK,
  UPD_BAD_HEADER,     // not a package (or another format)
  UPD_WRONG_BOARD,
  UPD_WRONG_KIND,
  UPD_WRONG_VARIANT,  // another build of the same board (it would switch builds)
  UPD_TOO_BIG,        // or empty
  UPD_WRONG_KEY,      // signed for another key
  UPD_BAD_SIGNATURE,
  UPD_NOT_STARTED,    // data, or the end, with no update going
  UPD_INCOMPLETE,     // the end before all of the image came
  UPD_BAD_HASH,       // all of it came, but not what was signed
  UPD_COUNT
};
const char* updateResultText(UpdateResult r);  // short, for the app and the board's screen

struct UpdateHeader {
  char board[UPD_NAME_LEN + 1], kind[UPD_NAME_LEN + 1], variant[UPD_NAME_LEN + 1], version[UPD_NAME_LEN + 1];
  uint32_t size, flags;
  uint8_t sha256[32];
  uint8_t key_id[8];
  uint8_t sig[UPD_SIG_LEN];
};

// The signature check: true if sig is msg's, signed by the key pub (the board: MeshCore's ed25519)
typedef bool (*UpdateVerifyFn)(const uint8_t sig[UPD_SIG_LEN], const uint8_t* msg, size_t len, const uint8_t pub[UPD_KEY_LEN]);

// What this board takes
struct UpdateTarget {
  const char* board;
  const char* kind;
  const char* variant;
  uint32_t max_size;        // its firmware slot's size
  const uint8_t* key;       // Vesper's release public key (UPD_KEY_LEN bytes)
  UpdateVerifyFn verify;
};

// The header's layout only (no checks of what it says): false if n is short or it isn't one
bool updateParseHeader(const uint8_t* b, size_t n, UpdateHeader& out);
// The header, checked against this board: its format, then what it's for, then its signature
UpdateResult updateCheckHeader(const uint8_t* b, size_t n, const UpdateTarget& t, UpdateHeader& out);

// One update coming in.
class UpdateTransfer {
public:
  // A header from the app. The same package again while one is going (the link dropped): it
  // carries on (resumed(): true; expected() says from where); anything else starts it over.
  UpdateResult begin(const uint8_t* hdr, size_t n, const UpdateTarget& t);
  bool resumed() const { return _resumed; }

  // A piece of the image at offset, n bytes: false if it's past what's wanted (one went missing:
  // nakDue() says to ask for expected() again). True: write `write` bytes of it, starting `skip`
  // bytes in (0 to write: already had), at offset expected() before the call.
  bool take(uint32_t offset, size_t n, size_t& skip, size_t& write);
  uint32_t expected() const { return _got; }
  // Ask the app to go back to expected(): once per gap (not for every piece after it)
  bool nakDue();
  // Tell the app how far it's got: every UPD_ACK_BYTES, and when it's all come
  bool ackDue();

  bool active() const { return _active; }
  bool complete() const { return _active && _got == _h.size; }
  // The end: all of it came and its SHA-256 (the board worked it out) is the signed one. Either
  // way the update is over (the board installs it on UPD_OK, throws it away otherwise).
  UpdateResult finish(const uint8_t sha[32]);
  void abort() { _active = false; _resumed = false; }
  const UpdateHeader& header() const { return _h; }

private:
  UpdateHeader _h = {};
  bool _active = false, _resumed = false;
  uint32_t _got = 0, _acked = 0;
  bool _nak_sent = false;
};

}  // namespace vesper
