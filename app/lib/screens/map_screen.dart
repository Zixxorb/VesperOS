// The Map (stage 1, the user's plan 2026-12-13): the nodes that share a position on a switchable
// map (topographic, satellite, street), the phone's position, and for each node or any spot
// (long press) its ground height, distance and direction, and the line of sight from you.
// Positions are shown on the map only, never as numbers. Nothing here sends on the mesh.
// Stage 2 (the user's choices 2026-12-13): a 2D/3D switch on the same map; in 3D the terrain (at its
// real height each time 3D opens, up to 3x taller with the slider), nodes on poles as tall as their
// antennas, you on the ground, and the line of sight drawn over the terrain.

import 'dart:async';
import 'dart:math';

import 'package:flutter_map/flutter_map.dart';
import 'package:latlong2/latlong.dart';
import 'package:material_ui/material_ui.dart';
import 'package:shared_preferences/shared_preferences.dart';

import '../map/compass.dart';
import '../map/elevation.dart';
import '../map/geo.dart';
import '../map/los.dart';
import '../map/map3d.dart';
import '../map/map_nodes.dart';
import '../map/my_location.dart';
import '../map/store_tile_provider.dart';
import '../map/tiles.dart';
import '../mesh.dart';
import '../session.dart';
import '../units.dart';
import 'contacts_screen.dart' show ContactScreen, agoText, typeName;
import 'los_screen.dart';
import 'map3d_view.dart';
import 'offline_areas_screen.dart';

Color kindColor(NodeKind k) => switch (k) {
      NodeKind.repeater => const Color(0xFF8C8CFF),
      NodeKind.room => const Color(0xFF4FC3A1),
      NodeKind.sensor => const Color(0xFFE0A84F),
      NodeKind.person => const Color(0xFFE57FB0),
    };

IconData kindIcon(NodeKind k) => switch (k) {
      NodeKind.repeater => Icons.cell_tower,
      NodeKind.room => Icons.forum_outlined,
      NodeKind.sensor => Icons.sensors,
      NodeKind.person => Icons.person_outline,
    };

String kindPlural(NodeKind k) => switch (k) {
      NodeKind.repeater => 'Repeaters',
      NodeKind.room => 'Rooms',
      NodeKind.sensor => 'Sensors',
      NodeKind.person => 'People',
    };

class MapScreen extends StatefulWidget {
  final BoardSession session;
  final Contact? at; // opened on this node (its page's Position)
  final bool saved; // without a board: the nodes saved from the last one (connect_screen.dart)
  const MapScreen({super.key, required this.session, this.at, this.saved = false});

  @override
  State<MapScreen> createState() => _MapScreenState();
}

class _MapScreenState extends State<MapScreen> with WidgetsBindingObserver {
  final _map = MapController();
  final _loc = MyLocation();
  TileStore? _store;
  Elevation? _elev;
  TileSource _style = topoSource;
  StoreTileProvider? _tiles; // (one per style)
  final Set<NodeKind> _shown = {...NodeKind.values};
  late bool _moved = widget.at != null; // the user moved the map (don't jump to "you" any more)
  // the node it was opened on: shown whatever kinds are hidden (not saved as a choice)
  bool _showing(MapNode n) => _shown.contains(n.kind) || n.keyHex == widget.at?.keyHex;
  // Repeaters' antenna tops above sea level for their labels (the user's choice 2026-12-13):
  // ground from the elevation data plus the antenna height. Keyed by node and position.
  final Map<String, double> _top = {};
  final Map<String, DateTime> _topTried = {};
  bool _topBusy = false;
  bool _ready = false;
  // 3D
  bool _in3d = false;
  Map3dController? _m3;
  Camera3d? _cam3; // where the 3D camera is (the 2D map goes there on the way back)
  (LatLng, double) _enter3d = (const LatLng(0, 0), 3); // where the 2D map was
  double _ex = 1; // hills taller by (1: real height)
  // Eye level ("View from here", the user's choice 2026-12-14): standing at a spot at head height,
  // the hills at their real height (the slider's setting kept for after)
  bool _eye = false;
  double? _exBeforeEye;
  (LatLng, double?)? _eyeWait; // (waiting for the 3D page: the spot and its ground)
  // Eye level where the phone is (the user's choice 2026-12-14: its own map button, and it follows
  // them as they walk; the base for the AR view)
  bool _eyeFollow = false;
  // Its compass (the user's choices 2026-12-17): on by itself there, a button in the banner turns it
  // off and on; turning and tilting the phone turn and tilt the view; a drag pauses it. The phone's
  // sensor is read only while it's on and the app's in front.
  bool _compass = false;
  bool _noCompass = false; // (this phone has none)
  int _compassRun = 0; // (each time it's turned on)
  StreamSubscription<Facing>? _facingSub;
  Facing? _facing;
  // The phone in dark mode: maps darkened (the user's choice 2026-12-14)
  bool _dark = false;
  // The 3D map's style: satellite at eye level (the user's choice 2026-12-14: the topographic
  // map's white paper washed the ground out there), the chosen one otherwise
  TileSource get _style3d => _eye ? imagerySource : _style;
  void _apply3dStyle() => _m3?.setStyle(_style3d, dark: _dark);
  bool _eyeBusy = false;
  LatLng? _eyeNext;
  Map<String, double> _antennas = {};
  _Los3d? _los;
  final _bodyKey = GlobalKey();

  BoardSession get _s => widget.session;

  static const _kStyle = 'map_style', _kHidden = 'map_hidden_kinds', _kEx = 'map3d_exaggeration';

  @override
  void initState() {
    super.initState();
    _loc.addListener(_onLocation);
    AntennaHeights.changed.addListener(_antennaChanged);
    WidgetsBinding.instance.addObserver(this);
    unawaited(_init());
  }

