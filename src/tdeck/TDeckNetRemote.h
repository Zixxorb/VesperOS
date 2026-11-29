// Remote access over Wi-Fi (T-Deck, normal firmware; the user's choice 2026-11-28): reach the
// T-Deck from a PC on the same network when USB isn't available. Locked down:
// - off unless switched on (Settings > Wi-Fi > Remote access), never on at start-up;
// - a new random key each time it's switched on, shown on the T-Deck's screen only;
// - the key never crosses the network: a challenge-response (HMAC-SHA256) proves it, and the
//   session is encrypted and authenticated (ChaCha20-Poly1305), its key from a one-time
//   X25519 exchange, so a recorded session stays unreadable even if the key is later guessed;
// - 5 wrong keys: off; off by itself after 1 hour unused; a dot on the screen while it's on;
// - never the identity (/identity: the private key) nor the Wi-Fi passwords (/sf32_wifi);
// - firmware updates over it refuse a debug build, and keep the old firmware until the new one
//   is complete and checked (two program slots).
// The PC side: tdeck/wremote.py.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace tdeck_remote {

const uint16_t PORT = 7337;

void setOn(bool on);
bool on();
bool clientConnected();
const char* key();                  // "ABCD-EFGH-JKLM" while on
uint32_t minutesLeft();             // before it turns itself off
void loop();                        // main loop: connections, commands
// a requested data-file path in plain form, false if refused (the identity, the Wi-Fi passwords)
bool safePath(const char* in, char* out, size_t n);

}  // namespace tdeck_remote
