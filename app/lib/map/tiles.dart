// Map and elevation tiles: where they come from, and keeping them on the phone. Every tile the
// map or the line of sight needs goes through [TileStore]: a downloaded area first, then the
// cache, then the server (the only outward requests the map makes; they say which area is
// looked at, nothing else: a plain app name as User-Agent, no account, no key).
//
// Sources (2026-12-13; each one's terms):
// - USGS Topo / USGS Imagery: The National Map, no use restrictions, the US only, zoom 16 at most
//   (ArcGIS order: {z}/{y}/{x}).
// - OpenStreetMap: viewing only (its tile policy forbids bulk downloads: not in offline areas).
// - Terrain Tiles on AWS (terrarium): elevation, free with attribution, zoom 15 at most.

import 'dart:async';
import 'dart:io';
import 'dart:typed_data';

import 'package:path_provider/path_provider.dart';

import '../platform.dart';
import '../version.dart';
import 'geo.dart';

class TileSource {
  final String id, name, attribution;
  final String Function(int z, int x, int y) url;
  final int maxNativeZoom;
  final bool downloadable; // allowed in offline areas
  final int avgBytes; // a tile's usual size (download estimates)
  const TileSource(
      {required this.id,
      required this.name,
      required this.attribution,
      required this.url,
      required this.maxNativeZoom,
      required this.downloadable,
      required this.avgBytes});
}

String _usgs(String service, int z, int x, int y) =>
    'https://basemap.nationalmap.gov/arcgis/rest/services/$service/MapServer/tile/$z/$y/$x';

final topoSource = TileSource(
  id: 'usgs_topo',
  name: 'Topographic',
  attribution: 'USGS The National Map',
  url: (z, x, y) => _usgs('USGSTopo', z, x, y),
  maxNativeZoom: 16,
  downloadable: true,
  avgBytes: 25000,
);

final imagerySource = TileSource(
  id: 'usgs_imagery',
  name: 'Satellite',
  attribution: 'USDA, USGS The National Map: Orthoimagery',
  url: (z, x, y) => _usgs('USGSImageryOnly', z, x, y),
  maxNativeZoom: 16,
  downloadable: true,
  avgBytes: 35000,
);

final streetSource = TileSource(
  id: 'osm',
  name: 'Street',
  attribution: '© OpenStreetMap contributors',
  url: (z, x, y) => 'https://tile.openstreetmap.org/$z/$x/$y.png',
  maxNativeZoom: 19,
  downloadable: false,
  avgBytes: 20000,
);

final elevationSource = TileSource(
  id: 'terrarium',
  name: 'Elevation',
  attribution: 'Terrain Tiles (Mapzen, AWS Open Data)',
  url: (z, x, y) => 'https://s3.amazonaws.com/elevation-tiles-prod/terrarium/$z/$x/$y.png',
  maxNativeZoom: 15,
  downloadable: true,
  avgBytes: 90000,
);

final mapStyles = [topoSource, imagerySource, streetSource];

// Dark maps (the phone in dark mode; the user's choice 2026-12-14: our own maps recoloured, so
// offline areas work and no other server's asked). Drawn maps: brightness turned over (white
// paper -> dark grey 25, black lines -> light 230) with the hues turned back (water stays blue):
// -0.8 x a 180 degree hue turn, plus 229.5. Photos: only dimmed.
const darkPaperMatrix = <double>[
  0.4592, -1.144, -0.1152, 0, 229.5,
  -0.3408, -0.344, -0.1152, 0, 229.5,
  -0.3408, -1.144, 0.6848, 0, 229.5,
  0, 0, 0, 1, 0,
];
const dimPhotoMatrix = <double>[
  0.7, 0, 0, 0, 0,
  0, 0.7, 0, 0, 0,
  0, 0, 0.7, 0, 0,
  0, 0, 0, 1, 0,
];
List<double> darkMatrixFor(TileSource s) => s.id == imagerySource.id ? dimPhotoMatrix : darkPaperMatrix;

// (the version: pubspec.yaml's, map_test.dart checks. The address: the tile servers ask who's calling)
const userAgent = 'Vesper/$appVersion (+https://github.com/Zixxorb/VesperOS)';

