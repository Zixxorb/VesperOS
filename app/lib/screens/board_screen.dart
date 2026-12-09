// A connected board: its name and battery on top, Vesper's settings in tabs by group.

import 'dart:async';

import 'package:material_ui/material_ui.dart';

import '../link.dart';
import '../vesper.dart';

class BoardScreen extends StatefulWidget {
  final VesperLink link;
  final String fallbackName;
  const BoardScreen({super.key, required this.link, required this.fallbackName});

  @override
  State<BoardScreen> createState() => _BoardScreenState();
}

class _BoardScreenState extends State<BoardScreen> {
  late final Vesper _vesper = Vesper(widget.link);
  String? _name;
  VesperInfo? _info;
  Battery? _battery;
  List<Setting>? _settings;
  String? _error;
  int _done = 0, _total = 0;
  final Set<String> _busy = {}; // settings being sent
  StreamSubscription<void>? _lost;

  @override
  void initState() {
    super.initState();
    _lost = widget.link.onDisconnected.listen((_) {
      if (mounted) setState(() => _error = 'The board disconnected.');
    });
    _load();
  }

  @override
  void dispose() {
    _lost?.cancel();
    super.dispose();
  }

  Future<void> _load() async {
    setState(() {
      _error = null;
      _settings = null;
      _done = 0;
      _total = 0;
    });
    try {
      await widget.link.deviceQuery();
      final self = await widget.link.appStart();
      final info = await _vesper.info();
      if (info.api > Vesper.supportedApi) {
        throw VesperException('This board\'s Vesper is newer than this app: update the app.');
      }
      Battery? batt;
      try {
        batt = await widget.link.battery();
      } catch (_) {}
      if (!mounted) return;
      setState(() {
        _name = self.name;
        _info = info;
        _battery = batt;
        _total = info.count;
      });
      final settings = await _vesper.loadSettings(info.count, progress: (d, t) {
        if (mounted) setState(() => _done = d);
      });
      if (mounted) setState(() => _settings = settings);
    } catch (e) {
      if (mounted) setState(() => _error = '$e');
    }
  }

  Future<void> _change(Setting s, int value) async {
    final old = s.value;
    setState(() {
      s.value = value; // shown at once; put back if the board says no
      _busy.add(s.key);
    });
    try {
      final v = await _vesper.set(s, value);
      s.value = v;
      if (s.key == 'format') await _reloadHourOptions(); // the night hours' labels follow 12 / 24 h
      if (s.key == 'style') await _reloadValue('color'); // each style keeps its own colour
    } catch (e) {
      s.value = old;
      if (mounted) {
        ScaffoldMessenger.of(context).showSnackBar(SnackBar(content: Text('${s.label}: $e')));
      }
    } finally {
      if (mounted) setState(() => _busy.remove(s.key));
    }
  }

  Future<void> _reloadValue(String key) async {
    for (final s in _settings ?? <Setting>[]) {
      if (s.key == key) await _vesper.reloadValue(s);
    }
  }

  Future<void> _reloadHourOptions() async {
    for (final s in _settings ?? <Setting>[]) {
      if (s.key == 'night_from' || s.key == 'night_until') await _vesper.reloadOptions(s);
    }
  }

  String get _subtitle {
    final parts = <String>[];
    if (_info != null) parts.add('Vesper ${_info!.version} · ${_info!.board}');
    if (_battery != null && _battery!.millivolts > 0) {
      parts.add('${(_battery!.millivolts / 1000).toStringAsFixed(2)} V');
    }
    return parts.join(' · ');
  }

