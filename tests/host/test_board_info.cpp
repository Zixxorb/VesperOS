// src/vesper/BoardInfo: what a board says about itself over Wi-Fi, as the app reads it
// (app/lib/wifi_remote.dart, WifiBoard.parse; the same text is in app/test/wifi_remote_test.dart).
#include "check.h"
#include "BoardInfo.h"

#include <string.h>

using namespace vesper;

void board_info() {
  BoardInfo b = {"tdeck", "T-Deck", "companion", "pm", "1.6.0-beta.1", 0x640000, "esp32s3"};
  const char* want = "INFO 1\nid=tdeck\nname=T-Deck\nkind=companion\nbuild=pm\nver=1.6.0-beta.1\nslot=6553600\nchip=esp32s3";
  char out[200];
  CHECK(boardInfoText(b, out, sizeof(out)) == strlen(want));
  CHECK(strcmp(out, want) == 0);
  char exact[200];
  CHECK(boardInfoText(b, exact, strlen(want) + 1) == strlen(want));
  // no room: nothing, never half of it
  CHECK(boardInfoText(b, exact, strlen(want)) == 0);
  CHECK(exact[0] == 0);
  CHECK(boardInfoText(b, exact, 0) == 0);
  // the longest names a package can hold (16 each) fit what TDeckNetRemote gives it
  BoardInfo l = {"abcdefghijklmnop", "A board with a fairly long name", "abcdefghijklmnop", "abcdefghijklmnop",
                 "1.6.0-abcdefghij", 0xFFFFFFFFu, "esp32s3-and-more"};
  CHECK(boardInfoText(l, out, sizeof(out)) > 0);
}
