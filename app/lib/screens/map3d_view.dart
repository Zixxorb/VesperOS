// The 3D map: a WebView with the bundled page (assets/map3d). It may only show that page; every
// tile it asks for is answered from the app's TileStore (saved areas, the cache, then the map
// servers, as the 2D map). Nothing the page sends is trusted beyond what parseMsg3d accepts.
// The page, MapLibre and its CSS go in as one document under a made-up https address (.invalid
// never resolves): a real origin for MapLibre's worker, which file:// pages may not get, and
// still nothing fetched from anywhere.

import 'dart:async';
import 'dart:convert';

import 'package:flutter/foundation.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:latlong2/latlong.dart';
import 'package:material_ui/material_ui.dart';
import 'package:webview_flutter/webview_flutter.dart';
import 'package:webview_flutter_android/webview_flutter_android.dart';

import '../map/compass.dart';
import '../map/elevation.dart';
import '../map/map3d.dart';
import '../map/tiles.dart';

const _base = 'https://vesper.invalid/map3d/';

String? _html;

// index.html with MapLibre, its CSS and map3d.js written in (each tag must be there)
Future<String> map3dPage() async {
  if (_html != null) return _html!;
  Future<String> a(String f) => rootBundle.loadString('assets/map3d/$f');
  final css = await a('maplibre-gl.css');
  final lib = (await a('maplibre-gl.js')).replaceAll(RegExp(r'//# sourceMappingURL=\S*'), '');
  final app = await a('map3d.js');
  var html = await a('index.html');
  for (final (tag, body) in [
    ('<link rel="stylesheet" href="maplibre-gl.css">', '<style>$css</style>'),
    ('<script src="maplibre-gl.js"></script>', '<script>$lib</script>'),
    ('<script src="map3d.js"></script>', '<script>$app</script>'),
  ]) {
    final i = html.indexOf(tag);
    if (i < 0) throw StateError('3D page: $tag missing');
    html = html.replaceRange(i, i + tag.length, body);
  }
  return _html = html;
}

class Map3dController {
  final WebViewController web;
  Map3dController(this.web);

  bool ready = false;
  final List<String> _queue = [];
  String? _lastNodes, _lastYou;

  Future<void> _run(String js) async {
    if (!ready) {
      _queue.add(js);
      return;
    }
    try {
      await web.runJavaScript(js);
    } catch (_) {}
  }

  void _flush() {
    final q = List.of(_queue);
    _queue.clear();
    for (final js in q) {
      unawaited(_run(js));
    }
  }

  // (sent only when changed: the page redraws every pin)
  void setNodes(List<Map<String, Object?>> nodes) {
    final j = jsonEncode(nodes);
    if (j == _lastNodes) return;
    _lastNodes = j;
    unawaited(_run('vesper.setNodes($j)'));
  }

  void setYou(LatLng? p) {
    final j = p == null ? 'null' : jsonEncode({'lat': p.latitude, 'lng': p.longitude});
    if (j == _lastYou) return;
    _lastYou = j;
    unawaited(_run('vesper.setYou($j)'));
  }

  void setExaggeration(double v) => unawaited(_run('vesper.setExaggeration(${v.toStringAsFixed(2)})'));

  void setStyle(TileSource s, {bool dark = false}) =>
      unawaited(_run('vesper.setStyle(${jsonEncode(styleFor3d(s, dark: dark))})'));

  void showLos(Map<String, Object?> ribbon, LatLng a, LatLng b, {bool fit = false}) => unawaited(_run(
      'vesper.showLos(${jsonEncode(ribbon)}, [${a.longitude}, ${a.latitude}], [${b.longitude}, ${b.latitude}], $fit)'));

  void clearLos() => unawaited(_run('vesper.clearLos()'));

  // Eye level at [p]: [height] m over the ground ([ground]: the app's height there, until the page
  // has its own), facing [bearing]
  void eye(LatLng p, {double? ground, double height = eyeHeight, double? bearing}) => unawaited(_run('vesper.eye(${jsonEncode({
        'lat': p.latitude,
        'lng': p.longitude,
        'h': height,
        'ground': ?ground,
        'bearing': ?bearing,
      })})'));

  void eyeOff() => unawaited(_run('vesper.eyeOff()'));

  // The compass at eye level ([run]: how many times it's been turned on: after a drag the page lets
  // go of the readings still on their way). To a tenth of a degree, only when changed, and not kept
  // for later while the page starts (30 a second).
  String? _lastFace;
  void face(Facing f, int run) {
    if (!ready) return;
    final j = '{"s":$run,"b":${f.bearing.toStringAsFixed(1)},"p":${f.pitch.toStringAsFixed(1)}}';
    if (j == _lastFace) return;
    _lastFace = j;
    unawaited(_run('vesper.face($j)'));
  }

  void faceOff() {
    _lastFace = null;
    unawaited(_run('vesper.face(null)'));
  }

  void flyTo(LatLng p, double mapZoom) =>
      unawaited(_run('vesper.flyTo(${jsonEncode({'lat': p.latitude, 'lng': p.longitude, 'zoom': toPageZoom(mapZoom)})})'));
}