  // Back from the phone's settings (location turned on, or precise allowed): look again. The
  // compass stops while the app's in the background, and goes on again when it's back.
  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    if (state == AppLifecycleState.resumed && _ready && _loc.state != LocState.ok) unawaited(_loc.start());
    if (state == AppLifecycleState.resumed && _compass && _facingSub == null) _compassListen();
    if (state == AppLifecycleState.paused || state == AppLifecycleState.hidden) _compassStop();
  }

  Future<void> _init() async {
    final p = await SharedPreferences.getInstance();
    final id = p.getString(_kStyle);
    _style = mapStyles.firstWhere((s) => s.id == id, orElse: () => topoSource);
    for (final k in p.getStringList(_kHidden) ?? const <String>[]) {
      _shown.removeWhere((x) => x.name == k);
    }
    unawaited(p.remove(_kEx)); // (no longer kept: 3D opens at real height every time)
    _antennas = await AntennaHeights.all();
    final store = await TileStore.open();
    if (!mounted) return;
    setState(() {
      _store = store;
      _elev = Elevation(store);
      _tiles = StoreTileProvider(store, _style);
      _ready = true;
    });
    unawaited(_loc.start());
  }

  @override
  void dispose() {
    WidgetsBinding.instance.removeObserver(this);
    AntennaHeights.changed.removeListener(_antennaChanged);
    _loc.removeListener(_onLocation);
    _loc.dispose();
    _compassStop();
    super.dispose();
  }

  // The first fix: the map goes to you (unless the user already moved it)
  bool _centred = false;
  void _onLocation() {
    if (!mounted) return;
    setState(() {});
    final p = _loc.position;
    if (p != null && _eye && _eyeFollow && _loc.usable) unawaited(_followTo(p));
    if (p != null && !_centred && !_moved && _ready) {
      _centred = true;
      // (after the frame: the map may not be laid out yet. And after everything else that waits for
      // that frame: the map tells its tiles its size there, with where it was before this move. Coming
      // second, that threw away the tiles for here, and the map stayed blurry until it was moved)
      WidgetsBinding.instance.addPostFrameCallback((_) => Future(() {
            if (mounted && !_moved) _map.move(p, 12);
          }));
    }
  }

  // Where the map opens: you if that's known already, the board's own position, else the nodes, else
  // the whole country
  (LatLng, double) _start(List<MapNode> nodes) {
    final at = widget.at;
    if (at != null) return (LatLng(at.latE6 / 1e6, at.lonE6 / 1e6), 13);
    final you = _loc.position;
    if (you != null) return (you, 12); // (as _onLocation: no tiles fetched for somewhere it's about to leave)
    final me = _s.self;
    if (me != null && (me.latE6 != 0 || me.lonE6 != 0)) return (LatLng(me.latE6 / 1e6, me.lonE6 / 1e6), 11);
    final reps = nodes.where((n) => n.kind == NodeKind.repeater).toList();
    final pick = reps.isNotEmpty ? reps : nodes;
    if (pick.isNotEmpty) {
      var lat = 0.0, lon = 0.0;
      for (final n in pick) {
        lat += n.position.latitude;
        lon += n.position.longitude;
      }
      return (LatLng(lat / pick.length, lon / pick.length), 10);
    }
    return (const LatLng(39.8, -98.6), 4);
  }

  Future<void> _setStyle(TileSource s) async {
    setState(() {
      _style = s;
      _tiles = StoreTileProvider(_store!, s);
    });
    _apply3dStyle();
    final p = await SharedPreferences.getInstance();
    await p.setString(_kStyle, s.id);
  }

  Future<void> _toggle(NodeKind k) async {
    setState(() => _shown.contains(k) ? _shown.remove(k) : _shown.add(k));
    final p = await SharedPreferences.getInstance();
    await p.setStringList(_kHidden, [for (final k in NodeKind.values) if (!_shown.contains(k)) k.name]);
  }

  void _pickStyle() {
    showModalBottomSheet<void>(
      context: context,
      showDragHandle: true,
      builder: (context) => SafeArea(
        child: Column(mainAxisSize: MainAxisSize.min, children: [
          for (final s in mapStyles)
            ListTile(
              leading: Icon(s == _style ? Icons.radio_button_checked : Icons.radio_button_unchecked),
              title: Text(s.name),
              subtitle: Text(switch (s.id) {
                'usgs_topo' => 'Contour lines and hill shading (US only)',
                'usgs_imagery' => 'Aerial photos (US only)',
                _ => 'OpenStreetMap, anywhere (not saved for offline use)',
              }),
              onTap: () {
                Navigator.pop(context);
                _setStyle(s);
              },
            ),
        ]),
      ),
    );
  }

  void _openAreas() {
    final store = _store;
    if (store == null) return;
    // (in 3D: the area a flat map of this size would show around the 3D view's centre)
    final cam = _cam3;
    final size = (_bodyKey.currentContext?.findRenderObject() as RenderBox?)?.size ?? MediaQuery.sizeOf(context);
    final LatLngBox view;
    if (_in3d && cam != null) {
      view = boxAround(cam.center, size.width, size.height, fromPageZoom(cam.zoom));
    } else {
      final b = _map.camera.visibleBounds;
      view = LatLngBox(b.southWest, b.northEast);
    }
    Navigator.of(context).push(MaterialPageRoute<void>(
      builder: (_) => OfflineAreasScreen(
        store: store,
        view: view,
        style: _style.downloadable ? _style : topoSource,
      ),
    ));
  }

  void _toYou() {
    final p = _loc.position;
    if (p == null) {
      unawaited(_loc.start());
      return;
    }
    if (_eye) _leaveEye();
    if (_in3d) {
      _m3?.flyTo(p, 13);
      return;
    }
    _map.move(p, _map.camera.zoom < 12 ? 13 : _map.camera.zoom);
  }

  // ---- 3D ----

  void _switch3d() {
    if (!_ready) return;
    if (!_in3d) {
      final c = _map.camera;
      setState(() {
        _enter3d = (c.center, c.zoom);
        _cam3 = null;
        _ex = 1;
        _in3d = true;
      });
      return;
    }
    _leave3d();
  }

  void _leave3d({String? why}) {
    final cam = _cam3;
    _compassOff(page: false);
    setState(() {
      _in3d = false;
      _m3 = null;
      _los = null;
      _eye = false;
      _eyeFollow = false;
      _eyeWait = null;
      _exBeforeEye = null;
    });
    // (the flat map goes where the 3D view was looking)
    if (cam != null) _map.move(cam.center, fromPageZoom(cam.zoom).clamp(3.0, 19.0));
    if (why != null) {
      ScaffoldMessenger.of(context).showSnackBar(SnackBar(content: Text('$why. Back to the flat map.')));
    }
  }

  void _on3d(Msg3d m) {
    if (!mounted || !_in3d) return;
    switch (m) {
      case Ready3d():
        setState(() {}); // (the nodes and you go to the page in build)
        if (_los?.result != null) unawaited(_drawLos(fit: true));
        final w = _eyeWait;
        if (w != null) {
          _eyeWait = null;
          _apply3dStyle();
          _m3?.eye(w.$1, ground: w.$2, bearing: 0);
        }
      case Failed3d():
        _leave3d(why: m.why);
      case Camera3d():
        _cam3 = m;
      case NodeTap3d():
        final n = mapNodes(_s.chats).where((n) => n.keyHex == m.key).firstOrNull;
        if (n != null) _nodeCard(n);
      case SpotPress3d():
        _spotCard(m.at);
      case HandLook3d():
        _compassOff(page: false); // (a drag: looking round by hand)
      default:
    }
  }

  static String _kindName(NodeKind k) => switch (k) {
        NodeKind.repeater => 'repeater',
        NodeKind.room => 'room',
        NodeKind.sensor => 'sensor',
        NodeKind.person => 'person',
      };

  void _push3d(List<MapNode> nodes) {
    final c = _m3;
    if (c == null) return;
    c.setNodes([
      for (final n in nodes)
        if (_showing(n))
          node3d(
            key: n.keyHex,
            name: n.name,
            kind: _kindName(n.kind),
            colour: kindColor(n.kind).toARGB32(),
            at: n.position,
            antenna: _antennas[n.keyHex] ?? AntennaHeights.defaultFor(n.kind),
            top: n.kind == NodeKind.repeater ? _top[_topKey(n)] : null,
          ),
    ]);
    c.setYou(_loc.position);
  }

  // Eye level at [p]: in 3D (switched to it from the flat map), the hills at their real height
  Future<void> _viewFromHere(LatLng p, {bool follow = false}) async {
    _eyeFollow = follow;
    if (!follow) _compassOff(); // (a spot elsewhere: looked round by hand)
    double? ground;
    try {
      ground = await _elev?.at(p);
    } catch (_) {
      // (offline here: the page's own ground is used)
    }
    if (!mounted || !_ready) return;
    if (!_in3d) {
      _switch3d(); // (3D opens at real height: back to that after)
      setState(() {
        _eye = true;
        _exBeforeEye = 1;
        _eyeWait = (p, ground);
      });
      return;
    }
    _exBeforeEye ??= _ex;
    setState(() {
      _eye = true;
      _ex = 1;
    });
    _m3?.setExaggeration(1);
    _apply3dStyle();
    _m3?.eye(p, ground: ground, bearing: _cam3?.bearing);
    unawaited(_drawLos());
  }

  // Eye level where the phone is, following it (again: leave)
  Future<void> _eyeHere() async {
    if (_eye && _eyeFollow) {
      _leaveEye();
      return;
    }
    final p = _loc.position;
    if (p == null || !_loc.usable) {
      if (_loc.state != LocState.ok || p == null) unawaited(_loc.start());
      ScaffoldMessenger.of(context).showSnackBar(SnackBar(
        content: Text(_loc.state == LocState.approximate
            ? 'Eye level where you are needs precise location.'
            : 'Eye level where you are needs your location.'),
      ));
      return;
    }
    await _viewFromHere(p, follow: true);
    if (mounted && _eye && _eyeFollow) _compassOn();
  }

  // The compass on: readings from the phone to the 3D view
  void _compassOn() {
    if (_noCompass) return;
    _compassRun++;
    setState(() => _compass = true);
    _compassListen();
  }

  void _compassListen() {
    _facingSub?.cancel();
    final run = _compassRun;
    _facingSub = Compass.watch(_loc.position).listen((f) {
      if (!mounted || run != _compassRun || !_compass) return;
      final was = _facing;
      _facing = f;
      _m3?.face(f, run);
      // (the banner: only when what it says changes)
      if (was == null || was.unsure != f.unsure || _accText(was) != _accText(f)) setState(() {});
    }, onError: (Object _) {
      _compassStop();
      if (!mounted) return;
      setState(() {
        _noCompass = true;
        _compass = false;
      });
    });
  }

  // Off: by its button, a drag (the page has stopped already), leaving eye level
  void _compassOff({bool page = true}) {
    _compassStop();
    if (page && _compass) _m3?.faceOff();
    if (_compass && mounted) setState(() => _compass = false);
    _compass = false;
  }

  // (the phone's sensor no longer read; the compass stays on to go again)
  void _compassStop() {
    unawaited(_facingSub?.cancel());
    _facingSub = null;
    _facing = null;
  }

  // The eye-level banner's words
  String _eyeText() {
    if (!_eyeFollow) return 'Eye level, real height\nDrag to look around, pinch to zoom';
    final f = _facing;
    final bits = [
      if (_loc.accuracyM != null) 'GPS ±${heightText(_loc.accuracyM!)}',
      if (_compass && _accText(f) != null) 'compass ${_accText(f)}',
    ];
    final head = 'Eye level where you are${bits.isEmpty ? '' : ' (${bits.join(', ')})'}';
    if (!_compass) return '$head\nFollows you as you walk. Drag to look around';
    if (f != null && f.unsure) return '$head\nCompass unsure: move the phone in a figure 8';
    return '$head\nTurns and tilts with the phone. Drag to look by hand';
  }

  // (in 5-degree steps: the phone's estimate wanders, and each change redraws the screen)
  static String? _accText(Facing? f) {
    final a = f?.accuracyDeg;
    return a == null ? null : '±${max(5, (a / 5).round() * 5)}°';
  }

  // As the phone moves: the eye goes with it (the newest position, once each ground's read)
  Future<void> _followTo(LatLng p) async {
    _eyeNext = p;
    if (_eyeBusy) return;
    _eyeBusy = true;
    try {
      while (_eyeNext != null) {
        final at = _eyeNext!;
        _eyeNext = null;
        double? ground;
        try {
          ground = await _elev?.at(at);
        } catch (_) {
          // (offline here: the page's own ground)
        }
        if (!mounted || !_eye || !_eyeFollow || _eyeWait != null) return;
        _m3?.eye(at, ground: ground);
      }
    } finally {
      _eyeBusy = false;
    }
  }

  void _leaveEye() {
    if (!_eye) return;
    _compassOff(page: false); // (the page's eye level stops it)
    final ex = _exBeforeEye ?? 1;
    setState(() {
      _eye = false;
      _eyeFollow = false;
      _eyeWait = null;
      _exBeforeEye = null;
      _ex = ex;
    });
    _m3?.eyeOff();
    _m3?.setExaggeration(ex);
    _apply3dStyle();
    unawaited(_drawLos());
  }

  Future<void> _setEx(double v) async {
    setState(() => _ex = v);
    _m3?.setExaggeration(v);
    unawaited(_drawLos());
  }

  // The line of sight drawn in 3D: the ground read once, then drawn (again after a height changes)
  Future<void> _startLos3d(LatLng to, String name, String key, double antennaDefault) async {
    final from = _loc.position;
    final elev = _elev;
    if (from == null || elev == null) return;
    final l = _Los3d(from, to, name, key, antennaDefault);
    setState(() => _los = l);
    final g = await elev.profile(from, to, progress: (d, t) {
      if (mounted && _los == l) setState(() => l.progress = (d, t));
    });
    if (!mounted || _los != l) return;
    if (g == null) {
      setState(() => l.error = 'Couldn\'t read the ground heights here: no connection, and this area isn\'t saved for '
          'offline use.');
      return;
    }
    l.ground = g;
    await _drawLos(fit: true);
  }

  Future<void> _drawLos({bool fit = false}) async {
    final l = _los;
    final g = l?.ground;
    if (l == null || g == null) return;
    final youH = await AntennaHeights.get(AntennaHeights.you, AntennaHeights.youDefault);
    final themH = await AntennaHeights.get(l.antennaKey, l.antennaDefault);
    final r = lineOfSight(g.d, g.h, startAntenna: youH, endAntenna: themH, freqMHz: radioFreqMHz(_s));
    if (!mounted || _los != l) return;
    setState(() => l.result = r);
    _m3?.showLos(losRibbon(r, l.from, l.to, exaggeration: _ex), l.from, l.to, fit: fit);
  }

  void _closeLos() {
    setState(() => _los = null);
    _m3?.clearLos();
  }

  void _losDetails(_Los3d l) {
    Navigator.of(context).push(MaterialPageRoute<void>(
      builder: (_) => LosScreen(
        session: _s,
        elevation: _elev!,
        from: l.from,
        to: l.to,
        toName: l.name,
        toAntennaKey: l.antennaKey,
        toAntennaDefault: l.antennaDefault,
      ),
    ));
  }

  Widget _losPanel(BuildContext context, _Los3d l) {
    final theme = Theme.of(context);
    final r = l.result;
    final Widget body;
    if (l.error != null) {
      body = Text(l.error!);
    } else if (r == null) {
      final (d, t) = l.progress;
      body = Column(crossAxisAlignment: CrossAxisAlignment.stretch, mainAxisSize: MainAxisSize.min, children: [
        Text(t > 0 ? 'Reading the ground: $d of $t tiles' : 'Reading the ground…'),
        const SizedBox(height: 8),
        LinearProgressIndicator(value: t > 0 ? d / t : null),
      ]);
    } else {
      final (icon, color, title, text) = losVerdict(r);
      body = Row(crossAxisAlignment: CrossAxisAlignment.start, children: [
        Icon(icon, color: color, size: 28),
        const SizedBox(width: 10),
        Expanded(
          child: Column(crossAxisAlignment: CrossAxisAlignment.start, mainAxisSize: MainAxisSize.min, children: [
            Text('$title · ${distanceText(r.length)} to ${l.name}',
                style: theme.textTheme.titleMedium?.copyWith(color: color), maxLines: 1, overflow: TextOverflow.ellipsis),
            Text(text, style: theme.textTheme.bodySmall, maxLines: 3, overflow: TextOverflow.ellipsis),
          ]),
        ),
      ]);
    }
    return Material(
      color: theme.colorScheme.surfaceContainerHigh,
      borderRadius: BorderRadius.circular(14),
      elevation: 3,
      child: Padding(
        padding: const EdgeInsets.fromLTRB(14, 8, 4, 4),
        child: Column(crossAxisAlignment: CrossAxisAlignment.stretch, mainAxisSize: MainAxisSize.min, children: [
          body,
          Row(mainAxisAlignment: MainAxisAlignment.end, children: [
            if (r != null) TextButton(onPressed: () => _losDetails(l), child: const Text('Details')),
            TextButton(onPressed: _closeLos, child: const Text('Close')),
          ]),
        ]),
      ),
    );
  }

  // ---- Repeater heights ----

  static String _topKey(MapNode n) => '${n.keyHex}@${n.contact.latE6},${n.contact.lonE6}';

  void _antennaChanged() {
    // (read again: the ground comes from memory, only the antenna changed)
    _top.clear();
    _topTried.clear();
    if (mounted) setState(() {});
    AntennaHeights.all().then((a) {
      if (!mounted) return;
      setState(() => _antennas = a);
      unawaited(_drawLos());
    });
  }

  // The repeaters without a height yet (tried again a minute after a miss, e.g. offline)
  void _wantTops(List<MapNode> nodes) {
    if (_topBusy || _elev == null) return;
    final now = DateTime.now();
    final need = [
      for (final n in nodes)
        if (n.kind == NodeKind.repeater &&
            !_top.containsKey(_topKey(n)) &&
            now.difference(_topTried[_topKey(n)] ?? DateTime(2000)) > const Duration(minutes: 1))
          n,
    ];
    if (need.isEmpty) return;
    _topBusy = true;
    for (final n in need) {
      _topTried[_topKey(n)] = now;
    }
    Future(() async {
      try {
        final ground = await _elev!.heights([for (final n in need) n.position]);
        final got = <String, double>{};
        for (var i = 0; i < need.length; i++) {
          final g = ground[i];
          if (g == null) continue;
          final n = need[i];
          got[_topKey(n)] = g + await AntennaHeights.get(n.keyHex, AntennaHeights.defaultFor(n.kind));
        }
        if (mounted && got.isNotEmpty) setState(() => _top.addAll(got));
      } catch (_) {
      } finally {
        _topBusy = false;
      }
    });
  }

  // ---- The cards ----

  void _nodeCard(MapNode n) {
    showModalBottomSheet<void>(
      context: context,
      showDragHandle: true,
      isScrollControlled: true,
      builder: (_) => _SpotCard(
        session: _s,
        elevation: _elev!,
        loc: _loc,
        target: n.position,
        title: n.name,
        icon: kindIcon(n.kind),
        color: kindColor(n.kind),
        subtitle: '${typeName(n.contact)} · ${n.saved ? 'heard' : 'heard (not saved)'} ${agoText(n.contact.lastAdvert)}',
        antennaKey: n.keyHex,
        antennaDefault: AntennaHeights.defaultFor(n.kind),
        onLineOfSight:
            _in3d ? () => _startLos3d(n.position, n.name, n.keyHex, AntennaHeights.defaultFor(n.kind)) : null,
        onContact: n.saved && !widget.saved // (its page needs the board)
            ? () => Navigator.of(context).push(MaterialPageRoute<void>(
                  builder: (_) => ContactScreen(session: _s, contact: n.contact, fromMap: true),
                ))
            : null,
      ),
    );
  }

  void _spotCard(LatLng p) {
    showModalBottomSheet<void>(
      context: context,
      showDragHandle: true,
      isScrollControlled: true,
      builder: (_) => _SpotCard(
        session: _s,
        elevation: _elev!,
        loc: _loc,
        target: p,
        title: 'This spot',
        icon: Icons.place_outlined,
        color: Theme.of(context).colorScheme.tertiary,
        subtitle: 'Long press anywhere on the map for its height and line of sight',
        antennaKey: 'spot',
        antennaDefault: AntennaHeights.repeaterDefault,
        onLineOfSight: _in3d ? () => _startLos3d(p, 'This spot', 'spot', AntennaHeights.repeaterDefault) : null,
        onViewFromHere: () => _viewFromHere(p),
      ),
    );
  }

  // ---- Building ----

  List<Marker> _markers(List<MapNode> nodes) => [
        for (final n in nodes)
          if (_showing(n))
            Marker(
              point: n.position,
              width: 170,
              height: 54,
              alignment: Marker.computePixelAlignment(width: 170, height: 54, left: 85, top: 15),
              child: GestureDetector(
                onTap: () => _nodeCard(n),
                child: Column(mainAxisSize: MainAxisSize.min, children: [
                  Container(
                    width: 30,
                    height: 30,
                    decoration: BoxDecoration(
                      color: kindColor(n.kind),
                      shape: BoxShape.circle,
                      border: Border.all(color: Colors.white, width: 2),
                      boxShadow: const [BoxShadow(blurRadius: 3, color: Colors.black54)],
                    ),
                    child: Icon(kindIcon(n.kind), size: 17, color: Colors.black87),
                  ),
                  const SizedBox(height: 2),
                  Container(
                    padding: const EdgeInsets.symmetric(horizontal: 5, vertical: 1),
                    decoration: BoxDecoration(color: Colors.black.withValues(alpha: 0.6), borderRadius: BorderRadius.circular(6)),
                    child: Row(mainAxisSize: MainAxisSize.min, children: [
                      Flexible(
                        child: Text(n.name,
                            maxLines: 1,
                            overflow: TextOverflow.ellipsis,
                            style: const TextStyle(color: Colors.white, fontSize: 11, fontWeight: FontWeight.w600)),
                      ),
                      // (the antenna top above sea level: repeaters only)
                      if (n.kind == NodeKind.repeater && _top[_topKey(n)] != null)
                        Text(' · ${heightText(_top[_topKey(n)]!)}',
                            style: const TextStyle(color: Colors.white70, fontSize: 11, fontWeight: FontWeight.w500)),
                    ]),
                  ),
                ]),
              ),
            ),
      ];

  Widget? _locationNote(BuildContext context) {
    final (String text, String action, VoidCallback onTap)? n = switch (_loc.state) {
      LocState.off => ('Location is off on this phone: turn it on for distances and line of sight.', 'Turn on',
          MyLocation.openLocationSettings),
      LocState.denied => ('Allow location for distances and line of sight (it stays on this phone).', 'Allow', _loc.start),
      LocState.deniedForever => ('Location is blocked for Vesper: allow it in the app\'s settings.', 'Settings', MyLocation.openSettings),
      LocState.approximate => ('Only approximate location is allowed: line of sight needs precise location.', 'Settings',
          MyLocation.openSettings),
      _ => null,
    };
    if (n == null) return null;
    return Material(
      color: Theme.of(context).colorScheme.surfaceContainerHigh,
      borderRadius: BorderRadius.circular(12),
      child: Padding(
        padding: const EdgeInsets.fromLTRB(14, 6, 6, 6),
        child: Row(children: [
          Expanded(child: Text(n.$1)),
          TextButton(onPressed: n.$3, child: Text(n.$2)),
        ]),
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    // (Back at eye level: out of it, not off the map)
    return PopScope(
      canPop: !_eye,
      onPopInvokedWithResult: (didPop, _) {
        if (!didPop) _leaveEye();
      },
      child: _page(context),
    );
  }

  Widget _page(BuildContext context) {
    return ListenableBuilder(
      listenable: Listenable.merge([_s, _s.chats]),
      builder: (context, _) {
        final nodes = mapNodes(_s.chats);
        _wantTops(nodes);
        final dark = MediaQuery.platformBrightnessOf(context) == Brightness.dark;
        if (dark != _dark) {
          _dark = dark;
          _apply3dStyle(); // (the phone switched while the map's open)
        }
        if (_in3d) _push3d(nodes);
        final counts = {for (final k in NodeKind.values) k: nodes.where((n) => n.kind == k).length};
        final (center, zoom) = _start(nodes);
        final you = _loc.position;
        final note = _locationNote(context);
        return Scaffold(
          appBar: AppBar(
            title: const Text('Map'),
            actions: [
              IconButton(tooltip: 'Map style', icon: const Icon(Icons.layers_outlined), onPressed: _pickStyle),
              IconButton(tooltip: 'Offline areas', icon: const Icon(Icons.download_for_offline_outlined), onPressed: _openAreas),
            ],
          ),
          floatingActionButton: Column(mainAxisSize: MainAxisSize.min, children: [
            FloatingActionButton.small(
              heroTag: 'map_eye',
              tooltip: _eye && _eyeFollow ? 'Leave eye level' : 'Eye level where you are',
              backgroundColor: _eye && _eyeFollow ? Theme.of(context).colorScheme.primary : null,
              foregroundColor: _eye && _eyeFollow ? Theme.of(context).colorScheme.onPrimary : null,
              onPressed: _eyeHere,
              child: const Icon(Icons.directions_walk),
            ),
            const SizedBox(height: 10),
            FloatingActionButton.small(
              heroTag: 'map_3d',
              tooltip: _in3d ? 'Flat map' : '3D',
              onPressed: _switch3d,
              child: Text(_in3d ? '2D' : '3D', style: const TextStyle(fontWeight: FontWeight.w700)),
            ),
            const SizedBox(height: 10),
            FloatingActionButton(
              heroTag: 'map_you',
              tooltip: 'You',
              onPressed: _toYou,
              child: Icon(you != null ? Icons.my_location : Icons.location_searching),
            ),
          ]),
          body: !_ready
              ? const Center(child: CircularProgressIndicator())
              : Stack(key: _bodyKey, children: [
                  FlutterMap(
                    mapController: _map,
                    options: MapOptions(
                      initialCenter: center,
                      initialZoom: zoom,
                      minZoom: 3,
                      maxZoom: 19,
                      interactionOptions: const InteractionOptions(flags: InteractiveFlag.all & ~InteractiveFlag.rotate),
                      onLongPress: (_, p) => _spotCard(p),
                      onPositionChanged: (_, hasGesture) {
                        if (hasGesture) _moved = true;
                      },
                    ),
                    children: [
                      TileLayer(
                        key: ValueKey(_style.id),
                        tileProvider: _tiles!,
                        maxNativeZoom: _style.maxNativeZoom,
                        maxZoom: 19,
                        userAgentPackageName: 'io.github.zixxorb.vesper',
                        tileBuilder: dark
                            ? (context, tile, _) =>
                                ColorFiltered(colorFilter: ColorFilter.matrix(darkMatrixFor(_style)), child: tile)
                            : null,
                      ),
                      MarkerLayer(markers: _markers(nodes)),
                      if (you != null)
                        MarkerLayer(markers: [
                          Marker(
                            point: you,
                            width: 22,
                            height: 22,
                            child: Container(
                              decoration: BoxDecoration(
                                color: const Color(0xFF4F9CFF),
                                shape: BoxShape.circle,
                                border: Border.all(color: Colors.white, width: 3),
                                boxShadow: const [BoxShadow(blurRadius: 4, color: Colors.black54)],
                              ),
                            ),
                          ),
                        ]),
                    ],
                  ),
                  if (_in3d)
                    Positioned.fill(
                      key: const ValueKey('map3d'),
                      child: Map3dView(
                        store: _store!,
                        center: _enter3d.$1,
                        mapZoom: _enter3d.$2,
                        style: _style3d,
                        dark: dark,
                        exaggeration: _ex,
                        onCreated: (c) => _m3 = c,
                        onEvent: _on3d,
                      ),
                    ),
                  if (_in3d && _los != null)
                    Positioned(left: 8, right: 84, bottom: 22 + MediaQuery.paddingOf(context).bottom, child: _losPanel(context, _los!)),
                  // (the sources' credit, as their terms ask: always in full view, so above the phone's
                  // navigation bar, on two lines if it must; more in About > licences: mapDataCredits)
                  Positioned(
                    left: 0,
                    right: 84,
                    bottom: MediaQuery.paddingOf(context).bottom,
                    child: Align(alignment: Alignment.bottomLeft, heightFactor: 1, child: Container(
                      padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 2),
                      color: Colors.black.withValues(alpha: 0.55),
                      child: Text('${(_in3d ? _style3d : _style).attribution} · ${elevationSource.attribution}',
                          style: const TextStyle(color: Colors.white, fontSize: 10)),
                    )),
                  ),
                  Positioned(
                    left: 8,
                    right: 8,
                    top: 8,
                    child: Column(crossAxisAlignment: CrossAxisAlignment.stretch, children: [
                      SingleChildScrollView(
                        scrollDirection: Axis.horizontal,
                        child: Row(children: [
                          for (final k in NodeKind.values)
                            if (counts[k]! > 0 || k != NodeKind.sensor)
                              Padding(
                                padding: const EdgeInsets.only(right: 6),
                                child: FilterChip(
                                  avatar: Icon(kindIcon(k), size: 18, color: kindColor(k)),
                                  label: Text('${kindPlural(k)} ${counts[k]}'),
                                  selected: _shown.contains(k),
                                  showCheckmark: false,
                                  onSelected: (_) => _toggle(k),
                                ),
                              ),
                        ]),
                      ),
                      if (_in3d && _eye) ...[
                        const SizedBox(height: 6),
                        Material(
                          color: Theme.of(context).colorScheme.surfaceContainerHigh.withValues(alpha: 0.92),
                          borderRadius: BorderRadius.circular(12),
                          child: Padding(
                            padding: const EdgeInsets.fromLTRB(14, 6, 6, 6),
                            child: Row(children: [
                              Icon(_eyeFollow ? Icons.directions_walk : Icons.landscape_outlined),
                              const SizedBox(width: 10),
                              Expanded(child: Text(_eyeText())),
                              if (_eyeFollow && !_noCompass)
                                IconButton(
                                  tooltip: _compass ? 'Compass on: turn it off' : 'Compass off: turn it on',
                                  isSelected: _compass,
                                  icon: const Icon(Icons.explore_off_outlined),
                                  selectedIcon: Icon(Icons.explore, color: Theme.of(context).colorScheme.primary),
                                  onPressed: () => _compass ? _compassOff() : _compassOn(),
                                ),
                              TextButton(onPressed: _leaveEye, child: const Text('Leave')),
                            ]),
                          ),
                        ),
                      ],
                      if (_in3d && !_eye) ...[
                        const SizedBox(height: 6),
                        Material(
                          color: Theme.of(context).colorScheme.surfaceContainerHigh.withValues(alpha: 0.92),
                          borderRadius: BorderRadius.circular(12),
                          child: Padding(
                            padding: const EdgeInsets.only(left: 14),
                            child: Row(children: [
                              Text(_ex == 1 ? 'Hills: real height' : 'Hills: ${_exText(_ex)}× taller'),
                              Expanded(
                                child: Slider(
                                  value: _ex,
                                  min: 1,
                                  max: 3,
                                  divisions: 8,
                                  onChanged: _setEx,
                                ),
                              ),
                            ]),
                          ),
                        ),
                      ],
                      if (note != null) ...[const SizedBox(height: 6), note],
                      if (nodes.isEmpty) ...[
                        const SizedBox(height: 6),
                        Material(
                          color: Theme.of(context).colorScheme.surfaceContainerHigh,
                          borderRadius: BorderRadius.circular(12),
                          child: Padding(
                            padding: const EdgeInsets.all(12),
                            child: Text(widget.saved
                                ? 'None of the nodes saved from your last board share a position.'
                                : 'No contacts share a position yet. Nodes appear here when their adverts '
                                    'include one.'),
                          ),
                        ),
                      ],
                    ]),
                  ),
                ]),
        );
      },
    );
  }
}

