// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// The two circle clock faces (2026-12-09): Magic circle and Elemental (the Magic / Alchemy themes'
// own, offered with every theme). Only their line-work is here, drawn through a small canvas
// (color, line, ring colour) so the same code renders on the PC for previews; the time digits
// are drawn by HomeScreen.
//
// The no-religion rule shapes them: rings, dots, arcs, spokes and single plain polygons only (one
// triangle, one square); no stars made of overlapping polygons, no crosses or crescents, no
// script-like glyphs. The element triangles (fire, air, water, earth) are plain triangles.
//
// Motion (Clock > Motion): Gentle: the outer ring (Magic) or the square (Elemental) turns slowly,
// the marks pulse (Elemental: a spark goes round). Full: more movement: a counter-turning ring,
// sparks travelling round, a ripple as each minute starts.
// Both at ~12 frames a second, driven by millis (smooth whatever the clock does).

struct FaceTime { int hour, min, sec; uint32_t ms; bool full; };

#define FACE_PI2 6.2831853f

template <class C> static void faceCircle(C& c, float cx, float cy, float r, float w, int seg = 48) {
  float px = cx, py = cy - r;
  for (int i = 1; i <= seg; i++) {
    float a = i * FACE_PI2 / seg, x = cx + sinf(a) * r, y = cy - cosf(a) * r;
    c.line(px, py, x, y, w);
    px = x; py = y;
  }
}
template <class C> static void faceArc(C& c, float cx, float cy, float r, float a0, float a1, float w) {
  int seg = (int)(fabsf(a1 - a0) / 0.12f) + 1;
  float px = cx + sinf(a0) * r, py = cy - cosf(a0) * r;
  for (int i = 1; i <= seg; i++) {
    float a = a0 + (a1 - a0) * i / seg, x = cx + sinf(a) * r, y = cy - cosf(a) * r;
    c.line(px, py, x, y, w);
    px = x; py = y;
  }
}
template <class C> static void faceDot(C& c, float x, float y, float w) { c.line(x, y, x, y, w); }
// a regular polygon (n sides) on radius r, turned by rot
template <class C> static void facePoly(C& c, float cx, float cy, float r, int n, float rot, float w) {
  float px = cx + sinf(rot) * r, py = cy - cosf(rot) * r;
  for (int i = 1; i <= n; i++) {
    float a = rot + i * FACE_PI2 / n, x = cx + sinf(a) * r, y = cy - cosf(a) * r;
    c.line(px, py, x, y, w);
    px = x; py = y;
  }
}

// ---- Magic circle: in the theme's ring colours (Magic: violet, gold, cyan) ----
template <class C> static void drawMagicCircle(C& c, float cx, float cy, float R, const FaceTime& t) {
  float secs = t.ms / 1000.0f;
  float turn = secs * FACE_PI2 / 150.0f;             // the outer band: a turn every 2.5 min
  float pulse = 0.78f + 0.22f * sinf(secs * FACE_PI2 / 4.0f);
  float hue = t.hour * 30 + t.min * 0.5f;            // the colours drift through the day (as Color)
  // the outer band: two rings, marks between them (dots, dashes, small arcs: an invented pattern)
  c.color(c.ring(hue, 0.7f, 0.55f));
  faceCircle(c, cx, cy, R, 1.1f, 64);
  faceCircle(c, cx, cy, R - 7, 0.8f, 64);
  for (int i = 0; i < 24; i++) {
    float a = turn + i * FACE_PI2 / 24, rr = R - 3.5f;
    float x = cx + sinf(a) * rr, y = cy - cosf(a) * rr;
    c.color(c.ring(hue + i * 15, 0.75f, pulse));
    int k = i % 3;
    if (k == 0) faceDot(c, x, y, 2.0f);
    else if (k == 1) c.line(cx + sinf(a) * (R - 1.5f), cy - cosf(a) * (R - 1.5f), cx + sinf(a) * (R - 5.5f), cy - cosf(a) * (R - 5.5f), 1.0f);
    else faceArc(c, cx, cy, rr, a - 0.06f, a + 0.06f, 1.0f);
  }
  // Full: a middle ring turning the other way, with dots
  float r2 = R - 14;
  if (t.full) {
    c.color(c.ring(hue + 120, 0.7f, 0.45f));
    faceCircle(c, cx, cy, r2, 0.8f, 56);
    for (int i = 0; i < 12; i++) {
      float a = -turn * 1.6f + i * FACE_PI2 / 12;
      faceDot(c, cx + sinf(a) * r2, cy - cosf(a) * r2, i % 2 ? 1.4f : 2.2f);
    }
  }
  // the minutes: 60 points just inside the band, lit up to now
  float rm = R - 10;
  for (int i = 0; i < 60; i++) {
    float a = i * FACE_PI2 / 60;
    bool lit = i <= t.min;
    c.color(c.ring(hue + i * 6, 0.8f, lit ? 1.0f : 0.22f));
    faceDot(c, cx + sinf(a) * rm, cy - cosf(a) * rm, lit ? (i % 5 ? 1.6f : 2.4f) : 1.2f);
  }
  // the hour: a bright point with a short arc behind it
  float ha = ((t.hour % 12) + t.min / 60.0f) * FACE_PI2 / 12, rh = R - 14;
  c.color(c.ring(hue + 180, 0.6f, 1.0f));
  faceArc(c, cx, cy, rh, ha - 0.35f, ha, 1.3f);
  faceDot(c, cx + sinf(ha) * rh, cy - cosf(ha) * rh, 3.4f);
  // one triangle, faint, behind the time (turns slowly the other way)
  c.color(c.ring(hue + 60, 0.6f, 0.22f + 0.1f * pulse));
  facePoly(c, cx, cy, R - 20, 3, -turn * 0.5f, 0.9f);
  // Full: three sparks running round the outer band, and a ripple as the minute starts
  if (t.full) {
    for (int k = 0; k < 3; k++) {
      float a = secs * FACE_PI2 / 9.0f + k * FACE_PI2 / 3;
      c.color(c.ring(hue + k * 120, 0.5f, 1.0f));
      faceArc(c, cx, cy, R - 3.5f, a - 0.22f, a, 1.0f);
      faceDot(c, cx + sinf(a) * (R - 3.5f), cy - cosf(a) * (R - 3.5f), 2.6f);
    }
    float into = t.sec + (t.ms % 1000) / 1000.0f;  // seconds into the minute
    if (into < 1.6f) {
      float f = into / 1.6f;
      c.color(c.ring(hue, 0.6f, 1.0f - f));
      faceCircle(c, cx, cy, 6 + f * (R - 10), 1.2f, 40);
    }
  }
}

