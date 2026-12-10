// Force-included (-include) into every T-Deck C++ file, like the SF32's sf32_platform.h: the
// filesystem the shared SF32 code calls InternalFS (the T-Deck's data partition: LittleFS since
// 2026-11-29, moved over from SPIFFS at start-up by TDeckStorage.cpp).
#pragma once
#if defined(__cplusplus) && __has_include(<SPIFFS.h>) && __has_include(<LittleFS.h>)  // (libraries that can't see them: not needed)
#include <Arduino.h>
#include <FS.h>
#include <SPIFFS.h>
#include <LittleFS.h>
#define InternalFS LittleFS
#ifdef VESPER_FS_REDIRECT  // project sources only (vesper_post.py), never the libraries themselves
// MeshCore's ESP32 start-up mounts "SPIFFS" itself (SPIFFS.begin(true): formatting on failure),
// and our older code names it too: all of it means the data partition, now LittleFS.
#define SPIFFS LittleFS
#endif
#endif

// MeshCore's companion object (MyMesh the_mesh, ~97 KB: 350 contacts, the phone's offline queue)
// in PSRAM, not the internal RAM that Wi-Fi and Bluetooth need (it was half of all the fixed
// internal RAM, 2026-12-01). The linker here can't place static data in PSRAM, so it's made
// there at start-up (vesper.py builds MeshCore's main.cpp with that one line changed) and this
// turns every use, MeshCore's "extern MyMesh the_mesh;" included, into the pointer.
#if defined(__cplusplus) && defined(VESPER_TDECK) && !defined(VESPER_SERVER)  // (the repeater and room server: MeshCore's own)
#define the_mesh (*the_mesh_p)
#endif
