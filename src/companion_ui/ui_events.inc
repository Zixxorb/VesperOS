// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Random events for the Starlit (both boards; the user's request, 2026-12-01). The idea of a
// visible dice roll for random encounters is from SquachWatch (GPL-3.0: the idea only, no code).
//
// A roll is earned for every so many minutes the screen is on (any page; Starlit menu > Events:
// Rare 20, Normal 10, Often 5; one held at a time, not kept over a restart). The next time the
// Starlit page is open, a d20 drops in and lands where everyone can see it, so nothing here can
// be taken for a real Starlit nearby (those come with their node's name: ui_meet.inc):
//   1: a flop (the die bonks it)   2-5: nothing   6-12 common   13-16 uncommon   17-18 rare
//   19: legendary   20: a shiny one (gold, sparkling), any kind; 1 in 64 of the others too
// Events cheer it up and make it curious (more for the rarer); some can be tapped (a shooting
// star caught, bubbles popped). Starlit menu > Journal counts them (/sf32_events, written when an
// event ends). Nothing while low power mode is on; nothing ever sent.

#define EVENTS_FILE  "/sf32_events"
#define EVENTS_MAGIC 0x31545645  // "EVT1"

enum StarlitEvent : uint8_t {
  EV_STAR, EV_PEBBLE, EV_CLOUD, EV_BUBBLES,  // common (6-12)
  EV_COMET, EV_SATELLITE, EV_UFO,            // uncommon (13-16)
  EV_AURORA, EV_SHOWER,                      // rare (17-18)
  EV_WANDERER,                               // legendary (19)
  EV_COUNT
};
static const char* const EV_NAME[EV_COUNT] = {
  "Shooting star", "Space pebble", "Rain cloud", "Glow bubbles", "Comet", "Satellite", "Tiny UFO",
  "Aurora", "Meteor shower", "Wandering Starlit"};
static const char* const EV_LINE[EV_COUNT] = {
  "A shooting star! Tap to catch it", "A space pebble bounces by", "A little rain cloud drifts over",
  "Glow bubbles! Tap to pop them", "A comet streaks across the sky", "A satellite passes overhead",
  "A tiny UFO says hello", "An aurora lights up the sky", "A meteor shower!", "A wandering Starlit stops by"};
static const uint16_t EV_MS[EV_COUNT] = {4200, 5200, 7000, 7000, 6500, 6500, 7500, 8000, 7000, 9000};
static const uint8_t EV_TIER[EV_COUNT] = {0, 0, 0, 0, 1, 1, 1, 2, 2, 3};  // (what it does for its needs)

struct EventSave {
  uint32_t magic;
  uint8_t freq;                 // 0 off, 1 rare, 2 normal, 3 often
  uint8_t _pad[3];
  uint16_t seen[EV_COUNT];
  uint16_t shiny, rolls, flops, caught;
};

static const ColorVal EV_GOLD = ((0xFF & 0xF8) << 8) | ((0xC8 & 0xFC) << 3) | (0x3C >> 3);
static const ColorVal EV_WHITE = 0xFFFF;
static const ColorVal EV_GREY = ((0x9A & 0xF8) << 8) | ((0xA4 & 0xFC) << 3) | (0xB4 >> 3);
static const ColorVal EV_SKYBLUE = ((0x7C & 0xF8) << 8) | ((0xC8 & 0xFC) << 3) | (0xFF >> 3);
static const ColorVal EV_AURORA_G = ((0x40 & 0xF8) << 8) | ((0xF0 & 0xFC) << 3) | (0xA0 >> 3);
static const ColorVal EV_AURORA_P = ((0xB0 & 0xF8) << 8) | ((0x70 & 0xFC) << 3) | (0xFF >> 3);
static const ColorVal EV_DIE_TXT = ((0x20 & 0xF8) << 8) | ((0x22 & 0xFC) << 3) | (0x2C >> 3);

class StarlitEvents {
public:
  enum Phase : uint8_t { IDLE, DIE, FLOP, DUD, EVENT };

  void begin() { load(); }
  uint8_t freq() { load(); return _s.freq; }
  void setFreq(uint8_t f) { load(); _s.freq = f % 4; save(); }
  const EventSave& stats() { load(); return _s; }

