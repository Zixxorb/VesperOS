// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Mesh SOS: triple-press button A (or Send SOS in the swipe-down menu) starts a 5 s
// countdown (beeping; tap or press A to cancel), then sends an SOS to the channel chosen
// in Settings > SOS to with the node's location (as set in the app) and battery, and
// repeats it every 5 min, 6 times in all, until stopped. The first send turns on low power mode
// (if it isn't on), so the battery lasts; stopping the SOS by hand turns it back off.

#define SOS_COUNTDOWN_MS 5000UL
#define SOS_REPEAT_MS    (5UL * 60 * 1000)
#define SOS_SENDS        6
#define SOS_RETRY_MS     30000UL  // a send that failed: again this soon (it isn't counted)

enum SosState : uint8_t { SOS_OFF, SOS_COUNTDOWN, SOS_ACTIVE, SOS_DONE };

// Settings > SOS to: SOS_CHAN_EMERGENCY (the default) or a channel index. #emergency is the
// shared hashtag channel (its key is the SHA-256 of its name, as the apps make it); it's
// added to the channel list when an SOS needs it and isn't there. A chosen channel that's
// gone falls back to #emergency, never to Public.
#define SOS_CHAN_EMERGENCY 0xFF
static const char SOS_EMERGENCY_NAME[] = "#emergency";
extern DataStore store;  // (companion main.cpp)

static int findEmergencyChannel(ChannelDetails& ch, bool add) {
  for (int i = 0; i < MAX_GROUP_CHANNELS; i++)
    if (the_mesh.getChannel(i, ch) && strcasecmp(ch.name, SOS_EMERGENCY_NAME) == 0) return i;
  if (!add) return -1;
  for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
    if (the_mesh.getChannel(i, ch) && ch.name[0]) continue;
    memset(&ch, 0, sizeof(ch));
    StrHelper::strncpy(ch.name, SOS_EMERGENCY_NAME, sizeof(ch.name));
    mesh::Utils::sha256(ch.channel.secret, 16, (const uint8_t*)SOS_EMERGENCY_NAME, strlen(SOS_EMERGENCY_NAME));
    if (!the_mesh.setChannel(i, ch)) return -1;
    store.saveChannels(&the_mesh);
    the_mesh.getChannel(i, ch);  // (with its hash)
    board.logEvent("SOS: added #emergency");
    return i;
  }
  return -1;  // no free channel slot
}

// the SOS channel: `add` puts #emergency on the list if it's needed and missing
static int sosChannel(uint8_t pref, ChannelDetails& ch, bool add = false) {
  if (pref != SOS_CHAN_EMERGENCY && the_mesh.getChannel(pref, ch) && ch.name[0]) return pref;
  return findEmergencyChannel(ch, add);
}
static const char* sosChannelName(uint8_t pref, ChannelDetails& ch) {
  return sosChannel(pref, ch) >= 0 ? ch.name : SOS_EMERGENCY_NAME;  // (added when needed)
}

// the next choice after `pref`: #emergency, then each other configured channel
static uint8_t nextSosChannel(uint8_t pref) {
  ChannelDetails ch;
  int from = pref == SOS_CHAN_EMERGENCY ? -1 : pref;
  for (int i = from + 1; i < MAX_GROUP_CHANNELS; i++)
    if (the_mesh.getChannel(i, ch) && ch.name[0] && strcasecmp(ch.name, SOS_EMERGENCY_NAME) != 0) return i;
  return SOS_CHAN_EMERGENCY;
}

class SosScreen : public UIScreen {
  UITask* _task;
public:
  SosScreen(UITask* task) : _task(task) {}

