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
//
// Also (2026-12-03, from the same list): a FREE ROLL every 12 hours (by the clock, so a restart
// keeps it; the first one waits from the start): a die sits by its feet, tap it to roll. About one
// time in 8 it was never a die: THE MIMIC opens its eyes and goes for the Starlit. And SEASONS
// (Starlit menu: on by default; by the local date): snow in winter, petals in spring, warm motes
// in summer, leaves in autumn. Seasons, not holidays (no religious themes: the project's rule).
// The die is a 3D d20: a hexagon of shaded triangular faces, lit from the upper left, tumbling.

#define EVENTS_FILE  "/sf32_events"
#define EVENTS_MAGIC    0x32545645  // "EVT2": + seasons, the free roll, the mimic
#define EVENTS_MAGIC_V1 0x31545645  // "EVT1" (its first day, 2026-12-03): moved over when read
#define FREE_ROLL_EVERY (12UL * 3600)

enum StarlitEvent : uint8_t {
  EV_STAR, EV_PEBBLE, EV_CLOUD, EV_BUBBLES,  // common (6-12)
  EV_COMET, EV_SATELLITE, EV_UFO,            // uncommon (13-16)
  EV_AURORA, EV_SHOWER,                      // rare (17-18)
  EV_WANDERER,                               // legendary (19)
  EV_MIMIC,                                  // the free roll's die, now and then
  EV_COUNT
};
static const char* const EV_NAME[EV_COUNT] = {
  "Shooting star", "Space pebble", "Rain cloud", "Glow bubbles", "Comet", "Satellite", "Tiny UFO",
  "Aurora", "Meteor shower", "Wandering Starlit", "Mimic"};
static const char* const EV_LINE[EV_COUNT] = {
  "A shooting star! Tap to catch it", "A space pebble bounces by", "A little rain cloud drifts over",
  "Glow bubbles! Tap to pop them", "A comet streaks across the sky", "A satellite passes overhead",
  "A tiny UFO says hello", "An aurora lights up the sky", "A meteor shower!", "A wandering Starlit stops by",
  "It was never a die! A mimic!"};
static const uint16_t EV_MS[EV_COUNT] = {4200, 5200, 7000, 7000, 6500, 6500, 7500, 8000, 7000, 9000, 5600};
static const uint8_t EV_TIER[EV_COUNT] = {0, 0, 0, 0, 1, 1, 1, 2, 2, 3, 1};  // (what it does for its needs)

struct EventSaveV1 {
  uint32_t magic;
  uint8_t freq;
  uint8_t _pad[3];
  uint16_t seen[10];
  uint16_t shiny, rolls, flops, caught;
};
struct EventSave {
  uint32_t magic;
  uint8_t freq;                 // 0 off, 1 rare, 2 normal, 3 often
  uint8_t seasons;              // 1: seasonal looks on
  uint8_t _pad[2];
  uint32_t last_free;           // when the last free roll was taken (UTC; 0: never: one waiting)
  uint16_t seen[EV_COUNT];
  uint16_t shiny, rolls, flops, caught, free_rolls, _pad2;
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
  enum Phase : uint8_t { IDLE, DIE, FLOP, DUD, EVENT, MIMIC };

  void begin() { load(); }
  uint8_t freq() { load(); return _s.freq; }
  void setFreq(uint8_t f) { load(); _s.freq = f % 4; save(); }
  const EventSave& stats() { load(); return _s; }
  bool seasons() { load(); return _s.seasons; }
  void setSeasons(bool on) { load(); _s.seasons = on; save(); }
  // the free roll: waiting? (by the clock; without one, every 12 h of running)
  bool freeReady() {
    load();
    if (rtc_clock.timeKnown()) { uint32_t now = rtc_clock.getCurrentTime(); return !_s.last_free || now - _s.last_free >= FREE_ROLL_EVERY || now < _s.last_free; }
    return !_free_taken_ms || millis() - _free_taken_ms >= FREE_ROLL_EVERY * 1000UL;
  }
  void freeText(char* out, size_t n) {  // Starlit menu: "ready", or how long until one
    if (freeReady()) { snprintf(out, n, "ready"); return; }
    uint32_t left = rtc_clock.timeKnown() ? FREE_ROLL_EVERY - (rtc_clock.getCurrentTime() - _s.last_free)
                                          : FREE_ROLL_EVERY - (millis() - _free_taken_ms) / 1000;
    if (left >= 3600) snprintf(out, n, "in %lu h", (unsigned long)((left + 1800) / 3600)); else snprintf(out, n, "in %lu min", (unsigned long)((left + 59) / 60));
  }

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