// A node's or a spot's card: height, distance and direction from you, line of sight
class _SpotCard extends StatefulWidget {
  final BoardSession session;
  final Elevation elevation;
  final MyLocation loc;
  final LatLng target;
  final String title, subtitle;
  final IconData icon;
  final Color color;
  final String antennaKey;
  final double antennaDefault;
  final VoidCallback? onContact;
  final VoidCallback? onLineOfSight; // (3D: drawn on the map instead of the profile page)
  final VoidCallback? onViewFromHere; // (eye level there, in 3D)
  const _SpotCard(
      {required this.session,
      required this.elevation,
      required this.loc,
      required this.target,
      required this.title,
      required this.subtitle,
      required this.icon,
      required this.color,
      required this.antennaKey,
      required this.antennaDefault,
      this.onContact,
      this.onLineOfSight,
      this.onViewFromHere});

  @override
  State<_SpotCard> createState() => _SpotCardState();
}

class _SpotCardState extends State<_SpotCard> {
  double? _ground;
  bool _groundFailed = false;
  double? _antenna;
  bool _antennaSet = false;

  @override
  void initState() {
    super.initState();
    widget.loc.addListener(_changed);
    widget.elevation.at(widget.target).then((v) {
      if (mounted) setState(() => v == null ? _groundFailed = true : _ground = v);
    });
    _readAntenna();
  }