  int render(DisplayDriver& display) override {
    char tmp[48];
    ChannelDetails ch;
    const char* chan = sosChannelName(_task->uiPrefs().sos_chan, ch);
    // red frame, title
    display.setColor(THEME_RED);
    display.fillRect(0, 0, UI_W, 3);
    display.fillRect(0, 125, UI_W, 3);
    display.setTextSize(2);
    display.drawTextCentered(UI_CX, 10, "SOS");

    uint8_t st = _task->sosState();
    if (st == SOS_COUNTDOWN) {
      int left = _task->sosSecondsLeft();
      display.setTextSize(5);
      display.setColor(UIColor::primary_txt);
      sprintf(tmp, "%d", left);
      display.drawTextCentered(UI_CX, 32, tmp);
      display.setTextSize(1);
      display.setColor(UIColor::secondary_txt);
      sprintf(tmp, "sending to %s", chan);
      display.drawTextCentered(UI_CX, 82, tmp);
      themeCard(display, UI_CX - 50, 96, 100, 22);
      display.setTextSize(2);
      display.setColor(UIColor::primary_txt);
      display.drawTextCentered(UI_CX, 100, "Cancel");
      return 200;
    }
    display.setTextSize(2);
    display.setColor(st == SOS_DONE ? UIColor::primary_txt : THEME_RED);
    bool none = st == SOS_DONE && _task->sosSent() == 0;  // no channel to send to
    bool trying = st == SOS_ACTIVE && _task->sosSent() == 0;  // none has gone out yet (retrying)
    display.drawTextCentered(UI_CX, 36, none ? "SOS not sent" : st == SOS_DONE ? "SOS finished" : trying ? "SOS retrying" : "SOS sent");
    display.setTextSize(1);
    display.setColor(UIColor::secondary_txt);
    if (none) strcpy(tmp, "channel list full");  // (no room to add #emergency)
    else sprintf(tmp, "to %s, %d of %d", chan, _task->sosSent(), SOS_SENDS);
    display.drawTextCentered(UI_CX, 60, tmp);
    if (st == SOS_ACTIVE) {
      int s = _task->sosSecondsLeft();
      sprintf(tmp, "again in %d:%02d", s / 60, s % 60);
      display.drawTextCentered(UI_CX, 72, tmp);
      display.drawTextCentered(UI_CX, 84, "hold Stop to end it");  // (swipe away: it keeps sending)
    }
    themeCard(display, UI_CX - 50, 96, 100, 22);
    display.setTextSize(2);
    display.setColor(UIColor::primary_txt);
    display.drawTextCentered(UI_CX, 100, st == SOS_DONE ? "Close" : "Stop");
    return 1000;
  }

  bool handleInput(char c) override {  // button A: cancel the countdown / close when done; while sending: leave it running
    if (c == 0) return false;
    if (_task->sosState() == SOS_ACTIVE) _task->leaveSos();  // (stopping needs the on-screen hold: never a stray press)
    else _task->stopSos();
    return true;
  }
};

void UITask::createSosScreen() { sos_screen = new SosScreen(this); }

void UITask::openSos() {
  if (_sos_state == SOS_COUNTDOWN || _sos_state == SOS_ACTIVE) {  // already on: just show it
    setCurrScreen(sos_screen);
    return;
  }
  if (_aod) exitAOD();
  if (_display && !_display->isOn()) _display->turnOn();
  _sos_state = SOS_COUNTDOWN;
  _sos_t = millis();
  _sos_sent = 0;
  _sos_beeped = 0xFF;
  _menu_return = NULL;
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_UP);
  setCurrScreen(sos_screen);
  board.logEvent("SOS countdown");
}

void UITask::stopSos() {
  uint8_t was = _sos_state;
  _sos_state = SOS_OFF;
  if (was == SOS_COUNTDOWN) { board.logEvent("SOS cancelled"); showAlert("SOS cancelled", 1500); }
  else if (was == SOS_ACTIVE) {
    board.logEvent("SOS stopped");
    showAlert("SOS stopped", 1500);
    if (_ui_prefs.low_power == 3) setLowPower(0);  // the SOS turned it on: off with it
  }
  ((HomeScreen*)home)->showClock();
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_DOWN);
  setCurrScreen(home);
}

// the SOS screen while it's sending: back to the pages, the SOS going on (the header's red chip
// or Power > "SOS active" brings it back); counting down or finished: as stopSos()
void UITask::leaveSos() {
  if (_sos_state != SOS_ACTIVE) { if (_sos_state != SOS_COUNTDOWN) stopSos(); return; }
  ((SF32Display*)_display)->setTransition(SF32Display::TRANSITION_RIGHT);
  setCurrScreen(home);
}