// Where the maps come from and their licences: About > licences > Map data (main.dart). The terrain
// list is the one its makers ask for (github.com/tilezen/joerd, docs/attribution.md).
const mapDataCredits = '''
Street map: © OpenStreetMap contributors. The data is available under the Open Database License (ODbL): https://www.openstreetmap.org/copyright

Topographic map: USGS The National Map. Map services and data are in the public domain.

Satellite: USDA, USGS The National Map: Orthoimagery. Public domain.

Ground heights: Terrain Tiles (Mapzen, hosted by AWS Open Data), made from:

ArcticDEM terrain data DEM(s) were created from DigitalGlobe, Inc., imagery and funded under National Science Foundation awards 1043681, 1559691, and 1542736.

Australia terrain data © Commonwealth of Australia (Geoscience Australia) 2017.

Austria terrain data © offene Daten Österreichs – Digitales Geländemodell (DGM) Österreich.

Canada terrain data contains information licensed under the Open Government Licence – Canada.

Europe terrain data produced using Copernicus data and information funded by the European Union - EU-DEM layers.

Global ETOPO1 terrain data: U.S. National Oceanic and Atmospheric Administration.

Mexico terrain data source: INEGI, Continental relief, 2016.

New Zealand terrain data Copyright 2011 Crown copyright (c) Land Information New Zealand and the New Zealand Government (All rights reserved).

Norway terrain data © Kartverket.

United Kingdom terrain data © Environment Agency copyright and/or database right 2015. All rights reserved.

United States 3DEP (formerly NED) and global GMTED2010 and SRTM terrain data courtesy of the U.S. Geological Survey.
''';

// Fetches one tile's bytes; null: none there (404) or no answer. Tests pass their own.
typedef TileFetcher = Future<Uint8List?> Function(Uri url);

class TileStore {
  final Directory cacheDir; // seen while browsing: the phone may clear it
  final Directory offlineDir; // downloaded areas: kept (and left out of backups)
  final TileFetcher _fetch;
  final int maxParallel;
  final Duration refreshAfter; // a cached (not downloaded) tile older than this is fetched again
  int _running = 0;
  final List<Completer<void>> _waiting = [];
  final Map<String, Future<Uint8List?>> _inFlight = {};
  bool offline = false; // the last fetch failed with no connection

  TileStore(this.cacheDir, this.offlineDir,
      {TileFetcher? fetch, this.maxParallel = 4, this.refreshAfter = const Duration(days: 30)})
      : _fetch = fetch ?? _httpFetch;

  static TileStore? _instance;

  // The app's store: cache/map_tiles and files/map_offline
  static Future<TileStore> open() async {
    if (_instance != null) return _instance!;
    final cache = Directory('${(await getApplicationCacheDirectory()).path}/map_tiles');
    final files = Directory('${(await privateStorage()).path}/map_offline');
    _instance = TileStore(cache, files);
    unawaited(_instance!.trimCache());
    return _instance!;
  }

  String _rel(TileSource s, int z, int x, int y) => '${s.id}/$z/$x/$y';
  File _cacheFile(TileSource s, int z, int x, int y) => File('${cacheDir.path}/${_rel(s, z, x, y)}');
  File offlineFile(TileSource s, int z, int x, int y) => File('${offlineDir.path}/${_rel(s, z, x, y)}');

  // A tile: from a downloaded area, the cache, or (when [network]) the server
  Future<Uint8List?> get(TileSource s, int z, int x, int y, {bool network = true}) async {
    final off = offlineFile(s, z, x, y);
    if (await off.exists()) return off.readAsBytes();
    final c = _cacheFile(s, z, x, y);
    Uint8List? stale;
    if (await c.exists()) {
      final age = DateTime.now().difference(await c.lastModified());
      final bytes = await c.readAsBytes();
      if (age < refreshAfter || !network) return bytes;
      stale = bytes;
    }
    if (!network) return null;
    final got = await _download(s, z, x, y, c);
    return got ?? stale;
  }

