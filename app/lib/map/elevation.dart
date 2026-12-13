// Ground height from elevation tiles (Terrain Tiles, "terrarium": metres = R*256 + G + B/256 -
// 32768, mostly bare ground: trees and buildings only partly). Tiles are decoded off the main
// thread and the last few kept in memory; heights are read between pixels (bilinear), across
// tile edges too. Bad values in the data (a stray pixel far above or below all around it, or past
// any real height: the 3D view showed one as a tall spike on the horizon, 2026-12-13) are put back
// to the height around them, for the line of sight and the 3D map alike.

import 'dart:collection';
import 'dart:math';

import 'package:flutter/foundation.dart';
import 'package:image/image.dart' as img;
import 'package:latlong2/latlong.dart';

import 'geo.dart';
import 'tiles.dart';

double terrariumMeters(int r, int g, int b) => r * 256.0 + g + b / 256.0 - 32768.0;

// Metres per pixel in tile row [y] at zoom [z] (its middle)
double tilePixelM(int z, int y) => metresPerPixel(tileCorner(0, y + 0.5, z).latitude, z);

bool _impossible(double v) => v.isNaN || v > 9000 || v < -12000; // (Everest 8849, Challenger Deep -10935)

// Puts stray pixels back to the middle (median) of the 5 x 5 around them; returns how many. A pixel
// is stray when it's past any real height, or more than [needle] metres above (or below) every
// point two pixels away and the middle of its 5 x 5 too: real ground can't do that at this scale
// (a 300 m needle, or 1.5 pixels' width, whichever is more: ~37 degrees all round from one pixel.
// Far off, the 3D map draws coarse tiles, a few hundred metres a pixel; one bad point there shows
// as a cone about twice as tall as wide at hills 1.5x, ~3 pixels' width, like the user's spike.
// The line of sight reads fine tiles, where the 300 m is what counts.)
int despike(Float32List h, double pixelM, {int size = 256}) {
  final needle = max(300.0, 1.5 * pixelM);
  final src = Float32List.fromList(h);
  final win = <double>[];
  var fixed = 0;
  for (var y = 0; y < size; y++) {
    for (var x = 0; x < size; x++) {
      final v = src[y * size + x];
      final impossible = _impossible(v);
      if (!impossible) {
        // (quick test: the points two pixels away, those inside the tile)
        var hi = double.negativeInfinity, lo = double.infinity, n = 0;
        for (final (dx, dy) in const [(0, -2), (0, 2), (-2, 0), (2, 0)]) {
          final xx = x + dx, yy = y + dy;
          if (xx < 0 || yy < 0 || xx >= size || yy >= size) continue;
          final u = src[yy * size + xx];
          if (_impossible(u)) continue;
          hi = max(hi, u);
          lo = min(lo, u);
          n++;
        }
        if (n < 2 || (v - hi <= needle && lo - v <= needle)) continue;
      }
      win.clear();
      for (var dy = -2; dy <= 2; dy++) {
        for (var dx = -2; dx <= 2; dx++) {
          final xx = x + dx, yy = y + dy;
          if ((dx == 0 && dy == 0) || xx < 0 || yy < 0 || xx >= size || yy >= size) continue;
          final u = src[yy * size + xx];
          if (!_impossible(u)) win.add(u);
        }
      }
      if (win.length < 3) continue;
      win.sort();
      final mid = win[win.length ~/ 2];
      if (impossible || (v - mid).abs() > needle) {
        h[y * size + x] = mid;
        fixed++;
      }
    }
  }
  return fixed;
}

// One tile's 256 x 256 heights, row by row (stray pixels put right when [pixelM] is given)
Float32List decodeTerrarium(Uint8List png, {double? pixelM}) {
  var im = img.decodePng(png);
  if (im == null) throw const FormatException('Not an elevation tile');
  if (im.hasPalette || im.numChannels < 3) im = im.convert(numChannels: 3);
  final w = im.width, h = im.height;
  final rgb = im.getBytes(order: img.ChannelOrder.rgb);
  final out = Float32List(256 * 256);
  for (var y = 0; y < min(h, 256); y++) {
    for (var x = 0; x < min(w, 256); x++) {
      final i = (y * w + x) * 3;
      out[y * 256 + x] = terrariumMeters(rgb[i], rgb[i + 1], rgb[i + 2]);
    }
  }
  if (pixelM != null) despike(out, pixelM);
  return out;
}

// For the 3D map: the tile as it came, or (when it had stray pixels) put right and encoded again
Uint8List cleanTerrariumPng((Uint8List, double) tile) {
  final (png, pixelM) = tile;
  try {
    var im = img.decodePng(png);
    if (im == null || im.width != 256 || im.height != 256) return png;
    if (im.hasPalette || im.numChannels != 3) im = im.convert(numChannels: 3);
    final rgb = im.getBytes(order: img.ChannelOrder.rgb);
    final h = Float32List(65536);
    for (var i = 0; i < 65536; i++) {
      h[i] = terrariumMeters(rgb[i * 3], rgb[i * 3 + 1], rgb[i * 3 + 2]);
    }
    final before = Float32List.fromList(h);
    if (despike(h, pixelM) == 0) return png;
    for (var i = 0; i < 65536; i++) {
      if (h[i] == before[i]) continue;
      final v = h[i] + 32768;
      final r = (v / 256).floor().clamp(0, 255), g = (v - r * 256).floor().clamp(0, 255);
      final b = ((v - v.floor()) * 256).floor().clamp(0, 255);
      im.setPixelRgb(i % 256, i ~/ 256, r, g, b);
    }
    return img.encodePng(im, level: 1);
  } catch (_) {
    return png;
  }
}

