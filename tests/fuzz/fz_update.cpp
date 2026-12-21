#include "common.h"
#include "UpdatePackage.h"
using namespace vesper;
// A firmware update from the phone (UpdatePackage): any header bytes, then begins, pieces at any
// offsets and sizes, ends and stops in any order. Rules: what's taken is always the next bytes in
// order and never past the image; a header is only taken if the (stand-in) signature checks out.
static bool g_sig_ok;
static bool verify(const uint8_t*, const uint8_t*, size_t len, const uint8_t*) {
  ORACLE(len == (size_t)UPD_SIGNED_LEN, "signed length");
  return g_sig_ok;
}
static const uint8_t KEY[UPD_KEY_LEN] = {1, 2, 3, 4, 5, 6, 7, 8};
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
  FuzzedDataProvider f(d, n);
  UpdateTarget t{"tdeck", "companion", "pm", f.ConsumeIntegralInRange<uint32_t>(0, 1 << 20), KEY, verify};
  UpdateTransfer u;
  uint8_t hdr[UPD_HEADER_LEN + 8];
  while (f.remaining_bytes()) {
    switch (f.ConsumeIntegralInRange<int>(0, 4)) {
      case 0: {  // a header: made-up bytes, or a plausible one
        std::vector<uint8_t> b = f.ConsumeBytes<uint8_t>(f.ConsumeIntegralInRange<size_t>(0, sizeof hdr));
        memset(hdr, 0, sizeof hdr);
        if (!b.empty()) memcpy(hdr, b.data(), b.size());
        size_t len = b.size();
        if (f.ConsumeBool()) {
          const uint32_t m = UPD_MAGIC;
          memcpy(hdr, &m, 4);
          hdr[4] = UPD_HEADER_LEN & 255; hdr[5] = UPD_HEADER_LEN >> 8; hdr[6] = 1; hdr[7] = 0;
          if (f.ConsumeBool()) { memcpy(hdr + 8, "tdeck", 6); memcpy(hdr + 24, "companion", 10); memcpy(hdr + 40, "pm", 3); }
          if (f.ConsumeBool()) memcpy(hdr + 112, KEY, 8);
          len = UPD_HEADER_LEN;
        }
        g_sig_ok = f.ConsumeBool();
        bool was = u.active();
        uint32_t at = u.expected();
        UpdateResult r = u.begin(hdr, len, t);
        ORACLE(r < UPD_COUNT, "result");
        if (r == UPD_OK) {
          ORACLE(g_sig_ok, "taken unsigned");
          ORACLE(u.header().size > 0 && u.header().size <= t.max_size, "size checked");
          ORACLE(strcmp(u.header().board, "tdeck") == 0 && strcmp(u.header().variant, "pm") == 0, "for this board");
          ORACLE(u.resumed() ? u.expected() == at : u.expected() == 0, "resumed where it was");
        } else {
          ORACLE(u.active() == was && u.expected() == at, "a refused header changes nothing");
        }
        UpdateHeader h;
        updateParseHeader(hdr, len, h);
        break;
      }
      case 1: {  // a piece
        uint32_t before = u.expected();
        uint32_t off = f.ConsumeBool() ? before - f.ConsumeIntegralInRange<uint32_t>(0, 300) : f.ConsumeIntegral<uint32_t>();
        size_t len = f.ConsumeIntegralInRange<size_t>(0, 400), skip = 7, write = 7;
        bool ok = u.take(off, len, skip, write);
        if (!ok) ORACLE(write == 0 && u.expected() == before, "a refused piece changes nothing");
        if (write) {
          ORACLE((uint64_t)off + skip == before, "the next bytes in order");
          ORACLE(skip + write <= len, "within the piece");
          ORACLE(u.expected() == before + write && u.expected() <= u.header().size, "never past the image");
        }
        u.nakDue();
        u.ackDue();
        break;
      }
      case 2: {
        uint8_t sha[32];
        memset(sha, f.ConsumeIntegral<uint8_t>(), 32);
        bool complete = u.complete();
        UpdateResult r = u.finish(f.ConsumeBool() ? sha : (u.active() ? u.header().sha256 : nullptr));
        if (r == UPD_OK) ORACLE(complete, "ended whole");
        ORACLE(!u.active(), "over after the end");
        break;
      }
      case 3: u.abort(); break;
      case 4: t.max_size = f.ConsumeIntegralInRange<uint32_t>(0, 1 << 20); break;
    }
  }
  return 0;
}