// ---- Elemental (transmutation): the four elements round a circle, each 6 hours of the day ----
// 00-06 water, 06-12 air, 12-18 fire, 18-24 earth. The circle turns once a day so the element of
// the hour moves to the top and glows. Its colours are the elements' own, whatever the theme (the
// face means them); the line-work is the theme's accent.
static const ColorVal ELEM_COL[4] = {
  (ColorVal)(((0x3D & 0xF8) << 8) | ((0xA5 & 0xFC) << 3) | (0xFF >> 3)),  // water
  (ColorVal)(((0xE6 & 0xF8) << 8) | ((0xF0 & 0xFC) << 3) | (0xFF >> 3)),  // air
  (ColorVal)(((0xFF & 0xF8) << 8) | ((0x7A & 0xFC) << 3) | (0x3D >> 3)),  // fire
  (ColorVal)(((0x9C & 0xF8) << 8) | ((0xCB & 0xFC) << 3) | (0x5A >> 3)),  // earth
};
static const char* const ELEM_NAME[4] = {"Water", "Air", "Fire", "Earth"};
static int elementNow(int hour) { return (hour / 6) & 3; }

// an element's triangle at x, y (s: half its size): fire and air point up, water and earth down;
// air and earth have a bar across
template <class C> static void elementGlyph(C& c, int e, float x, float y, float s, float w) {
  float d = (e == 2 || e == 1) ? -1 : 1;  // -1: pointing up
  float ax = x, ay = y + d * s, bx = x - s * 0.9f, by = y - d * s * 0.6f, qx = x + s * 0.9f, qy = by;
  c.line(ax, ay, bx, by, w); c.line(bx, by, qx, qy, w); c.line(qx, qy, ax, ay, w);
  if (e == 1 || e == 3) {  // the bar
    float yb = y + d * s * 0.15f, half = s * 0.75f;
    c.line(x - half, yb, x + half, yb, w);
  }
}

