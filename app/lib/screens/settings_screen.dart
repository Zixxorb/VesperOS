// Settings: the board's groups (as on the board itself), each opening its own page.

import 'package:material_ui/material_ui.dart';

import '../session.dart';
import '../vesper.dart';

IconData groupIcon(String g) {
  switch (g) {
    case 'Radio':
      return Icons.cell_tower;
    case 'Connections':
      return Icons.bluetooth;
    case 'Messages':
      return Icons.chat_bubble_outline;
    case 'Sound':
      return Icons.volume_up_outlined;
    case 'Display':
      return Icons.brightness_6_outlined;
    case 'Clock':
      return Icons.schedule;
    case 'Modes':
      return Icons.dark_mode_outlined;
    case 'Battery':
      return Icons.battery_std;
    case 'Safety':
      return Icons.health_and_safety_outlined;
    case 'Extras':
      return Icons.auto_awesome_outlined;
    case 'System':
      return Icons.settings_outlined;
  }
  return Icons.tune;
}

class SettingsScreen extends StatelessWidget {
  final BoardSession session;
  const SettingsScreen({super.key, required this.session});

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: session,
      builder: (context, _) {
        final groups = session.groups;
        return Scaffold(
          appBar: AppBar(title: const Text('Settings')),
          body: session.settings == null
              ? Center(
                  child: Column(mainAxisSize: MainAxisSize.min, children: [
                    const CircularProgressIndicator(),
                    const SizedBox(height: 16),
                    Text(session.error ??
                        (session.total > 0 ? 'Reading settings ${session.done} / ${session.total}' : 'Connecting…')),
                  ]),
                )
              : ListView(children: [
                  for (final g in groups)
                    ListTile(
                      leading: Icon(groupIcon(g)),
                      title: Text(g),
                      // what's in it, as Galaxy's Settings shows under each group
                      subtitle: Text(
                        session.inGroup(g).map((s) => _short(s.label)).take(3).join(', '),
                        maxLines: 1,
                        overflow: TextOverflow.ellipsis,
                      ),
                      onTap: () => Navigator.of(context).push(MaterialPageRoute<void>(
                        builder: (_) => SettingsGroupScreen(session: session, group: g),
                      )),
                    ),
                ]),
        );
      },
    );
  }

  // a label without its explanation in brackets ("Region (empty: none)": "Region")
  static String _short(String label) {
    final p = label.indexOf(' (');
    return p > 0 ? label.substring(0, p) : label;
  }
}

// One group's settings. Read again from the board when it opens, when the app comes back to the
// front, and when the list is pulled down.
class SettingsGroupScreen extends StatefulWidget {
  final BoardSession session;
  final String group;
  const SettingsGroupScreen({super.key, required this.session, required this.group});

  @override
  State<SettingsGroupScreen> createState() => _SettingsGroupScreenState();
}

class _SettingsGroupScreenState extends State<SettingsGroupScreen> {
  late final ResumeWatcher _resume = ResumeWatcher(_refresh);
  BoardSession get _s => widget.session;

  @override
  void initState() {
    super.initState();
    _resume; // (created: watching)
    _refresh();
  }

  @override
  void dispose() {
    _resume.dispose();
    super.dispose();
  }

  Future<void> _refresh() => _s.refreshGroup(widget.group);

  void _say(Setting s, Object e) {
    if (mounted) ScaffoldMessenger.of(context).showSnackBar(SnackBar(content: Text('${s.label}: $e')));
  }

  Future<void> _change(Setting s, int value) async {
    try {
      await _s.change(s, value);
    } catch (e) {
      _say(s, e);
    }
  }

  Future<bool> _send(Setting s, Future<void> Function() f) async {
    try {
      await _s.run(s, f);
      return true;
    } catch (e) {
      _say(s, e);
      return false;
    }
  }

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: _s,
      builder: (context, _) => Scaffold(
        appBar: AppBar(title: Text(widget.group)),
        body: Column(children: [
          if (_s.lost) const MaterialBanner(content: Text('The board disconnected.'), actions: [SizedBox()]),
          Expanded(
            child: RefreshIndicator(
              onRefresh: _refresh,
              child: ListView(
                physics: const AlwaysScrollableScrollPhysics(),
                children: [for (final s in _s.inGroup(widget.group)) _row(context, s)],
              ),
            ),
          ),
        ]),
      ),
    );
  }

  Widget _row(BuildContext context, Setting s) {
    final busy = _s.busy.contains(s.key);
    final enabled = _s.link.isOpen && !busy;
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
    await _send(s, () => _s.vesper.setText(s, typed));
  }

  Future<void> _openList(BuildContext context, Setting s) async {
    await Navigator.of(context).push(MaterialPageRoute<void>(
      builder: (_) => _ListScreen(
        setting: s,
        add: (t) => _send(s, () => _s.vesper.addItem(s, t)),
        remove: (k) => _send(s, () => _s.vesper.removeItem(s, k)),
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
