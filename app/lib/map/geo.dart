// Distances, directions and map tiles (Web Mercator, the z/x/y scheme every tile server here
// uses). Plain Dart: the 2D map, line of sight and (later) 3D, AR and the planner share it.
// Positions are never logged or shown as numbers (the user's rule).

import 'dart:math';

import 'package:latlong2/latlong.dart';

const earthRadiusM = 6371008.8;

double _rad(double d) => d * pi / 180;
double _deg(double r) => r * 180 / pi;

// Great-circle distance in metres
double distanceM(LatLng a, LatLng b) {
  final dLat = _rad(b.latitude - a.latitude), dLon = _rad(b.longitude - a.longitude);
  final h = pow(sin(dLat / 2), 2) + cos(_rad(a.latitude)) * cos(_rad(b.latitude)) * pow(sin(dLon / 2), 2);
  return 2 * earthRadiusM * asin(min(1.0, sqrt(h)));
}

// Initial direction from [a] to [b], degrees clockwise from north (0..360)
double bearingDeg(LatLng a, LatLng b) {
  final la1 = _rad(a.latitude), la2 = _rad(b.latitude), dLon = _rad(b.longitude - a.longitude);
  final y = sin(dLon) * cos(la2);
  final x = cos(la1) * sin(la2) - sin(la1) * cos(la2) * cos(dLon);
  return (_deg(atan2(y, x)) + 360) % 360;
}

// The point [t] (0..1) of the way along the great circle from [a] to [b]
LatLng along(LatLng a, LatLng b, double t) {
  final la1 = _rad(a.latitude), lo1 = _rad(a.longitude), la2 = _rad(b.latitude), lo2 = _rad(b.longitude);
  final d = distanceM(a, b) / earthRadiusM;
  if (d < 1e-12) return a;
  final s1 = sin((1 - t) * d) / sin(d), s2 = sin(t * d) / sin(d);
  final x = s1 * cos(la1) * cos(lo1) + s2 * cos(la2) * cos(lo2);
  final y = s1 * cos(la1) * sin(lo1) + s2 * cos(la2) * sin(lo2);
  final z = s1 * sin(la1) + s2 * sin(la2);
  return LatLng(_deg(atan2(z, sqrt(x * x + y * y))), _deg(atan2(y, x)));
}

const _compass = ['N', 'NNE', 'NE', 'ENE', 'E', 'ESE', 'SE', 'SSE', 'S', 'SSW', 'SW', 'WSW', 'W', 'WNW', 'NW', 'NNW'];

// "NE", "SSW" ...
String compassPoint(double bearing) => _compass[((bearing % 360) / 22.5 + 0.5).floor() % 16];

String distanceText(double m) {
  if (m < 1000) return '${m.round()} m';
  if (m < 10000) return '${(m / 1000).toStringAsFixed(2)} km';
  return '${(m / 1000).toStringAsFixed(1)} km';
}

// ---- Tiles ----

// The point [metres] from [p] towards [bearing] (degrees)
LatLng offsetM(LatLng p, double bearing, double metres) {
  final d = metres / earthRadiusM, b = _rad(bearing), la = _rad(p.latitude), lo = _rad(p.longitude);
  final la2 = asin(sin(la) * cos(d) + cos(la) * sin(d) * cos(b));
  final lo2 = lo + atan2(sin(b) * sin(d) * cos(la), cos(d) - sin(la) * sin(la2));
  return LatLng(_deg(la2), (_deg(lo2) + 540) % 360 - 180);
}

const maxMercatorLat = 85.05112878;

// The position as fractional tile coordinates at zoom [z]
(double, double) tileXY(LatLng p, int z) {
  final n = (1 << z).toDouble();
  final lat = p.latitude.clamp(-maxMercatorLat, maxMercatorLat);
  final x = (p.longitude + 180) / 360 * n;
  final r = _rad(lat);
  final y = (1 - log(tan(r) + 1 / cos(r)) / pi) / 2 * n;
  return (x, y);
}

// The north-west corner of tile ([x], [y]) at zoom [z] (fractions allowed)
LatLng tileCorner(double x, double y, int z) {
  final n = (1 << z).toDouble();
  final lon = x / n * 360 - 180;
  final lat = _deg(atan(_sinh(pi * (1 - 2 * y / n))));
  return LatLng(lat, lon);
}

double _sinh(double v) => (exp(v) - exp(-v)) / 2;

// Ground size of one pixel of a 256-pixel tile at zoom [z], at latitude [lat]
double metresPerPixel(double lat, int z) => 2 * pi * earthRadiusM * cos(_rad(lat)) / (256 * (1 << z));

class TileId {
  final int z, x, y;
  const TileId(this.z, this.x, this.y);
  @override
  bool operator ==(Object other) => other is TileId && other.z == z && other.x == x && other.y == y;
  @override
  int get hashCode => Object.hash(z, x, y);
  @override
  String toString() => '$z/$x/$y';
}

// The tiles covering a box (south-west to north-east) at zoom [z]
Iterable<TileId> tilesIn(LatLng sw, LatLng ne, int z) sync* {
  final (x0, y1) = tileXY(sw, z);
  final (x1, y0) = tileXY(ne, z);
  final last = (1 << z) - 1;
  final xa = x0.floor().clamp(0, last), xb = x1.floor().clamp(0, last);
  final ya = y0.floor().clamp(0, last), yb = y1.floor().clamp(0, last);
  for (var x = xa; x <= xb; x++) {
    for (var y = ya; y <= yb; y++) {
      yield TileId(z, x, y);
    }
  }
}

int countTiles(LatLng sw, LatLng ne, int zMin, int zMax) {
  var n = 0;
  for (var z = zMin; z <= zMax; z++) {
    final (x0, y1) = tileXY(sw, z);
    final (x1, y0) = tileXY(ne, z);
    final last = (1 << z) - 1;
    n += (x1.floor().clamp(0, last) - x0.floor().clamp(0, last) + 1) *
        (y1.floor().clamp(0, last) - y0.floor().clamp(0, last) + 1);
  }
  return n;
}

// A box on the map: south-west and north-east corners
class LatLngBox {
  final LatLng sw, ne;
  const LatLngBox(this.sw, this.ne);
  double get widthM => distanceM(LatLng((sw.latitude + ne.latitude) / 2, sw.longitude),
      LatLng((sw.latitude + ne.latitude) / 2, ne.longitude));
  double get heightM => distanceM(LatLng(sw.latitude, sw.longitude), LatLng(ne.latitude, sw.longitude));
  bool contains(LatLng p) =>
      p.latitude >= sw.latitude && p.latitude <= ne.latitude && p.longitude >= sw.longitude && p.longitude <= ne.longitude;
}

// What a flat (unpitched) map of [widthPx] x [heightPx] shows around [center] at [zoom] (256 px
// tiles, fractions allowed): the 3D view's area for saving offline
LatLngBox boxAround(LatLng center, double widthPx, double heightPx, double zoom) {
  final zi = zoom.floor().clamp(0, 22);
  final tilePx = 256 * pow(2, zoom - zi).toDouble();
  final (x, y) = tileXY(center, zi);
  final hx = widthPx / 2 / tilePx, hy = heightPx / 2 / tilePx;
  final n = (1 << zi).toDouble();
  return LatLngBox(tileCorner(x - hx, (y + hy).clamp(0, n), zi), tileCorner(x + hx, (y - hy).clamp(0, n), zi));
}
