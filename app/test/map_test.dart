// The map's core: tiles and distances, elevation tiles, the tile store, line of sight. Synthetic
// data only: no network (a fake fetcher) and no real positions beyond a public landmark.

import 'dart:io';
import 'dart:math';
import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:image/image.dart' as img;
import 'package:latlong2/latlong.dart';
import 'package:vesper/map/areas.dart';
import 'package:vesper/map/elevation.dart';
import 'package:vesper/map/geo.dart';
import 'package:vesper/map/los.dart';
import 'package:vesper/map/tiles.dart';

// A terrarium tile whose height is f(pixel x, pixel y)
Uint8List terrariumPng(double Function(int x, int y) f) {
  final im = img.Image(width: 256, height: 256);
  for (var y = 0; y < 256; y++) {
    for (var x = 0; x < 256; x++) {
      final v = f(x, y) + 32768;
      final r = v ~/ 256, g = (v - r * 256).floor(), b = ((v - v.floor()) * 256).round().clamp(0, 255);
      im.setPixelRgb(x, y, r, g, b);
    }
  }
  return img.encodePng(im);
}

void main() {
  group('geo', () {
    test('tiles: a known spot, and z/y/x order for USGS', () {
      const canyon = LatLng(36.0544, -112.1401); // (a public landmark)
      final (x, y) = tileXY(canyon, 16);
      expect([x.floor(), y.floor()], [12353, 25722]);
      final back = tileCorner(x, y, 16);
      expect(back.latitude, closeTo(canyon.latitude, 1e-9));
      expect(back.longitude, closeTo(canyon.longitude, 1e-9));
      expect(topoSource.url(16, 12353, 25722), endsWith('/USGSTopo/MapServer/tile/16/25722/12353'));
      expect(elevationSource.url(14, 3088, 6430), endsWith('/terrarium/14/3088/6430.png'));
    });

    test('distance, bearing, the way between', () {
      expect(distanceM(const LatLng(0, 0), const LatLng(1, 0)), closeTo(111195, 5));
      expect(bearingDeg(const LatLng(0, 0), const LatLng(0, 1)), closeTo(90, 1e-6));
      expect(bearingDeg(const LatLng(0, 0), const LatLng(-1, 0)), closeTo(180, 1e-6));
      expect(compassPoint(44), 'NE');
      expect(compassPoint(359), 'N');
      final mid = along(const LatLng(0, 0), const LatLng(0, 2), 0.5);
      expect(mid.longitude, closeTo(1, 1e-9));
    });

    test('an area: tile count matches the tiles listed', () {
      const box = LatLngBox(LatLng(36.0, -112.2), LatLng(36.1, -112.1));
      final plan = AreaPlan(box, [topoSource], 14);
      expect(plan.tiles().length, plan.count);
      expect(plan.estimatedBytes, greaterThan(0));
    });
  });

  group('elevation', () {
    test('terrarium decode', () {
      expect(terrariumMeters(128, 0, 0), 0);
      expect(terrariumMeters(0, 0, 0), -32768);
      final h = decodeTerrarium(terrariumPng((x, y) => x + y * 0.5));
      expect(h[0], closeTo(0, 0.01));
      expect(h[10 * 256 + 20], closeTo(25, 0.01));
    });

    test('stray pixels put right; real steep ground kept', () {
      // rolling ground with one needle 5000 m up, one pit 2000 m down, one impossible value
      double ground(int x, int y) => 200 + 30 * sin(x / 20) + 20 * cos(y / 15);
      final h = Float32List(65536);
      for (var y = 0; y < 256; y++) {
        for (var x = 0; x < 256; x++) {
          h[y * 256 + x] = ground(x, y);
        }
      }
      h[100 * 256 + 50] = 5200;
      h[30 * 256 + 200] = -1800;
      h[0] = 40000; // (a corner)
      final before = Float32List.fromList(h);
      expect(despike(h, 8), 3);
      expect(h[100 * 256 + 50], closeTo(ground(50, 100), 15));
      expect(h[30 * 256 + 200], closeTo(ground(200, 30), 15));
      expect(h[0], closeTo(ground(0, 0), 15));
      var changed = 0;
      for (var i = 0; i < 65536; i++) {
        if (h[i] != before[i]) changed++;
      }
      expect(changed, 3);

      // a cliff 800 m high, a 3-pixel-wide ridge 250 m up and a steep slope: nothing changed
      final c = Float32List(65536);
      for (var y = 0; y < 256; y++) {
        for (var x = 0; x < 256; x++) {
          c[y * 256 + x] = (x < 128 ? 100.0 : 900.0) + (y >= 60 && y <= 62 ? 250 : 0) + y * 6.0;
        }
      }
      final c0 = Float32List.fromList(c);
      expect(despike(c, 8), 0);
      expect(c, c0);

      // a coarse tile (500 m a pixel): needles 2 km and 2.5 pixels' width (1250 m) go, a big
      // real peak (600 m up from 1 km out, all round) stays
      final k = Float32List(65536)..fillRange(0, 65536, 400);
      k[10 * 256 + 10] = 2400;
      k[60 * 256 + 90] = 400 + 1250;
      for (var dy = -2; dy <= 2; dy++) {
        for (var dx = -2; dx <= 2; dx++) {
          k[(200 + dy) * 256 + 200 + dx] = 400 + 600 - 300.0 * max(dx.abs(), dy.abs());
        }
      }
      expect(despike(k, 500), 2);
      expect(k[10 * 256 + 10], 400);
      expect(k[60 * 256 + 90], 400);
      expect(k[200 * 256 + 200], 1000);
    });

    test('a 3D map elevation tile cleaned, the rest unchanged', () {
      final ok = terrariumPng((x, y) => 300 + x * 0.5);
      expect(identical(cleanTerrariumPng((ok, 8)), ok), isTrue); // (nothing to fix: sent as it came)
      final bad = terrariumPng((x, y) => x == 77 && y == 140 ? 6000 : 300 + x * 0.5);
      final fixed = decodeTerrarium(cleanTerrariumPng((bad, 8)));
      expect(fixed[140 * 256 + 77], closeTo(300 + 77 * 0.5, 2));
      final want = decodeTerrarium(ok);
      for (var i = 0; i < 65536; i++) {
        if (i != 140 * 256 + 77) expect(fixed[i], want[i]);
      }
      // and the line of sight's own reading of it
      expect(decodeTerrarium(bad, pixelM: 8)[140 * 256 + 77], closeTo(300 + 77 * 0.5, 2));
    });

    test('bilinear between pixels and across tile edges', () {
      const z = 10;
      // two side-by-side tiles forming one slope: height = global pixel x
      final a = Float32List(65536), b = Float32List(65536);
      for (var y = 0; y < 256; y++) {
        for (var x = 0; x < 256; x++) {
          a[y * 256 + x] = x.toDouble();
          b[y * 256 + x] = 256.0 + x;
        }
      }
      final grid = ElevationGrid(z, {const TileId(z, 100, 200): a, const TileId(z, 101, 200): b});
      // the point at global pixel x = 255.75 + 0.5 (between the last pixel of a and the first of b)
      final p = tileCorner(101 - 0.25 / 256 * 0 + (255.75 + 0.5 - 256) / 256, 200 + 100.5 / 256, z);
      expect(grid.heightAt(p), closeTo(255.75, 1e-3));
      // a tile not loaded: null
      expect(grid.heightAt(tileCorner(103.5, 200.5, z)), isNull);
    });

    test('the store: fetched once, then cached; offline areas kept; a profile from fake tiles', () async {
      final dir = await Directory.systemTemp.createTemp('vesper_map');
      final fetched = <String>[];
      final png = terrariumPng((x, y) => 100);
      final store = TileStore(Directory('${dir.path}/c'), Directory('${dir.path}/o'), fetch: (u) async {
        fetched.add(u.path);
        return png;
      });
      final b1 = await store.get(elevationSource, 14, 1, 2);
      final b2 = await store.get(elevationSource, 14, 1, 2);
      expect(b1, png);
      expect(b2, png);
      expect(fetched.length, 1);
      expect(await store.keep(elevationSource, 14, 1, 2), true); // (copied from the cache)
      expect(fetched.length, 1);
      expect(await store.offlineFile(elevationSource, 14, 1, 2).exists(), true);
      // no network and not stored: null
      expect(await store.get(elevationSource, 14, 9, 9, network: false), isNull);

      final e = Elevation(store, decodeInIsolate: false);
      const a = LatLng(36.0, -112.2), b = LatLng(36.02, -112.18);
      final prof = await e.profile(a, b);
      expect(prof, isNotNull);
      expect(prof!.h.every((v) => (v - 100).abs() < 0.01), true);
      expect(prof.length, closeTo(distanceM(a, b), 1));
      // several spots at once (the repeaters' labels)
      final hs = await e.heights([a, b]);
      expect(hs.length, 2);
      expect(hs.every((v) => v != null && (v - 100).abs() < 0.01), true);
      await dir.delete(recursive: true);
    });

    test('a long line (250 km, more tiles than kept in memory) still reads whole', () async {
      final dir = await Directory.systemTemp.createTemp('vesper_map');
      final png = terrariumPng((x, y) => 300);
      final store = TileStore(Directory('${dir.path}/c'), Directory('${dir.path}/o'), fetch: (u) async => png);
      final e = Elevation(store, keep: 8, decodeInIsolate: false);
      const a = LatLng(35.0, -113.0), b = LatLng(36.6, -110.8);
      expect(distanceM(a, b), greaterThan(250000));
      final prof = await e.profile(a, b);
      expect(prof, isNotNull);
      expect(prof!.h.every((v) => (v - 300).abs() < 0.01), true);
      await dir.delete(recursive: true);
    });

    test('a failed fetch: no profile (not a made-up ground)', () async {
      final dir = await Directory.systemTemp.createTemp('vesper_map');
      final store = TileStore(Directory('${dir.path}/c'), Directory('${dir.path}/o'), fetch: (u) async => null);
      final e = Elevation(store, decodeInIsolate: false);
      expect(await e.profile(const LatLng(36.0, -112.2), const LatLng(36.02, -112.18)), isNull);
      await dir.delete(recursive: true);
    });
  });

  group('offline areas', () {
    test('download, list, and delete keeps tiles another area still uses', () async {
      final dir = await Directory.systemTemp.createTemp('vesper_map');
      var fetches = 0;
      final store = TileStore(Directory('${dir.path}/c'), Directory('${dir.path}/o'), fetch: (u) async {
        fetches++;
        return Uint8List.fromList([1, 2, 3, 4]);
      });
      final areas = OfflineAreas(store);
      const boxA = LatLngBox(LatLng(36.00, -112.20), LatLng(36.05, -112.15));
      const boxB = LatLngBox(LatLng(36.03, -112.18), LatLng(36.08, -112.13)); // overlaps A
      final planA = AreaPlan(boxA, [topoSource], 12);
      final progress = <int>[];
      final a = await areas.download('A', planA, progress: (d, t, f) => progress.add(d));
      expect(a, isNotNull);
      expect(a!.tiles, planA.count);
      expect(a.failed, 0);
      expect(a.bytes, planA.count * 4);
      expect(fetches, planA.count);
      expect(progress.last, planA.count);
      final b = await areas.download('B', AreaPlan(boxB, [topoSource], 12));
      expect((await areas.list()).map((x) => x.name), ['A', 'B']);

      await areas.delete(a);
      expect((await areas.list()).map((x) => x.name), ['B']);
      for (final (s, t) in b!.plan().tiles()) {
        expect(await store.offlineFile(s, t.z, t.x, t.y).exists(), true, reason: '$s $t is B\'s');
      }
      final onlyA = planA.tiles().where((x) => !b.plan().tiles().any((y) => y.$1 == x.$1 && y.$2 == x.$2));
      expect(onlyA, isNotEmpty);
      for (final (s, t) in onlyA) {
        expect(await store.offlineFile(s, t.z, t.x, t.y).exists(), false);
      }
      await dir.delete(recursive: true);
    });

    test('stopped part way: nothing saved as an area', () async {
      final dir = await Directory.systemTemp.createTemp('vesper_map');
      final store = TileStore(Directory('${dir.path}/c'), Directory('${dir.path}/o'),
          fetch: (u) async => Uint8List.fromList([1]));
      final areas = OfflineAreas(store);
      var n = 0;
      final r = await areas.download('X', AreaPlan(const LatLngBox(LatLng(36.0, -112.2), LatLng(36.1, -112.1)), [topoSource], 13),
          progress: (d, t, f) => n = d, cancelled: () => n >= 5);
      expect(r, isNull);
      expect(await areas.list(), isEmpty);
      // (and what came in before Stop is gone again)
      final left = Directory('${dir.path}/o').existsSync()
          ? Directory('${dir.path}/o').listSync(recursive: true).whereType<File>().toList()
          : <File>[];
      expect(left, isEmpty);
      await dir.delete(recursive: true);
    });
  });

  group('line of sight', () {
    List<double> dist(double total, int n) => [for (var i = 0; i <= n; i++) total * i / n];

    test('Fresnel radius and the earth\'s bulge', () {
      // 10 km at 910.5 MHz, in the middle: 17.32 * sqrt(5 * 5 / (0.9105 * 10))
      expect(fresnelRadius(5000, 5000, 910.5), closeTo(17.32 * sqrt(25 / 9.105), 1e-6));
      expect(fresnelRadius(0, 10000, 910.5), 0);
      // 20 km, in the middle, k = 4/3: 1e8 / (2 * 4/3 * R)
      expect(earthBulge(10000, 10000), closeTo(1e8 / (2 * 4 / 3 * 6371008.8), 1e-9));
    });

    test('flat ground, high antennas: clear', () {
      final d = dist(5000, 100);
      final r = lineOfSight(d, List.filled(101, 0.0), startAntenna: 30, endAntenna: 30, freqMHz: 910.5);
      expect(r.verdict, LosVerdict.clear);
      expect(r.blocks, isEmpty);
      expect(r.minClearPct, greaterThan(60));
    });

    test('a hill above the line: blocked, how far and how much', () {
      final d = dist(10000, 100);
      final g = [for (var i = 0; i <= 100; i++) (i >= 40 && i <= 45) ? 50.0 : 0.0];
      final r = lineOfSight(d, g, startAntenna: 10, endAntenna: 10, freqMHz: 910.5);
      expect(r.verdict, LosVerdict.blocked);
      expect(r.blocks.length, 1);
      final b = r.blocks.single;
      expect(b.distance, inInclusiveRange(4000, 4500));
      // ground 50 + bulge, line at 10
      expect(b.above, closeTo(50 + earthBulge(b.distance, 10000 - b.distance) - 10, 1e-6));
    });

    test('the line clear but the zone not: partly blocked', () {
      final d = dist(10000, 100);
      // a ridge 5 m under a 20 m line: well inside the ~28 m zone
      final g = [for (var i = 0; i <= 100; i++) i == 50 ? 15.0 - earthBulge(5000, 5000) : 0.0];
      final r = lineOfSight(d, g, startAntenna: 20, endAntenna: 20, freqMHz: 910.5);
      expect(r.verdict, LosVerdict.partial);
      expect(r.blocks, isEmpty);
      expect(r.worst!.index, 50);
      expect(r.minClearPct, closeTo(5 / fresnelRadius(5000, 5000, 910.5) * 100, 1e-6));
    });
  });

  test('the tile servers are told the app\'s real version', () {
    final v = RegExp(r'^version: ([^+\s]+)', multiLine: true).firstMatch(File('pubspec.yaml').readAsStringSync())![1];
    expect(userAgent, startsWith('Vesper/$v '));
  });
  test('every map source is credited in About > licences too', () {
    for (final s in ['openstreetmap.org/copyright', 'Open Database License', 'USGS The National Map', 'Terrain Tiles', 'USDA']) {
      expect(mapDataCredits, contains(s));
    }
  });
}