  // the main loop: screen time earns a roll (one held at a time)
  void tick(bool screen_on) {
    load();
    unsigned long now = millis();
    unsigned long dt = _last_tick ? now - _last_tick : 0;
    _last_tick = now;
    if (!screen_on || !_s.freq || _pending || _phase != IDLE) return;
    _bank += dt;
    static const unsigned long EVERY[4] = {0, 20UL * 60000, 10UL * 60000, 5UL * 60000};
    if (_bank >= EVERY[_s.freq]) { _bank = 0; _pending = true; }
  }

  // the Starlit page, each frame (after the Starlit itself): starts a held roll, draws what's on;
  // the ms until the next frame it needs (0: nothing going on)
  int draw(DisplayDriver& display, bool still, bool page_free) {
    SF32Display& d = (SF32Display&)display;
    unsigned long now = millis();
    if (_phase == IDLE) {
      if (!_pending || still || !page_free) return 0;
      start(now);
    }
    unsigned long t = now - _t0;
    switch (_phase) {
      case DIE: {
        drawDie(d, t);
        if (t >= 1900) outcome(now);
        break;
      }
      case FLOP: {
        // the die hops onto its head; stars go round
        float p = t < 600 ? t / 600.0f : 1;
        float x = dieX() + (UI_CX - dieX()) * p, y = 70 - sinf(p * 3.1416f) * 26 + (40 - 70) * p;
        drawDieAt(d, x, y, 1, false);
        if (t > 500) drawStars(d, UI_CX, 30, t);
        if (t >= 2600) finish(false);
        break;
      }
      case DUD: {
        if (t < 900) drawDieAt(d, dieX(), 70, _roll, false, 1 - t / 900.0f);
        if (t >= 1800) finish(false);
        break;
      }
      case EVENT: {
        if (t < 500) drawDieAt(d, dieX(), 70, _roll, _roll == 20, 1 - t / 500.0f);
        drawEvent(d, t);
        if (t >= EV_MS[_ev]) finish(true);
        break;
      }
      default: break;
    }
    return 30;
  }

  // the line under its needs while something's on (NULL: the usual one)
  const char* line() {
    unsigned long t = millis() - _t0;
    switch (_phase) {
      case DIE: if (t < 1300) return "Rolling..."; snprintf(_text, sizeof(_text), "Rolled %d", _roll); return _text;
      case FLOP: return "Ouch! A 1: the die bonked it";
      case DUD: snprintf(_text, sizeof(_text), "Rolled %d: nothing this time", _roll); return _text;
      case EVENT:
        if (_caught) return _ev == EV_BUBBLES ? "Pop!" : "Caught it!";
        if (_shiny) { snprintf(_text, sizeof(_text), "Shiny! %s", EV_LINE[_ev]); return _text; }
        return EV_LINE[_ev];
      default: return NULL;
    }
  }
  bool busy() const { return _phase != IDLE; }

  // a tap on the Starlit page: true if it was on something of an event's (a star, a bubble)
  bool tap(int x, int y) {
    if (_phase != EVENT) return false;
    unsigned long t = millis() - _t0;
    if (_ev == EV_STAR && !_caught) {
      float sx, sy;
      starPos(t, sx, sy);
      if (fabsf(x - sx) < 14 && fabsf(y - sy) < 12) { catchIt(); return true; }
    }
    if (_ev == EV_BUBBLES) {
      for (int i = 0; i < 5; i++) {
        if (_popped & (1 << i)) continue;
        float bx, by, r;
        if (!bubblePos(i, t, bx, by, r)) continue;
        if (fabsf(x - bx) < r + 5 && fabsf(y - by) < r + 5) { _popped |= 1 << i; if (!_caught) catchIt(); return true; }
      }
    }
    return false;
  }

  // debug builds (remote: evreset): the journal cleared (after testing), the setting kept
  void resetJournal() { load(); uint8_t f = _s.freq; memset(&_s, 0, sizeof(_s)); _s.freq = f; save(); }
  // debug builds (remote: petroll N): a roll now, its number N (0: random)
  void forceRoll(int n) {
    _pending = true; _force = n;
#ifdef TDECK_SHOT
    Serial.printf("PETEV force %d (phase %d, freq %d)\n", n, (int)_phase, (int)freq());
#endif
  }

private:
  EventSave _s = {};
  bool _loaded = false, _pending = false, _shiny = false, _caught = false;
  Phase _phase = IDLE;
  uint8_t _roll = 0, _ev = 0, _popped = 0;
  int _force = 0;
  unsigned long _t0 = 0, _bank = 0, _last_tick = 0;
  uint32_t _seed = 0;
  char _text[48];