  Future<void> _readAntenna() async {
    final h = await AntennaHeights.get(widget.antennaKey, widget.antennaDefault);
    final set = await AntennaHeights.isSet(widget.antennaKey);
    if (mounted) {
      setState(() {
        _antenna = h;
        _antennaSet = set;
      });
    }
  }

  void _changed() {
    if (mounted) setState(() {});
  }

  @override
  void dispose() {
    widget.loc.removeListener(_changed);
    super.dispose();
  }

  Future<void> _editAntenna() async {
    final v = await askAntennaHeight(context, widget.title, _antenna ?? widget.antennaDefault);
    if (v == null) return;
    await AntennaHeights.set(widget.antennaKey, v);
    await _readAntenna();
  }

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final you = widget.loc.position;
    final canLos = widget.loc.usable;
    final dist = you != null ? distanceM(you, widget.target) : null;
    final dir = you != null ? bearingDeg(you, widget.target) : null;
    return SafeArea(
      child: Padding(
        padding: const EdgeInsets.fromLTRB(20, 0, 20, 16),
        child: Column(mainAxisSize: MainAxisSize.min, crossAxisAlignment: CrossAxisAlignment.start, children: [
          Row(children: [
            CircleAvatar(backgroundColor: widget.color, child: Icon(widget.icon, color: Colors.black87)),
            const SizedBox(width: 14),
            Expanded(
              child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
                Text(widget.title, style: theme.textTheme.titleLarge, maxLines: 1, overflow: TextOverflow.ellipsis),
                Text(widget.subtitle, style: theme.textTheme.bodyMedium?.copyWith(color: theme.colorScheme.onSurfaceVariant)),
              ]),
            ),
          ]),
          const SizedBox(height: 8),
          ListTile(
            contentPadding: EdgeInsets.zero,
            leading: const Icon(Icons.straighten),
            title: Text(dist != null ? '${distanceText(dist)} ${compassPoint(dir!)} of you' : 'Distance from you'),
            subtitle: dist == null ? const Text('Needs your location') : Text('Direction ${dir!.round()}°'),
          ),
          ListTile(
            contentPadding: EdgeInsets.zero,
            leading: const Icon(Icons.terrain_outlined),
            title: Text(_ground != null
                ? 'Ground ${heightText(_ground!)} above sea level'
                : (_groundFailed ? 'Ground height: not available offline here' : 'Ground height…')),
            subtitle: const Text('From elevation data (bare ground)'),
          ),
          ListTile(
            contentPadding: EdgeInsets.zero,
            leading: const Icon(Icons.height),
            title: Text(_antenna == null
                ? 'Antenna height…'
                : 'Antenna ${heightText(_antenna!, fine: true)} above the ground${_antennaSet ? '' : ' (a guess)'}'),
            subtitle: Text(_ground != null && _antenna != null
                ? 'Top at ${heightText(_ground! + _antenna!)} above sea level · tap to change'
                : 'Tap to change'),
            onTap: _editAntenna,
          ),
          const SizedBox(height: 8),
          Row(children: [
            Expanded(
              child: FilledButton.icon(
                icon: const Icon(Icons.visibility_outlined),
                label: const Text('Line of sight'),
                onPressed: canLos
                    ? () {
                        Navigator.pop(context);
                        if (widget.onLineOfSight != null) {
                          widget.onLineOfSight!();
                          return;
                        }
                        Navigator.of(context).push(MaterialPageRoute<void>(
                          builder: (_) => LosScreen(
                            session: widget.session,
                            elevation: widget.elevation,
                            from: you!,
                            to: widget.target,
                            toName: widget.title,
                            toAntennaKey: widget.antennaKey,
                            toAntennaDefault: widget.antennaDefault,
                          ),
                        ));
                      }
                    : null,
              ),
            ),
            if (widget.onContact != null) ...[
              const SizedBox(width: 10),
              OutlinedButton(
                onPressed: () {
                  Navigator.pop(context);
                  widget.onContact!();
                },
                child: const Text('Contact'),
              ),
            ],
            if (widget.onViewFromHere != null) ...[
              const SizedBox(width: 10),
              OutlinedButton.icon(
                icon: const Icon(Icons.landscape_outlined),
                label: const Text('View from here'),
                onPressed: () {
                  Navigator.pop(context);
                  widget.onViewFromHere!();
                },
              ),
            ],
          ]),
          if (!canLos)
            Padding(
              padding: const EdgeInsets.only(top: 6),
              child: Text(
                  widget.loc.state == LocState.approximate
                      ? 'Line of sight needs precise location.'
                      : 'Line of sight needs your location.',
                  style: theme.textTheme.bodySmall),
            ),
        ]),
      ),
    );
  }
}

