// The 3D map's app side: what the page may ask, the camera between 2D and 3D, and the line of
// sight's ribbon. Synthetic data only.

import 'dart:convert';
import 'dart:io';
import 'dart:math';

import 'package:flutter_test/flutter_test.dart';
import 'package:latlong2/latlong.dart';
import 'package:vesper/map/geo.dart';
import 'package:vesper/map/los.dart';
import 'package:vesper/map/map3d.dart';
import 'package:vesper/map/tiles.dart';
import 'package:vesper/screens/map3d_view.dart';

void main() {
  group('from the page', () {
    test('tile requests: known sources, in range, whole numbers', () {
      final ok = parseMsg3d('{"t":"tile","id":7,"s":"terrarium","z":12,"x":771,"y":1609}');
      expect(ok, isA<TileAsk3d>());
      final t = ok as TileAsk3d;
      expect([t.id, t.source.id, t.z, t.x, t.y], [7, 'terrarium', 12, 771, 1609]);
      expect(parseMsg3d('{"t":"tile","id":7,"s":"usgs_topo","z":16,"x":0,"y":65535}'), isA<TileAsk3d>());
      for (final bad in [
        '{"t":"tile","id":7,"s":"somewhere","z":3,"x":1,"y":1}', // unknown source
        '{"t":"tile","id":7,"s":"terrarium","z":16,"x":1,"y":1}', // past the source's zoom
        '{"t":"tile","id":7,"s":"usgs_topo","z":3,"x":8,"y":1}', // off the map
        '{"t":"tile","id":7,"s":"usgs_topo","z":3,"x":-1,"y":1}',
        '{"t":"tile","id":0,"s":"usgs_topo","z":3,"x":1,"y":1}', // bad id
        '{"t":"tile","id":1.5,"s":"usgs_topo","z":3,"x":1,"y":1}',
        '{"t":"tile","id":"1","s":"usgs_topo","z":3,"x":1,"y":1}',
        '{"t":"tile","s":"usgs_topo","z":3,"x":1,"y":1}',
        'not json',
        '[1,2]',
        '{"t":"navigate","url":"https://example.com"}',
      ]) {
        expect(parseMsg3d(bad), isNull, reason: bad);
      }
    });

    test('taps, long presses, the camera', () {
      expect((parseMsg3d('{"t":"node","k":"a1b2c3"}') as NodeTap3d).key, 'a1b2c3');
      expect(parseMsg3d('{"t":"node","k":"<script>"}'), isNull);
      expect(parseMsg3d('{"t":"node","k":"${'a' * 65}"}'), isNull);
      final s = parseMsg3d('{"t":"spot","lat":36.1,"lng":-112.1}') as SpotPress3d;
      expect([s.at.latitude, s.at.longitude], [36.1, -112.1]);
      expect(parseMsg3d('{"t":"spot","lat":96,"lng":0}'), isNull);
      final c = parseMsg3d('{"t":"cam","lat":36,"lng":-112,"zoom":11.5,"pitch":60,"bearing":-30}') as Camera3d;
      expect([c.zoom, c.pitch, c.bearing], [11.5, 60, -30]);
      expect(parseMsg3d('{"t":"cam","lat":36,"lng":-112,"zoom":99,"pitch":60,"bearing":0}'), isNull);
      expect(parseMsg3d('{"t":"ready"}'), isA<Ready3d>());
      expect(parseMsg3d('{"t":"page"}'), isA<PageLoaded3d>());
      expect((parseMsg3d('{"t":"fail","why":"${'x' * 500}"}') as Failed3d).why.length, 200);
      expect(parseMsg3d('{"t":"x","pad":"${'y' * 3000}"}'), isNull); // (too long to read)
    });
  });

  group('camera and geometry', () {
    test('2D and 3D zooms: the same scale', () {
      // MapLibre (512 px world) at z shows what flutter_map (256 px) shows at z + 1
      expect(toPageZoom(12), 11);
      expect(fromPageZoom(toPageZoom(13.4)), closeTo(13.4, 1e-12));
    });

    test('a point so many metres away', () {
      const p = LatLng(36.0, -112.0);
      for (final b in [0.0, 45.0, 90.0, 200.0, 315.0]) {
        final q = offsetM(p, b, 1234);
        expect(distanceM(p, q), closeTo(1234, 0.01));
        expect((bearingDeg(p, q) - b + 540) % 360 - 180, closeTo(0, 1e-6));
      }
    });

    test('the area a flat map shows around a centre', () {
      const c = LatLng(36.0, -112.0);
      final box = boxAround(c, 400, 800, 13.5);
      final mpp = metresPerPixel(36.0, 13) / pow(2, 0.5);
      expect(box.widthM, closeTo(400 * mpp, 400 * mpp * 0.01));
      expect(box.heightM, closeTo(800 * mpp, 800 * mpp * 0.01));
      expect(box.contains(c), true);
    });

    test('node colours as #rrggbb', () {
      expect(hexColour(0xFF8C8CFF), '#8c8cff');
      expect(hexColour(0xFF00000A), '#00000a');
      final n = node3d(key: 'ab', name: 'X', kind: 'repeater', colour: 0xFF8C8CFF, at: const LatLng(1, 2), antenna: 6);
      expect(n.containsKey('top'), false);
      expect(jsonDecode(jsonEncode(n))['c'], '#8c8cff');
      expect(styleFor3d(topoSource), {'id': 'usgs_topo', 'maxzoom': 16});
      expect(styleFor3d(imagerySource, dark: true), {'id': 'usgs_imagery', 'maxzoom': 16, 'dark': true});
    });

    test('dark maps: paper dark, lines light, water still blue, photos dimmed', () {
      List<double> apply(List<double> m, List<double> c) => [
            for (var r = 0; r < 3; r++)
              (m[r * 5] * c[0] + m[r * 5 + 1] * c[1] + m[r * 5 + 2] * c[2] + m[r * 5 + 4]).clamp(0.0, 255.0),
          ];
      final paper = darkMatrixFor(topoSource);
      for (final v in apply(paper, [255, 255, 255])) {
        expect(v, closeTo(25.5, 0.5));
      }
      for (final v in apply(paper, [0, 0, 0])) {
        expect(v, closeTo(229.5, 0.5));
      }
      final water = apply(paper, [160, 200, 255]); // (a light blue: lighter and bluer than the rest)
      expect(water[2] > water[0] && water[2] > water[1], true);
      expect(darkMatrixFor(streetSource), same(paper));
      expect(apply(darkMatrixFor(imagerySource), [100, 200, 50]), [70, 140, 35]);
    });
  });

  test('the page as the WebView gets it: everything written in, nothing to fetch', () async {
    TestWidgetsFlutterBinding.ensureInitialized();
    final html = await map3dPage();
    expect(html, isNot(contains('<script src=')));
    expect(html, isNot(contains('<link rel=')));
    expect(html, isNot(contains('sourceMappingURL')));
    expect(html, contains("connect-src 'none'"));
    expect(html, contains('maplibregl.addProtocol'));
    expect(html.length, greaterThan(1000000));
    // MapLibre's ground haze, worked out per pixel (tools/patch_maplibre_fog.py; unpatched: pure
    // blue and black at your feet at eye level). A MapLibre update needs the patch again.
    expect(html, contains('v_fog_zw=pos.zw;'));
    expect(html, isNot(contains('v_fog_depth=pos.z/pos.w')));
    final out = Platform.environment['VESPER_DUMP_PAGE'];
    if (out != null) File(out).writeAsStringSync(html);
  });

  group('the ribbon', () {
    const from = LatLng(36.0, -112.2), to = LatLng(36.05, -112.15);

    LosResult hillAt(double h) {
      final len = distanceM(from, to);
      final d = [for (var i = 0; i <= 600; i++) len * i / 600];
      final g = [for (var i = 0; i <= 600; i++) (i >= 290 && i <= 310) ? h : 0.0];
      return lineOfSight(d, g, startAntenna: 20, endAntenna: 20, freqMHz: 910.5);
    }

    List<Map<String, dynamic>> pieces(LosResult r, double ex, {int maxPieces = 240}) =>
        [for (final f in losRibbon(r, from, to, exaggeration: ex, maxPieces: maxPieces)['features'] as List) f as Map<String, dynamic>];

    test('at most the pieces asked for, end to end, closed rings', () {
      final r = hillAt(0);
      final p = pieces(r, 1.5);
      expect(p.length, lessThanOrEqualTo(240));
      expect(p.length, greaterThan(100));
      final first = (p.first['geometry']['coordinates'] as List).first as List;
      expect(first.first, first.last);
      expect(first.length, 5);
      // the first piece starts at you, the last ends at the node
      final a = first[0] as List;
      expect(distanceM(LatLng(a[1] as double, a[0] as double), from), lessThan(100));
    });

    test('over flat ground: all clear, floating at the line\'s height, stretched like the hills', () {
      final r = hillAt(0);
      final one = pieces(r, 1), two = pieces(r, 2);
      for (final f in one) {
        expect(f['properties']['c'], hexColour(losClear));
      }
      final mid1 = one[one.length ~/ 2]['properties'], mid2 = two[two.length ~/ 2]['properties'];
      final above = r.line[300] - r.ground[300]; // ~20 m (less the earth's curve)
      final thick = ribbonThickness(r.length);
      expect((mid1['b'] as num) + thick / 2, closeTo(above, 1.0));
      expect((mid2['b'] as num) + thick / 2, closeTo(above * 2, 2.0));
      expect((mid1['h'] as num) - (mid1['b'] as num), closeTo(thick, 1e-9));
    });

    test('a hill above the line: red pieces lying on the ground there, clear elsewhere', () {
      final r = hillAt(80);
      expect(r.verdict, LosVerdict.blocked);
      final p = pieces(r, 1.5);
      final red = p.where((f) => f['properties']['c'] == hexColour(losBlocked)).toList();
      expect(red, isNotEmpty);
      for (final f in red) {
        expect(f['properties']['b'], 0.0);
      }
      expect(p.first['properties']['c'], isNot(hexColour(losBlocked)));
      expect(p.last['properties']['c'], isNot(hexColour(losBlocked)));
    });

    // For a look at it in a browser: VESPER_DUMP_RIBBON=<file> writes the pieces as a script
    test('dump (only when asked)', () {
      final out = Platform.environment['VESPER_DUMP_RIBBON'];
      if (out == null) return;
      // the browser check's made-up hill: 1200 m plus a 900 m bump around (36.0, -112.1)
      (double, double) world(LatLng p) {
        final s = sin(p.latitude * pi / 180);
        return ((p.longitude + 180) / 360, 0.5 - log((1 + s) / (1 - s)) / (4 * pi));
      }

      final c = world(const LatLng(36.0, -112.1));
      const a = LatLng(35.92, -112.12), b = LatLng(36.0, -112.1);
      final len = distanceM(a, b);
      final d = [for (var i = 0; i <= 800; i++) len * i / 800];
      final g = [
        for (var i = 0; i <= 800; i++)
          () {
            final w = world(along(a, b, i / 800));
            final dx = w.$1 - c.$1, dy = w.$2 - c.$2;
            return 1200 + 900 * exp(-(dx * dx + dy * dy) / (0.00012 * 0.00012));
          }(),
      ];
      final r = lineOfSight(d, g, startAntenna: 1.5, endAntenna: 30, freqMHz: 910.5);
      final ribbon = losRibbon(r, a, b, exaggeration: 1.5);
      File(out).writeAsStringSync('window.RIBBON = ${jsonEncode({
            'geo': ribbon,
            'a': [a.longitude, a.latitude],
            'b': [b.longitude, b.latitude],
            'verdict': r.verdict.name,
          })};');
    });
  });
}
