// Ground height from elevation tiles (Terrain Tiles, "terrarium": metres = R*256 + G + B/256 -
// 32768, mostly bare ground: trees and buildings only partly). Tiles are decoded off the main
// thread and the last few kept in memory; heights are read between pixels (bilinear), across
// tile edges too.

import 'dart:collection';
import 'dart:math';

import 'package:flutter/foundation.dart';
import 'package:image/image.dart' as img;
import 'package:latlong2/latlong.dart';

import 'geo.dart';
import 'tiles.dart';

double terrariumMeters(int r, int g, int b) => r * 256.0 + g + b / 256.0 - 32768.0;

// One tile's 256 x 256 heights, row by row
Float32List decodeTerrarium(Uint8List png) {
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
  return out;
}

List<Float32List?> _decodeAll(List<Uint8List> pngs) => [
      for (final p in pngs)
        () {
          try {
            return decodeTerrarium(p);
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
      final pngs = [for (final e in toDecode) e.$2];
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