  void load() {
    if (_loaded) return;
    _loaded = true;
    EventSave s = {};
    if (File f = InternalFS.open(EVENTS_FILE, "r")) {
      if (f.read((uint8_t*)&s, sizeof(s)) == sizeof(s) && s.magic == EVENTS_MAGIC) _s = s;
      f.close();
    }
    if (_s.magic != EVENTS_MAGIC) { memset(&_s, 0, sizeof(_s)); _s.magic = EVENTS_MAGIC; _s.freq = 2; }  // (Normal at first)
  }
  void save() {
    _s.magic = EVENTS_MAGIC;
    if (File f = InternalFS.open(EVENTS_FILE, "w", true)) { f.write((const uint8_t*)&_s, sizeof(_s)); f.close(); }
  }

  static int dieX() { return UI_CX + 40; }

  void start(unsigned long now) {
    _pending = false;
    _roll = _force ? _force : (uint8_t)the_mesh.getRNG()->nextInt(1, 21);
    _force = 0;
    _seed = the_mesh.getRNG()->nextInt(1, 0x7FFFFFFF);
    _phase = DIE;
    _t0 = now;
    _caught = false;
    _popped = 0;
    _s.rolls++;
  }
  void outcome(unsigned long now) {
    _t0 = now;
    if (_roll == 1) { _phase = FLOP; pet.boop(); _s.flops++; return; }
    if (_roll <= 5) { _phase = DUD; return; }
    _shiny = _roll == 20 || the_mesh.getRNG()->nextInt(0, 64) == 0;
    int tier = _roll <= 12 ? 0 : _roll <= 16 ? 1 : _roll <= 18 ? 2 : _roll == 19 ? 3 : (int)the_mesh.getRNG()->nextInt(0, 4);
    static const uint8_t FIRST[4] = {EV_STAR, EV_COMET, EV_AURORA, EV_WANDERER}, COUNT[4] = {4, 3, 2, 1};
    _ev = FIRST[tier] + the_mesh.getRNG()->nextInt(0, COUNT[tier]);
    _phase = EVENT;
    pet.greet();
  }
  void finish(bool event) {
    if (event) {
      static const int HAPPY[4] = {4, 6, 10, 15}, CURIOUS[4] = {6, 10, 14, 20};
      int tr = EV_TIER[_ev];
      pet.treat(HAPPY[tr] + (_shiny ? 10 : 0), CURIOUS[tr]);
      if (_s.seen[_ev] < 0xFFFF) _s.seen[_ev]++;
      if (_shiny && _s.shiny < 0xFFFF) _s.shiny++;
    }
    save();  // (the counts: one write an event)
    _phase = IDLE;
    _shiny = false;
  }
  void catchIt() {
    _caught = true;
    if (_s.caught < 0xFFFF) _s.caught++;
    pet.treat(6, 2);
    pet.greet();
  }

  // ---- drawing ----
  void drawDie(SF32Display& d, unsigned long t) {
    // falls from above, bounces twice, settles; its face flicks through numbers until it lands
    float y;
    if (t < 600) { float p = t / 600.0f; y = -10 + p * p * 80; }
    else if (t < 1000) { float p = (t - 600) / 400.0f; y = 70 - sinf(p * 3.1416f) * 14; }
    else if (t < 1300) { float p = (t - 1000) / 300.0f; y = 70 - sinf(p * 3.1416f) * 5; }
    else y = 70;
    int face = t < 1300 ? (int)((t / 90 + _seed) % 20) + 1 : _roll;
    drawDieAt(d, dieX(), y, face, t >= 1300 && _roll == 20);
  }
  void drawDieAt(SF32Display& d, float x, float y, int face, bool gold, float fade = 1) {
    if (fade <= 0.05f) return;
    int s = (int)(14 * (0.6f + 0.4f * fade));
    d.setColor(gold ? EV_GOLD : EV_WHITE);
    d.fillRounded((int)(x - s / 2), (int)(y - s / 2), s, s, 3.5f);
    char n[4];
    snprintf(n, sizeof(n), "%d", face);
    d.setTextSize(1);
    d.setColor(EV_DIE_TXT);
    d.drawTextCentered((int)x, (int)y - 3, n);
  }
  void drawStars(SF32Display& d, float cx, float cy, unsigned long t) {  // (round its head: dizzy)
    d.setColor(EV_GOLD);
    for (int i = 0; i < 3; i++) {
      float a = t / 260.0f + i * 2.094f;
      sparkle(d, cx + cosf(a) * 14, cy + sinf(a) * 4, 2.2f);
    }
  }
  static void sparkle(SF32Display& d, float x, float y, float r) {
    d.drawLineAA(x - r, y, x + r, y, 0.9f);
    d.drawLineAA(x, y - r, x, y + r, 0.9f);
  }
  void starPos(unsigned long t, float& x, float& y) const {
    float p = t / (float)EV_MS[EV_STAR];
    x = -12 + p * (UI_W + 24);
    y = 28 + p * 14;
  }
  bool bubblePos(int i, unsigned long t, float& x, float& y, float& r) const {
    float st = i * 900.0f, life = 4200;
    if (t < st || t > st + life) return false;
    float p = (t - st) / life;
    x = 14 + ((_seed >> (i * 5)) % (UI_W - 28)) + sinf(p * 9 + i) * 4;
    y = 100 - p * 80;
    r = 4 + (i % 3);
    return true;
  }