int UITask::sosSecondsLeft() const {
  long ms = _sos_state == SOS_COUNTDOWN ? (long)(_sos_t + SOS_COUNTDOWN_MS - millis()) : (long)(_sos_t - millis());
  return ms > 0 ? (int)((ms + 999) / 1000) : 0;
}

void UITask::sendSos() {
  ChannelDetails ch;
  if (sosChannel(_ui_prefs.sos_chan, ch, true) < 0) {
    board.logEvent("SOS failed: no channel (list full)");
    _sos_state = SOS_DONE;
    return;
  }
  if (_sos_sent == 0 && !lowPower()) {  // the first send: low power mode, to last as long as it can
    setLowPower(3);
    showAlert("Low power on: saving battery", 2500);
  }
  char text[MAX_TEXT_LEN + 1], loc[40];
  double lat = _node_prefs->node_lat, lon = _node_prefs->node_lon;
#ifdef VESPER_TDECK
  gpsSosLocation(lat, lon);  // (a recent GPS fix first: the GPS stays on during an SOS)
#endif
  if (lat != 0 || lon != 0) snprintf(loc, sizeof(loc), "%.5f,%.5f", lat, lon);
  else strcpy(loc, "unknown");
  char batt[12];
  int bp = sf32ShownPercent(getBattMilliVolts());
  if (bp < 0) strcpy(batt, "unknown"); else snprintf(batt, sizeof(batt), "%d%%", bp);  // (on USB, not known yet)
  snprintf(text, sizeof(text), "SOS! I need help. Location: %s. Battery %s. (%d/%d)", loc, batt, _sos_sent + 1, SOS_SENDS);
  uint32_t ts = the_mesh.getRTCClock()->getCurrentTimeUnique();
#ifdef SF32_UI_TEST  // scripted test builds: never put a test SOS on the air
  bool ok = false;
  (void)ts;
#else
  bool ok = the_mesh.sendGroupMessage(ts, ch.channel, the_mesh.getNodeName(), text, strlen(text));
#endif
  char line[48];
  snprintf(line, sizeof(line), "SOS %s %d/%d: %s", ok ? "sent" : "failed", _sos_sent + 1, SOS_SENDS, ch.name);
  static uint8_t failed_logged = 0xFF;  // a failure is logged once per send, not every retry (the log keeps ~20)
  if (_sos_state == SOS_COUNTDOWN) failed_logged = 0xFF;  // (a new SOS: its own first failure is logged)
  if (ok || failed_logged != _sos_sent) board.logEvent(line);
  if (!ok) failed_logged = _sos_sent;
  if (!ok) {  // not sent (MeshCore had no free packet): try again soon, and the screen says so
    _sos_t = millis() + SOS_RETRY_MS;
    _sos_state = SOS_ACTIVE;
    return;
  }
  _sos_sent++;
  sound.tone(2000, 400, SF32Sound::VOL_HIGH);
  _sos_t = millis() + SOS_REPEAT_MS;
  _sos_state = _sos_sent >= SOS_SENDS ? SOS_DONE : SOS_ACTIVE;
}

void UITask::sosLoop() {
  if (_sos_state == SOS_COUNTDOWN) {
    _auto_off = millis() + autoOffMillis();  // keep the countdown visible
    uint8_t left = sosSecondsLeft();
    if (left != _sos_beeped) {  // a beep each second
      _sos_beeped = left;
      if (left > 0) sound.tone(1800, 120, SF32Sound::VOL_HIGH);
      if (curr == sos_screen) _next_refresh = 0;
    }
    if (millis() - _sos_t >= SOS_COUNTDOWN_MS) {
      sendSos();
      if (curr == sos_screen) _next_refresh = 0;
    }
  } else if (_sos_state == SOS_ACTIVE && (long)(millis() - _sos_t) >= 0) {
    sendSos();
    if (curr == sos_screen) _next_refresh = 0;
  }
}