List<Float32List?> _decodeAll(List<(Uint8List, double)> tiles) => [
      for (final (p, pixelM) in tiles)
        () {
          try {
            return decodeTerrarium(p, pixelM: pixelM);
          } catch (_) {
            return null;
          }
        }(),
    ];

// The zoom the line of sight reads at: finer for shorter paths (zoom 14: ~8 m per pixel here)
int profileZoom(double distanceM) => distanceM <= 25000 ? 14 : (distanceM <= 60000 ? 13 : 12);

// Decoded tiles at one zoom, read as one surface
class ElevationGrid {
  final int z;
  final Map<TileId, Float32List> tiles;
  ElevationGrid(this.z, this.tiles);

  double? _pixel(int gx, int gy) {
    final t = tiles[TileId(z, gx >> 8, gy >> 8)];
    return t?[(gy & 255) * 256 + (gx & 255)];
  }

  // The height at [p]; null where a tile is missing
  double? heightAt(LatLng p) {
    final (tx, ty) = tileXY(p, z);
    final px = tx * 256 - 0.5, py = ty * 256 - 0.5; // (pixel centres)
    final x0 = px.floor(), y0 = py.floor();
    final fx = px - x0, fy = py - y0;
    final a = _pixel(x0, y0), b = _pixel(x0 + 1, y0), c = _pixel(x0, y0 + 1), d = _pixel(x0 + 1, y0 + 1);
    if (a == null || b == null || c == null || d == null) return null;
    return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy;
  }

  // The tiles [p] needs at zoom [z] (up to 4, at tile edges)
  static Iterable<TileId> tilesFor(LatLng p, int z) {
    final (tx, ty) = tileXY(p, z);
    final px = tx * 256 - 0.5, py = ty * 256 - 0.5;
    final x0 = px.floor(), y0 = py.floor();
    final last = (1 << z) * 256 - 1;
    return {
      for (final gx in [x0, x0 + 1])
        for (final gy in [y0, y0 + 1]) TileId(z, gx.clamp(0, last) >> 8, gy.clamp(0, last) >> 8),
    };
  }
}

class Elevation {
  final TileStore store;
  final int keep; // decoded tiles kept in memory (256 KB each)
  final LinkedHashMap<TileId, Float32List> _lru = LinkedHashMap();
  final bool decodeInIsolate;

  Elevation(this.store, {this.keep = 48, this.decodeInIsolate = true});

  // The tiles the points need at zoom [z]: from memory, the store (downloaded / cached / fetched)
  Future<ElevationGrid> load(Iterable<LatLng> points, int z, {void Function(int done, int total)? progress}) async {
    final need = <TileId>{for (final p in points) ...ElevationGrid.tilesFor(p, z)};
    final have = <TileId, Float32List>{};
    final missing = <TileId>[];
    for (final t in need) {
      final m = _lru.remove(t);
      if (m != null) {
        _lru[t] = m; // (most recent last)
        have[t] = m;
      } else {
        missing.add(t);
      }
    }
    var done = have.length;
    progress?.call(done, need.length);
    final fetched = await Future.wait(missing.map((t) async {
      final b = await store.get(elevationSource, t.z, t.x, t.y);
      progress?.call(++done, need.length);
      return b;
    }));
    final toDecode = <(TileId, Uint8List)>[
      for (var i = 0; i < missing.length; i++)
        if (fetched[i] != null) (missing[i], fetched[i]!),
    ];
    if (toDecode.isNotEmpty) {
      final pngs = [for (final e in toDecode) (e.$2, tilePixelM(e.$1.z, e.$1.y))];
      // (compute: a top-level function and its message only, nothing of this object goes along)
      final decoded = decodeInIsolate ? await compute(_decodeAll, pngs) : _decodeAll(pngs);
      for (var i = 0; i < toDecode.length; i++) {
        final h = decoded[i];
        if (h == null) continue;
        have[toDecode[i].$1] = h;
        _lru[toDecode[i].$1] = h;
      }
      while (_lru.length > keep) {
        _lru.remove(_lru.keys.first);
      }
    }
    return ElevationGrid(z, have);
  }


  // The ground height at one spot (null: no elevation data, e.g. offline and not cached)
  Future<double?> at(LatLng p, {int z = 14}) async => (await load([p], z)).heightAt(p);

  // Several spots at once (one read of their tiles); null where there's no data
  Future<List<double?>> heights(List<LatLng> points, {int z = 14}) async {
    final g = await load(points, z);
    return [for (final p in points) g.heightAt(p)];
  }

  // The ground from [a] to [b], one sample about every pixel (64 to 1200 samples)
  Future<GroundProfile?> profile(LatLng a, LatLng b, {void Function(int done, int total)? progress}) async {
    final dist = distanceM(a, b);
    final z = profileZoom(dist);
    final step = metresPerPixel((a.latitude + b.latitude) / 2, z);
    final n = (dist / step).round().clamp(64, 1200);
    final pts = [for (var i = 0; i <= n; i++) along(a, b, i / n)];
    final grid = await load(pts, z, progress: progress);
    final d = <double>[], h = <double>[];
    for (var i = 0; i <= n; i++) {
      final v = grid.heightAt(pts[i]);
      if (v == null) return null;
      d.add(dist * i / n);
      h.add(v);
    }
    return GroundProfile(d, h, z);
  }
}

// The ground between two points: distance from the start and height, in metres
class GroundProfile {
  final List<double> d, h;
  final int zoom;
  GroundProfile(this.d, this.h, this.zoom);
  double get length => d.last;
}
