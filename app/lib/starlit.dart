// A node's Starlit, as its board draws it: the look from the public key (src/vesper/Pet.cpp: seedOf,
// lookOf) and the drawing (src/companion_ui/ui_pet.inc, PetGame::draw), shape for shape, so the one here
// is the one on the board. Change them together (test/starlit_test.dart holds looks worked out by
// the board's code). Lengths are the board's units; the caller scales the canvas.

import 'dart:math';
import 'dart:ui' as ui;

import 'package:flutter/foundation.dart';
import 'package:flutter/painting.dart';

const _u32 = 0xFFFFFFFF;

enum StarlitKind { drake, fluff, glimmer, ember }

enum StarlitTop { horns, crystal, stalks, flame }

enum StarlitTail { spade, comet, flame, none }

enum StarlitWing { none, back, petal }

int starlitSeed(Uint8List publicKey) {
  var h = 2166136261;
  for (var i = 0; i < 32; i++) {
    h = ((h ^ publicKey[i]) * 16777619) & _u32;
  }
  return h != 0 ? h : 1;
}

class StarlitLook {
  final int seed;
  late final StarlitKind kind;
  late final int colour, eyes, head, build, marks;
  late final StarlitTop top;
  late final StarlitTail tail;
  late final StarlitWing wing;

  StarlitLook(this.seed) {
    colour = seed & 7;
    final k = (seed >> 3) & 3;
    kind = StarlitKind.values[k];
    eyes = (seed >> 9) & 3;
    head = (seed >> 12) % 5;
    build = (seed >> 15) % 5;
    var mx = (seed * 2246822519) & _u32;
    mx ^= mx >> 15;
    mx = (mx * 3266489917) & _u32;
    mx ^= mx >> 13;
    int pick(int own, int n, int sh) => (mx >> sh) & 1 != 0 ? own : (own + 1 + (mx >> (sh + 1)) % (n - 1)) % n;
    top = StarlitTop.values[pick(k, 4, 0)];
    final g = kind == StarlitKind.glimmer;
    tail = g ? StarlitTail.none : StarlitTail.values[pick(const [0, 1, 3, 2][k], 3, 3)];
    wing = g ? StarlitWing.petal : StarlitWing.values[pick(const [1, 0, 2, 0][k], 3, 6)];
    marks = (mx >> 9) % 3;
  }

  factory StarlitLook.of(Uint8List publicKey) => StarlitLook(starlitSeed(publicKey));

  String get id => '${kind.name} $colour $eyes $head $build ${top.name} ${tail.name} ${wing.name} $marks';
}

enum StarlitReaction { none, petted, playing, booped }

// What it's doing at a moment: [t] ms since it was shown; a reaction with its start
class StarlitPose {
  final int t;
  final StarlitReaction reaction;
  final int reactionAt, reactionLen;
  final bool still, asleep, mail, happy;
  final int hashSize; // its node's path-hash size (1-3: the ring round it; 0: not known)
  const StarlitPose(
      {this.t = 0,
      this.reaction = StarlitReaction.none,
      this.reactionAt = 0,
      this.reactionLen = 1,
      this.still = false,
      this.asleep = false,
      this.mail = false,
      this.happy = false,
      this.hashSize = 0});
}

Color _hsv(double h, double s, double v) {
  h %= 360;
  final c = v * s, x = c * (1 - ((h / 60) % 2 - 1).abs()), m = v - c;
  final (r, g, b) = switch (h ~/ 60) {
    0 => (c, x, 0.0),
    1 => (x, c, 0.0),
    2 => (0.0, c, x),
    3 => (0.0, x, c),
    4 => (x, 0.0, c),
    _ => (c, 0.0, x),
  };
  return Color.fromARGB(255, ((r + m) * 255).toInt(), ((g + m) * 255).toInt(), ((b + m) * 255).toInt());
}

// The lit ball every solid part is: drawn once a colour and gloss, then stretched. The board shades
// each pixel by which way it faces, and that only depends on where it is on the ball.
class _Balls {
  static const _n = 160, _edge = 1.03;
  static final Map<(int, double), ui.Image?> _made = {};
  static final ValueNotifier<int> ready = ValueNotifier(0);

