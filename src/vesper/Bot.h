#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): the bot (its own page;
// Settings > Bot). It replies to messages sent with 1-byte path hashes, asking the sender to switch
// to 2-byte. Off by default.
//
// A flood packet's path_len carries the hash size its sender chose, and repeaters keep it, so on a
// received flood message it is the sender's setting. Direct-routed packets follow a stored path
// instead, so they are skipped.
//
// Etiquette (Settings > Bot): each sender gets the reminder at most once in the Repeat time (a RAM
// table, cleared at boot), one reply in the Gap time overall and Daily max in 24 h (channel sender
// names can be made up, so the per-sender table alone can't stop a flood of replies), and messages
// that look like auto-replies are never answered (two bots can't ping-pong).
//
// Here: whether a message gets a reply, the reply waiting to go, its text, and what's kept and
// logged once it went. The board finds the contacts, sends (only when due() says so), follows the
// channel reply's repeats (HeardRepeats), plays the sound and writes the event log.

#include <stddef.h>
#include <stdint.h>

#include "UiPrefs.h"

namespace vesper {

constexpr uint32_t BOT_DAY_MS = 24UL * 60 * 60 * 1000;  // the daily count runs over 24 h
constexpr uint32_t BOT_REPLY_DELAY_MS = 3000;           // let the incoming flood and its ACK clear first
constexpr int BOT_KEY_SIZE = 32;                         // a contact's public key (MeshCore's PUB_KEY_SIZE)
constexpr int BOT_SEEN = 16;                             // senders remembered (the least recent goes)

// Settings > Bot > Limits: replies a day in all, how soon one sender can get another, the least
// time between any two replies (indexes: SF32UIPrefs bot_max, bot_repeat, bot_gap)
constexpr uint8_t BOT_MAX_DAY[] = {5, 10, 20, 50};
constexpr uint8_t BOT_REPEAT_H[] = {12, 24, 168};
constexpr uint8_t BOT_GAP_MIN[] = {1, 5, 15};

// what goes out (the channel's starts with "@[name] ")
constexpr char BOT_DM_TEXT[] =
  "Auto-reply: your node sends 1-byte path hashes. Please switch to 2-byte "
  "(path hash mode in your settings; update firmware if it isn't there).";
constexpr char BOT_CHAN_TEXT[] =
  "auto-reply: you're on 1-byte path hashes, please switch to 2-byte.";

struct BotReply {          // the reply waiting to go (the channel's own key: the board keeps it)
  bool pending;
  bool in_channel;         // in the channel (else a DM, to pub_key)
  uint32_t due;
  uint8_t pub_key[BOT_KEY_SIZE];
  char name[32];
  char chan_name[24];
};

class Bot {
public:
  // a contact named exactly that: its public key into key (false: none)
  typedef bool (*ContactByNameFn)(const char* name, uint8_t key[BOT_KEY_SIZE]);

  // A message received (the board's bot switch on, a packet): true if a reply is now waiting.
  // flood / hash_size: the packet's. A DM: from_key and from_name (its sender); a channel
  // message: from_key null, chan_name its channel's name (null: no channel), text
  // "<sender>: <message>". sos_chan: the channel is the one Settings > SOS sends to. Never a
  // reply in an emergency: a channel named "...emergency...", the SOS channel, an SOS ("SOS" at
  // the start, "SOS!" anywhere) or a message that says "emergency".
  bool check(bool flood, int hash_size, const uint8_t* from_key, const char* from_name,
             const char* chan_name, const char* text, uint32_t now_ms, const SF32UIPrefs& ui,
             ContactByNameFn by_name, bool sos_chan = false);

  // The waiting reply's time came: true if the board sends it now (it's taken either way; on:
  // the bot still on, low power mode off). Then sent() with the outcome.
  bool due(uint32_t now_ms, bool on);
  const BotReply& reply() const { return _reply; }
  static void channelText(char* out, size_t n, const char* name);  // the channel reply's text

  // The reply went (ok) or not: counted. True if the board logs line now; a channel reply
  // that went is logged once its repeats are known (echoResult).
  bool sent(bool ok, uint32_t now_ms, char* line, size_t n);

  // The channel reply's repeats, while logPending(): have, heard and tries from HeardRepeats'
  // takeResult (read only when have). LISTENING: nothing yet; else log line (NOT_FOLLOWED: the
  // board also clears the tag, so it doesn't land on the user's next message).
  enum Echo { LISTENING, NOT_FOLLOWED, HEARD };
  bool logPending() const { return _log_pending; }
  Echo echoResult(bool have, uint8_t heard, uint8_t tries, uint32_t now_ms, char* line, size_t n);

  // the Bot page
  uint16_t count() const { return _count; }  // replies sent since boot
  const char* lastName() const { return _last; }  // who got the last one
  int16_t lastHeard() const { return _last_heard; }  // its repeats heard: -1 still listening, -2 not known (a DM)

  static uint32_t key(const uint8_t* data, int len);  // a sender's (FNV-1a; never 0)
  static bool looksAutomatic(const char* text);       // "Auto-reply" / "auto-reply" in it, not at the start
  // "<head><name> in <channel>" for the event log, which keeps 47 characters of a line: the
  // sender's name is shortened (not mid-character) so the channel still shows
  static void logLine(char* out, size_t n, const char* head, const char* name, const char* chan);

  struct Seen { uint32_t key; uint32_t at; };
  const Seen* seen() const { return _seen; }  // (the tests)
  uint32_t lastSent() const { return _last_sent; }
  uint32_t dayStart() const { return _day_start; }  // 0: no reply yet in this 24 h
  uint8_t dayCount() const { return _day_n; }
  const char* logChannel() const { return _log_chan; }

private:
  BotReply _reply = {};
  Seen _seen[BOT_SEEN] = {};
  uint32_t _last_sent = 0;
  uint32_t _day_start = 0;  // the 24 h the daily reply cap counts in (0: none yet)
  uint8_t _day_n = 0;
  uint16_t _count = 0;
  char _last[32] = "";
  int16_t _last_heard = -2;
  bool _log_pending = false;  // the channel reply's log entry waits for its repeats
  char _log_chan[24] = "";
};

}  // namespace vesper
