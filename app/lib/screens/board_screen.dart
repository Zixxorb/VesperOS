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

class _BoardScreenState extends State<BoardScreen> with WidgetsBindingObserver {
  late final Vesper _vesper = Vesper(widget.link);
  String? _name;
  VesperInfo? _info;
  Battery? _battery;
  List<Setting>? _settings;
  String? _error;
  int _done = 0, _total = 0;
  final Set<String> _busy = {}; // settings being sent
  StreamSubscription<void>? _lost;
  TabController? _tabs; // (its listener: the tab shown is read again)
  List<String> _groups = const [];
  bool _refreshing = false;

  @override
  void initState() {
    super.initState();
    _lost = widget.link.onDisconnected.listen((_) {
      if (mounted) setState(() => _error = 'The board disconnected.');
    });
    WidgetsBinding.instance.addObserver(this);
    _load();
  }

  @override
  void dispose() {
    WidgetsBinding.instance.removeObserver(this);
    _tabs?.removeListener(_tabChanged);
    _lost?.cancel();
    super.dispose();
  }

  // Back in the app (settings may have been changed on the board meanwhile): the tab shown, again
  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    if (state == AppLifecycleState.resumed) _refreshShown();
  }

  void _tabChanged() {
    if (_tabs != null && !_tabs!.indexIsChanging) _refreshShown();
  }

  Future<void> _refreshShown() async {
    final t = _tabs;
    if (t == null || t.index >= _groups.length) return;
    await _refreshGroup(_groups[t.index]);
  }

  // The settings of one tab as the board has them now: what was changed on the board itself shows
  // (the board doesn't tell the app; the app asks when a tab comes up, the app comes back to the
  // front, or the list is pulled down). A setting being sent is left alone.
  Future<void> _refreshGroup(String group) async {
    final settings = _settings;
    if (settings == null || _refreshing || !widget.link.isOpen) return;
    _refreshing = true;
    var hours = false;
    try {
      for (final s in settings.where((s) => s.group == group)) {
        if (_busy.contains(s.key)) continue;
        final changed = await _vesper.refresh(s);
        if (changed && s.key == 'format') hours = true; // the night hours' labels follow 12 / 24 h
      }
      if (hours) await _reloadHourOptions();
      _battery = await widget.link.battery();
    } catch (_) {
      // (a missed reading: the next tab or pull reads again; a lost link shows its own banner)
    } finally {
      _refreshing = false;
      if (mounted) setState(() {});
    }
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
    _groups = groups;
    return DefaultTabController(
      length: groups.length,
      child: Builder(builder: (context) {
        final tabs = DefaultTabController.of(context);
        if (!identical(tabs, _tabs)) {
          _tabs?.removeListener(_tabChanged);
          _tabs = tabs..addListener(_tabChanged);
        }
        return Scaffold(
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
                    RefreshIndicator(
                      // pull down: this tab read again from the board
                      onRefresh: () => _refreshGroup(g),
                      child: ListView(
                        physics: const AlwaysScrollableScrollPhysics(),
                        children: [
                          for (final s in settings.where((s) => s.group == g)) _row(context, s),
                        ],
                      ),
                    ),
                ],
              ),
            ),
          ],
        ),
        );
      }),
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
      case SettingType.text:
      case SettingType.list:
        return ListTile(
          title: Text(s.label),
          subtitle: Text(s.valueLabel),
          trailing: busy
              ? const SizedBox(width: 20, height: 20, child: CircularProgressIndicator(strokeWidth: 2))
              : Icon(s.type == SettingType.text ? Icons.edit : Icons.chevron_right),
          onTap: !enabled
              ? null
              : s.type == SettingType.text
                  ? () => _editText(context, s)
                  : s.type == SettingType.list
                      ? () => _openList(context, s)
                      : () => _pick(context, s),
        );
    }
  }

  // Runs a change to a text or list setting: busy meanwhile, the board's "no" shown.
  Future<bool> _send(Setting s, Future<void> Function() f) async {
    setState(() => _busy.add(s.key));
    try {
      await f();
      return true;
    } catch (e) {
      if (mounted) {
        ScaffoldMessenger.of(context).showSnackBar(SnackBar(content: Text('${s.label}: $e')));
      }
      return false;
    } finally {
      if (mounted) setState(() => _busy.remove(s.key));
    }
  }

  Future<void> _editText(BuildContext context, Setting s) async {
    final ctrl = TextEditingController(text: s.text);
    final typed = await showDialog<String>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: Text(s.label),
        content: TextField(
          controller: ctrl,
          autofocus: true,
          maxLength: s.max, // (characters; the board counts bytes and says if it's too long)
          textInputAction: TextInputAction.done,
          onSubmitted: (v) => Navigator.of(ctx).pop(v),
        ),
        actions: [
          TextButton(onPressed: () => Navigator.of(ctx).pop(), child: const Text('Cancel')),
          FilledButton(onPressed: () => Navigator.of(ctx).pop(ctrl.text), child: const Text('Save')),
        ],
      ),
    );
    ctrl.dispose();
    if (typed == null || typed.trim() == s.text) return;
    await _send(s, () => _vesper.setText(s, typed));
  }

  Future<void> _openList(BuildContext context, Setting s) async {
    await Navigator.of(context).push(MaterialPageRoute<void>(
      builder: (_) => _ListScreen(
        setting: s,
        add: (t) => _send(s, () => _vesper.addItem(s, t)),
        remove: (k) => _send(s, () => _vesper.removeItem(s, k)),
      ),
    ));
    if (mounted) setState(() {}); // (its count, on the row)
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

// A list setting (the spam filter's names, words): its items, each with a remove button, and a
// field to add one. The board checks what's added, as its own keyboard does.
class _ListScreen extends StatefulWidget {
  final Setting setting;
  final Future<bool> Function(String) add;
  final Future<bool> Function(int) remove;
  const _ListScreen({required this.setting, required this.add, required this.remove});

  @override
  State<_ListScreen> createState() => _ListScreenState();
}

class _ListScreenState extends State<_ListScreen> {
  final _ctrl = TextEditingController();
  bool _busy = false;

  @override
  void dispose() {
    _ctrl.dispose();
    super.dispose();
  }

  Future<void> _run(Future<bool> Function() f, {bool clear = false}) async {
    setState(() => _busy = true);
    final ok = await f();
    if (!mounted) return;
    setState(() {
      _busy = false;
      if (ok && clear) _ctrl.clear();
    });
  }

  @override
  Widget build(BuildContext context) {
    final s = widget.setting;
    final full = s.items.length >= s.max;
    return Scaffold(
      appBar: AppBar(title: Text(s.label)),
      body: Column(children: [
        Padding(
          padding: const EdgeInsets.fromLTRB(16, 8, 8, 0),
          child: Row(children: [
            Expanded(
              child: TextField(
                controller: _ctrl,
                enabled: !_busy && !full,
                decoration: InputDecoration(hintText: full ? 'The list is full' : 'Add'),
                textInputAction: TextInputAction.done,
                onSubmitted: (v) => v.trim().isEmpty ? null : _run(() => widget.add(v), clear: true),
              ),
            ),
            IconButton(
              tooltip: 'Add',
              icon: const Icon(Icons.add),
              onPressed: _busy || full ? null : () => _ctrl.text.trim().isEmpty ? null : _run(() => widget.add(_ctrl.text), clear: true),
            ),
          ]),
        ),
        if (_busy) const LinearProgressIndicator(),
        Expanded(
          child: s.items.isEmpty
              ? const Center(child: Text('None yet'))
              : ListView(children: [
                  for (var k = 0; k < s.items.length; k++)
                    ListTile(
                      title: Text(s.items[k]),
                      trailing: IconButton(
                        tooltip: 'Remove',
                        icon: const Icon(Icons.delete_outline),
                        onPressed: _busy ? null : () => _run(() => widget.remove(k)),
                      ),
                    ),
                ]),
        ),
      ]),
    );
  }
}