  static ui.Image? get(Color c, double gloss) {
    final key = (c.toARGB32(), gloss);
    if (_made.containsKey(key)) return _made[key];
    _made[key] = null;
    ui.decodeImageFromPixels(_pixels(c, gloss), _n, _n, ui.PixelFormat.rgba8888, (i) {
      _made[key] = i;
      ready.value++;
    });
    return null;
  }

  static Uint8List _pixels(Color c, double gloss) {
    final out = Uint8List(_n * _n * 4);
    final base = [c.r * 255, c.g * 255, c.b * 255];
    for (var y = 0; y < _n; y++) {
      for (var x = 0; x < _n; x++) {
        final nx = ((x + 0.5) / _n * 2 - 1) * _edge, ny = ((y + 0.5) / _n * 2 - 1) * _edge, d2 = nx * nx + ny * ny;
        final a = ((1 - sqrt(d2)) * _n / 2 / _edge + 0.5).clamp(0.0, 1.0);
        if (a <= 0) continue;
        final nz = d2 < 1 ? sqrt(1 - d2) : 0.0;
        final lam = max(0.0, -0.45 * nx - 0.62 * ny + 0.64 * nz);
        final shade = 0.38 + 0.72 * lam + (ny > 0 ? 0.10 * ny * (1 - nz) : 0);
        final add = pow(max(0.0, -0.2 * nx - 0.276 * ny + 0.94 * nz), 32) * gloss * 230;
        final at = (y * _n + x) * 4;
        for (var k = 0; k < 3; k++) {
          out[at + k] = (min(255.0, base[k] * shade + add) * a).round();
        }
        out[at + 3] = (a * 255).round();
      }
    }
    return out;
  }
}

// (a ball drawn the first time is ready a moment later: listen to this to paint again)
Listenable get starlitReady => _Balls.ready;

class _Pen {
  final Canvas canvas;
  _Pen(this.canvas);
  Color color = const Color(0xFFFFFFFF);

  void line(double x0, double y0, double x1, double y1, double width) {
    if (width <= 0) return;
    final p = Paint()
      ..color = color
      ..isAntiAlias = true;
    if (x0 == x1 && y0 == y1) {
      canvas.drawCircle(Offset(x0, y0), width / 2, p);
    } else {
      canvas.drawLine(Offset(x0, y0), Offset(x1, y1), p..strokeWidth = width..strokeCap = StrokeCap.round);
    }
  }

  void soft(double cx, double cy, double rx, double ry, Color c, num alpha) {
    if (rx <= 0 || ry <= 0 || alpha <= 0) return;
    final a = min(1.0, alpha / 15);
    const at = [0.0, 0.2, 0.4, 0.6, 0.8, 1.0];
    canvas
      ..save()
      ..translate(cx, cy)
      ..scale(rx, ry)
      ..drawCircle(
          Offset.zero,
          1,
          Paint()
            ..shader = ui.Gradient.radial(
                Offset.zero, 1, [for (final d in at) c.withValues(alpha: a * (1 - d * d) * (1 - d * d))], at))
      ..restore();
  }

  void ball(double cx, double cy, double rx, double ry, Color c, double gloss, [double rot = 0]) {
    if (rx <= 0 || ry <= 0) return;
    // the ball's own directions stay the screen's (the light is), only its outline turns: R D R^-1
    final cr = cos(rot), sr = sin(rot);
    final m = Float64List(16);
    m[0] = rx * cr * cr + ry * sr * sr;
    m[1] = m[4] = (rx - ry) * cr * sr;
    m[5] = rx * sr * sr + ry * cr * cr;
    m[10] = m[15] = 1;
    m[12] = cx;
    m[13] = cy;
    canvas
      ..save()
      ..transform(m);
    final i = _Balls.get(c, gloss);
    if (i == null) {
      canvas.drawCircle(Offset.zero, 1, Paint()..color = c);
    } else {
      canvas.drawImageRect(i, Rect.fromLTWH(0, 0, i.width.toDouble(), i.height.toDouble()),
          Rect.fromCircle(center: Offset.zero, radius: _Balls._edge), Paint()..filterQuality = FilterQuality.medium);
    }
    canvas.restore();
  }

