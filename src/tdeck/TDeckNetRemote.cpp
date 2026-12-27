// Remote access over Wi-Fi (see TDeckNetRemote.h). The protocol, for tdeck/wremote.py:
//
//   T-Deck -> PC   "VSPR2" + 16 random bytes (sn) + a one-time X25519 public key (sp, 32)
//   PC -> T-Deck   16 random bytes (cn) + its one-time X25519 public key (cp, 32)
//                  + HMAC-SHA256(key, "auth" + sn + cn + sp + cp)
//   then both use the session key HMAC-SHA256(key, "sess" + sn + cn + X25519 shared secret)
//   and send frames: 2-byte length (little endian) + ChaCha20-Poly1305(data) + 16-byte tag;
//   nonce = direction byte (0 PC -> T-Deck, 1 back), 3 zero bytes, 8-byte frame counter (LE).
//   key = the 12 characters shown on the T-Deck (no dashes, capitals): ~59 bits. The one-time
//   keys mean a recorded session can't be read later, even by someone who works out the key.
//
// Any board: a client asks "info" first (src/vesper/BoardInfo.h) and goes by the answer. Firmware
// from before it (2026-12-26) says "ERR unknown": "OK Vesper T-Deck" at the login is then a T-Deck.
//
// Commands (one per frame, text), answers in frames:
//   info                 what this board is and the updates it takes: "INFO 1", a line each
//   shot                 "SHOT w h n" (+ " off": screen off), the shown frame (RGB565 LE) in frames, "END"
//   wake [hard]          the screen on, as a key press ("hard": the panel set up again too): "WAKE ..."
//   rt HEX               a touch (SF32TouchInput's remote touch codes), queued: "OK"
//   key HEX              a key (KEY_ENTER, KEY_UP, ... as the trackball/keyboard give): "OK"
//   type TEXT            characters into an open text field: "OK"
//   ls                   the data files "name size" lines, "END"
//   ls data              the same without /bl/ (each contact's last advert, a file each: hundreds of
//                        them, over a minute to list, and they come back as nodes are heard)
//   cat PATH             a data file: "CAT n", its bytes in frames, "END" (never /identity*, /sf32_wifi)
//   sdls PATH, sdcat PATH  the same for the microSD card
//   ota SIZE SHA256HEX   then SIZE bytes in frames: written to the other program slot, checked
//                        (SHA-256, not a debug build), then it restarts into it: "OK"/"ERR ..."
//   reboot, bye
//   recovery             restarts into the recovery screen (TDeckRecovery.h; back by itself in 2 minutes)
#include "VesperConsole.h"  // (console text: paused on the T-Deck while a PC app is linked)
#include "TDeckNetRemote.h"
#include "TDeckRecovery.h"
#include "MyMesh.h"  // (the_mesh: contact changes saved before a restart)
void tdeckBootNote(const char* state);  // TDeckBoard.cpp (why the next start happened)
#include <Arduino.h>
#include <WiFi.h>
#include <SPIFFS.h>
#include <SD.h>
#include <Update.h>
#include <SHA256.h>
#include <ChaChaPoly.h>
#include <Curve25519.h>
#include "compat/rtthread.h"  // (LCD_HOR_RES_MAX, LCD_VER_RES_MAX)
#include "TDeckWifi.h"
#include "TDeckUpdate.h"
#include "TDeckKeys.h"
#include "SF32SDCard.h"
#include "target.h"

extern "C" uint16_t* volatile sf32_shown_fb;      // SF32Display.cpp: the frame on the panel
extern "C" volatile uint32_t sf32_remote_touch;  // SF32TouchInput.cpp: taken (zeroed) by the UI

#ifdef TDECK_WATCH
extern "C" volatile const char* g_where;  // (TDeckBoard.cpp's watcher)
extern "C" void tdeck_alive();            // a long job moving on: not a stuck main loop
#define ALIVE() tdeck_alive()
#else
#define ALIVE()
#endif

