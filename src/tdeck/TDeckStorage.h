// The T-Deck's data partition: moved from SPIFFS to LittleFS once (TDeckStorage.cpp).
#pragma once
#include <stddef.h>

struct TDeckStorageResult {
  bool moved;     // the files were moved over just now
  bool fresh;     // a new, empty LittleFS (new or factory-reset node)
  int files;
  size_t bytes;
  unsigned long ms;
};
typedef void (*TDeckStorageNote)(const char* title, const char* line);  // shown on the screen

// First thing at start-up, before MeshCore: LittleFS mounted afterwards, or it never returns
// (see TDeckStorage.cpp). on_usb: the move waits for USB power.
TDeckStorageResult tdeckStorageBegin(bool (*on_usb)(), TDeckStorageNote note);
