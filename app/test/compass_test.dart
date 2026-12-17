import 'dart:math';

import 'package:flutter_test/flutter_test.dart';
import 'package:vesper/map/compass.dart';
import 'package:vesper/map/map3d.dart';

// A reading from the phone's axes in the world (east, north, up): x = its right side, y = its top,
// z = out of the screen
List<double> reading(List<double> x, List<double> y, List<double> z,
        {int turn = 0, double accRad = -1, int status = 3, double decl = 0}) =>
    [x[0], y[0], z[0], x[1], y[1], z[1], x[2], y[2], z[2], turn.toDouble(), accRad, status.toDouble(), decl];

void main() {
  const e = [1.0, 0.0, 0.0], w = [-1.0, 0.0, 0.0], n = [0.0, 1.0, 0.0], s = [0.0, -1.0, 0.0], up = [0.0, 0.0, 1.0];

  test('held up like a camera: faces where the back camera looks, level', () {
    final f = facingFrom(reading(e, up, s))!; // (camera north)
    expect(f.bearing, closeTo(0, 1e-9));
    expect(f.pitch, closeTo(90, 1e-9));
    final g = facingFrom(reading(s, up, w))!; // (camera east)
    expect(g.bearing, closeTo(90, 1e-9));
  });

  test('flat, screen up: faces where its top points, looking straight down', () {
    final f = facingFrom(reading(n, w, up))!; // (top west)
    expect(f.bearing, closeTo(270, 1e-9));
    expect(f.pitch, closeTo(0, 1e-9));
  });

  test('tilted up 20 degrees facing west: bearing 270, pitch 110', () {
    final c = cos(20 * pi / 180), sn = sin(20 * pi / 180);
    final f = facingFrom(reading(n, [sn, 0, c], [c, 0, -sn]))!;
    expect(f.bearing, closeTo(270, 1e-9));
    expect(f.pitch, closeTo(110, 1e-9));
  });

  test('from flat to upright the bearing stays put (no jump)', () {
    for (var a = 0; a <= 90; a += 5) {
      // (top north and tilted back by a: at 90 upright, the camera north)
      final r = a * pi / 180;
      final f = facingFrom(reading(e, [0, cos(r), sin(r)], [0, -sin(r), cos(r)]))!;
      expect(f.bearing % 360, anyOf(closeTo(0, 1e-6), closeTo(360, 1e-6)), reason: 'at $a');
      expect(f.pitch, closeTo(a.toDouble(), 1e-6), reason: 'at $a');
    }
  });

  test('landscape: the screen top is the phone side that points away', () {
    // (flat, turned a quarter: the phone's top west, its right side north; the screen's top is north)
    final f = facingFrom(reading(n, w, up, turn: 1))!;
    expect(f.bearing, closeTo(0, 1e-9));
    final g = facingFrom(reading(s, e, up, turn: 3))!; // (the other way: top east, right side south)
    expect(g.bearing, closeTo(0, 1e-9));
  });

  test('true north: the compass difference there is added', () {
    expect(facingFrom(reading(e, up, s, decl: 10.5))!.bearing, closeTo(10.5, 1e-9));
    expect(facingFrom(reading(e, up, s, decl: -8))!.bearing, closeTo(352, 1e-9));
  });

  test('accuracy: the phone\'s estimate in degrees; unsure when it says so', () {
    final f = facingFrom(reading(e, up, s, accRad: 0.1))!;
    expect(f.accuracyDeg, closeTo(5.73, 0.01));
    expect(f.unsure, isFalse);
    expect(facingFrom(reading(e, up, s))!.accuracyDeg, isNull);
    expect(facingFrom(reading(e, up, s, accRad: 0))!.accuracyDeg, isNull); // (0: unknown on some phones)
    expect(facingFrom(reading(e, up, s, status: 1))!.unsure, isTrue);
    expect(facingFrom(reading(e, up, s, accRad: 0.7))!.unsure, isTrue);
  });

  test('bad readings: none', () {
    expect(facingFrom([1, 2, 3]), isNull);
    expect(facingFrom(reading(e, up, s)..[4] = double.nan), isNull);
  });

  test('the page saying a drag paused the compass', () {
    expect(parseMsg3d('{"t":"hand"}'), isA<HandLook3d>());
  });
}
