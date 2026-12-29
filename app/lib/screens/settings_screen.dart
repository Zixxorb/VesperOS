// Settings: the board's groups (as on the board itself), each opening its own page.

import 'dart:async';

import 'package:material_ui/material_ui.dart';

import '../look.dart';
import '../notifications.dart';
import '../platform.dart';
import '../session.dart';
import '../units.dart';
import '../version.dart';
import '../vesper.dart';
import '../board_themes.dart';
import 'look_picker.dart';
import 'radio_screen.dart';
import 'update_screen.dart';
import 'wifi_screen.dart';
import 'link_banner.dart';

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
    case 'About':
      return Icons.info_outline;
  }
  return Icons.tune;
}

class SettingsScreen extends StatelessWidget {
  final BoardSession session;
  const SettingsScreen({super.key, required this.session});

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: Listenable.merge([session, Look.now, Units.feet]),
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
              : ListView(padding: const EdgeInsets.fromLTRB(16, 0, 16, 24), children: [
                  _section(context, 'On ${session.name}', [
                    for (final g in groups)
                      ListTile(
                        leading: Icon(groupIcon(g)),
                        title: Text(g),
                        subtitle: Text(_about(g)),
                        trailing: const Icon(Icons.chevron_right),
                        onTap: () => Navigator.of(context).push(MaterialPageRoute<void>(
                          builder: (_) => SettingsGroupScreen(session: session, group: g),
                        )),
                      ),
                  ]),
                  _section(context, 'In this app', [
                    ListTile(
                      leading: const Icon(Icons.palette_outlined),
                      title: const Text('App colors'),
                      subtitle: Text(Look.now.value.name),
                      trailing: const Icon(Icons.chevron_right),
                      onTap: () => showLookPicker(context),
                    ),
                    SwitchListTile(
                      secondary: const Icon(Icons.straighten),
                      title: const Text('Feet and miles'),
                      subtitle: Text(Units.feet.value ? 'On the map' : 'Off: meters and kilometers'),
                      value: Units.feet.value,
                      onChanged: Units.pick,
                    ),
                  ]),
                ]),
        );
      },
    );
  }

  // A titled card of rows, as the home screen's cards
  Widget _section(BuildContext context, String title, List<Widget> rows) {
    final scheme = Theme.of(context).colorScheme;
    return Column(crossAxisAlignment: CrossAxisAlignment.stretch, children: [
      Padding(
        padding: const EdgeInsets.fromLTRB(4, 16, 4, 8),
        child: Text(title, style: Theme.of(context).textTheme.titleMedium?.copyWith(color: scheme.primary)),
      ),
      Card(
        margin: EdgeInsets.zero,
        clipBehavior: Clip.antiAlias,
        child: ListTileTheme.merge(
          iconColor: scheme.primary,
          child: Column(children: [
            for (final (i, r) in rows.indexed) ...[
              if (i > 0) Divider(height: 1, indent: 56, color: scheme.onSurface.withValues(alpha: 0.08)),
              r,
            ],
          ]),
        ),
      ),
    ]);
  }

  // What's in a group, in a few words (a group the app doesn't know, or a board without Vesper: its rows)
  String _about(String g) {
    final own = session.inGroup(g);
    final words = _aboutGroup[g];
    if (words != null && (own.isNotEmpty || g == 'About')) return words;
    return [...?_meshLabels[g], ...own.map((s) => _short(s.label))].take(3).join(', ');
  }

  static const _aboutGroup = {
    'Radio': 'Frequency, adverts, region',
    'Connections': 'Position, Bluetooth name',
    'Messages': 'Alerts, new contacts, spam filter',
    'Sound': 'Volume, chimes, taps',
    'Display': 'Brightness, theme, wallpaper',
    'Clock': 'Face, format, daylight saving',
    'Modes': 'Night and low power',
    'Battery': 'Graph, low alert, sleep',
    'Extras': 'Starlit sounds',
    'System': 'Node name',
    'About': 'Firmware and updates',
  };

  // MeshCore's own rows in a group (SettingsGroupScreen._meshRows), named first under it
  static const _meshLabels = {
    'Radio': ['Radio', 'Send advert'],
    'Connections': ['Position'],
    'Messages': ['Adding contacts', 'Notifications'],
    'About': ['Firmware', 'Update firmware'],
  };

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

  Future<void> _refresh() async {
    if (widget.group == 'Messages') unawaited(Notifications.instance.checkPermission());
    if (meshGroups.contains(widget.group)) await _s.refreshSelf();
    await _s.refreshGroup(widget.group);
  }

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
      listenable: Listenable.merge([_s, Notifications.instance]),
      builder: (context, _) => Scaffold(
        appBar: AppBar(title: Text(widget.group)),
        body: Column(children: [
          LinkBanner(session: _s),
          Expanded(
            child: RefreshIndicator(
              onRefresh: _refresh,
              child: ListView(
                physics: const AlwaysScrollableScrollPhysics(),
                children: [
                  ..._meshRows(context),
                  if (widget.group == 'Messages') ..._phoneRows(context),
                  for (final s in _s.inGroup(widget.group)) _row(context, s),
                ],
              ),
            ),
          ),
        ]),
      ),
    );
  }

  // MeshCore's own settings, first in their group (where the board has them: the radio under
  // Radio, the position under Connections, adding contacts under Messages)
  List<Widget> _meshRows(BuildContext context) {
    final me = _s.self;
    if (me == null) return const [];
    final on = _s.link.isOpen;
    Future<void> run(String what, Future<void> Function() f) async {
      try {
        await f();
      } catch (e) {
        if (mounted) ScaffoldMessenger.of(this.context).showSnackBar(SnackBar(content: Text('$what: $e')));
      }
    }

    switch (widget.group) {
      case 'Radio':
        return [
          ListTile(
            leading: const Icon(Icons.tune),
            title: const Text('Radio'),
            subtitle: Text('${mhz(me.freqKhz)} MHz · ${khz(me.bwHz)} kHz · SF${me.sf} · CR${me.cr} · ${me.txPower} dBm'),
            trailing: const Icon(Icons.chevron_right),
            onTap: !on
                ? null
                : () => Navigator.of(context).push(MaterialPageRoute<void>(builder: (_) => RadioScreen(session: _s))),
          ),
          ListTile(
            leading: const Icon(Icons.campaign_outlined),
            title: const Text('Send advert'),
            subtitle: const Text('Let other nodes know this one is here'),
            onTap: !on ? null : () => _advert(context, run),
          ),
        ];
      case 'Connections':
        final has = me.latE6 != 0 || me.lonE6 != 0;
        return [
          ListTile(
            leading: const Icon(Icons.place_outlined),
            title: const Text('Position'),
            subtitle: Text(has ? 'Set' : 'Not set'), // (the numbers only inside: screenshots)
            trailing: const Icon(Icons.edit),
            onTap: !on ? null : () => _position(context, run),
          ),
          SwitchListTile(
            secondary: const Icon(Icons.share_location_outlined),
            title: const Text('Share position in adverts'),
            value: me.advertLocPolicy != 0,
            onChanged: !on ? null : (v) => run('Share position', () => _s.setOther(sharePosition: v)),
          ),
        ];
      case 'About':
        final i = _s.info;
        final d = _s.device;
        return [
          ListTile(
            leading: Icon(onIos ? Icons.phone_iphone : Icons.phone_android),
            title: const Text('Vesper app'),
            subtitle: const Text('Version $appVersion'),
          ),
          ListTile(
            leading: const Icon(Icons.memory),
            title: const Text('Firmware'),
            subtitle: Text(i != null
                ? ['Vesper ${i.version}', i.board, if (d != null && d.firmwareVersion.isNotEmpty) 'MeshCore ${d.firmwareVersion}']
                    .join(' · ')
                : 'MeshCore${d != null && d.firmwareVersion.isNotEmpty ? ' ${d.firmwareVersion}' : ''}'),
          ),
          ListTile(
            leading: Icon(_s.updateAvailable ? Icons.system_update : Icons.system_update_alt),
            title: const Text('Update firmware'),
            subtitle: Text(_s.updateAvailable
                ? 'Update available: Vesper ${_s.release!.version}'
                : _s.takesUpdates
                    ? 'Over Bluetooth, from the latest release or a file'
                    : 'Not on this board yet'),
            trailing: const Icon(Icons.chevron_right),
            onTap: () => Navigator.of(context).push(MaterialPageRoute<void>(builder: (_) => UpdateScreen(session: _s))),
          ),
          if (i?.wifi ?? false)
            ListTile(
              leading: const Icon(Icons.wifi),
              title: Text('${i!.board} over Wi-Fi'),
              subtitle: const Text('Read its logs, or update it from a file'),
              trailing: const Icon(Icons.chevron_right),
              onTap: () => Navigator.of(context).push(MaterialPageRoute<void>(builder: (_) => const WifiScreen())),
            ),
        ];
      case 'Messages':
        return [
          SwitchListTile(
            secondary: const Icon(Icons.person_add_alt),
            title: const Text('Add new contacts automatically'),
            subtitle: const Text('Off: nodes heard are offered, not added'),
            value: me.manualAddContacts & 1 == 0,
            onChanged: !on ? null : (v) => run('Add contacts', () => _s.setOther(autoAdd: v)),
          ),
        ];
    }
    return const [];
  }

  // The app's own settings, kept on the phone (usable with no board connected)
  List<Widget> _phoneRows(BuildContext context) {
    final n = Notifications.instance;
    final theme = Theme.of(context);
    Widget sub(String t) => Padding(
          padding: const EdgeInsets.fromLTRB(16, 16, 16, 4),
          child: Text(t, style: theme.textTheme.titleSmall?.copyWith(color: theme.colorScheme.primary)),
        );
    return [
      sub('On this phone'),
      if (n.allowed == false)
        ListTile(
          leading: Icon(Icons.notifications_off_outlined, color: Theme.of(context).colorScheme.error),
          title: const Text('Notifications are off for this app'),
          subtitle: Text(onIos ? 'Tap to allow them' : 'Tap to allow them (needed to stay connected in the background too)'),
          onTap: () async {
            await n.askPermission(again: true);
            if (n.allowed == false) await n.openSettings(); // (refused before: the phone's own page)
          },
        ),
      SwitchListTile(
        secondary: const Icon(Icons.notifications_outlined),
        title: const Text('Notify: direct messages'),
        value: n.notifyDirect,
        onChanged: n.setNotifyDirect,
      ),
      SwitchListTile(
        secondary: const Icon(Icons.notifications_none),
        title: const Text('Notify: channel messages'),
        value: n.notifyChannels,
        onChanged: n.setNotifyChannels,
      ),
      // (the board's own settings follow: said so, so the two aren't mixed up)
      if (_s.inGroup(widget.group).isNotEmpty) sub('On the board'),
    ];
  }

  Future<void> _advert(BuildContext context, Future<void> Function(String, Future<void> Function()) run) async {
    final flood = await showModalBottomSheet<bool>(
      context: context,
      showDragHandle: true,
      builder: (ctx) => SafeArea(
        child: Column(mainAxisSize: MainAxisSize.min, children: [
          ListTile(
            leading: const Icon(Icons.wifi_tethering),
            title: const Text('Nearby'),
            subtitle: const Text('Nodes in range only (zero hop)'),
            onTap: () => Navigator.of(ctx).pop(false),
          ),
          ListTile(
            leading: const Icon(Icons.public),
            title: const Text('Whole mesh'),
            subtitle: const Text('Passed on by repeaters'),
            onTap: () => Navigator.of(ctx).pop(true),
          ),
        ]),
      ),
    );
    if (flood == null) return;
    await run('Advert', () => _s.sendAdvert(flood: flood));
    if (context.mounted) {
      ScaffoldMessenger.of(context).showSnackBar(SnackBar(content: Text(flood ? 'Advert sent to the mesh' : 'Advert sent nearby')));
    }
  }

  Future<void> _position(BuildContext context, Future<void> Function(String, Future<void> Function()) run) async {
    final me = _s.self!;
    String deg(int e6) => (e6 / 1e6).toStringAsFixed(6);
    final has = me.latE6 != 0 || me.lonE6 != 0;
    final lat = TextEditingController(text: has ? deg(me.latE6) : '');
    final lon = TextEditingController(text: has ? deg(me.lonE6) : '');
    const kb = TextInputType.numberWithOptions(decimal: true, signed: true);
    final r = await showDialog<String>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('Position'),
        content: Column(mainAxisSize: MainAxisSize.min, children: [
          TextField(controller: lat, keyboardType: kb, decoration: const InputDecoration(labelText: 'Latitude', hintText: '-90 to 90')),
          TextField(controller: lon, keyboardType: kb, decoration: const InputDecoration(labelText: 'Longitude', hintText: '-180 to 180')),
        ]),
        actions: [
          if (has) TextButton(onPressed: () => Navigator.of(ctx).pop('clear'), child: const Text('Clear')),
          TextButton(onPressed: () => Navigator.of(ctx).pop(), child: const Text('Cancel')),
          FilledButton(onPressed: () => Navigator.of(ctx).pop('save'), child: const Text('Save')),
        ],
      ),
    );
    final a = double.tryParse(lat.text.trim().replaceAll(',', '.'));
    final o = double.tryParse(lon.text.trim().replaceAll(',', '.'));
    lat.dispose();
    lon.dispose();
    if (r == 'clear') {
      await run('Position', () => _s.setPosition(0, 0));
    } else if (r == 'save') {
      if (a == null || o == null || a.abs() > 90 || o.abs() > 180) {
        if (context.mounted) {
          ScaffoldMessenger.of(context).showSnackBar(const SnackBar(content: Text('Position: latitude -90 to 90, longitude -180 to 180')));
        }
        return;
      }
      await run('Position', () => _s.setPosition((a * 1e6).round(), (o * 1e6).round()));
    }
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
              : Row(mainAxisSize: MainAxisSize.min, spacing: 8, children: [
                  if (s.key == 'color') ?themeDot(s.valueLabel),
                  Icon(s.type == SettingType.text ? Icons.edit : Icons.chevron_right),
                ]),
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
                      RadioListTile<int>(
                        value: k,
                        title: Text(s.options[k]),
                        secondary: s.key == 'color' ? themeDot(s.options[k]) : null,
                      ),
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