template <class C> static void drawElemental(C& c, float cx, float cy, float R, const FaceTime& t, ColorVal accent) {
  float secs = t.ms / 1000.0f;
  float pulse = 0.75f + 0.25f * sinf(secs * FACE_PI2 / 3.0f);
  int now_e = elementNow(t.hour);
  float day = (t.hour + t.min / 60.0f) / 24.0f;  // the circle's turn: the hour's element at the top
  float base = -(day - 0.125f) * FACE_PI2;      // (an element's 6 hours centred on its place)
  ColorVal ec = ELEM_COL[now_e];
  // the rings
  c.color(c.mix(0, accent, 0.6f));
  faceCircle(c, cx, cy, R, 1.1f, 64);
  faceCircle(c, cx, cy, R - 4, 0.7f, 64);
  // the minutes: 60 points, lit in the element's colour up to now
  for (int i = 0; i < 60; i++) {
    float a = i * FACE_PI2 / 60;
    bool lit = i <= t.min;
    c.color(lit ? ec : c.mix(0, accent, 0.25f));
    faceDot(c, cx + sinf(a) * (R - 2), cy - cosf(a) * (R - 2), lit ? (i % 5 ? 1.5f : 2.3f) : 1.1f);
  }
  // the four elements on an inner ring, joined by one square (its corners at the elements)
  float re = R - 10;  // (the elements clear the time's digits at 3 and 9 o'clock)
  // the square drifts round between them (Gentle too since 2026-12-10, the user's ask: the face
  // hardly moved; a turn every 6 min, Full every 4)
  float sq = secs * FACE_PI2 / (t.full ? 240.0f : 360.0f);
  c.color(c.mix(0, accent, 0.35f));
  faceCircle(c, cx, cy, re, 0.7f, 56);
  facePoly(c, cx, cy, re, 4, base + sq, 0.8f);
  for (int e = 0; e < 4; e++) {
    float a = base + e * FACE_PI2 / 4;
    float x = cx + sinf(a) * re, y = cy - cosf(a) * re;
    bool on = e == now_e;
    c.color(on ? ELEM_COL[e] : c.mix(0, ELEM_COL[e], 0.4f));
    float s = on ? 5.2f + (t.full ? 0.8f : 0.5f) * pulse : 4.0f;  // the hour's element breathes
    elementGlyph(c, e, x, y, s, on ? 1.3f : 0.9f);
    if (on) {  // its glow: a ring that breathes
      c.color(c.mix(0, ELEM_COL[e], 0.5f * pulse));
      faceCircle(c, x, y, s + 3.5f, 0.8f, 20);
    }
  }
  // Gentle: one spark along the square (Full: four, and a ripple as the minute starts)
  if (!t.full) {
    float f = fmodf(secs / 4.0f, 4.0f);  // a side every 4 s, round the square
    int side = (int)f;
    f -= side;
    float a0 = base + sq + side * FACE_PI2 / 4, a1 = a0 + FACE_PI2 / 4;
    float x0 = cx + sinf(a0) * re, y0 = cy - cosf(a0) * re, x1 = cx + sinf(a1) * re, y1 = cy - cosf(a1) * re;
    c.color(c.mix(0, ec, 0.85f));
    faceDot(c, x0 + (x1 - x0) * f, y0 + (y1 - y0) * f, 1.8f);
  }
  if (t.full) {
    for (int k = 0; k < 4; k++) {
      float f = fmodf(secs / 2.5f + k * 0.25f, 1.0f);   // a quarter of the way round each
      int side = k;
      float a0 = base + sq + side * FACE_PI2 / 4, a1 = a0 + FACE_PI2 / 4;
      float x0 = cx + sinf(a0) * re, y0 = cy - cosf(a0) * re, x1 = cx + sinf(a1) * re, y1 = cy - cosf(a1) * re;
      c.color(c.mix(0, ec, 1.0f - f * 0.5f));
      faceDot(c, x0 + (x1 - x0) * f, y0 + (y1 - y0) * f, 2.0f);
    }
    float into = t.sec + (t.ms % 1000) / 1000.0f;
    if (into < 1.6f) {
      float f = into / 1.6f;
      c.color(c.mix(0, ec, 1.0f - f));
      faceCircle(c, cx, cy, 6 + f * (R - 8), 1.2f, 40);
    }
  }
}

// ---- on the board ----
#ifndef FACE_PREVIEW  // (the PC preview: scratch harness, just the drawing above)
struct DisplayCanvas {
  SF32Display& d;
  void color(ColorVal c) { d.setColor(c); }
  void line(float x0, float y0, float x1, float y1, float w) { d.drawLineAA(x0, y0, x1, y1, w); }
  ColorVal ring(float deg, float sat, float val) { return ringColor(deg, sat, val); }
  ColorVal mix(ColorVal a, ColorVal b, float t) { return mix565(a, b, t); }
};

// Clock > Motion: 0 Gentle, 1 Full (its own file: the UI settings file isn't grown for it)
#define FACE_MOTION_FILE "/vesper_motion"
static uint8_t g_face_motion = 0;
static void faceMotionLoad() {
  File f = InternalFS.open(FACE_MOTION_FILE, "r");
  uint8_t v = 0;
  if (f) { if (f.read(&v, 1) == 1 && v <= 1) g_face_motion = v; f.close(); }
}
static void faceMotionSave() {
  File f = InternalFS.open(FACE_MOTION_FILE, "w", true);
  if (f) { f.write(&g_face_motion, 1); f.close(); }
}
#endif
