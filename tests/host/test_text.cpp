// src/vesper/Text.h: text cut to fit never ends partway through a UTF-8 character; and where it's
// used (names kept, sent and listed; the history's titles and previews).
#include "check.h"
#include "Text.h"
#include "TodayFinds.h"
#include "MessageStore.h"
#include "msg_fakes.h"

#include <string.h>

using namespace vesper;

static std::string trimmed(const char* in) {
  char b[64];
  snprintf(b, sizeof(b), "%s", in);
  utf8Trim(b);
  return b;
}

TEST(text_utf8_trim) {
  CHECK_STR(trimmed("").c_str(), "");
  CHECK_STR(trimmed("plain").c_str(), "plain");
  CHECK_STR(trimmed("caf\xC3\xA9").c_str(), "caf\xC3\xA9");      // whole: kept
  CHECK_STR(trimmed("caf\xC3").c_str(), "caf");                  // half of é
  CHECK_STR(trimmed("ok\xE2\x9C\x93").c_str(), "ok\xE2\x9C\x93"); // ✓ whole
  CHECK_STR(trimmed("ok\xE2\x9C").c_str(), "ok");
  CHECK_STR(trimmed("ok\xE2").c_str(), "ok");
  CHECK_STR(trimmed("hi\xF0\x9F\x98\x80").c_str(), "hi\xF0\x9F\x98\x80");  // an emoji whole
  CHECK_STR(trimmed("hi\xF0\x9F\x98").c_str(), "hi");
  CHECK_STR(trimmed("hi\xF0\x9F").c_str(), "hi");
  CHECK_STR(trimmed("hi\xF0").c_str(), "hi");
  CHECK_STR(trimmed("\xF0\x9F\x98").c_str(), "");
  CHECK_STR(trimmed("\x80\x80").c_str(), "\x80\x80");  // (only stray bytes: left)
  CHECK_STR(trimmed("a\x80").c_str(), "a\x80");          // (a stray byte after plain text: left)
  // every cut of a mixed string: never half a character, never more than one dropped
  const char* s = "A\xC3\xA9\xE2\x9C\x93\xF0\x9F\x98\x80z";
  for (size_t n = 0; n <= strlen(s); n++) {
    char b[32];
    memcpy(b, s, n);
    b[n] = 0;
    utf8Trim(b);
    size_t m = strlen(b);
    CHECK(m <= n && n - m <= 3);
    CHECK(m == 0 || m == 1 || m == 3 || m == 6 || m == 10 || m == 11);  // (a character's end)
  }
}

TEST(text_cuts_in_use) {
  char out[8];
  copyName(out, "Jos\xC3\xA9 Mar\xC3\xAD" "a", sizeof(out));  // (7 bytes fit: "José M")
  CHECK_STR(out, "Jos\xC3\xA9 M");
  copyName(out, "abcdef\xC3\xA9", sizeof(out));  // (the é would be cut in half)
  CHECK_STR(out, "abcdef");
  copyName(out, "abc", sizeof(out));
  CHECK_STR(out, "abc");
  copyName(out, "abcdef\xC3", sizeof(out));  // (not cut: left as it came)
  CHECK_STR(out, "abcdef\xC3");
  // the history's title and preview
  msgtest::MemHost h;
  MessageStore st(&h);
  uint8_t k[6];
  msgtest::key6(k, 1);
  char title[64];
  memset(title, 'x', 30);
  strcpy(title + 30, "\xF0\x9F\x98\x80!");  // (31 bytes fit: the emoji's first byte)
  int ci = st.find(false, k, title, true);
  CHECK_EQ(strlen(st.convs()[ci].title), 30u);
  char text[64];
  memset(text, 'y', 38);
  strcpy(text + 38, "\xC3\xA9 end");  // (39 bytes fit: half of é)
  st.append(ci, msgtest::textRec(5, text, 0));
  CHECK_EQ(strlen(st.convs()[ci].last), 38u);
}