  // the Starlit page, each frame, BEFORE the Starlit: what's behind it (the far half of the season,
  // the sky's events: a comet, a shower, an aurora, a satellite, the rain cloud). Draws only: the
  // phases move on in draw(), after it.
  void drawBack(DisplayDriver& display, bool still, int month) {
    if (still) return;
    SF32Display& d = (SF32Display&)display;
    unsigned long now = millis();
    d.pushClip(0, SKY_Y0, UI_W, SKY_Y1 - SKY_Y0);  // (clear of the header and its needs' labels)
    if (month && seasons()) drawSeason(d, month, now, false);
    if (_phase == EVENT) drawEvent(d, now - _t0, false);
    d.popClip();
  }
  // the Starlit page, each frame (after the Starlit itself): starts a held roll, draws what's in
  // front; the ms until the next frame it needs (0: nothing going on)
  int draw(DisplayDriver& display, bool still, bool page_free, int month) {
    SF32Display& d = (SF32Display&)display;
    unsigned long now = millis();
    if (month && !still && seasons()) {
      d.pushClip(0, SKY_Y0, UI_W, SKY_Y1 - SKY_Y0);
      drawSeason(d, month, now, true);
      d.popClip();
    }
    if (_phase == IDLE) {
      if (still || !page_free) return 0;
      if (!_pending) {
        if (freeReady()) drawWaitingDie(d, now);  // the free roll: a die by its feet (tap it)
        return 0;
      }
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
        float x = dieX() + (UI_CX - dieX()) * p, y = dieY() - sinf(p * 3.1416f) * 26 + (40 - dieY()) * p;
        drawDieAt(d, x, y, 1, false);
        if (t > 500) drawStars(d, UI_CX, 30, t);
        if (t >= 2600) finish(false);
        break;
      }
      case DUD: {
        if (t < 900) drawDieAt(d, dieX(), dieY(), _roll, false, 1 - t / 900.0f);
        if (t >= 1800) finish(false);
        break;
      }
      case MIMIC: {
        drawMimic(d, t);
        if (t >= EV_MS[EV_MIMIC]) finish(true);
        break;
      }
      case EVENT: {
        if (t < 500) drawDieAt(d, dieX(), dieY(), _roll, _roll == 20, 1 - t / 500.0f);
        if (_shiny && t < 800) burst(d, dieX(), dieY(), t / 800.0f);  // (shiny: a burst of sparkles where the die was)
        drawEvent(d, t, true);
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
      case MIMIC: return EV_LINE[EV_MIMIC];
      case EVENT:
        if (_caught) return _ev == EV_BUBBLES ? "Pop!" : "Caught it!";
        if (_shiny) { snprintf(_text, sizeof(_text), "Shiny! %s", EV_LINE[_ev]); return _text; }
        return EV_LINE[_ev];
      default:
        if (_pending || !freeReady() || ((millis() / 4000) % 3)) return NULL;
        return "A free roll: tap the die";  // (now and then, while it waits)
    }
  }
  bool busy() const { return _phase != IDLE; }

