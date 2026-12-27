// The 3D map's app side, without the WebView: what the page may ask (checked strictly: a tile from
// a known source, in range; a tap; the camera), what's sent to it (nodes, the line of sight as a
// ribbon of short raised pieces), and the camera between the 2D map and the 3D one.

import 'dart:convert';
import 'dart:math';

import 'package:latlong2/latlong.dart';

import 'geo.dart';
import 'los.dart';
import 'tiles.dart';
import '../units.dart';

// ---- From the page ----

sealed class Msg3d {}

class PageLoaded3d extends Msg3d {}

class Ready3d extends Msg3d {}

class Failed3d extends Msg3d {
  final String why;
  Failed3d(this.why);
}

class TileAsk3d extends Msg3d {
  final int id;
  final TileSource source;
  final int z, x, y;
  TileAsk3d(this.id, this.source, this.z, this.x, this.y);
}

class Camera3d extends Msg3d {
  final LatLng center;
  final double zoom; // the page's (MapLibre's) zoom
  final double pitch, bearing;
  Camera3d(this.center, this.zoom, this.pitch, this.bearing);
}

class NodeTap3d extends Msg3d {
  final String key;
  NodeTap3d(this.key);
}

class SpotPress3d extends Msg3d {
  final LatLng at;
  SpotPress3d(this.at);
}

// A drag at eye level with the compass on: paused, looking round by hand
class HandLook3d extends Msg3d {}

final _sources3d = {for (final s in [...mapStyles, elevationSource]) s.id: s};

int? _int(Object? v) => v is int ? v : (v is double && v == v.roundToDouble() && v.isFinite ? v.toInt() : null);
double? _num(Object? v) => v is num && v.isFinite ? v.toDouble() : null;

LatLng? _latLng(Object? lat, Object? lng) {
  final a = _num(lat), o = _num(lng);
  if (a == null || o == null || a.abs() > 90 || o.abs() > 180) return null;
  return LatLng(a, o);
}

// The page's message, or null for anything not exactly as expected
Msg3d? parseMsg3d(String raw) {
  if (raw.length > 2000) return null;
  final Object? j;
  try {
    j = jsonDecode(raw);
  } catch (_) {
    return null;
  }
  if (j is! Map) return null;
  switch (j['t']) {
    case 'page':
      return PageLoaded3d();
    case 'ready':
      return Ready3d();
    case 'fail':
      final why = j['why'];
      return Failed3d(why is String ? (why.length > 200 ? why.substring(0, 200) : why) : '');
    case 'tile':
      final id = _int(j['id']), z = _int(j['z']), x = _int(j['x']), y = _int(j['y']);
      final s = _sources3d[j['s']];
      if (id == null || z == null || x == null || y == null || s == null) return null;
      if (id <= 0 || id > 0x7fffffff || z < 0 || z > s.maxNativeZoom) return null;
      final n = 1 << z;
      if (x < 0 || x >= n || y < 0 || y >= n) return null;
      return TileAsk3d(id, s, z, x, y);
    case 'cam':
      final c = _latLng(j['lat'], j['lng']);
      final zoom = _num(j['zoom']), pitch = _num(j['pitch']), bearing = _num(j['bearing']);
      if (c == null || zoom == null || pitch == null || bearing == null || zoom < 0 || zoom > 24) return null;
      return Camera3d(c, zoom, pitch, bearing);
    case 'node':
      final k = j['k'];
      if (k is! String || !RegExp(r'^[0-9a-f]{2,64}$').hasMatch(k)) return null;
      return NodeTap3d(k);
    case 'spot':
      final p = _latLng(j['lat'], j['lng']);
      return p == null ? null : SpotPress3d(p);
    case 'hand':
      return HandLook3d();
  }
  return null;
}

// ---- The camera ----

// MapLibre's world is 512 px at zoom 0, flutter_map's 256: the same scale is one zoom lower there
double toPageZoom(double mapZoom) => mapZoom - 1;
double fromPageZoom(double pageZoom) => pageZoom + 1;