  @override
  Widget build(BuildContext context) {
    final settings = _settings;
    final groups = <String>[];
    if (settings != null) {
      for (final s in settings) {
        if (!groups.contains(s.group)) groups.add(s.group);
      }
    }
    final title = Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Text(_name ?? widget.fallbackName),
        if (_subtitle.isNotEmpty) Text(_subtitle, style: const TextStyle(fontSize: 14)),
      ],
    );
    if (settings == null || groups.isEmpty) {
      return Scaffold(
        appBar: AppBar(title: title),
        body: Center(child: _status(context)),
      );
    }
    return DefaultTabController(
      length: groups.length,
      child: Scaffold(
        appBar: AppBar(
          title: title,
          actions: [
            IconButton(tooltip: 'Read again', icon: const Icon(Icons.refresh), onPressed: _load),
          ],
          bottom: TabBar(
            isScrollable: true,
            tabAlignment: TabAlignment.start,
            tabs: [for (final g in groups) Tab(text: g)],
          ),
        ),
        body: Column(
          children: [
            if (_error != null)
              MaterialBanner(
                content: Text(_error!),
                actions: [TextButton(onPressed: () => Navigator.of(context).pop(), child: const Text('Back'))],
              ),
            Expanded(
              child: TabBarView(
                children: [
                  for (final g in groups)
                    ListView(
                      children: [
                        for (final s in settings.where((s) => s.group == g)) _row(context, s),
                      ],
                    ),
                ],
              ),
            ),
          ],
        ),
      ),
    );
  }

  Widget _status(BuildContext context) {
    final theme = Theme.of(context);
    if (_error != null) {
      return Padding(
        padding: const EdgeInsets.all(24),
        child: Column(mainAxisSize: MainAxisSize.min, children: [
          Text(_error!, textAlign: TextAlign.center, style: theme.textTheme.titleMedium),
          const SizedBox(height: 16),
          FilledButton(
            onPressed: widget.link.isOpen ? _load : () => Navigator.of(context).pop(),
            child: Text(widget.link.isOpen ? 'Try again' : 'Back'),
          ),
        ]),
      );
    }
    return Column(mainAxisSize: MainAxisSize.min, children: [
      const CircularProgressIndicator(),
      const SizedBox(height: 16),
      Text(_total > 0 ? 'Reading settings $_done / $_total' : 'Connecting…', style: theme.textTheme.titleMedium),
    ]);
  }

  Widget _row(BuildContext context, Setting s) {
    final busy = _busy.contains(s.key);
    final enabled = widget.link.isOpen && !busy;
    switch (s.type) {
      case SettingType.toggle:
        return SwitchListTile(
          title: Text(s.label),
          value: s.value != 0,
          onChanged: enabled ? (v) => _change(s, v ? 1 : 0) : null,
        );
      case SettingType.percent:
        return _PercentRow(setting: s, enabled: enabled, onChanged: (v) => _change(s, v));
      case SettingType.choice:
        return ListTile(
          title: Text(s.label),
          subtitle: Text(s.valueLabel),
          trailing: busy
              ? const SizedBox(width: 20, height: 20, child: CircularProgressIndicator(strokeWidth: 2))
              : const Icon(Icons.chevron_right),
          onTap: enabled ? () => _pick(context, s) : null,
        );
    }
  }

  Future<void> _pick(BuildContext context, Setting s) async {
    final picked = await showModalBottomSheet<int>(
      context: context,
      isScrollControlled: true,
      showDragHandle: true,
      builder: (ctx) => SafeArea(
        child: ConstrainedBox(
          constraints: BoxConstraints(maxHeight: MediaQuery.of(ctx).size.height * 0.7),
          child: Column(mainAxisSize: MainAxisSize.min, children: [
            Padding(
              padding: const EdgeInsets.only(bottom: 8),
              child: Text(s.label, style: Theme.of(ctx).textTheme.titleLarge),
            ),
            Flexible(
              child: RadioGroup<int>(
                groupValue: s.value,
                onChanged: (v) => Navigator.of(ctx).pop(v),
                child: ListView(
                  shrinkWrap: true,
                  children: [
                    for (var k = 0; k < s.options.length; k++)
                      RadioListTile<int>(value: k, title: Text(s.options[k])),
                  ],
                ),
              ),
            ),
          ]),
        ),
      ),
    );
    if (picked != null && picked != s.value) await _change(s, picked);
  }
}

// A percentage: the slider moves freely, the board is told when the finger lifts.
class _PercentRow extends StatefulWidget {
  final Setting setting;
  final bool enabled;
  final ValueChanged<int> onChanged;
  const _PercentRow({required this.setting, required this.enabled, required this.onChanged});

  @override
  State<_PercentRow> createState() => _PercentRowState();
}

class _PercentRowState extends State<_PercentRow> {
  double? _drag;

  @override
  Widget build(BuildContext context) {
    final s = widget.setting;
    final v = _drag ?? s.value.toDouble().clamp(s.min.toDouble(), s.max.toDouble());
    return ListTile(
      title: Text(s.label),
      trailing: Text('${v.round()}%', style: Theme.of(context).textTheme.titleMedium),
      subtitle: Slider(
        value: v,
        min: s.min.toDouble(),
        max: s.max.toDouble(),
        divisions: (s.max - s.min) ~/ 5,
        onChanged: widget.enabled ? (x) => setState(() => _drag = x) : null,
        onChangeEnd: widget.enabled
            ? (x) {
                setState(() => _drag = null);
                widget.onChanged(x.round());
              }
            : null,
      ),
    );
  }
}