  // a tap on the Starlit page: true if it was on something of an event's (a star, a bubble)
  bool tap(int x, int y) {
    if (_phase == IDLE && !_pending && freeReady() && fabsf(x - waitX()) < 12 && fabsf(y - waitY()) < 12) { useFree(); return true; }
    if (_phase != EVENT) return false;
    unsigned long t = millis() - _t0;
    if (_ev == EV_STAR && !_caught) {
      float sx, sy;
      starPos(t, sx, sy);
      if (fabsf(x - sx) < 14 && fabsf(y - sy) < 12) { _catch_x = sx; _catch_y = sy; catchIt(); return true; }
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

  // debug builds (remote: evreset): the journal cleared (after testing), the settings kept, the
  // free roll waiting again
  void resetJournal() { load(); uint8_t f = _s.freq, se = _s.seasons; memset(&_s, 0, sizeof(_s)); _s.freq = f; _s.seasons = se; _free_taken_ms = 0; save(); }
  void forceMimic() { _force_mimic = true; }  // (debug: the next free roll is the mimic)
  // debug builds (remote: petev K [1]): a roll now that comes up event K (shiny with 1)
  void forceEvent(int k, bool shiny) { _force_ev = k % EV_MIMIC; _force_shiny = shiny; forceRoll(shiny ? 20 : 14); }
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
  bool _force_mimic = false, _force_shiny = false;
  int _force_ev = -1;
  float _catch_x = 0, _catch_y = 0;
  static const int SKY_Y0 = 22, SKY_Y1 = 88;  // the band events and seasons stay in (header .. labels)
  unsigned long _caught_ms = 0, _t0 = 0, _bank = 0, _last_tick = 0, _free_taken_ms = 0;
  uint32_t _seed = 0;
  char _text[48];

  void load() {
    if (_loaded) return;
    _loaded = true;
    EventSave s = {};
    if (File f = InternalFS.open(EVENTS_FILE, "r")) {
      size_t n = f.read((uint8_t*)&s, sizeof(s));
      if (n == sizeof(s) && s.magic == EVENTS_MAGIC) _s = s;
      else if (n == sizeof(EventSaveV1) && s.magic == EVENTS_MAGIC_V1) {  // the first day's: carried over
        EventSaveV1 v;
        memcpy(&v, &s, sizeof(v));
        memset(&_s, 0, sizeof(_s));
        _s.magic = EVENTS_MAGIC;
        _s.freq = v.freq;
        _s.seasons = 1;
        memcpy(_s.seen, v.seen, sizeof(v.seen));
        _s.shiny = v.shiny; _s.rolls = v.rolls; _s.flops = v.flops; _s.caught = v.caught;
      }
      f.close();
    }
    if (_s.magic != EVENTS_MAGIC) { memset(&_s, 0, sizeof(_s)); _s.magic = EVENTS_MAGIC; _s.freq = 2; _s.seasons = 1; }  // (Normal, seasons on)
  }
  void save() {
    _s.magic = EVENTS_MAGIC;
    if (File f = InternalFS.open(EVENTS_FILE, "w", true)) { f.write((const uint8_t*)&_s, sizeof(_s)); f.close(); }
  }

  static int dieX() { return UI_CX + 40; }
  static int waitX() { return UI_W - 12; }  // the free roll's die: by the right edge, on the ground
  static int waitY() { return 72; }
  void useFree() {  // its die tapped: a roll (or, now and then, the mimic)
    _s.last_free = rtc_clock.timeKnown() ? rtc_clock.getCurrentTime() : 1;
    _free_taken_ms = millis() | 1;
    if (_s.free_rolls < 0xFFFF) _s.free_rolls++;
    if (_force_mimic || the_mesh.getRNG()->nextInt(0, 8) == 0) {
      _force_mimic = false;
      _phase = MIMIC;
      _ev = EV_MIMIC;
      _shiny = false;
      _t0 = millis();
      save();
      return;
    }
    save();
    _pending = true;  // (the roll itself: as any other, from here)
  }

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
    if (_force_ev >= 0) { _ev = _force_ev; _shiny = _force_shiny; _force_ev = -1; }  // (debug: petev)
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
    _caught_ms = millis();
    if (_s.caught < 0xFFFF) _s.caught++;
    pet.treat(6, 2);
    pet.greet();
  }

  // ---- drawing ----
  // (the polish of 2026-12-03, from a look at it all: things lit and glowing as the Starlit is,
  // bigger, behind it when they're in the sky, a patch of ground under what lands, shiny golden)
  static ColorVal rgb(int r, int g, int b) { return (ColorVal)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); }
  static int dieY() { return 68; }  // (its bottom on the Starlit's ground)
  void drawDie(SF32Display& d, unsigned long t) {
    // falls from above, bounces twice, settles; its face flicks through numbers until it lands
    float y;
    const float Y = dieY();
    if (t < 600) { float p = t / 600.0f; y = -12 + p * p * (Y + 12); }
    else if (t < 1000) { float p = (t - 600) / 400.0f; y = Y - sinf(p * 3.1416f) * 14; }
    else if (t < 1300) { float p = (t - 1000) / 300.0f; y = Y - sinf(p * 3.1416f) * 5; }
    else y = Y;
    int face = t < 1300 ? (int)((t / 90 + _seed) % 20) + 1 : _roll;
    float ang = t < 1300 ? (1300 - t) / 1300.0f * 9.0f : 0;  // (tumbling, slowing to rest)
    contact(d, dieX(), Y + 13, 11, (Y - y) / 60);
    bool gold = t >= 1300 && _roll == 20;
    if (gold) d.fillSoft(dieX(), Y, 20, 20, EV_GOLD, 6);
    drawDieAt(d, dieX(), y, t < 1300 ? 0 : face, gold, 1, ang);
  }
  // A d20 as it looks from the front: a hexagon of triangular faces (the face up, its three
  // neighbours, six round the edge), each shaded by which way it faces (light from the upper left),
  // its edges drawn smooth, the number on the face up. `ang`: turned (tumbling), in radians.
  static ColorVal shade(ColorVal c, float f) {
    int r = (int)(((c >> 11) & 31) * f), g = (int)(((c >> 5) & 63) * f), b = (int)((c & 31) * f);
    return (ColorVal)(((r > 31 ? 31 : r) << 11) | ((g > 63 ? 63 : g) << 5) | (b > 31 ? 31 : b));
  }
  void drawD20(SF32Display& d, float cx, float cy, float R, float ang, int face, bool gold) {
    float hx[6], hy[6], ix[3], iy[3];
    for (int k = 0; k < 6; k++) { float a = ang + (-90 + k * 60) * 0.0174533f; hx[k] = cx + cosf(a) * R; hy[k] = cy + sinf(a) * R; }
    static const int IA[3] = {-90, 30, 150};
    for (int k = 0; k < 3; k++) { float a = ang + IA[k] * 0.0174533f; ix[k] = cx + cosf(a) * R * 0.64f; iy[k] = cy + sinf(a) * R * 0.64f; }
    const ColorVal base = gold ? EV_GOLD : rgb(0xEE, 0xEA, 0xE2);
    auto face3 = [&](float x0, float y0, float x1, float y1, float x2, float y2, float boost) {
      float mx = (x0 + x1 + x2) / 3 - cx, my = (y0 + y1 + y2) / 3 - cy, l = sqrtf(mx * mx + my * my);
      float lit = l > 0.01f ? (mx * -0.6f + my * -0.8f) / l : 0;  // (toward the light: brighter)
      d.setColor(shade(base, boost + 0.22f * lit));
      d.fillTriangle(x0, y0, x1, y1, x2, y2);
    };
    const int O[6][3] = {{0, 1, 0}, {1, 2, 1}, {2, 3, 1}, {3, 4, 2}, {4, 5, 2}, {5, 0, 0}};  // (hex, hex, inner)
    for (int k = 0; k < 6; k++) face3(hx[O[k][0]], hy[O[k][0]], hx[O[k][1]], hy[O[k][1]], ix[O[k][2]], iy[O[k][2]], 0.72f);
    face3(ix[0], iy[0], ix[1], iy[1], hx[1], hy[1], 0.88f);
    face3(ix[1], iy[1], ix[2], iy[2], hx[3], hy[3], 0.88f);
    face3(ix[2], iy[2], ix[0], iy[0], hx[5], hy[5], 0.88f);
    d.setColor(shade(base, 1.02f));
    d.fillTriangle(ix[0], iy[0], ix[1], iy[1], ix[2], iy[2]);
    d.setColor(shade(base, 0.45f));  // the edges
    for (int k = 0; k < 6; k++) d.drawLineAA(hx[k], hy[k], hx[(k + 1) % 6], hy[(k + 1) % 6], 0.55f);
    for (int k = 0; k < 3; k++) d.drawLineAA(ix[k], iy[k], ix[(k + 1) % 3], iy[(k + 1) % 3], 0.45f);
    for (int k = 0; k < 6; k++) d.drawLineAA(hx[k], hy[k], ix[O[k][2]], iy[O[k][2]], 0.4f);
    d.drawLineAA(hx[1], hy[1], ix[1], iy[1], 0.4f); d.drawLineAA(hx[3], hy[3], ix[2], iy[2], 0.4f); d.drawLineAA(hx[5], hy[5], ix[0], iy[0], 0.4f);
    if (face > 0) {
      char n[4];
      snprintf(n, sizeof(n), "%d", face);
      d.setTextSize(1);
      d.setColor(EV_DIE_TXT);
      d.drawTextCentered((int)lroundf(cx), (int)lroundf(cy) - 3, n);  // (its face's wide lower half)
    }
  }
  void drawDieAt(SF32Display& d, float x, float y, int face, bool gold, float fade = 1, float ang = 0) {
    if (fade <= 0.05f) return;
    drawD20(d, x, y, 13.0f * (0.6f + 0.4f * fade), ang, face, gold);
  }
  void drawWaitingDie(SF32Display& d, unsigned long now) {  // the free roll's: now and then it rocks
    float rock = 0, ph = (now % 7000) / 7000.0f;
    if (ph > 0.85f) rock = sinf((ph - 0.85f) / 0.15f * 3.1416f * 2) * 0.35f;
    contact(d, waitX(), waitY() + 9.5f, 8, 0);
    drawD20(d, waitX(), waitY(), 9.5f, rock, 0, false);
  }
  // a patch of ground under something that lands (fainter, smaller the higher it is: lift 0..1).
  // Black under Glass (its wallpaper shows a shadow); on plain black a faint cool grey (a shadow
  // wouldn't show there), as a lit floor.
  static void contact(SF32Display& d, float x, float ground, float rx, float lift) {
    float k = 1 - (lift < 0 ? 0 : lift);
    if (k < 0.1f) return;
    d.fillSoft(x, ground, rx * (0.55f + 0.45f * k), 2.2f, d.glassOn() ? (ColorVal)0x0000 : rgb(0x40, 0x4A, 0x60), (int)(10 * k + 0.5f));
  }
  // a burst of golden sparkles flying out from (x, y), q 0..1 (shiny; a star caught)
  static void burst(SF32Display& d, float x, float y, float q) {
    if (q >= 1) return;
    d.fillSoft(x, y, 9 + q * 10, 9 + q * 10, EV_GOLD, (int)(9 * (1 - q) + 0.5f));
    d.setColor(EV_GOLD);
    for (int k = 0; k < 8; k++) {
      float a = k * 0.785f + 0.3f, r = 5 + q * 20;
      sparkle(d, x + cosf(a) * r, y + sinf(a) * r * 0.8f, 2.8f * (1 - q) + 0.4f);
    }
  }
  void halo(SF32Display& d, float x, float y, float r) { if (_shiny) d.fillSoft(x, y, r, r, EV_GOLD, 8); }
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
    y = 92 - p * 70;
    r = 5 + (i % 3) * 1.2f;
    return true;
  }

  // the mimic: the waiting die opens its eyes, grows teeth, hops at the Starlit twice, chomping,
  // and goes off the way it came
  void drawMimic(SF32Display& d, unsigned long t) {
    float x = waitX(), y = waitY(), hop = 0;
    if (t > 1200 && t < 3600) {  // two hops in, chomp, two hops back
      float q = (t - 1200) / 2400.0f;
      float reach = q < 0.5f ? q * 2 : (1 - q) * 2;
      x = waitX() - reach * (waitX() - (UI_CX + 20));
      hop = -fabsf(sinf(q * 3.1416f * 4)) * 9;
      if (fabsf(q - 0.5f) < 0.02f) pet.boop();
    } else if (t >= 3600) {
      float q = (t - 3600) / 2000.0f;
      x = waitX() + q * 40;
      hop = -fabsf(sinf(q * 3.1416f * 3)) * 6;
    }
    contact(d, x, waitY() + 9.5f, 8, -hop / 12);
    y += hop;
    drawD20(d, x, y, 9.5f, sinf(t / 90.0f) * 0.15f, 0, false);
    if (t < 400) return;
    // eyes (white, dark pupils looking at it), then a mouth of teeth that opens and shuts
    for (int s = -1; s <= 1; s += 2) {
      d.setColor(EV_WHITE);
      d.drawLineAA(x + s * 3.4f, y - 2.4f, x + s * 3.4f, y - 2.4f, 3.2f);
      d.setColor(EV_DIE_TXT);
      d.drawLineAA(x + s * 3.4f - 0.7f, y - 2.2f, x + s * 3.4f - 0.7f, y - 2.2f, 1.5f);
    }
    if (t > 900) {
      float open = fabsf(sinf(t / 120.0f)) * 2.4f;
      d.setColor(THEME_RED);
      d.fillTriangle(x - 5, y + 2, x + 5, y + 2, x, y + 2 + open + 1.6f);
      d.setColor(EV_WHITE);
      for (int k = 0; k < 4; k++) { float tx = x - 4.5f + k * 2.9f; d.fillTriangle(tx, y + 2, tx + 1.7f, y + 2, tx + 0.85f, y + 3.8f); }
    }
  }

  // the seasons (the local month): things drifting down (up: the motes), in two depths: the far
  // ones (behind the Starlit) small, dim and slow, a few near ones in front, bigger and quicker
  void drawSeason(SF32Display& d, int month, unsigned long now, bool front) {
    int season = (month == 12 || month <= 2) ? 0 : (month <= 5 ? 1 : (month <= 8 ? 2 : 3));  // winter, spring, summer, autumn
    static const int N[4] = {15, 9, 8, 9};
    const float SPAN = SKY_Y1 - SKY_Y0 + 8;
    for (int i = 0; i < N[season]; i++) {
      bool near = i % 3 == 0;
      if (near != front) continue;
      uint32_t h = (uint32_t)(i + 1) * 2654435761u;
      float speed = (0.010f + (h % 7) * 0.0025f) * (near ? 1.0f : 0.6f);  // logical px a ms (falling)
      float x0 = 4 + (h >> 8) % (UI_W - 8);
      float fall = fmodf(now * speed + (h >> 4) % 100, SPAN), y = SKY_Y0 - 4 + fall;
      switch (season) {
        case 0: {  // snow
          float x = x0 + sinf(now / 900.0f + i) * (near ? 3.5f : 2.0f);
          if (near) { d.fillSoft(x, y, 2.4f, 2.4f, EV_WHITE, 4); d.setColor(EV_WHITE); d.drawLineAA(x, y, x, y, 1.7f); }
          else { d.setColor(rgb(0x98, 0xA6, 0xBC)); d.drawLineAA(x, y, x, y, 0.8f + (i % 2) * 0.3f); }
          break;
        }
        case 1: {  // petals, swaying
          float x = x0 + sinf(now / 700.0f + i * 1.7f) * 6;
          y = SKY_Y0 - 4 + fmodf(now * speed * 0.6f + (h >> 4) % 100, SPAN);
          ColorVal c = rgb(0xFF, 0xB0, 0xD0);
          float s = near ? 1.25f : 0.8f;
          d.fillShaded(x, y, 2.2f * s, 1.2f * s, near ? c : shade(c, 0.7f), 0.4f, now / 500.0f + i);
          break;
        }
        case 2: {  // warm motes, drifting up
          float x = x0 + sinf(now / 1300.0f + i) * 4;
          y = SKY_Y1 + 4 - fmodf(now * speed * 0.35f + (h >> 4) % 100, SPAN);
          d.fillSoft(x, y, near ? 3.0f : 2.0f, near ? 3.0f : 2.0f, rgb(0xFF, 0xD8, 0x70), near ? 11 : 6);
          break;
        }
        default: {  // leaves, tumbling down
          static const ColorVal LEAF[3] = {rgb(0xE8, 0x7A, 0x22), rgb(0xD0, 0x44, 0x22), rgb(0xE8, 0xB0, 0x30)};
          float x = x0 + sinf(now / 800.0f + i * 2.1f) * 7;
          y = SKY_Y0 - 4 + fmodf(now * speed * 0.7f + (h >> 4) % 100, SPAN);
          float s = near ? 1.3f : 0.8f;
          d.fillShaded(x, y, 2.6f * s, 1.3f * s, near ? LEAF[i % 3] : shade(LEAF[i % 3], 0.7f), 0.4f, now / 400.0f + i);
          break;
        }
      }
    }
  }

  // an event: the far half (front false: before the Starlit) or the near one
  void drawEvent(SF32Display& d, unsigned long t, bool front) {
    const float p = t / (float)EV_MS[_ev];
    const ColorVal glow = _shiny ? EV_GOLD : EV_SKYBLUE;
    if (front) d.pushClip(0, SKY_Y0, UI_W, SKY_Y1 - SKY_Y0);
    switch (_ev) {
      case EV_STAR: {  // a falling star: warm, a sparkling head, a short tail and sparks behind (tap it)
        if (!front) break;
        if (_caught) { burst(d, _catch_x, _catch_y, (millis() - _caught_ms) / 900.0f); break; }
        float x, y;
        starPos(t, x, y);
        const ColorVal warm = rgb(0xFF, 0xE0, 0x8A), ember = rgb(0xD8, 0x8A, 0x40);
        for (int k = 4; k >= 1; k--) {
          d.setColor(k == 1 ? EV_WHITE : (k == 2 ? warm : ember));
          d.drawLineAA(x - (k - 1) * 3.4f, y - (k - 1) * 0.8f, x - k * 3.4f, y - k * 0.8f, 1.9f - k * 0.35f);
        }
        d.setColor(EV_GOLD);
        for (int j = 0; j < 3; j++) if (((t / 140) + j) % 3) {
          float sx = x - 7 - j * 5.5f, sy = y - 1.5f + sinf(t / 120.0f + j * 2) * 2.2f;
          d.drawLineAA(sx, sy, sx, sy, 1.0f - j * 0.2f);
        }
        d.fillSoft(x, y, 7, 7, _shiny ? EV_GOLD : warm, 10);
        float r = 4.2f + sinf(t / 90.0f) * 0.9f;
        d.setColor(EV_WHITE);
        sparkle(d, x, y, r);
        d.drawLineAA(x - r * 0.45f, y - r * 0.45f, x + r * 0.45f, y + r * 0.45f, 0.6f);
        d.drawLineAA(x - r * 0.45f, y + r * 0.45f, x + r * 0.45f, y - r * 0.45f, 0.6f);
        d.fillSoft(x, y, 2, 2, EV_WHITE, 15);
        break;
      }
      case EV_PEBBLE: {  // a pebble bouncing and rolling along the ground in front of it
        if (!front) break;
        float x = UI_W + 8 - p * (UI_W + 16), hop = fabsf(sinf(p * 3.1416f * 5)) * 16 * (1 - p * 0.5f), y = 77 - hop;
        contact(d, x, 81.5f, 5.5f, hop / 18);
        halo(d, x, y, 9);
        float rot = -x / 4.0f;
        d.fillShaded(x, y, 4.2f, 3.7f, _shiny ? EV_GOLD : EV_GREY, 0.45f, rot);
        d.setColor(shade(_shiny ? EV_GOLD : EV_GREY, 0.55f));
        d.drawLineAA(x + cosf(rot) * 1.9f, y + sinf(rot) * 1.6f, x + cosf(rot) * 1.9f, y + sinf(rot) * 1.6f, 1.1f);
        d.drawLineAA(x + cosf(rot + 2.4f) * 2.2f, y + sinf(rot + 2.4f) * 1.8f, x + cosf(rot + 2.4f) * 2.2f, y + sinf(rot + 2.4f) * 1.8f, 0.8f);
        break;
      }
      case EV_CLOUD: {  // a puffy cloud comes over its head (behind its antennae), rains on it, moves on
        float x = p < 0.25f ? -26 + p / 0.25f * (UI_CX + 26) :
                  (p > 0.75f ? UI_CX + (p - 0.75f) / 0.25f * (UI_W - UI_CX + 26) : UI_CX + sinf((p - 0.25f) * 6) * 3);
        const float y = 31;
        if (!front) {
          halo(d, x, y, 18);
          const ColorVal light = _shiny ? EV_GOLD : rgb(0xC8, 0xD2, 0xE0), dark = _shiny ? shade(EV_GOLD, 0.6f) : rgb(0x84, 0x90, 0xA8);
          d.fillShaded(x + 1, y + 2.4f, 12.5f, 3.2f, dark, 0.1f);
          d.fillShaded(x - 9, y + 0.5f, 5.2f, 4.0f, light, 0.15f);
          d.fillShaded(x + 10, y + 0.8f, 4.6f, 3.6f, light, 0.15f);
          d.fillShaded(x + 4, y - 2.0f, 6.0f, 5.2f, light, 0.2f);
          d.fillShaded(x - 3, y - 3.0f, 6.6f, 5.6f, light, 0.2f);
          break;
        }
        if (p < 0.2f || p > 0.8f) break;
        for (int k = 0; k < 7; k++) {
          float dx = x - 10 + k * 3.4f, q = ((t + k * 137) % 520) / 520.0f;
          bool head = fabsf(dx - UI_CX) < 15;
          float end = head ? 41 : 70, dy = y + 5 + q * (end - y - 5);
          d.setColor(glow);
          if (head && q > 0.85f) {  // a splash on its head
            d.drawLineAA(dx - 1.8f, end - 1.5f, dx - 1.8f, end - 1.5f, 0.8f);
            d.drawLineAA(dx + 1.8f, end - 1.5f, dx + 1.8f, end - 1.5f, 0.8f);
          } else d.drawLineAA(dx, dy, dx - 0.6f, dy + 3.4f, 0.9f);
        }
        break;
      }
      case EV_BUBBLES: {  // glow bubbles rising (tap to pop): a tint, a two-tone rim, a glint
        if (!front) break;
        for (int i = 0; i < 5; i++) {
          if (_popped & (1 << i)) continue;
          float x, y, r;
          if (!bubblePos(i, t, x, y, r)) continue;
          halo(d, x, y, r + 4);
          d.fillSoft(x, y, r, r, glow, 3);
          d.setColor(_shiny ? EV_GOLD : EV_SKYBLUE);
          iconArc(d, x, y, r, 150, 390, 0.9f);
          d.setColor(_shiny ? EV_WHITE : rgb(0xF0, 0xA8, 0xE0));
          iconArc(d, x, y, r, 30, 150, 0.9f);
          d.setColor(EV_WHITE);
          iconArc(d, x, y, r * 0.62f, 200, 250, 0.8f);
        }
        break;
      }
      case EV_COMET: {  // slow, high, behind it: a glowing head and a long plume fading out
        if (front) break;
        float x = UI_W + 20 - p * (UI_W + 60), y = 27 + p * 12;
        for (int k = 13; k >= 1; k--) {
          float tx = x + k * 3.0f, ty = y - k * 0.8f;
          d.fillSoft(tx, ty, 1.6f + k * 0.34f, 1.2f + k * 0.24f, k < 4 ? EV_WHITE : glow, 12 - k * 4 / 5);
          if (k % 2) d.fillSoft(tx + 1, ty + 1.5f + k * k * 0.03f, 1.2f + k * 0.3f, 1.0f + k * 0.2f, rgb(0xA0, 0xB8, 0xD0), 6 - k / 3);  // (a fainter dust tail)
        }
        d.fillSoft(x, y, 7, 7, glow, 10);
        d.fillSoft(x, y, 2.8f, 2.8f, EV_WHITE, 15);
        break;
      }
      case EV_SATELLITE: {  // a satellite crossing behind it: solar panels that glint, a blinking light
        if (front) break;
        float x = -16 + p * (UI_W + 32), y = 30 - sinf(p * 3.1416f) * 4;
        halo(d, x, y, 14);
        for (int s = -1; s <= 1; s += 2) {
          float a = x + s * 4.5f, b = x + s * 13.5f;
          d.setColor(EV_GREY);
          d.drawLineAA(x + s * 2.5f, y, a, y, 0.8f);
          d.setColor(shade(_shiny ? EV_GOLD : rgb(0x30, 0x58, 0xC0), 0.8f + 0.35f * sinf(t / 500.0f + s)));
          d.fillTriangle(a, y - 3, b, y - 3, b, y + 3);
          d.fillTriangle(a, y - 3, b, y + 3, a, y + 3);
          d.setColor(rgb(0x80, 0xA8, 0xF0));
          d.drawLineAA((a + b) / 2, y - 3, (a + b) / 2, y + 3, 0.35f);
          d.drawLineAA(a, y, b, y, 0.35f);
        }
        d.fillShaded(x, y, 3.0f, 2.6f, _shiny ? EV_GOLD : rgb(0xC8, 0xCC, 0xD4), 0.8f);
        d.setColor(EV_GREY);
        d.drawLineAA(x, y - 2.4f, x + 1.6f, y - 5.2f, 0.5f);
        if ((t / 500) % 2) { d.fillSoft(x + 1.6f, y - 5.2f, 3, 3, THEME_RED, 10); d.setColor(THEME_RED); d.drawLineAA(x + 1.6f, y - 5.2f, x + 1.6f, y - 5.2f, 1.2f); }
        break;
      }
      case EV_UFO: {  // comes down over it, shines a soft friendly beam, goes back up
        if (!front) break;
        float y = p < 0.25f ? 12 + p / 0.25f * 18 : (p > 0.8f ? 30 - (p - 0.8f) / 0.2f * 30 : 30);
        float x = UI_CX + sinf(t / 500.0f) * 6;
        if (p > 0.3f && p < 0.78f) {
          float on = fminf(1, fminf((p - 0.3f) / 0.06f, (0.78f - p) / 0.06f));
          for (int k = 0; k < 6; k++) d.fillSoft(x, y + 8 + k * 5.5f, 4 + k * 1.9f, 4.2f, _shiny ? EV_GOLD : rgb(0xFF, 0xF4, 0xC0), (int)(7 * on + 0.5f));  // (a warm light: green wouldn't show on it)
        }
        halo(d, x, y, 18);
        d.fillShaded(x, y - 2.6f, 5.8f, 4.6f, EV_SKYBLUE, 0.8f);
        d.fillShaded(x, y + 1.2f, 14, 3.8f, _shiny ? EV_GOLD : EV_GREY, 0.6f);
        d.fillShaded(x, y + 3.2f, 7.5f, 1.5f, shade(EV_GREY, 0.55f), 0.2f);
        for (int k = -2; k <= 2; k++) {
          ColorVal c = ((t / 220 + k + 3) % 3) ? EV_GOLD : THEME_RED;
          d.fillSoft(x + k * 5.2f, y + 2.2f, 2.2f, 2.2f, c, 9);
          d.setColor(c);
          d.drawLineAA(x + k * 5.2f, y + 2.2f, x + k * 5.2f, y + 2.2f, 1.2f);
        }
        break;
      }
      case EV_AURORA: {  // soft curtains of light behind it, green below and violet above, shimmering
        if (front) break;
        float a = p < 0.2f ? p / 0.2f : (p > 0.8f ? (1 - p) / 0.2f : 1);
        if (a < 0.08f) break;
        const int n = UI_W / 12 + 1;  // (wide, overlapping: one sheet of light, not stripes; and light to draw)
        for (int i = 0; i < n; i++) {
          float x = i * (float)UI_W / (n - 1), base = 44 + sinf(i * 0.5f + t / 1100.0f) * 3;
          float ry = 11 + 3 * sinf(i * 0.9f + t / 800.0f), sh = 0.6f + 0.4f * sinf(i * 1.7f + t / 350.0f);
          d.fillSoft(x, base - ry * 0.4f, 7.5f, ry, _shiny ? EV_GOLD : EV_AURORA_G, (int)(10 * a * sh + 0.5f));
          if (i % 2 == 0) d.fillSoft(x + 6, base - ry * 1.25f, 11.0f, ry * 0.6f, _shiny ? rgb(0xFF, 0xF0, 0xB0) : EV_AURORA_P, (int)(7 * a * sh + 0.5f));
        }
        break;
      }
      case EV_SHOWER: {  // a meteor shower behind it: streaks from the upper right, several at once
        if (front) break;
        for (int k = 0; k < 12; k++) {
          float st = k * 450.0f, life = 700;
          if (t < st || t > st + life) continue;
          uint32_t h = _seed ^ ((uint32_t)(k + 1) * 2654435761u);
          h ^= h >> 13;
          float q = (t - st) / life, f = q < 0.2f ? q / 0.2f : 1 - (q - 0.2f) / 0.8f;
          float x = 10 + h % (UI_W + 4) - q * 28, y = SKY_Y0 + 1 + (h >> 8) % 14 + q * 12;
          for (int j = 2; j >= 0; j--) {
            d.setColor(j == 0 ? (_shiny ? EV_GOLD : EV_WHITE) : shade(EV_SKYBLUE, j == 1 ? 0.9f : 0.5f));
            d.drawLineAA(x + j * 5.0f, y - j * 2.1f, x + (j + 1) * 5.0f, y - (j + 1) * 2.1f, (1.4f - j * 0.38f) * f + 0.1f);
          }
          d.fillSoft(x, y, 2.8f, 2.8f, _shiny ? EV_GOLD : EV_WHITE, (int)(10 * f + 0.5f));
        }
        break;
      }
      case EV_WANDERER: {  // another Starlit, made up (a "?" over it: no node of the mesh), comes and goes
        if (!front) break;
        float x = p < 0.3f ? UI_W + 20 - (p / 0.3f) * (UI_W + 20 - (UI_CX + 38)) :
                  (p > 0.75f ? UI_CX + 38 + (p - 0.75f) / 0.25f * (UI_W + 20 - (UI_CX + 38)) : UI_CX + 38);
        float bob = fabsf(sinf(t / 180.0f)) * -2.5f;
        halo(d, x, 60, 20);
        pet.draw(d, x, 62 + bob, 0.6f, false, _seed | 1, -1, 0);
        d.setColor(_shiny ? EV_GOLD : EV_WHITE);
        d.setTextSize(1);
        d.drawTextCentered((int)x, 33, "?");
        break;
      }
    }
    if (front && _shiny && (t / 300) % 2) { d.setColor(EV_GOLD); sparkle(d, 10 + (t / 37) % (UI_W - 20), 26 + (t / 53) % 18, 1.8f); }
    if (front) d.popClip();
  }
};
static StarlitEvents starlit_events;

#ifdef SF32_REMOTE_TOUCH
// debug builds: remote.py / usbcmd "petroll N": a roll now (N 1-20, 0 random)
extern "C" { volatile int sf32_pet_roll = -1; }  // (-2: evreset, the journal cleared)
#endif

#ifdef TDECK_SHOT
extern "C" { volatile bool sf32_frame_log = false; }  // (debug: framelog 1: FRAMET, FRAMEB, PETFPS every 2 s: UITask.cpp, ui_home.inc)
#ifdef VESPER_TDECK
extern "C" volatile unsigned long sf32_prim_us[4];  // (SF32Display.cpp: time in its shapes, debug PETPRIM)
#endif
#endif
