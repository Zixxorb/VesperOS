// Offline areas: save what the map shows now (a map style or two, plus the elevation for line of
// sight) for places without signal, and the saved ones (size, delete). Street maps can't be saved
// (OpenStreetMap's rules).

import 'dart:async';

import 'package:material_ui/material_ui.dart';

import '../map/areas.dart';
import '../map/geo.dart';
import '../map/tiles.dart';
import '../units.dart';

String sizeText(int bytes) {
  if (bytes < 1024 * 1024) return '${(bytes / 1024).round()} KB';
  if (bytes < 1024 * 1024 * 1024) return '${(bytes / 1024 / 1024).round()} MB';
  return '${(bytes / 1024 / 1024 / 1024).toStringAsFixed(1)} GB';
}

class OfflineAreasScreen extends StatefulWidget {
  final TileStore store;
  final LatLngBox view; // what the map shows now
  final TileSource style; // its style (if it can be saved)
  const OfflineAreasScreen({super.key, required this.store, required this.view, required this.style});

  @override
  State<OfflineAreasScreen> createState() => _OfflineAreasScreenState();
}

class _OfflineAreasScreenState extends State<OfflineAreasScreen> {
  late final OfflineAreas _areas = OfflineAreas(widget.store);
  List<OfflineArea>? _list;
  // the download running (one at a time)
  bool _busy = false, _cancel = false;
  int _done = 0, _total = 0, _failed = 0;

  @override
  void initState() {
    super.initState();
    _reload();
  }

  Future<void> _reload() async {
    final l = await _areas.list();
    if (mounted) setState(() => _list = l);
  }

  Future<void> _save() async {
    final choice = await showDialog<(String, List<TileSource>, int)>(
      context: context,
      builder: (_) => _SaveDialog(view: widget.view, style: widget.style, number: (_list?.length ?? 0) + 1),
    );
    if (choice == null || !mounted) return;
    final (name, styles, zoom) = choice;
    setState(() {
      _busy = true;
      _cancel = false;
      _done = 0;
      _failed = 0;
      _total = AreaPlan(widget.view, styles, zoom).count;
    });
    final area = await _areas.download(name, AreaPlan(widget.view, styles, zoom), cancelled: () => _cancel,
        progress: (d, t, f) {
      if (mounted) {
        setState(() {
          _done = d;
          _total = t;
          _failed = f;
        });
      }
    });
    if (!mounted) return;
    setState(() => _busy = false);
    await _reload();
    if (!mounted) return;
    final m = ScaffoldMessenger.of(context);
    if (area == null) {
      m.showSnackBar(const SnackBar(content: Text('Stopped. Nothing was kept.')));
    } else if (area.failed > 0) {
      m.showSnackBar(SnackBar(
          content: Text('Saved, but ${area.failed} of ${area.tiles} tiles didn\'t download (no connection?): '
              'save it again later to fill them in.')));
    }
  }