  void drawEvent(SF32Display& d, unsigned long t) {
    const float p = t / (float)EV_MS[_ev];
    ColorVal main = _shiny ? EV_GOLD : EV_WHITE;
    switch (_ev) {
      case EV_STAR: {
        if (_caught) {  // a burst where it was caught, fading
          d.setColor(EV_GOLD);
          sparkle(d, UI_CX, 30, 3 + (t % 600) / 120.0f);
          break;
        }
        float x, y;
        starPos(t, x, y);
        for (int k = 5; k >= 1; k--) { d.setColor(k > 3 ? EV_GREY : main); d.drawLineAA(x - k * 5.0f, y - k * 1.2f, x - (k - 1) * 5.0f, y - (k - 1) * 1.2f, 0.4f + (6 - k) * 0.25f); }
        d.setColor(main);
        sparkle(d, x, y, 2.6f);
        break;
      }
      case EV_PEBBLE: {  // a pebble bouncing along the ground in front of it
        float x = UI_W + 8 - p * (UI_W + 16), y = 80 - fabsf(sinf(p * 3.1416f * 5)) * 16 * (1 - p * 0.5f);
        d.fillShaded(x, y, 3.2f, 3.2f, _shiny ? EV_GOLD : EV_GREY, 0.6f);
        break;
      }
      case EV_CLOUD: {  // a cloud drifting over, raining a little on the way
        float x = -24 + p * (UI_W + 48), y = 31;
        if (x > UI_CX - 30 && x < UI_CX + 30) {
          d.setColor(EV_SKYBLUE);
          for (int k = 0; k < 4; k++) { float dx = x - 9 + k * 6, dy = y + 6 + ((t / 70 + k * 7) % 14); d.drawLineAA(dx, dy, dx - 1, dy + 3, 0.8f); }
        }
        ColorVal c = _shiny ? EV_GOLD : EV_GREY;
        d.fillSoft(x - 7, y + 1, 8, 5, c, 13);
        d.fillSoft(x + 2, y - 2, 9, 6, c, 14);
        d.fillSoft(x + 10, y + 1, 7, 5, c, 13);
        break;
      }
      case EV_BUBBLES: {
        for (int i = 0; i < 5; i++) {
          if (_popped & (1 << i)) continue;
          float x, y, r;
          if (!bubblePos(i, t, x, y, r)) continue;
          d.setColor(_shiny ? EV_GOLD : EV_SKYBLUE);
          iconArc(d, x, y, r, 0, 360, 0.9f);
          d.setColor(EV_WHITE);
          d.drawLineAA(x - r * 0.45f, y - r * 0.45f, x - r * 0.25f, y - r * 0.6f, 0.8f);
        }
        break;
      }
      case EV_COMET: {  // slow, a long tail
        float x = UI_W + 14 - p * (UI_W + 40), y = 25 + p * 10;
        for (int k = 1; k <= 8; k++) { d.setColor(k > 5 ? EV_GREY : main); d.drawLineAA(x + k * 4.0f, y - k * 0.9f, x + (k + 1) * 4.0f, y - (k + 1) * 0.9f, 2.6f - k * 0.28f); }
        d.fillSoft(x, y, 4.5f, 4.5f, _shiny ? EV_GOLD : EV_SKYBLUE, 15);
        break;
      }
      case EV_SATELLITE: {  // a small satellite, its light blinking (a mesh of its own up there)
        float x = -10 + p * (UI_W + 20), y = 29 - sinf(p * 3.1416f) * 3;
        d.setColor(_shiny ? EV_GOLD : EV_GREY);
        d.drawLineAA(x - 7, y, x - 3, y, 1.8f);
        d.drawLineAA(x + 3, y, x + 7, y, 1.8f);
        d.fillRounded((int)x - 2, (int)y - 2, 4, 4, 1);
        if ((t / 400) % 2) { d.setColor(THEME_RED); d.drawLineAA(x, y - 3.5f, x, y - 3.5f, 1.6f); }
        break;
      }
      case EV_UFO: {  // comes down over it, shines a friendly light, goes back up
        float y = p < 0.25f ? 10 + p / 0.25f * 18 : (p > 0.8f ? 28 - (p - 0.8f) / 0.2f * 30 : 28);
        float x = UI_CX + sinf(t / 500.0f) * 6;
        if (p > 0.3f && p < 0.78f) d.fillSoft(x, y + 16, 9, 14, _shiny ? EV_GOLD : EV_AURORA_G, 7);
        d.fillShaded(x, y - 2, 4.5f, 3.5f, EV_SKYBLUE, 0.7f);
        d.fillShaded(x, y + 1, 11, 3.2f, _shiny ? EV_GOLD : EV_GREY, 0.5f);
        for (int k = -1; k <= 1; k++) { d.setColor(((t / 250 + k + 2) % 3) ? EV_GOLD : THEME_RED); d.drawLineAA(x + k * 5, y + 2, x + k * 5, y + 2, 1.4f); }
        break;
      }
      case EV_AURORA: {  // ribbons over the sky, in and out
        float a = p < 0.2f ? p / 0.2f : (p > 0.8f ? (1 - p) / 0.2f : 1);
        if (a < 0.1f) break;
        for (int band = 0; band < 2; band++) {
          d.setColor(_shiny ? EV_GOLD : (band ? EV_AURORA_P : EV_AURORA_G));
          float px = 0, py = 0;
          for (int i = 0; i <= 24; i++) {
            float x = 4 + i * (UI_W - 8) / 24.0f;
            float y = 30 + band * 6 + sinf(i * 0.55f + t / 600.0f + band) * 4;
            if (i) d.drawLineAA(px, py, x, y, (1.2f + band * 0.4f) * a);
            px = x; py = y;
          }
        }
        break;
      }
      case EV_SHOWER: {  // streaks, one after another, from places the seed picks
        for (int k = 0; k < 7; k++) {
          float st = k * 750.0f, life = 900;
          if (t < st || t > st + life) continue;
          float q = (t - st) / life, x0 = 10 + ((_seed >> (k * 3)) % (UI_W - 20)), y0 = 25 + (k % 3) * 4;
          float x = x0 + q * 22, y = y0 + q * 9;
          d.setColor(main);
          d.drawLineAA(x - 7, y - 3, x, y, 1.2f);
          sparkle(d, x, y, 1.6f);
        }
        break;
      }
      case EV_WANDERER: {  // another Starlit, made up (a "?" over it: no node of the mesh), comes and goes
        float x = p < 0.3f ? UI_W + 20 - (p / 0.3f) * (UI_W + 20 - (UI_CX + 38)) :
                  (p > 0.75f ? UI_CX + 38 + (p - 0.75f) / 0.25f * (UI_W + 20 - (UI_CX + 38)) : UI_CX + 38);
        float bob = fabsf(sinf(t / 180.0f)) * -2.5f;
        pet.draw(d, x, 62 + bob, 0.6f, false, _seed | 1, -1, 0);
        d.setColor(_shiny ? EV_GOLD : EV_WHITE);
        d.setTextSize(1);
        d.drawTextCentered((int)x, 33, "?");
        if (_shiny) { d.setColor(EV_GOLD); sparkle(d, x - 10, 45, 2); sparkle(d, x + 11, 52, 1.8f); }
        break;
      }
    }
    if (_shiny && _ev != EV_WANDERER && (t / 300) % 2) { d.setColor(EV_GOLD); sparkle(d, 10 + (t / 37) % (UI_W - 20), 26 + (t / 53) % 18, 1.8f); }
  }
};
static StarlitEvents starlit_events;

#ifdef SF32_REMOTE_TOUCH
// debug builds: remote.py / usbcmd "petroll N": a roll now (N 1-20, 0 random)
extern "C" { volatile int sf32_pet_roll = -1; }  // (-2: evreset, the journal cleared)
#endif