// ---- To the page ----

String hexColour(int argb) => '#${(argb & 0xFFFFFF).toRadixString(16).padLeft(6, '0')}';

// [dark]: the phone in dark mode (the map recoloured, a night sky; the user's choice 2026-12-14)
Map<String, Object?> styleFor3d(TileSource s, {bool dark = false}) =>
    {'id': s.id, 'maxzoom': s.maxNativeZoom, if (dark) 'dark': true};

// One node for the page: [antenna] metres above the ground, [top] its antenna top above sea level
// (shown in the label, repeaters only), [kind] 'repeater' / 'room' / 'person' / 'sensor'
Map<String, Object?> node3d(
        {required String key,
        required String name,
        required String kind,
        required int colour,
        required LatLng at,
        required double antenna,
        double? top}) =>
    {
      'k': key,
      'n': name,
      'kind': kind,
      'c': hexColour(colour),
      'lat': at.latitude,
      'lng': at.longitude,
      'ant': antenna,
      'top': ?top,
      'topText': ?(top == null ? null : heightText(top)),
    };

const losClear = 0xFF4FC37A, losPartial = 0xFFE0A84F, losBlocked = 0xFFE5675F;

// Eye level ("View from here"): head height over the ground (m)
const eyeHeight = 1.7;

double ribbonWidth(double length) => (length / 160).clamp(4.0, 80.0);
double ribbonThickness(double length) => (length / 400).clamp(2.0, 30.0);

// The line of sight as short raised pieces (GeoJSON for a fill-extrusion layer). The page's
// terrain is flat-earth, so each piece sits at the line's clearance above the ground there (the
// earth's curve already counted in it), stretched like the hills. Where the ground is above the
// line, the piece lies on the ground in red. Pieces: at most [maxPieces], each coloured by its
// worst point (clear / in the signal's zone / blocked).
Map<String, Object?> losRibbon(LosResult r, LatLng from, LatLng to,
    {required double exaggeration, int maxPieces = 240}) {
  final n = r.d.length - 1;
  final step = max(1, (n / maxPieces).ceil());
  // (metres: wide enough to see from afar; thin up and down, centred on the line, so it shows the
  // line's real height and only touches the ground where the line nearly does)
  final wide = ribbonWidth(r.length), thick = ribbonThickness(r.length);
  final features = <Map<String, Object?>>[];
  for (var i = 0; i < n; i += step) {
    final j = min(i + step, n);
    var clear = double.infinity, pct = double.infinity;
    for (var k = i; k <= j; k++) {
      final c = r.line[k] - r.ground[k];
      clear = min(clear, c);
      if (r.fresnel[k] > 0) pct = min(pct, c / r.fresnel[k] * 100);
    }
    final blocked = clear < 0;
    final colour = blocked ? losBlocked : (pct < 60 ? losPartial : losClear);
    final mid = (i + j) ~/ 2;
    final above = max(0.0, r.line[mid] - r.ground[mid]) * exaggeration;
    final base = blocked ? 0.0 : max(0.0, above - thick / 2);
    final top = blocked ? thick / 2 : above + thick / 2;
    final a = along(from, to, r.d[i] / r.length), b = along(from, to, r.d[j] / r.length);
    final brg = bearingDeg(a, b);
    final half = wide / 2;
    final ring = [
      offsetM(a, brg - 90, half),
      offsetM(b, brg - 90, half),
      offsetM(b, brg + 90, half),
      offsetM(a, brg + 90, half),
      offsetM(a, brg - 90, half),
    ];
    features.add({
      'type': 'Feature',
      'properties': {'c': hexColour(colour), 'b': base, 'h': top},
      'geometry': {
        'type': 'Polygon',
        'coordinates': [
          [for (final p in ring) [p.longitude, p.latitude]],
        ],
      },
    });
  }
  return {'type': 'FeatureCollection', 'features': features};
}