  Future<void> _delete(OfflineArea a) async {
    final ok = await showDialog<bool>(
      context: context,
      builder: (context) => AlertDialog(
        title: Text('Delete ${a.name}?'),
        content: const Text('Its map and elevation tiles are removed from this phone (any still used by another '
            'saved area stay).'),
        actions: [
          TextButton(onPressed: () => Navigator.pop(context, false), child: const Text('Cancel')),
          FilledButton(onPressed: () => Navigator.pop(context, true), child: const Text('Delete')),
        ],
      ),
    );
    if (ok != true) return;
    await _areas.delete(a);
    await _reload();
  }

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final list = _list;
    return PopScope(
      canPop: !_busy,
      child: Scaffold(
        appBar: AppBar(title: const Text('Offline areas')),
        body: ListView(padding: const EdgeInsets.only(bottom: 32), children: [
          Padding(
            padding: const EdgeInsets.fromLTRB(16, 8, 16, 8),
            child: Text(
                'Save the part of the map you see now, with its elevation, so the map and line of sight work '
                'without signal. Street maps can\'t be saved (OpenStreetMap\'s rules).',
                style: theme.textTheme.bodyLarge),
          ),
          if (_busy)
            Card(
              margin: const EdgeInsets.symmetric(horizontal: 16, vertical: 8),
              child: Padding(
                padding: const EdgeInsets.all(16),
                child: Column(crossAxisAlignment: CrossAxisAlignment.stretch, children: [
                  Text('Downloading: $_done of $_total tiles${_failed > 0 ? ' ($_failed failed)' : ''}'),
                  const SizedBox(height: 10),
                  LinearProgressIndicator(value: _total > 0 ? _done / _total : null),
                  Align(
                    alignment: Alignment.centerRight,
                    child: TextButton(onPressed: () => setState(() => _cancel = true), child: const Text('Stop')),
                  ),
                ]),
              ),
            )
          else
            Padding(
              padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 8),
              child: FilledButton.icon(
                onPressed: _save,
                icon: const Icon(Icons.download),
                label: const Text('Save the area on screen'),
              ),
            ),
          const Divider(),
          if (list == null)
            const Padding(padding: EdgeInsets.all(24), child: Center(child: CircularProgressIndicator()))
          else if (list.isEmpty)
            const ListTile(title: Text('No saved areas yet'))
          else
            for (final a in list)
              ListTile(
                leading: const Icon(Icons.map_outlined),
                title: Text(a.name),
                subtitle: Text('${sizeText(a.bytes)} · ${distanceText(a.box.widthM)} × ${distanceText(a.box.heightM)} · '
                    '${[for (final id in a.styles) ...mapStyles.where((s) => s.id == id).map((s) => s.name)].join(' + ')}'
                    '${a.failed > 0 ? ' · ${a.failed} tiles missing' : ''}'),
                trailing: IconButton(
                  tooltip: 'Delete',
                  icon: const Icon(Icons.delete_outline),
                  onPressed: _busy ? null : () => _delete(a),
                ),
              ),
        ]),
      ),
    );
  }
}

class _SaveDialog extends StatefulWidget {
  final LatLngBox view;
  final TileSource style;
  final int number;
  const _SaveDialog({required this.view, required this.style, required this.number});

  @override
  State<_SaveDialog> createState() => _SaveDialogState();
}

class _SaveDialogState extends State<_SaveDialog> {
  late final _name = TextEditingController(text: 'Area ${widget.number}');
  late final Set<String> _styles = {widget.style.id};
  int _zoom = 15;

  static const _detail = {12: 'Overview', 13: 'Towns', 14: 'Streets', 15: 'Detail', 16: 'Most detail'};

  @override
  Widget build(BuildContext context) {
    final styles = [for (final s in mapStyles) if (s.downloadable && _styles.contains(s.id)) s];
    final plan = AreaPlan(widget.view, styles, _zoom);
    final count = plan.count;
    final tooBig = count > maxAreaTiles;
    return AlertDialog(
      title: const Text('Save this area'),
      content: SingleChildScrollView(
        child: Column(mainAxisSize: MainAxisSize.min, crossAxisAlignment: CrossAxisAlignment.start, children: [
          TextField(controller: _name, decoration: const InputDecoration(labelText: 'Name')),
          const SizedBox(height: 12),
          Text('${distanceText(widget.view.widthM)} × ${distanceText(widget.view.heightM)}, as on screen'),
          const SizedBox(height: 8),
          for (final s in mapStyles.where((s) => s.downloadable))
            CheckboxListTile(
              contentPadding: EdgeInsets.zero,
              value: _styles.contains(s.id),
              title: Text(s.name),
              onChanged: (v) => setState(() => v == true ? _styles.add(s.id) : _styles.remove(s.id)),
            ),
          const Text('Elevation (for line of sight) is always included.'),
          const SizedBox(height: 12),
          Text('Detail: ${_detail[_zoom]}'),
          Slider(
            value: _zoom.toDouble(),
            min: 12,
            max: 16,
            divisions: 4,
            label: _detail[_zoom],
            onChanged: (v) => setState(() => _zoom = v.round()),
          ),
          Text(
            tooBig
                ? 'Too big ($count tiles): zoom the map in, or pick less detail.'
                : 'About $count tiles, ${sizeText(plan.estimatedBytes)}',
            style: TextStyle(color: tooBig ? Theme.of(context).colorScheme.error : null),
          ),
        ]),
      ),
      actions: [
        TextButton(onPressed: () => Navigator.pop(context), child: const Text('Cancel')),
        FilledButton(
          onPressed: tooBig || _name.text.trim().isEmpty
              ? null
              : () => Navigator.pop(context, (_name.text.trim(), styles, _zoom)),
          child: const Text('Download'),
        ),
      ],
    );
  }
}
