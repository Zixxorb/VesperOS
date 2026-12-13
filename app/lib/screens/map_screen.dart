// The Map (stage 1, the user's plan 2026-12-13): the nodes that share a position on a switchable
// map (topographic, satellite, street), the phone's position, and for each node or any spot
// (long press) its ground height, distance and direction, and the line of sight from you.
// Positions are shown on the map only, never as numbers. Nothing here sends on the mesh.

import 'dart:async';

import 'package:flutter_map/flutter_map.dart';
import 'package:latlong2/latlong.dart';
import 'package:material_ui/material_ui.dart';
import 'package:shared_preferences/shared_preferences.dart';

import '../map/elevation.dart';
import '../map/geo.dart';
import '../map/map_nodes.dart';
import '../map/my_location.dart';
import '../map/store_tile_provider.dart';
import '../map/tiles.dart';
import '../session.dart';
import 'contacts_screen.dart' show ContactScreen, agoText, typeName;
import 'los_screen.dart';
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
  const MapScreen({super.key, required this.session});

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
  bool _moved = false; // the user moved the map (don't jump to "you" any more)
  // Repeaters' antenna tops above sea level for their labels (the user's choice 2026-12-13):
  // ground from the elevation data plus the antenna height. Keyed by node and position.
  final Map<String, double> _top = {};
  final Map<String, DateTime> _topTried = {};
  bool _topBusy = false;
  bool _ready = false;

  BoardSession get _s => widget.session;

  static const _kStyle = 'map_style', _kHidden = 'map_hidden_kinds';

  @override
  void initState() {
    super.initState();
    _loc.addListener(_onLocation);
    AntennaHeights.changed.addListener(_antennaChanged);
    WidgetsBinding.instance.addObserver(this);
    unawaited(_init());
  }

  // Back from the phone's settings (location turned on, or precise allowed): look again
  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    if (state == AppLifecycleState.resumed && _ready && _loc.state != LocState.ok) unawaited(_loc.start());
  }

  Future<void> _init() async {
    final p = await SharedPreferences.getInstance();
    final id = p.getString(_kStyle);
    _style = mapStyles.firstWhere((s) => s.id == id, orElse: () => topoSource);
    for (final k in p.getStringList(_kHidden) ?? const <String>[]) {
      _shown.removeWhere((x) => x.name == k);
    }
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
    super.dispose();
  }

  // The first fix: the map goes to you (unless the user already moved it)
  bool _centred = false;
  void _onLocation() {
    if (!mounted) return;
    setState(() {});
    final p = _loc.position;
    if (p != null && !_centred && !_moved && _ready) {
      _centred = true;
      // (after the frame: the map may not be laid out yet)
      WidgetsBinding.instance.addPostFrameCallback((_) {
        if (mounted && !_moved) _map.move(p, 12);
      });
    }
  }

  // Where the map opens: the board's own position, else the nodes, else the whole country
  (LatLng, double) _start(List<MapNode> nodes) {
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
    final b = _map.camera.visibleBounds;
    Navigator.of(context).push(MaterialPageRoute<void>(
      builder: (_) => OfflineAreasScreen(
        store: store,
        view: LatLngBox(b.southWest, b.northEast),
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
    _map.move(p, _map.camera.zoom < 12 ? 13 : _map.camera.zoom);
  }

  // ---- Repeater heights ----

  static String _topKey(MapNode n) => '${n.keyHex}@${n.contact.latE6},${n.contact.lonE6}';

  void _antennaChanged() {
    // (read again: the ground comes from memory, only the antenna changed)
    _top.clear();
    _topTried.clear();
    if (mounted) setState(() {});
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
        onContact: n.saved
            ? () => Navigator.of(context).push(MaterialPageRoute<void>(
                  builder: (_) => ContactScreen(session: _s, contact: n.contact),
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
      ),
    );
  }

  // ---- Building ----

  List<Marker> _markers(List<MapNode> nodes) => [
        for (final n in nodes)
          if (_shown.contains(n.kind))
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
                        Text(' · ${_top[_topKey(n)]!.round()} m',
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
    return ListenableBuilder(
      listenable: Listenable.merge([_s, _s.chats]),
      builder: (context, _) {
        final nodes = mapNodes(_s.chats);
        _wantTops(nodes);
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
          floatingActionButton: FloatingActionButton(
            tooltip: 'You',
            onPressed: _toYou,
            child: Icon(you != null ? Icons.my_location : Icons.location_searching),
          ),
          body: !_ready
              ? const Center(child: CircularProgressIndicator())
              : Stack(children: [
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
                  // (the sources' credit, as their terms ask)
                  Positioned(
                    left: 0,
                    bottom: 0,
                    child: Container(
                      padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 2),
                      color: Colors.black.withValues(alpha: 0.55),
                      child: Text('${_style.attribution} · ${elevationSource.attribution}',
                          style: const TextStyle(color: Colors.white70, fontSize: 10)),
                    ),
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
                      if (note != null) ...[const SizedBox(height: 6), note],
                      if (nodes.isEmpty) ...[
                        const SizedBox(height: 6),
                        Material(
                          color: Theme.of(context).colorScheme.surfaceContainerHigh,
                          borderRadius: BorderRadius.circular(12),
                          child: const Padding(
                            padding: EdgeInsets.all(12),
                            child: Text('No contacts share a position yet. Nodes appear here when their adverts '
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
      this.onContact});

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
                ? 'Ground ${_ground!.round()} m above sea level'
                : (_groundFailed ? 'Ground height: not available offline here' : 'Ground height…')),
            subtitle: const Text('From elevation data (bare ground)'),
          ),
          ListTile(
            contentPadding: EdgeInsets.zero,
            leading: const Icon(Icons.height),
            title: Text(_antenna == null
                ? 'Antenna height…'
                : 'Antenna ${_fmtM(_antenna!)} above the ground${_antennaSet ? '' : ' (a guess)'}'),
            subtitle: Text(_ground != null && _antenna != null
                ? 'Top at ${(_ground! + _antenna!).round()} m above sea level · tap to change'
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

String _fmtM(double m) => m == m.roundToDouble() ? '${m.round()} m' : '${m.toStringAsFixed(1)} m';

// A number of metres (0 to 300), or null if cancelled
Future<double?> askAntennaHeight(BuildContext context, String name, double current) async {
  final c = TextEditingController(text: _fmtM(current).replaceAll(' m', ''));
  final r = await showDialog<double>(
    context: context,
    builder: (context) {
      String? error;
      return StatefulBuilder(builder: (context, set) {
        void ok() {
          final v = double.tryParse(c.text.trim().replaceAll(',', '.'));
          if (v == null || v < 0 || v > 300) {
            set(() => error = 'A height from 0 to 300 m');
            return;
          }
          Navigator.pop(context, v);
        }

        return AlertDialog(
          title: Text('Antenna height: $name'),
          content: Column(mainAxisSize: MainAxisSize.min, children: [
            const Text('How high the antenna is above the ground: a handheld about 1.5 m, a roof 6 to 10 m, '
                'a tower more.'),
            const SizedBox(height: 12),
            TextField(
              controller: c,
              autofocus: true,
              keyboardType: const TextInputType.numberWithOptions(decimal: true),
              decoration: InputDecoration(suffixText: 'm', errorText: error),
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