// 1 -> "1", 1.25 -> "1.25", 1.5 -> "1.5"
String _exText(double v) {
  final s = v.toStringAsFixed(2).replaceFirst(RegExp(r'0+$'), '');
  return s.endsWith('.') ? s.substring(0, s.length - 1) : s;
}

// An antenna's height in meters (0 to 300; typed in the unit shown), or null if cancelled
Future<double?> askAntennaHeight(BuildContext context, String name, double current) async {
  final first = heightNumber(current, fine: true);
  final c = TextEditingController(text: first);
  final r = await showDialog<double>(
    context: context,
    builder: (context) {
      String? error;
      return StatefulBuilder(builder: (context, set) {
        void ok() {
          final v = double.tryParse(c.text.trim().replaceAll(',', '.'));
          if (v == null || v < 0 || heightMeters(v) > 300) {
            set(() => error = 'A height from 0 to ${Units.feet.value ? '984 ft' : '300 m'}');
            return;
          }
          // (not touched: as it was, not the rounded number shown)
          Navigator.pop(context, c.text.trim() == first ? current : heightMeters(v));
        }

        return AlertDialog(
          title: Text('Antenna height: $name'),
          content: Column(mainAxisSize: MainAxisSize.min, children: [
            Text('How high the antenna is above the ground: a handheld about ${Units.feet.value ? '5 ft' : '1.5 m'}, '
                'a roof ${Units.feet.value ? '20 to 30 ft' : '6 to 10 m'}, a tower more.'),
            const SizedBox(height: 12),
            TextField(
              controller: c,
              autofocus: true,
              keyboardType: const TextInputType.numberWithOptions(decimal: true),
              decoration: InputDecoration(suffixText: heightUnit, errorText: error),
              onSubmitted: (_) => ok(),
            ),
          ]),
          actions: [
            TextButton(onPressed: () => Navigator.pop(context), child: const Text('Cancel')),
            FilledButton(onPressed: ok, child: const Text('Save')),
          ],
        );
      });
    },
  );
  // (the controller is left to go with the dialog: disposed here, it could still be in use while
  // the dialog animates away)
  return r;
}

// A line of sight shown in 3D: the ground read once, the verdict redone when heights change
class _Los3d {
  final LatLng from, to;
  final String name, antennaKey;
  final double antennaDefault;
  _Los3d(this.from, this.to, this.name, this.antennaKey, this.antennaDefault);
  (int, int) progress = (0, 0);
  GroundProfile? ground;
  LosResult? result;
  String? error;
}