extern "C" void sf32_sd_routine(const char* text);  // ui_sdcard.inc: an event for the card's log only

namespace tdeck_remote {

#define IDLE_OFF_MS   (60UL * 60 * 1000)  // unused this long: off
#define AUTH_MS       5000UL              // a new connection proves the key this soon
#define OTA_STALL_MS  60000UL             // an update with nothing coming in this long: given up
#define MAX_FAILS     5
#define FRAME_MAX     4096
#define KEY_CHARS     "ABCDEFGHJKMNPQRSTUVWXYZ23456789"  // (no 0/O, 1/I/L)

static WiFiServer s_server(PORT);
static WiFiClient s_client;
static bool s_on = false, s_listening = false, s_authed = false;
#define KEY_LEN 12
static char s_key[16] = "";       // "ABCD-EFGH-JKLM"
static uint8_t s_kb[KEY_LEN];     // the key's characters
static uint8_t s_sn[16], s_sk[32];
static uint8_t s_ep_priv[32], s_ep_pub[32];  // this connection's one-time X25519 key
static uint64_t s_rx_ctr = 0, s_tx_ctr = 0;
static unsigned long s_last_use = 0, s_accepted_at = 0;
static uint8_t s_fails = 0;
static uint8_t* s_rx = nullptr;   // a frame coming in (2 + FRAME_MAX + 16)
static uint8_t* s_buf = nullptr;  // a frame's data / an answer (FRAME_MAX + 16)
static uint8_t* s_chunk = nullptr; // a file's piece / the update's look-back window (64 + FRAME_MAX)
// (all three malloc'd: over 256 bytes, so in PSRAM, not the internal RAM Wi-Fi needs)
static size_t s_rx_n = 0;
static uint32_t s_touch_q[32];
static uint8_t s_touch_head = 0, s_touch_n = 0;
// a firmware update in progress
static struct { bool on; unsigned long at; uint32_t left, size; uint8_t sha[32]; SHA256 hash; char tail[32]; bool debug; } s_ota;

bool on() { return s_on; }
bool clientConnected() { return s_on && s_authed && s_client.connected(); }
const char* key() { return s_on ? s_key : ""; }
uint32_t minutesLeft() {
  if (!s_on) return 0;
  unsigned long used = millis() - s_last_use;
  return used >= IDLE_OFF_MS ? 0 : (IDLE_OFF_MS - used) / 60000 + 1;
}

static void dropClient() {
#ifdef TDECK_WATCH
  g_where = "remote: dropping";
#endif
#ifdef TDECK_SHOT
  VCON_PRINTF("wremote: client dropped (authed %d)\n", (int)s_authed);
#endif
  if (s_ota.on) { Update.abort(); s_ota.on = false; }
  s_client.stop();
  s_authed = false;
  s_rx_n = 0;
}

// A client that has gone leaves its session (an update half in: the next client's commands would be
// taken for its image). WiFiClient's bool is connected(), so "is there one" can't be asked of it.
static void dropGone() {
  if (s_authed || s_ota.on || s_rx_n) dropClient();
}

void setOn(bool on) {
  if (on == s_on) return;
  s_on = on;
  if (on) {
    if (!s_rx) s_rx = (uint8_t*)malloc(2 + FRAME_MAX + 16);
    if (!s_buf) s_buf = (uint8_t*)malloc(FRAME_MAX + 16);
    if (!s_chunk) s_chunk = (uint8_t*)malloc(64 + FRAME_MAX);
    if (!s_rx || !s_buf || !s_chunk) { s_on = false; return; }
#ifdef TDECK_SHOT
    VCON_PRINTF("HEAPLOG remote buffers at %p %p %p (0x3FC8..0x3FCF: internal)\n", s_rx, s_buf, s_chunk);
#endif
    for (int i = 0; i < KEY_LEN; i++) s_kb[i] = KEY_CHARS[esp_random() % (sizeof(KEY_CHARS) - 1)];
    snprintf(s_key, sizeof(s_key), "%.4s-%.4s-%.4s", (const char*)s_kb, (const char*)s_kb + 4, (const char*)s_kb + 8);
    s_fails = 0;
    s_last_use = millis();
    tdeck_wifi::hold(true);
    board.logEvent("Remote access on");
  } else {
    dropClient();
    if (s_listening) { s_server.end(); s_listening = false; }
    tdeck_wifi::hold(false);
    memset(s_kb, 0, sizeof(s_kb));
    s_key[0] = 0;
    board.logEvent("Remote access off");
  }
}

// ---- frames ----
static void nonce(uint8_t iv[12], uint8_t dir, uint64_t ctr) {
  memset(iv, 0, 12);
  iv[0] = dir;
  memcpy(iv + 4, &ctr, 8);
}
// all of it, or false: on a slow link the socket takes part of a write (a 4 KB frame: seen
// 2026-11-30, every screenshot and file over ~4 KB timing out), and a short write left the two
// ends out of step for good. The rest is tried until it goes, or 5 s without progress.
static bool writeAll(const uint8_t* p, size_t n) {
  unsigned long last = millis();
  while (n) {
    size_t w = s_client.write(p, n);
    if (w > 0) { p += w; n -= w; last = millis(); continue; }
    if (!s_client.connected() || millis() - last > 3000) {
      s_client.stop();  // (stuck: the session ends here, not after every line still to send)
      return false;
    }
    delay(2);
  }
  return true;
}

static bool sendFrame(const void* data, size_t n) {
  if (n > FRAME_MAX || !s_client.connected()) return false;
  ALIVE();  // (2026-12-08: "ls" of 374 files held the loop over a minute: the freeze detector fired)
  uint8_t iv[12];
  nonce(iv, 1, s_tx_ctr++);
  ChaChaPoly c;
  c.setKey(s_sk, 32);
  c.setIV(iv, 12);
  c.encrypt(s_buf, (const uint8_t*)data, n);
  c.computeTag(s_buf + n, 16);
  c.clear();
  uint8_t len[2] = {(uint8_t)((n + 16) & 0xFF), (uint8_t)((n + 16) >> 8)};
#ifdef TDECK_SHOT
  unsigned long t0 = millis();
  bool ok = writeAll(len, 2) && writeAll(s_buf, n + 16);
  if (n > 200 || !ok) VCON_PRINTF("wremote: frame %u bytes %s in %lu ms\n", (unsigned)n, ok ? "sent" : "FAILED", millis() - t0);
  return ok;
#else
  return writeAll(len, 2) && writeAll(s_buf, n + 16);
#endif
}
static bool sendText(const char* s) { return sendFrame(s, strlen(s)); }
static void sendFile(File& f, const char* head) {
  char h[32];
  snprintf(h, sizeof(h), "%s %d", head, f ? (int)f.size() : -1);
  sendText(h);
  while (f && f.available()) {
    int n = f.read(s_chunk, FRAME_MAX);
    if (n <= 0 || !sendFrame(s_chunk, n)) break;
  }
  sendText("END");
}

// A requested path in its plain form ("/a/b"), or false if it's refused: never the private key
// (/identity...) or the Wi-Fi passwords (/sf32_wifi). LittleFS (since 2026-11-29) resolves
// "//", "/./" and "a/.." itself, so the check is on the plain form: compared as written,
// "//identity/_main.id" or "/./sf32_wifi" got through. ".." and control characters: refused.
bool safePath(const char* in, char* out, size_t n) {
  if (!in || in[0] != '/' || n < 2) return false;
  size_t o = 0;
  out[0] = 0;
  const char* p = in;
  while (*p) {
    while (*p == '/') p++;
    const char* e = p;
    while (*e && *e != '/') {
      if ((unsigned char)*e < 0x20 || *e == '\\') return false;
      e++;
    }
    size_t len = e - p;
    if (len == 0) break;
    if (len == 1 && p[0] == '.') { p = e; continue; }
    if (len == 2 && p[0] == '.' && p[1] == '.') return false;
    if (o + 1 + len + 1 > n) return false;
    out[o++] = '/';
    memcpy(out + o, p, len);
    o += len;
    out[o] = 0;
    p = e;
  }
  if (o == 0) { out[0] = '/'; out[1] = 0; return true; }
  if (strncasecmp(out, "/identity", 9) == 0 && (out[9] == 0 || out[9] == '/')) return false;
  if (strcasecmp(out, "/sf32_wifi") == 0) return false;
  return true;
}

// ---- a firmware update ----
static void otaData(const uint8_t* d, size_t n) {
  ALIVE();
  s_ota.at = millis();
  if (n > s_ota.left) n = s_ota.left;
  if (Update.write((uint8_t*)d, n) != n) { Update.abort(); s_ota.on = false; sendText("ERR write"); return; }
  s_ota.hash.update(d, n);
  // a debug build carries this mark (TDeckRemote.cpp): look across frame edges too. (Made at
  // run time, so this firmware doesn't carry it itself.)
  char mark[32];
  strcpy(mark, "VESPER-DEBUG");
  strcat(mark, "-BUILD-MARK");
  size_t ml = strlen(mark), tl = strlen(s_ota.tail);
  uint8_t* win = s_chunk;
  memcpy(win, s_ota.tail, tl);
  memcpy(win + tl, d, n);
  if (!s_ota.debug && memmem(win, tl + n, mark, ml)) s_ota.debug = true;
  size_t keep = tl + n < ml - 1 ? tl + n : ml - 1;
  memcpy(s_ota.tail, win + tl + n - keep, keep);
  s_ota.tail[keep] = 0;  // (the image may hold 0 bytes: the tail is only for the mark's letters)
  for (size_t i = 0; i < keep; i++) if (!s_ota.tail[i]) s_ota.tail[i] = 1;
  s_ota.left -= n;
  if (s_ota.left) return;
  uint8_t got[32];
  s_ota.hash.finalize(got, 32);
  s_ota.on = false;
  if (s_ota.debug) { Update.abort(); sendText("ERR a debug build: not over Wi-Fi"); return; }
  if (memcmp(got, s_ota.sha, 32) != 0) { Update.abort(); sendText("ERR checksum"); return; }
  if (!Update.end(true)) { sendText("ERR not accepted"); return; }
  board.logEvent("Firmware updated over Wi-Fi");
  sendText("OK restarting");
  s_client.flush();
  delay(300);
  the_mesh.vesperFlushContacts();  // (contact refreshes not saved yet)
  tdeckBootNote("update");
  ESP.restart();
}

static bool hexBytes(const char* hex, uint8_t* out, size_t n) {
  for (size_t i = 0; i < n; i++) {
    unsigned v;
    if (sscanf(hex + 2 * i, "%2x", &v) != 1) return false;
    out[i] = (uint8_t)v;
  }
  return true;
}

// ---- commands ----
static void lsDir(const char* path, bool adverts) {  // "ls": every file, in every folder (names and sizes)
  File d = SPIFFS.open(path);
  if (!d || !d.isDirectory()) return;
  char l[96];
  for (File f = d.openNextFile(); f; f = d.openNextFile()) {
    if (f.isDirectory()) { char sub[64]; strncpy(sub, f.path(), sizeof(sub) - 1); sub[sizeof(sub) - 1] = 0; f.close(); if (adverts || strcmp(sub, "/bl") != 0) lsDir(sub, adverts); continue; }
    snprintf(l, sizeof(l), "%s %u", f.path(), (unsigned)f.size());
    sendText(l);
  }
}

extern "C" volatile uint8_t vesper_wake_req;  // UITask.cpp: "wake" (1) / "wake hard" (2)

static void command(const char* in) {
  char line[256];  // (a copy: answers reuse the frame buffer)
  snprintf(line, sizeof(line), "%s", in);
  s_last_use = millis();
  if (strcmp(line, "info") == 0) {
    char b[200];
    sendText(vesper::boardInfoText(tdeckBoardInfo(), b, sizeof(b)) ? b : "ERR info");
  } else if (strcmp(line, "shot") == 0) {
    char h[40];
    size_t n = (size_t)LCD_HOR_RES_MAX * LCD_VER_RES_MAX * 2;
    snprintf(h, sizeof(h), "SHOT %d %d %u%s", LCD_HOR_RES_MAX, LCD_VER_RES_MAX, (unsigned)n,
             display.isOn() ? "" : " off");  // (" off": the screen is off: the last frame shown)
    sendText(h);
    const uint8_t* p = (const uint8_t*)sf32_shown_fb;
    for (size_t off = 0; p && off < n; off += FRAME_MAX)
      if (!sendFrame(p + off, n - off < FRAME_MAX ? n - off : FRAME_MAX)) return;
    sendText("END");
  } else if (strcmp(line, "clock") == 0) {  // the time to the microsecond (tdeck/clockcheck.py)
    char c[200];
    tdeck_clock_line(c, sizeof(c));
    sendText(c);
  } else if (strcmp(line, "wake") == 0 || strcmp(line, "wake hard") == 0) {  // the screen on (UITask.cpp)
    char h[48];
    snprintf(h, sizeof(h), "WAKE screen was %s%s", display.isOn() ? "on" : "off", line[4] ? ", panel set up again" : "");
    sendText(h);
    vesper_wake_req = line[4] ? 2 : 1;
  } else if (strncmp(line, "rt ", 3) == 0) {
    if (s_touch_n < 32) s_touch_q[(s_touch_head + s_touch_n++) % 32] = strtoul(line + 3, NULL, 16);
    sendText("OK");
  } else if (strncmp(line, "key ", 4) == 0) {
    tdeckKeysInject((char)strtoul(line + 4, NULL, 16));
    sendText("OK");
  } else if (strncmp(line, "type ", 5) == 0) {
    for (const char* c = line + 5; *c; c++) tdeckKeysInjectChar(*c);
    sendText("OK");
  } else if (strcmp(line, "ls") == 0 || strcmp(line, "ls data") == 0) {
    lsDir("/", line[2] == 0);  // (LittleFS has real folders: each one listed in turn)
    sendText("END");
  } else if (strncmp(line, "cat /", 5) == 0) {
    char path[96];
    if (!safePath(line + 4, path, sizeof(path))) { sendText("ERR refused"); return; }
    File f = SPIFFS.open(path, "r");
    sendFile(f, "CAT");
  } else if (strncmp(line, "sdls /", 6) == 0) {
    File d = sdcard::mounted() ? SD.open(line + 5) : File();
    char l[96];
    if (d && d.isDirectory())
      for (File e = d.openNextFile(); e; e = d.openNextFile()) {
        snprintf(l, sizeof(l), "%s%s %u", e.name(), e.isDirectory() ? "/" : "", (unsigned)e.size());
        sendText(l);
      }
    sendText("END");
  } else if (strncmp(line, "sdcat /", 7) == 0) {
    File f = sdcard::mounted() ? SD.open(line + 6, FILE_READ) : File();
    sendFile(f, "SDCAT");
  } else if (strncmp(line, "ota ", 4) == 0) {
    unsigned long size = strtoul(line + 4, NULL, 10);
    const char* hex = strchr(line + 4, ' ');
    if (!size || !hex || !hexBytes(hex + 1, s_ota.sha, 32)) { sendText("ERR ota SIZE SHA256"); return; }
    if (!Update.begin(size, U_FLASH)) { sendText("ERR no room"); return; }
    s_ota.on = true;
    s_ota.at = millis();
    s_ota.left = s_ota.size = size;
    s_ota.hash.reset();
    s_ota.tail[0] = 0;
    s_ota.debug = false;
    board.logEvent("Firmware update over Wi-Fi: receiving");
    sendText("OK send");
  } else if (strcmp(line, "reboot") == 0 || strcmp(line, "recovery") == 0) {
    if (line[2] == 'c' && !tdeckRecoveryAsk()) { sendText("ERR not saved"); return; }
    sendText("OK");
    s_client.flush();
    delay(200);
    the_mesh.vesperFlushContacts();  // (contact refreshes not saved yet)
    tdeckBootNote("reboot");
    ESP.restart();
  } else if (strcmp(line, "bye") == 0) {
    sendText("OK");
    dropClient();
  } else {
    sendText("ERR unknown");
  }
}

// a whole frame from the PC (s_rx: its length and the sealed data)
static void frameIn(size_t n) {
  if (n < 16) { dropClient(); return; }
  uint8_t iv[12];
  nonce(iv, 0, s_rx_ctr++);
  ChaChaPoly c;
  c.setKey(s_sk, 32);
  c.setIV(iv, 12);
  c.decrypt(s_buf, s_rx + 2, n - 16);
  bool ok = c.checkTag(s_rx + 2 + n - 16, 16);
  c.clear();
  if (!ok) { board.logEvent("Remote access: a bad frame, dropped"); dropClient(); return; }
  if (s_ota.on) { otaData(s_buf, n - 16); return; }
  s_buf[n - 16] = 0;
  command((char*)s_buf);
}

static void hmac(const uint8_t* msg, size_t n, uint8_t out[32]) {
  SHA256 h;
  h.resetHMAC(s_kb, KEY_LEN);
  h.update(msg, n);
  h.finalizeHMAC(s_kb, KEY_LEN, out, 32);
}

// the PC's answer to the challenge (AUTH_IN bytes in s_rx: cn, cp, mac)
#define AUTH_IN (16 + 32 + 32)
static void authIn() {
  uint8_t msg[4 + 16 + 16 + 32 + 32], mac[32];
  memcpy(msg, "auth", 4);
  memcpy(msg + 4, s_sn, 16);
  memcpy(msg + 20, s_rx, 16);          // cn
  memcpy(msg + 36, s_ep_pub, 32);      // sp
  memcpy(msg + 68, s_rx + 16, 32);     // cp
  hmac(msg, sizeof(msg), mac);
  uint8_t diff = 0;
  for (int i = 0; i < 32; i++) diff |= mac[i] ^ s_rx[48 + i];
  if (diff) {
    s_fails++;
    char extra[24];
    snprintf(extra, sizeof(extra), "%d of %d", s_fails, MAX_FAILS);
    board.logEvent("Remote access: wrong key", extra);
    dropClient();
    if (s_fails >= MAX_FAILS) setOn(false);
    return;
  }
  // the session key: the shared secret of the two one-time keys, bound to the key and nonces
  uint8_t shared[32], peer[32];
  memcpy(peer, s_rx + 16, 32);
  bool good = Curve25519::eval(shared, s_ep_priv, peer);
  memset(s_ep_priv, 0, sizeof(s_ep_priv));
  uint8_t zero = 0;
  for (int i = 0; i < 32; i++) zero |= shared[i];
  if (!good || !zero) { dropClient(); return; }
  uint8_t sess[4 + 16 + 16 + 32];
  memcpy(sess, "sess", 4);
  memcpy(sess + 4, s_sn, 16);
  memcpy(sess + 20, s_rx, 16);
  memcpy(sess + 36, shared, 32);
  hmac(sess, sizeof(sess), s_sk);
  memset(shared, 0, sizeof(shared));
  memset(sess, 0, sizeof(sess));
  s_authed = true;
  s_rx_ctr = s_tx_ctr = 0;
  s_rx_n = 0;
  s_last_use = millis();
  char who[40];
  snprintf(who, sizeof(who), "%s", s_client.remoteIP().toString().c_str());
  {  // (routine: the SD card's log only, not the flash's 20 lines)
    char ev[64];
    snprintf(ev, sizeof(ev), "Remote access: connected (%s)", who);
    sf32_sd_routine(ev);
  }
  sendText("OK Vesper T-Deck");
}

#ifdef TDECK_WATCH
  #define CRUMB(x) g_where = x
#else
  #define CRUMB(x)
#endif
void loop() {
  if (!s_on) return;
  CRUMB("remote: start");
  unsigned long now = millis();
  if (now - s_last_use > IDLE_OFF_MS && !s_ota.on) { setOn(false); return; }
  // touches: one at a time, as the UI takes them
  if (s_touch_n && sf32_remote_touch == 0) {
    sf32_remote_touch = s_touch_q[s_touch_head];
    s_touch_head = (s_touch_head + 1) % 32;
    s_touch_n--;
  }
  if (!tdeck_wifi::connected()) {
    dropGone();
    if (s_listening) { s_server.end(); s_listening = false; }
    return;
  }
  if (!s_listening) {
    s_server.begin(); s_server.setNoDelay(true); s_listening = true;
#ifdef TDECK_SHOT
    VCON_PRINTLN("wremote: listening");
#endif
  }
  CRUMB("remote: connected?");
  if (!s_client || !s_client.connected()) {
    dropGone();
    CRUMB("remote: available");
    WiFiClient c = s_server.available();
    if (!c) return;
    s_client = c;
    s_client.setNoDelay(true);
    s_authed = false;
    s_rx_n = 0;
    s_accepted_at = now;
    for (int i = 0; i < 16; i++) s_sn[i] = (uint8_t)esp_random();
    for (int i = 0; i < 32; i++) s_ep_priv[i] = (uint8_t)esp_random();  // (RFC 7748 clamping:)
    s_ep_priv[0] &= 0xF8;
    s_ep_priv[31] = (s_ep_priv[31] & 0x7F) | 0x40;
    CRUMB("remote: x25519");
    Curve25519::eval(s_ep_pub, s_ep_priv, NULL);  // (NULL: the base point)
    CRUMB("remote: hello");
    uint8_t hello[5 + 16 + 32];
    memcpy(hello, "VSPR2", 5);
    memcpy(hello + 5, s_sn, 16);
    memcpy(hello + 21, s_ep_pub, 32);
    size_t hw = s_client.write(hello, sizeof(hello));
#ifdef TDECK_SHOT
    VCON_PRINTF("wremote: accepted, hello %u of %u bytes\n", (unsigned)hw, (unsigned)sizeof(hello));
#else
    (void)hw;
#endif
    return;
  }
  if (s_ota.on && now - s_ota.at > OTA_STALL_MS) {  // (the other end gone without a word)
    board.logEvent("Firmware update over Wi-Fi: stopped, nothing came in");
    dropClient();
    return;
  }
  CRUMB("remote: auth wait");
  if (!s_authed && now - s_accepted_at > AUTH_MS) { dropClient(); return; }
  CRUMB("remote: reading");
  // what's come in: the challenge answer, then frames
  for (int guard = 0; guard < 8 && s_client.available(); guard++) {
    size_t want = !s_authed ? AUTH_IN : s_rx_n < 2 ? 2 : 2 + (s_rx[0] | s_rx[1] << 8);
    if (s_authed && s_rx_n >= 2 && want > 2 + FRAME_MAX + 16) { dropClient(); return; }
    int got = s_client.read(s_rx + s_rx_n, want - s_rx_n);
    if (got <= 0) break;
    s_rx_n += got;
    if (s_rx_n < want) continue;
    if (!s_authed) { authIn(); continue; }
    if (want == 2) continue;  // (the length: now the frame)
    CRUMB("remote: command");
    frameIn(want - 2);
    s_rx_n = 0;
    if (!s_client.connected()) return;
  }
}

}  // namespace tdeck_remote
