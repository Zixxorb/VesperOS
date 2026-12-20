// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Bot: auto-reply to messages sent with 1-byte path hashes, asking the sender to switch to
// 2-byte. Its own page in the main pages (tap: on/off; swipe up: options). Off by default.
// Whether a message gets a reply, its limits (Settings > Bot) and what's logged are Vesper's
// logic (src/vesper/Bot, with its tests); here, the board's side: the packet, the contacts, the
// channel, sending the reply when it's due, following its repeats (ui_echo.inc), the sound and
// the event log. Replies are queued from the receive callbacks and sent from loop().

#include "../vesper/Bot.h"

static_assert(BOT_KEY_SIZE == PUB_KEY_SIZE, "the bot keeps a contact's whole public key");

static bool botContactByName(const char* name, uint8_t key[BOT_KEY_SIZE]) {  // exactly that name
  ContactInfo* c = the_mesh.searchContactsByPrefix(name);
  if (c == NULL || strcmp(c->name, name) != 0) return false;
  memcpy(key, c->id.pub_key, PUB_KEY_SIZE);
  return true;
}

void UITask::botCheck(mesh::Packet* pkt, const ContactInfo* from, const ChannelDetails* chan, const char* text, bool sos_chan) {
  if (!botOn() || pkt == NULL) return;
  if (_bot.check(pkt->isRouteFlood(), pkt->getPathHashSize(), from ? from->id.pub_key : NULL, from ? from->name : NULL,
                 chan ? chan->name : NULL, text, millis(), _ui_prefs, botContactByName, sos_chan))
    _bot_channel = _bot.reply().in_channel ? chan->channel : mesh::GroupChannel();
}

void UITask::botLoop() {
  if (!_bot.due(millis(), botOn())) return;
  const BotReply& r = _bot.reply();

  uint32_t ts = the_mesh.getRTCClock()->getCurrentTimeUnique();
  bool ok = false;
  if (r.in_channel) {
    char text[MAX_TEXT_LEN + 1];
    Bot::channelText(text, sizeof(text), r.name);
    echo_tracker.tagNext(ECHO_TAG_BOT);  // listen for a repeater passing it on (ui_echo.inc)
    ok = the_mesh.sendGroupMessage(ts, _bot_channel, the_mesh.getNodeName(), text, strlen(text));
  } else {
    ContactInfo* c = the_mesh.lookupContactByPubKey(r.pub_key, PUB_KEY_SIZE);
    if (c) {
      uint32_t expected_ack, est_timeout;
      ok = the_mesh.sendMessage(*c, ts, 0, BOT_DM_TEXT, expected_ack, est_timeout) != MSG_SEND_FAILED;
    }
  }
  if (ok) {  // remember it was nudged (its Starlit shows it; an upgrade later shows in today's finds)
    ContactInfo* c = the_mesh.lookupContactByPubKey(r.pub_key, PUB_KEY_SIZE);
    if (!c && r.in_channel) {  // a channel reply: by name, if it's a contact
      c = the_mesh.searchContactsByPrefix(r.name);
      if (c && strcmp(c->name, r.name) != 0) c = NULL;
    }
    if (c) hash_sizes.setNudged(c->id.pub_key);
  }
  char line[48];
  bool log = _bot.sent(ok, millis(), line, sizeof(line));
  if (ok) {
    eventSound(SF32Sound::CHIME_BOT);
    _next_refresh = 0;  // the Bot page shows it
  } else {
    if (r.in_channel) echo_tracker.untag(ECHO_TAG_BOT);  // nothing went out to follow
  }
  if (log) board.logEvent(line);
}

// The bot's channel reply: once the tracker is done listening, log it with the repeats heard
void UITask::botEchoLoop() {
  if (!_bot.logPending()) return;
  uint8_t heard = 0, tries = 0;
  bool have = echo_tracker.takeResult(ECHO_TAG_BOT, heard, tries);
  char line[64];
  switch (_bot.echoResult(have, heard, tries, millis(), line, sizeof(line))) {
    case Bot::LISTENING: return;
    case Bot::NOT_FOLLOWED:  // (it didn't go out, or something else went first)
      echo_tracker.untag(ECHO_TAG_BOT);  // (and the tag doesn't land on the user's next message)
      break;
    case Bot::HEARD:
      _next_refresh = 0;  // the Bot page shows it
      break;
  }
  board.logEvent(line);
}