  // a short curve: up ("^") or down (a smile, a closed eye)
  void arc(double cx, double cy, double r, bool down, double width) {
    final p = Path();
    for (var i = 0; i <= 6; i++) {
      final a = pi * (0.1 + 0.8 * i / 6), x = cx - cos(a) * r, y = cy + (down ? 1 : -1) * sin(a) * r * 0.55;
      i == 0 ? p.moveTo(x, y) : p.lineTo(x, y);
    }
    canvas.drawPath(
        p,
        Paint()
          ..color = color
          ..style = PaintingStyle.stroke
          ..strokeWidth = width
          ..strokeCap = StrokeCap.round
          ..strokeJoin = StrokeJoin.round);
  }

  void sparkle(double x, double y, double r, Color c) {
    if (r <= 0.2) return;
    color = c;
    line(x - r, y, x + r, y, 0.7);
    line(x, y - r, x, y + r, 0.7);
  }

  void star(double x, double y, double r, Color c) {
    color = c;
    for (var i = 0; i < 5; i++) {
      final a = -1.5708 + i * 1.2566;
      line(x, y, x + cos(a) * r, y + sin(a) * r, r * 0.42);
    }
    line(x, y, x, y, r * 0.75);
  }

  void heart(double x, double y, double r, Color c) => canvas.drawPath(
      Path()
        ..moveTo(x, y + r * 1.5)
        ..cubicTo(x - r * 2.1, y + r * 0.2, x - r * 1.0, y - r * 1.3, x, y - r * 0.25)
        ..cubicTo(x + r * 1.0, y - r * 1.3, x + r * 2.1, y + r * 0.2, x, y + r * 1.5),
      Paint()..color = c);
}

bool _blinking(int t, int seed) {
  final slot = t ~/ 4000, r = ((slot * 2654435761) & _u32) ^ seed, at = slot * 4000 + r % 3000;
  return t >= at && t < at + 140;
}

