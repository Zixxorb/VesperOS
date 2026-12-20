#pragma once
// Vesper's logic, apart from the screens (src/vesper/, see its README): the message history's
// messages coming and going (the store: MessageStore). What's kept: what this board received,
// what the T-Deck sent, and what the phone app sent through the board (its link watched: the
// phone's frames below; never sent again by the board).
//
// A DM waits for its ack: the expected ack of every attempt is kept (a late one for an earlier
// attempt still counts). The T-Deck tries again as the phone app does (the same timestamp, the
// attempt number up; the last one flooded) until MSG_RETRIES, then "no reply". A DM the phone
// sent is only watched: the app does its own retries. A channel message of ours waits for its
// repeats heard (the board's HeardRepeats). The board does the sends, the contacts and the
// channels, the repeats and the clock (MessageWaitsHost).

#include <stddef.h>
#include <stdint.h>

#include "MessageStore.h"

namespace vesper {

constexpr int MSG_TEXT_MAX = 160;          // MeshCore's MAX_TEXT_LEN: a message's text at most
constexpr int DM_WAITS = 6;                // DMs waiting for their ack at once
constexpr uint32_t PHONE_GRACE_MS = 30000;  // a phone's DM waits this much longer (the app's retry)

struct PendingDM {
  bool used;
  int8_t ci;
  int16_t recno;
  uint32_t ts;
  uint8_t attempt;
  bool phone;                  // sent by the phone app: it does its own retries (here: only watched)
  uint32_t acks[4];            // every attempt's (by attempt, the phone's beyond 3 wrapping)
  uint32_t due;                // the current attempt's timeout (millis)
};

// The phone app's frames (MeshCore's companion protocol), as the board watches them:
// CMD_SEND_TXT_MSG [2] type attempt ts(4) key(6) text, CMD_SEND_CHANNEL_TXT_MSG [3] type channel
// ts(4) text (type 0: plain text, not a repeater's admin commands)
struct PhoneSend {
  bool dm;
  uint8_t idx;                 // dm: the attempt; else: the channel
  uint32_t ts;
  const uint8_t* key;          // dm: the contact's public key's start (6)
  const uint8_t* text;         // not ended
  int n;                       // its length, cut to MSG_TEXT_MAX
};
bool parsePhoneSend(const uint8_t* f, size_t len, PhoneSend& s);  // false: neither
// MeshCore's reply, written straight after: RESP_CODE_SENT [6] flood ack(4) timeout(4), or
// RESP_CODE_ERR [1]
enum PhoneReply : uint8_t { REPLY_OTHER = 0, REPLY_SENT, REPLY_ERR };
PhoneReply parsePhoneReply(const uint8_t* f, size_t len, uint32_t& ack, uint32_t& est);

// The board's side
class MessageWaitsHost {
public:
  virtual uint32_t nowMs() = 0;  // the board's millis() (read after a file's opened, where it was)
  // A DM to the conversation's contact: found (false: none; a board that doesn't send: false,
  // nothing looked up), then attempt p.attempt sent to it (MessageWaits::attemptSent; false: it
  // didn't go). Only after dmContact said true.
  virtual bool dmContact(int ci) = 0;
  virtual bool dmSend(PendingDM& p, const char* text) = 0;
  virtual const char* contactName(const uint8_t* key6) = 0;  // a contact by its key's start (nullptr: none)
  virtual const char* channel(uint8_t idx, uint8_t key[6]) = 0;  // a named channel: its name and key (nullptr: none)
  virtual void echoFollow() = 0;   // the next channel message sent: its repeats counted
  virtual void echoCancel() = 0;   // ... not after all (it didn't go)
  virtual bool echoResult(uint8_t& heard) = 0;  // the followed message's repeats, once known
};

class MessageWaits {
public:
  constexpr MessageWaits(MessageStore* store, MessageWaitsHost* host) : _st(store), _h(host) {}

  // every append goes here: after a trim, the waits' record numbers follow
  int append(int ci, const ConvRec& r);
  // a message received for a conversation: kept
  void received(int ci, uint32_t now, const char* sender, const char* text);
  // a message of ours, being sent (ts: the clock's unique time)
  static ConvRec sending(uint32_t ts, const char* text);
  // our channel message, sent or not (ok): kept, and its repeats counted; its record's number
  int channelSent(int ci, ConvRec& r, bool ok);
  // our DM: kept, a wait for its ack (the six are full: the one due soonest gives up), its
  // first attempt sent through the board; false if it didn't go (r's status: sent / not sent)
  bool sendDirect(int ci, ConvRec& r);
  // which attempt is flooded (the board resets the path first): the last
  static bool flooded(uint8_t attempt) { return attempt == MSG_RETRIES - 1; }
  // an attempt sent (the board's dmSend): its ack expected, and when it gives up
  static void attemptSent(PendingDM& p, uint32_t ack, uint32_t est_timeout, uint32_t now_ms);
  // an ack: its DM delivered; false: none of ours (ci: its conversation)
  bool ack(uint32_t ack_crc, int& ci);
  // the main loop: DMs due tried again or "no reply", the channel message's repeats; the
  // conversations changed (bit ci)
  uint64_t loop(uint32_t now_ms);
  // a frame on the phone's link (from_phone: the app's; else the reply MeshCore wrote): a
  // message the phone sent, kept and watched; the conversation changed, or -1
  int phoneFrame(const uint8_t* f, size_t len, bool from_phone);

  const PendingDM& pending(int i) const { return _p[i]; }
  int echoConv() const { return _echo_ci; }
  int echoRec() const { return _echo_recno; }

  struct Phone { bool waiting; int8_t pend; int8_t ci; int16_t recno; bool chan; };  // the phone's last send
  const Phone& phone() const { return _phone; }

private:
  MessageStore* _st;
  MessageWaitsHost* _h;
  PendingDM _p[DM_WAITS] = {};
  int _echo_ci = -1, _echo_recno = -1;  // the channel message whose repeats are being counted
  Phone _phone = {};
  void sync();
  PendingDM* slot();
  void shift(int ci, int drop);
  int phoneRec(int ci, uint32_t ts);
};

}  // namespace vesper