class Map3dView extends StatefulWidget {
  final TileStore store;
  final LatLng center;
  final double mapZoom; // flutter_map's zoom (the 2D map's)
  final TileSource style;
  final bool dark;
  final double exaggeration;
  final void Function(Map3dController c) onCreated;
  final void Function(Msg3d m) onEvent; // ready, failed, camera, node tap, spot press
  const Map3dView(
      {super.key,
      required this.store,
      required this.center,
      required this.mapZoom,
      required this.style,
      this.dark = false,
      required this.exaggeration,
      required this.onCreated,
      required this.onEvent});

  @override
  State<Map3dView> createState() => _Map3dViewState();
}

class _Map3dViewState extends State<Map3dView> {
  late final WebViewController _web;
  late final Map3dController _c;
  Timer? _giveUp;
  int _cleaning = 0;
  final List<Completer<void>> _cleanWait = [];
  // Cleaned elevation tiles, the last few (the terrain and the shading each ask for the same ones)
  final _cleaned = <String, Uint8List>{};
  bool _started = false; // the page answered (and was asked to start the map)

  @override
  void initState() {
    super.initState();
    _web = WebViewController()
      ..setJavaScriptMode(JavaScriptMode.unrestricted)
      ..setBackgroundColor(const Color(0xFF1B1F24))
      ..addJavaScriptChannel('Vesper', onMessageReceived: (m) => _onMessage(m.message))
      ..setNavigationDelegate(NavigationDelegate(
        // (only the bundled page: no links, no other sites)
        onNavigationRequest: (r) => r.url == _base ? NavigationDecision.navigate : NavigationDecision.prevent,
        onWebResourceError: (e) {
          if (e.isForMainFrame ?? false) _fail('The 3D page didn\'t load');
        },
      ));
    _c = Map3dController(_web);
    widget.onCreated(_c);
    unawaited(map3dPage()
        .then((html) => _web.loadHtmlString(html, baseUrl: _base))
        .catchError((Object _) => _fail('The 3D page didn\'t load')));
    // (no WebGL, or the page stuck: back to 2D rather than a blank screen)
    // (the message says how far it got: the page, or the map in it)
    _giveUp = Timer(const Duration(seconds: 20), () {
      if (_c.ready) return;
      _fail(_started ? 'The 3D map didn\'t start on this phone (graphics)' : 'The 3D page didn\'t load');
    });
  }

  @override
  void dispose() {
    _giveUp?.cancel();
    super.dispose();
  }

  void _fail(String why) {
    _giveUp?.cancel();
    if (mounted) widget.onEvent(Failed3d(why));
  }

  void _onMessage(String raw) {
    final m = parseMsg3d(raw);
    if (m == null || !mounted) return;
    switch (m) {
      case PageLoaded3d():
        if (_started) return;
        _started = true;
        final init = {
          'style': styleFor3d(widget.style, dark: widget.dark),
          'lat': widget.center.latitude,
          'lng': widget.center.longitude,
          'zoom': toPageZoom(widget.mapZoom),
          'pitch': 60,
          'bearing': 0,
          'ex': widget.exaggeration,
        };
        unawaited(_web.runJavaScript('vesper.init(${jsonEncode(init)})').catchError((_) {}));
      case TileAsk3d():
        unawaited(_tile(m));
      case Ready3d():
        _giveUp?.cancel();
        _c.ready = true;
        _c._flush();
        widget.onEvent(m);
      case Failed3d():
        _fail(m.why.isEmpty ? 'The 3D view stopped' : m.why);
      default:
        widget.onEvent(m);
    }
  }

  Future<void> _tile(TileAsk3d t) async {
    Uint8List? b;
    try {
      b = await widget.store.get(t.source, t.z, t.x, t.y);
      if (b != null && t.source.id == elevationSource.id) {
        final key = '${t.z}/${t.x}/${t.y}';
        final hit = _cleaned.remove(key);
        b = hit ?? await _clean(b, t);
        _cleaned[key] = b; // (most recent last)
        if (_cleaned.length > 48) _cleaned.remove(_cleaned.keys.first);
      }
    } catch (_) {}
    if (!mounted) return;
    final b64 = b == null ? '' : base64Encode(b);
    try {
      await _web.runJavaScript('vesperTile(${t.id},"$b64")');
    } catch (_) {}
  }

  // An elevation tile with its stray pixels put right (off the main thread, two at a time)
  Future<Uint8List> _clean(Uint8List b, TileAsk3d t) async {
    while (_cleaning >= 2) {
      final c = Completer<void>();
      _cleanWait.add(c);
      await c.future;
    }
    _cleaning++;
    try {
      return await compute(cleanTerrariumPng, (b, tilePixelM(t.z, t.y)));
    } catch (_) {
      return b;
    } finally {
      _cleaning--;
      if (_cleanWait.isNotEmpty) _cleanWait.removeAt(0).complete();
    }
  }

  @override
  Widget build(BuildContext context) {
    // (every touch to the map: pan, pinch, two-finger tilt and turn)
    final touches = {Factory<OneSequenceGestureRecognizer>(() => EagerGestureRecognizer())};
    final p = _web.platform;
    if (p is AndroidWebViewController) {
      // The web view drawn by Android itself (hybrid composition), not copied through a texture
      // every frame: smoother on the user's phone (2026-12-14)
      return WebViewWidget.fromPlatformCreationParams(
        params: AndroidWebViewWidgetCreationParams(controller: p, gestureRecognizers: touches, displayWithHybridComposition: true),
      );
    }
    return WebViewWidget(controller: _web, gestureRecognizers: touches);
  }
}