// [cx], [cy]: its middle (its feet are 22 [size] below); [accent], [alert]: the app's look
void drawStarlit(Canvas canvas, StarlitLook lk, StarlitPose pose,
    {required double cx, required double cy, double size = 1.08, required Color accent, required Color alert}) {
  final d = _Pen(canvas);
  const white = Color(0xFFFFFFFF), ink = Color(0xFF181820);
  final hue = const [155.0, 22.0, 268.0, 205.0, 352.0, 45.0, 120.0, 300.0][lk.colour];
  final k = lk.kind, sd0 = lk.seed;
  final body = _hsv(hue, 0.45, 0.95), deep = _hsv(hue, 0.55, 0.72), belly = _hsv(hue, 0.14, 1);
  final pink = _hsv(350, 0.38, 1);
  final iris = _hsv(const [38.0, 268.0, 178.0, 22.0][lk.eyes], lk.eyes == 3 ? 0.55 : 0.62, lk.eyes == 3 ? 0.62 : 0.95);
  final star = _hsv(hue + 200, 0.35, 1);

  final still = pose.still, t = still ? 0 : pose.t;
  final rk = pose.reaction == StarlitReaction.none ? 1.0 : (pose.t - pose.reactionAt) / pose.reactionLen;
  final react = still || rk < 0 || rk >= 1 ? StarlitReaction.none : pose.reaction;
  final petted = react == StarlitReaction.petted, booped = react == StarlitReaction.booped, playing = react == StarlitReaction.playing;
  final sleepy = pose.asleep, mail = pose.mail && !sleepy;

  // ---- animation ----
  double wave(num ms, [double ph = 0]) => sin(t * 2 * pi / ms + ph);
  final br = wave(sleepy ? 5200 : 3400);
  var sx = 1 - 0.02 * br, sy = 1 + 0.028 * br;
  var lift = 0.0, headtilt = 0.0, gx = 0.0, gy = 0.0, flap = 0.0, tailSpeed = 1500.0, ap = 0.0;
  var act = 0;
  if (!still && react == StarlitReaction.none && !sleepy) {
    final slot = t ~/ 8000, inSlot = t % 8000;
    if (inSlot < 1500) {
      act = 1 + (((slot * 2654435761) & _u32) ^ sd0) % 5;
      ap = inSlot / 1500;
    }
  }
  switch (act) {
    case 1: // a hop
      lift = sin(ap * pi) * 4;
    case 2: // looks around
      gx = sin(ap * 2 * pi);
    case 3: // tilts its head
      headtilt = sin(ap * pi) * 0.22;
    case 4: // flutters its wings
      flap = sin(ap * pi * 6) * (1 - ap);
    case 5: // a stretch
      sy *= 1 + 0.07 * sin(ap * pi);
      sx *= 1 - 0.04 * sin(ap * pi);
  }
  if (petted) {
    final q = sin(rk * pi * 3) * (1 - rk);
    sy *= 1 - 0.08 * q;
    sx *= 1 + 0.06 * q;
    flap = sin(rk * 40) * (1 - rk);
    tailSpeed = 260;
    headtilt = sin(rk * 2 * pi) * 0.12;
  }
  if (booped) {
    final q = sin(rk * pi);
    lift = q * 3;
    sy *= 1 + 0.06 * q;
    sx *= 1 - 0.05 * q;
  }
  if (playing) {
    final ph = sin(rk * pi * 4).abs();
    lift = ph * 7;
    sy *= 1 + 0.05 * ph;
    sx *= 1 - 0.04 * ph;
    flap = sin(rk * 50) * 0.8;
    tailSpeed = 300;
  }
  if (act == 0 && !still) {
    gx = wave(7000) * 0.6;
    gy = wave(11000) * 0.3;
  }
  final wag = still ? 0.0 : wave(tailSpeed);
  var glow = still ? 0.6 : 0.6 + 0.4 * wave(2400);
  if (sleepy) glow *= 0.4;

  // ---- its build ----
  final drake = k == StarlitKind.drake, fluff = k == StarlitKind.fluff;
  final glimmer = k == StarlitKind.glimmer, ember = k == StarlitKind.ember;
  final vh = 0.92 + lk.head * 0.04, vb = 0.92 + lk.build * 0.04;
  final ground = cy + 22 * size;
  final hover = !glimmer ? 0.0 : (still ? 3.0 : 3 + wave(1800) * 2.2);
  var (bw, bh, hw, hh) = switch (k) {
    StarlitKind.drake => (13 * vb, 12 * vb, 14 * vh, 12.5 * vh),
    StarlitKind.fluff => (0.0, 0.0, 19 * vh, 17.5 * vh),
    StarlitKind.glimmer => (5.5 * vb, 9 * vb, 15.5 * vh, 14.5 * vh),
    StarlitKind.ember => (18.5 * vb, 10 * vb, 15 * vh, 12 * vh),
  };
  bw *= size * sx;
  bh *= size * sy;
  hw *= size * sx;
  hh *= size * sy;
  double byc, hyc;
  if (fluff) {
    hyc = ground - hh - 2.5 * size - lift;
    byc = hyc + hh * 0.45;
  } else if (glimmer) {
    hyc = ground - 14 * size - hh * 0.62 - lift - hover;
    byc = hyc + hh * 0.72 + bh * 0.55;
  } else {
    byc = ground - bh - 2.5 * size - lift;
    hyc = ember ? byc - bh * 0.5 - hh * 0.38 : byc - bh - hh * 0.5;
  }
  final hxc = cx + sin(headtilt) * 4;
  final abw = bw > 0 ? bw : hw * 0.8;

  // its node's path-hash size: a faint ring of light (1 byte amber, 2 cyan, 3 violet)
  if (pose.hashSize >= 1 && pose.hashSize <= 3) {
    final top = hyc - hh, bot = max(hyc + hh, byc + bh);
    final pulse = still ? 1.0 : 0.85 + 0.15 * wave(3000);
    d.soft((hxc + cx) / 2, (top + bot) / 2, max(hw, bw) + 12 * size, (bot - top) / 2 + 9 * size,
        _hsv(const [35.0, 185.0, 275.0][pose.hashSize - 1], 0.8, 1), 16 * pulse);
  }
  final air = (lift + hover) / 8;
  if (glimmer) {
    d.soft(cx, ground, 12 * size * (1 - air * 0.15), 3 * size, star, 7 * (1 - air * 0.3));
  } else {
    d.soft(cx, ground, (ember ? 19 : 15) * size * (1 - air * 0.2), 3.2 * size, const Color(0xFF000000), 11 * (1 - air * 0.4));
  }

  // ---- behind: tail, wings ----
  switch (lk.tail) {
    case StarlitTail.spade:
      var px = cx + abw * 0.6, py = byc + bh * 0.5;
      d.color = deep;
      for (var i = 1; i <= 6; i++) {
        final u = i / 6, a = -0.3 + u * 1.4 + wag * 0.35 * u;
        final nx = cx + abw * 0.6 + u * 15 * size, ny = byc + bh * 0.5 - sin(a) * 8 * u * size;
        d.line(px, py, nx, ny, 3.2 * size * (1 - u * 0.5));
        px = nx;
        py = ny;
      }
      d.ball(px + 1.5, py - 1, 3.4 * size, 2.4 * size, deep, 0.4, -0.6 + wag * 0.3);
    case StarlitTail.comet:
      for (var i = 4; i >= 0; i--) {
        final u = i / 4, a = wag * 0.3 * u;
        final ox = cx + abw * 0.8 + u * 9 * size + sin(a) * 4, oy = byc - u * 15 * size, rr = (4.4 - u * 2.6) * size;
        d.soft(ox, oy, rr * 2.2, rr * 2.2, star, 9 - u * 5);
        d.ball(ox, oy, rr, rr, i == 0 ? body : star, 0.7);
      }
    case StarlitTail.flame:
      final tx = cx + abw * 1.1 + wag * 2, ty = byc + bh * 0.1;
      d.color = deep;
      d.line(cx + abw * 0.5, byc + bh * 0.5, tx, ty, 3 * size);
      final fl = still ? 0.0 : sin(t * 0.025) * 0.15 + sin(t * 0.041) * 0.1;
      d.soft(tx, ty - 3, 7 * size, 8 * size, _hsv(30, 0.8, 1), 7);
      d.ball(tx, ty - 3 * size, 3.4 * size * (1 + fl), 5.2 * size * (1 - fl), _hsv(25, 0.85, 1), 0.3, fl);
      d.ball(tx, ty - 2 * size, 1.8 * size, 3 * size * (1 + fl), _hsv(50, 0.6, 1), 0.2, -fl);
    case StarlitTail.none:
      break;
  }
  if (lk.wing != StarlitWing.none) {
    if (glimmer && !still) flap += wave(1300) * 0.35;
    final back = lk.wing == StarlitWing.back;
    for (final side in const [-1, 1]) {
      final a = side * (0.9 + flap * 0.35);
      final wx = back ? cx + side * (abw + 4 * size) : cx + side * hw * 0.95;
      final wy = back ? (bw > 0 ? byc - bh * 0.4 : hyc + hh * 0.1) : hyc + hh * 0.35;
      if (back) {
        d.ball(wx, wy, 5.2 * size, 9 * size, deep, 0.3, a);
        d.color = _hsv(hue, 0.6, 0.55);
        d.line(cx + side * abw * 0.8, wy + 2, wx + side * sin(a.abs()) * 7, wy - 7 * size, 0.9);
      } else {
        d.ball(wx + side, wy - 3, 3.6 * size, 9.5 * size, _hsv(hue + 30, 0.3, 1), 0.5, a - side * 0.25);
        d.ball(wx + side * 2, wy + 3, 3 * size, 7 * size, _hsv(hue + 60, 0.22, 1), 0.5, a + side * 0.55);
        d.color = _hsv(hue + 30, 0.15, 1);
        d.line(cx + side * hw * 0.8, wy, wx + side * sin(a.abs()) * 8, wy - 8 * size, 0.6);
      }
    }
  }

  // ---- the body ----
  if (glimmer) {
    final sw = still ? 0.0 : wave(2200) * 0.25;
    d.ball(cx, byc, bw, bh, body, 0.4, sw);
    final tx = cx + sin(sw) * bh * 0.9, ty = byc + bh * 0.95;
    d.soft(tx, ty, 4 * size, 4 * size, star, 5 + 4 * glow);
    d.ball(tx, ty, 1.6 * size, 1.6 * size, star, 0.9);
  } else if (!fluff) {
    d.ball(cx, byc, bw, bh, body, 0.4);
    d.ball(cx, byc + bh * 0.2, bw * 0.6, bh * 0.68, belly, 0.2);
    if (drake) {
      d.color = _hsv(hue, 0.22, 0.85);
      for (var i = 0; i < 3; i++) {
        final yy = byc + bh * (-0.1 + i * 0.28);
        d.line(cx - bw * 0.4, yy, cx + bw * 0.4, yy, 0.7);
      }
    }
  }
  if (!glimmer) {
    final fw = ember ? 5.6 : (fluff ? 3.4 : 4.8), fx = fluff ? hw * 0.38 : bw * 0.5;
    for (final side in const [-1, 1]) {
      d.ball(cx + side * fx, ground - 2.2 * size - lift, fw * size, 2.6 * size, deep, 0.3);
      if (drake) {
        d.color = _hsv(40, 0.15, 1);
        for (final c in const [-1, 0, 1]) {
          final x = cx + side * fx + c * 1.6, y = ground - 1 - lift;
          d.line(x, y, x, y, 1);
        }
      }
      if (!fluff) d.ball(cx + side * bw * 0.85, byc - bh * 0.05, 2.6 * size, 3.6 * size, body, 0.3, side * 0.4);
    }
  }

  // ---- on its head, behind it ----
  final twitch = !still && !sleepy && t % 5000 < 220 ? sin(t % 5000 / 220 * pi) * 0.3 : 0.0;
  final droop = sleepy ? 0.35 : 0.0;
  for (final side in const [-1, 1]) {
    final ex = hxc + side * hw * 0.6, ey = hyc - hh * 0.7, tw = side > 0 ? twitch : 0.0;
    switch (lk.top) {
      case StarlitTop.crystal:
        final a = side * (0.3 + droop) + tw + headtilt, gem = _hsv(hue + 190, 0.35, 1);
        d.ball(ex + side * 1.5, ey - 5 * size, 2.6 * size, 9.5 * size, gem, 1, a);
        d.ball(ex - side * 2.5, ey - 3 * size, 1.9 * size, 6.5 * size, gem, 1, a - side * 0.35);
        if (!still) d.soft(ex + side * 1.5, ey - 8 * size, 3.5 * size, 4.5 * size, white, 3 + 3 * glow);
      case StarlitTop.flame:
        final fl = still ? 0.0 : sin(t * 0.03 + side * 1.7) * 0.18 + sin(t * 0.047 + side) * 0.1;
        d.soft(ex, ey - 3 * size, 5 * size, 7 * size, _hsv(30, 0.8, 1), 6);
        d.ball(ex, ey - 2.5 * size, 3.4 * size * (1 + fl), 6 * size * (1 - fl), _hsv(22, 0.85, 1), 0.3, side * 0.25 + fl);
        d.ball(ex, ey - 1.5 * size, 1.8 * size, 3.6 * size * (1 + fl), _hsv(48, 0.6, 1), 0.2, side * 0.2 - fl);
      case StarlitTop.horns:
        d.ball(ex - side * 1.5, ey - 2 * size, 2.2 * size, 6 * size, _hsv(40, 0.18, 1), 0.6, side * 0.45 + headtilt);
      case StarlitTop.stalks:
        final sway = still ? 0.0 : wave(2800, side.toDouble()) * 1.5;
        d.color = deep;
        var px = hxc + side * hw * 0.3, py = hyc - hh * 0.85;
        for (var i = 1; i <= 6; i++) {
          final u = i / 6, nx = hxc + side * (hw * 0.3 + sin(u * 2.2) * 7 * size) + sway * u, ny = hyc - hh * 0.85 - u * 12 * size;
          d.line(px, py, nx, ny, 1.2 - u * 0.4);
          px = nx;
          py = ny;
        }
        d.soft(px, py, 5 * size, 5 * size, star, 5 + 5 * glow);
        d.ball(px, py, 2 * size, 2 * size, star, 0.9);
    }
  }

  // ---- head ----
  d.ball(hxc, hyc, hw, hh, body, 0.45, headtilt);
  if (fluff) d.ball(hxc, hyc + hh * 0.48, hw * 0.55, hh * 0.38, belly, 0.2);
  if (drake) {
    d.ball(hxc, hyc + hh * 0.42, hw * 0.52, hh * 0.36, belly, 0.3, headtilt);
    d.color = deep;
    for (final x in [hxc - 2, hxc + 2]) {
      d.line(x, hyc + hh * 0.3, x, hyc + hh * 0.3, 1.1);
    }
  }
  if (lk.marks == 1) {
    for (final side in const [-1, 1]) {
      d.ball(hxc + side * hw * 0.58, hyc - hh * 0.42, 1.7 * size, 1.5 * size, deep, 0.3);
      d.ball(hxc + side * hw * 0.74, hyc - hh * 0.12, 1.2 * size, 1.1 * size, deep, 0.3);
      d.ball(hxc + side * hw * 0.4, hyc - hh * 0.72, 1.0 * size, 0.9 * size, deep, 0.3);
    }
  } else if (lk.marks == 2) {
    d.color = deep;
    for (final side in const [-1, 1]) {
      for (var i = 0; i < 2; i++) {
        final yy = hyc - hh * 0.05 + i * hh * 0.22;
        d.line(hxc + side * hw * 0.97, yy, hxc + side * hw * 0.72, yy + hh * 0.06, 1.4 * size);
      }
    }
  }
  final sty = hyc - hh * 0.62;
  d.soft(hxc, sty, 6 * size, 6 * size, star, 10 * glow);
  d.star(hxc, sty, 2.6 * size, _hsv(hue + 200, 0.25 + 0.25 * glow, 1));

  // ---- face ----
  final fy = hyc + hh * (drake ? -0.12 : (fluff ? -0.06 : 0.06)), eg = (ember ? 7.6 : 6.8) * size * sx;
  final eyes = [hxc - eg + gx * 1.2, hxc + eg + gx * 1.2], eyy = fy + gy * 0.9;
  final blush = pose.happy || petted ? 12 : 7;
  d.soft(hxc - eg - 4, fy + 5.5, 4, 2.4, pink, blush);
  d.soft(hxc + eg + 4, fy + 5.5, 4, 2.4, pink, blush);
  if (petted) {
    d.color = ink;
    for (final x in eyes) {
      d.arc(x, eyy + 1.2, 3.2 * size, false, 2);
    }
  } else if ((sleepy || (!still && _blinking(t, sd0))) && !booped && !mail) {
    d.color = ink;
    for (final x in eyes) {
      d.arc(x, eyy - 0.6, 3 * size, true, 1.7);
    }
  } else {
    final erx = 4 * size * (booped ? 1.15 : 1), ery = 4.8 * size * (booped ? 1.15 : 1);
    for (final x in eyes) {
      d.ball(x, eyy, erx, ery, white, 0.1);
      final ix = x + gx * erx * 0.22, iy = eyy + gy * ery * 0.2;
      d.ball(ix, iy + 0.3, erx * 0.78, ery * 0.78, iris, 0.5);
      d.ball(ix, iy + 0.3, erx * (booped ? 0.36 : 0.42), ery * (booped ? 0.39 : 0.45), ink, 0.4);
      d.color = white;
      d.line(ix - erx * 0.32, iy - ery * 0.32, ix - erx * 0.32, iy - ery * 0.32, erx * 0.55);
      d.sparkle(ix + erx * 0.34, iy + ery * 0.36, erx * 0.2, white);
    }
  }
  final my = drake ? hyc + hh * 0.52 : fy + 7 * size;
  d.color = ink;
  if (petted || booped || playing || (sleepy && !still && t % 7000 < 1200)) {
    final o = sleepy ? 1.5 : (booped ? 0.8 : 1.0);
    d.ball(hxc, my + 0.8, 2.5 * size * o, 2 * size * o, ink, 0.2);
    d.ball(hxc, my + 1.5 * o, 1.5 * size * o, 0.9 * size * o, pink, 0.1);
  } else {
    d.arc(hxc, my + 1.4, 2.4 * size, true, 1.4);
  }
  if (drake) {
    d.color = white;
    d.line(hxc - 2.4, my + 0.6, hxc - 2.2, my + 1.8, 0.9);
    d.line(hxc + 2.4, my + 0.6, hxc + 2.2, my + 1.8, 0.9);
  }

  // ---- what's going on ----
  if (sleepy) {
    for (var z = 0; z < 3; z++) {
      if (still && z == 2) continue;
      final zp = still ? 0.15 + z * 0.33 : (t / 3600 + z / 3) % 1;
      final fade = zp > 0.65 ? (1 - zp) / 0.35 : (zp < 0.1 ? zp / 0.1 : 1.0);
      d.color = _hsv(hue + 200, 0.22, 0.95).withValues(alpha: fade);
      final zs = (1.3 + zp * 1.5) * size, zx = hxc + hw * 1.05 + zp * 13 * size, zy = hyc - hh * 0.15 - zp * 22 * size;
      canvas.drawPath(
          Path()
            ..moveTo(zx - zs, zy - zs)
            ..lineTo(zx + zs, zy - zs)
            ..lineTo(zx - zs, zy + zs)
            ..lineTo(zx + zs, zy + zs),
          Paint()
            ..color = d.color
            ..style = PaintingStyle.stroke
            ..strokeWidth = 0.8 + zp * 0.3
            ..strokeCap = StrokeCap.round
            ..strokeJoin = StrokeJoin.round);
    }
  }
  if (mail) {
    final ey = (fluff ? hyc + hh * 0.62 : (glimmer ? byc + bh * 0.35 : byc + bh * 0.05)) + (still ? 0 : wave(900) * 0.8);
    final ew = 7.5 * size, eh = 5.2 * size;
    canvas.drawRect(Rect.fromLTRB(cx - ew, ey - eh, cx + ew, ey + eh), Paint()..color = white);
    d.color = Color.lerp(accent, const Color(0xFF000000), 0.25)!;
    d.line(cx - ew, ey - eh, cx, ey + eh * 0.15, 1);
    d.line(cx, ey + eh * 0.15, cx + ew, ey - eh, 1);
    for (final side in const [-1, 1]) {
      d.ball(cx + side * ew * 0.95, ey + eh * 0.3, 2.4 * size, 2.2 * size, body, 0.3);
    }
  }
  if (petted) {
    for (var i = 0; i < 3; i++) {
      final hp = rk * 1.4 - i * 0.25;
      if (hp <= 0 || hp >= 1) continue;
      d.heart(hxc + (i - 1) * 10 + sin(hp * 7 + i) * 2, hyc - hh - 2 - hp * 18, 2.3 * (1 - hp * 0.3), _hsv(350, 0.6, 1));
    }
  }
  if (booped && rk < 0.7) {
    d.color = alert;
    d.line(hxc + hw + 2, hyc - hh, hxc + hw + 1.6, hyc - hh + 5, 1.4);
    d.line(hxc + hw + 1.4, hyc - hh + 7.4, hxc + hw + 1.4, hyc - hh + 7.4, 1.6);
  }
  if (playing) {
    final ph = cos(rk * pi * 5).abs(), bx = cx + bw + 14, by = ground - 3.4 - ph * 15;
    d.soft(bx, ground, 4, 1.4, const Color(0xFF000000), 8);
    d.soft(bx, by, 6, 6, star, 6);
    d.ball(bx, by, 3.4, 3.4, accent, 0.8);
    for (var i = 0; i < 3; i++) {
      final sp = (rk * 3 + i * 0.33) % 1;
      d.sparkle(hxc + (i - 1) * 16, hyc - hh - 4 - sp * 10, 2.2 * (1 - sp), alert);
    }
  }
}
