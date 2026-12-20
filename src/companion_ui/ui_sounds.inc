// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Sound theme, message chime choices and event sounds (Settings > Sound), kept in /sf32_snd
// (their own file: the settings file stays as it is). The sounds themselves are recipes in
// SF32Sound.cpp; this picks them and plays the events. The file's format and the changes that
// make a sound are Vesper's logic (src/vesper/Sounds, with its tests); here, the board's side.

#include "../vesper/Sounds.h"

#define SND_FILE  "/sf32_snd"

static int sndRead(void* into, size_t len) {
  File f = InternalFS.open(SND_FILE, "r");
  return f ? f.read((uint8_t*)into, len) : 0;
}
static void sndWrite(const void* from, size_t len) {
  File f = InternalFS.open(SND_FILE, "w", true);
  if (f) f.write((const uint8_t*)from, len);
}

void UITask::loadSoundPrefs() {
  SoundPrefs p;
  p.theme = _snd_theme;
  p.direct = _snd_direct;
  p.channel = _snd_channel;
  p.events = _snd_events;
  SoundPrefsFile::load(p, sndRead, SF32Sound::THEMES, SF32Sound::CHIMES);
  _snd_theme = p.theme;
  _snd_direct = p.direct;
  _snd_channel = p.channel;
  _snd_events = p.events;
  sound.setTheme(_snd_theme, _snd_direct, _snd_channel);
}

void UITask::saveSoundPrefs() {
  SoundPrefs p;
  p.theme = _snd_theme;
  p.direct = _snd_direct;
  p.channel = _snd_channel;
  p.events = _snd_events;
  SoundPrefsFile::save(p, sndWrite);
  sound.setTheme(_snd_theme, _snd_direct, _snd_channel);
}

// an event's sound: at the Sound volume, only with Events on, and never when it should be
// quiet (do not disturb, lying face down, low power mode): src/vesper/Alerts
void UITask::eventSound(SF32Sound::Chime kind) {
  if (!eventSoundPlays(_snd_events, _ui_prefs.sound, lowPower(), quietNow())) return;
  sound.chime(kind, (SF32Sound::Volume)_ui_prefs.sound);
}

// changes that make a sound: the phone connecting or going (held 12 s: a phone app dropping and
// coming back, backgrounded, stays quiet), the charger in or out (held 1.5 s: a wobbly cable
// doesn't chirp on every blip)
extern "C" void sf32_sd_routine(const char* text);  // ui_sdcard.inc: the card's log only
void UITask::eventLoop() {
  static HeldChange link(12000), usb(1500);
  int l = link.update(hasConnection(), millis());
  if (l >= 0) {
    eventSound(l ? SF32Sound::CHIME_CONNECT : SF32Sound::CHIME_DISCONNECT);
    sf32_sd_routine(l ? "Phone connected" : "Phone disconnected");  // (what made the sound: the SD card's log)
  }
  int u = usb.update(board.isExternalPowered(), millis());
  if (u >= 0) {
    eventSound(u ? SF32Sound::CHIME_PLUG : SF32Sound::CHIME_UNPLUG);
    sf32_sd_routine(u ? "USB power in" : "USB power out");
  }
}
