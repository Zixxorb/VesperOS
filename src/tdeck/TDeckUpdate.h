#pragma once
// A firmware update from the Vesper app over Bluetooth (2026-12-21), the T-Deck's side: a GATT
// service of its own beside MeshCore's (on the same server, the same pairing: only a bonded phone
// can write to it), taking a signed update package (src/vesper/UpdatePackage.h) into the other
// program slot. The board's checks: what the package is for, Vesper's release signature, the
// image's SHA-256 as it comes, no debug build on a normal one. Installed: a microSD backup first
// (a card in), then the restart into it, which rolls back by itself if it crashes in its first
// minute (TDeckBoard.cpp).
//
// The service (UUIDs below): CTRL (write, notify) and DATA (write without response).
// App to board, CTRL:
//   'H' part(1) bytes   the package's header in two parts of 92 (184 doesn't fit one write)
//   'B'                 begin: the header checked. The same package again carries on.
//   'E'                 the end: the image checked, then installed
//   'A'                 stop
// App to board, DATA:  offset(u32 LE) bytes   a piece of the image
// Board to app, CTRL notifications:
//   'B' result(1) next(u32)    the begin's answer (result: UpdateResult) and where to send from
//   'K' next(u32)              how far it's got (every 4 KB): the app keeps at most 8 KB ahead
//   'N' next(u32)              a piece went missing: send again from here
//   'E' result(1)              the end's answer: 0 = installing (restarts after the backup)
//   'X' result(1)              stopped by the board (it timed out, or failed to write)
//   'R'                        restarting into it now
#include <stdint.h>
#include "../vesper/BoardInfo.h"

#define VUP_SERVICE_UUID "7b3c0001-5e1a-4f3b-9c2d-56e59e5f7a10"
#define VUP_CTRL_UUID    "7b3c0002-5e1a-4f3b-9c2d-56e59e5f7a10"
#define VUP_DATA_UUID    "7b3c0003-5e1a-4f3b-9c2d-56e59e5f7a10"

enum TDeckUpdateState : uint8_t {
  TDU_IDLE,
  TDU_RECEIVING,   // an update coming in
  TDU_INSTALLED,   // checked and set to start next: the backup, then the restart (UITask)
};
TDeckUpdateState tdeckUpdateState();
uint8_t tdeckUpdatePercent();
const char* tdeckUpdateVersion();      // the one coming in
const char* tdeckUpdateVariant();      // this build's: "pm" or "arduino" (vesper info's ota=)
vesper::BoardInfo tdeckBoardInfo();    // what it says it is ("info" over Wi-Fi, vesper info's id=)
void tdeckUpdateRestarting();          // UITask: just before the restart (tells the app)
