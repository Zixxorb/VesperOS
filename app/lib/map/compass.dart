// The compass for the 3D map's eye level where you are (the user's choices 2026-12-17: on by itself
// there; turning and tilting the phone turn and tilt the view; a drag pauses it). The phone's own
// orientation sensor (Android's rotation vector: compass, gyro and gravity together, MainActivity's
// "vesper/facing"), read only while the compass is on. Nothing here is sent anywhere or logged.

import 'dart:async';
import 'dart:math';

import 'package:flutter/services.dart';
import 'package:latlong2/latlong.dart';

class Facing {
  final double bearing; // degrees from true north, 0 to 360
  final double pitch; // the 3D map's: 90 looking level, 0 straight down, 180 straight up
  final double? accuracyDeg; // the phone's own estimate for the bearing, when it gives one
  final bool unsure; // the compass needs calibrating
  const Facing(this.bearing, this.pitch, {this.accuracyDeg, this.unsure = false});
}

// One reading from the phone: the rotation matrix (the phone's axes in east, north, up), the
// screen's turn (0-3, a quarter each), the heading's accuracy (radians, -1 unknown), the reading's
// accuracy (0 unreliable to 3 high) and the compass's difference from true north there (degrees).
// The way you face is where the back camera looks with the phone held up, and where its top points
// with it held flat (looking down, the two added: steady all the way between, no jump).
Facing? facingFrom(List<double> v) {
  if (v.length < 13 || v.any((x) => !x.isFinite)) return null;
  // (the phone's axes in the world: x = v[0], v[3], v[6]; y = v[1], v[4], v[7]; z = v[2], v[5], v[8])
  final (ux, uy) = switch (v[9].round() & 3) {
    1 => (v[0], v[3]), // (turned to landscape one way: the screen's top is the phone's right side)
    2 => (-v[1], -v[4]),
    3 => (-v[0], -v[3]),
    _ => (v[1], v[4]),
  };
  final fx = -v[2], fy = -v[5], fz = -v[8]; // (out of the phone's back: the camera's way)
  var hx = fx, hy = fy;
  if (fz < 0) {
    hx += ux;
    hy += uy;
  }
  if (hx * hx + hy * hy < 1e-6) return null;
  final b = (atan2(hx, hy) * 180 / pi + v[12]) % 360;
  final up = asin(fz.clamp(-1.0, 1.0)) * 180 / pi;
  final acc = v[10] > 0 ? v[10] * 180 / pi : null; // (some phones give 0 for unknown)
  return Facing(b < 0 ? b + 360 : b, 90 + up, accuracyDeg: acc, unsure: v[11] <= 1 || (acc != null && acc > 30));
}

class Compass {
  static const _channel = EventChannel('vesper/facing');

  // Readings ~30 a second while listened to ([at]: where you are, for true north; it stays on the
  // phone). An error: this phone has no compass.
  static Stream<Facing> watch(LatLng? at) => _channel
      .receiveBroadcastStream({'lat': ?at?.latitude, 'lng': ?at?.longitude})
      .map((e) => e is List ? facingFrom([for (final x in e) (x as num).toDouble()]) : null)
      .where((f) => f != null)
      .cast<Facing>();
}