  // For an offline area: into the kept folder (skipped when already there). False: failed.
  Future<bool> keep(TileSource s, int z, int x, int y) async {
    final off = offlineFile(s, z, x, y);
    if (await off.exists()) return true;
    final c = _cacheFile(s, z, x, y);
    if (await c.exists()) {
      await off.parent.create(recursive: true);
      await c.copy(off.path);
      return true;
    }
    return await _download(s, z, x, y, off) != null;
  }

  Future<Uint8List?> _download(TileSource s, int z, int x, int y, File to) {
    final key = to.path;
    return _inFlight[key] ??= () async {
      await _slot();
      try {
        final bytes = await _fetch(Uri.parse(s.url(z, x, y)));
        offline = false; // (an answer, even "no tile": the connection works)
        if (bytes != null) {
          await to.parent.create(recursive: true);
          final tmp = File('${to.path}.part');
          await tmp.writeAsBytes(bytes, flush: false);
          await tmp.rename(to.path);
        }
        return bytes;
      } on SocketException {
        offline = true;
        return null;
      } catch (_) {
        return null;
      } finally {
        _release();
        _inFlight.remove(key);
      }
    }();
  }

  Future<void> _slot() async {
    if (_running < maxParallel) {
      _running++;
      return;
    }
    final c = Completer<void>();
    _waiting.add(c);
    await c.future;
  }

  void _release() {
    if (_waiting.isNotEmpty) {
      _waiting.removeAt(0).complete(); // (the slot passes on)
    } else {
      _running--;
    }
  }

  // The browsing cache kept under [maxBytes]: the oldest go first
  Future<void> trimCache({int maxBytes = 400 * 1024 * 1024}) async {
    try {
      if (!await cacheDir.exists()) return;
      final files = <(File, int, DateTime)>[];
      var total = 0;
      await for (final e in cacheDir.list(recursive: true, followLinks: false)) {
        if (e is File) {
          final st = await e.stat();
          files.add((e, st.size, st.modified));
          total += st.size;
        }
      }
      if (total <= maxBytes) return;
      files.sort((a, b) => a.$3.compareTo(b.$3));
      for (final f in files) {
        if (total <= maxBytes * 0.8) break;
        try {
          await f.$1.delete();
          total -= f.$2;
        } catch (_) {}
      }
    } catch (_) {}
  }

  static final HttpClient _client = HttpClient()
    ..userAgent = userAgent
    ..connectionTimeout = const Duration(seconds: 15);

  static Future<Uint8List?> _httpFetch(Uri url) async {
    final req = await _client.getUrl(url);
    final res = await req.close().timeout(const Duration(seconds: 30));
    if (res.statusCode != 200) {
      await res.drain<void>();
      return null;
    }
    final b = BytesBuilder(copy: false);
    await for (final chunk in res.timeout(const Duration(seconds: 30))) {
      b.add(chunk);
    }
    return b.takeBytes();
  }
}

// Which tiles an offline area holds: the map style(s) to [maxZoom] and elevation to 14
// (the line of sight reads zoom 12 to 14).
class AreaPlan {
  final LatLngBox box;
  final List<TileSource> styles;
  final int maxZoom;
  AreaPlan(this.box, this.styles, this.maxZoom);

  static const minZoom = 8, elevationMaxZoom = 14;

  Iterable<(TileSource, TileId)> tiles() sync* {
    for (final s in styles) {
      for (var z = minZoom; z <= maxZoom; z++) {
        for (final t in tilesIn(box.sw, box.ne, z)) {
          yield (s, t);
        }
      }
    }
    for (var z = minZoom; z <= elevationMaxZoom; z++) {
      for (final t in tilesIn(box.sw, box.ne, z)) {
        yield (elevationSource, t);
      }
    }
  }

  int get count {
    var n = 0;
    for (final _ in styles) {
      n += countTiles(box.sw, box.ne, minZoom, maxZoom);
    }
    return n + countTiles(box.sw, box.ne, minZoom, elevationMaxZoom);
  }

  int get estimatedBytes {
    var b = 0;
    for (final s in styles) {
      b += countTiles(box.sw, box.ne, minZoom, maxZoom) * s.avgBytes;
    }
    return b + countTiles(box.sw, box.ne, minZoom, elevationMaxZoom) * elevationSource.avgBytes;
  }
}
