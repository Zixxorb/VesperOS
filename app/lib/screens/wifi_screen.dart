// A board over Wi-Fi (Settings > About, or the first screen: no Bluetooth needed): with it on this
// phone's hotspot, or both on the same Wi-Fi, reads its logs and updates its firmware from a .vup
// file (wifi_remote.dart, wifi_files.dart, vup_check.dart). For any Vesper board with Remote access:
// it says what it is, and the names here and the updates it's allowed follow that. Nothing is sent
// to its firmware until Install is tapped in the confirmation, and never before the logs have been read:
// an update can cost a freeze note otherwise.

import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:file_picker/file_picker.dart';
import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';
import 'package:shared_preferences/shared_preferences.dart';

import '../dates.dart';
import '../keep_alive.dart';
import '../platform.dart';
import '../update.dart' show UpdatePackage, buildName, compareVersions;
import '../vup_check.dart';
import '../wifi_files.dart';
import '../wifi_remote.dart';

typedef WifiConnect = Future<WifiRemote> Function(String address, String key, void Function(WifiRemote) onSocket);

Future<WifiRemote> _connect(String address, String key, void Function(WifiRemote) onSocket) =>
    WifiRemote.connect(address, key, onSocket: onSocket);

Future<(String, Uint8List)?> _pickFile() async {
  final files = await FilePicker.pickFiles(dialogTitle: 'Choose a Vesper update (.vup)');
  return files.isEmpty ? null : (files.first.name, await files.first.readAsBytes());
}

Future<bool> _saveFile(String name, Uint8List bytes) async =>
    await FilePicker.saveFile(dialogTitle: 'Save the logs', fileName: name, bytes: bytes, mimeType: 'text/plain') != null;

class WifiScreen extends StatefulWidget {
  // (all of these: tests only)
  final WifiConnect connect;
  final Future<(String, Uint8List)?> Function() pickFile;
  final Future<bool> Function(String name, Uint8List bytes) saveFile;
  final Future<Directory> Function() storage;
  final List<int> publicKey;
  const WifiScreen({
    super.key,
    this.connect = _connect,
    this.pickFile = _pickFile,
    this.saveFile = _saveFile,
    this.storage = privateStorage,
    this.publicKey = vesperUpdateKey,
  });

  @override
  State<WifiScreen> createState() => _WifiScreenState();
}

class _WifiScreenState extends State<WifiScreen> {
  static const _kAddress = 'wifi_remote_address'; // (the address only: the key is never kept)

  final _address = TextEditingController(), _key = TextEditingController();
  String? _addressError, _keyError;

  WifiRemote? _remote; // the connection now
  bool _stopping = false;
  bool _updating = false; // this job, or the last one, is an update (its outcome sits under its button)
  bool _sending = false; // the image itself is going out
  bool _checking = false; // all of it has: too late to stop
  String? _stage, _detail; // what's happening; null: nothing
  double? _fraction;

  String? _result; // the last job's outcome
  bool _ok = false;

  BoardLogs? _logs;
  String _logsFrom = ''; // the address and key they were read with: a new key means a restart since
  bool _saved = false; // (the logs, to a file or the clipboard)
  bool _keptCopy = false; // (and in the app's storage)
  File? _kept; // logs read some other day, still in the app's storage
  String _stuckKey = ''; // an update was cut off with this key: the board needs Remote access off and on

  String? _pickedName;
  CheckedUpdate? _picked;

  bool get _busy => _stage != null;
  String get _here => '${cleanAddress(_address.text)} ${cleanKey(_key.text)}';
  bool get _logsRead => _logs != null && _logsFrom == _here;
  WifiBoard? get _board => _logsRead ? _logs!.board : null; // (null: not known yet)
  String get _it => _nameOf(_board);
  static String _nameOf(WifiBoard? b) => b?.id == null ? 'the board' : 'the ${b!.name}';
  static String _cap(String t) => t[0].toUpperCase() + t.substring(1);
  bool get _saveFirst => !_keptCopy && !_saved; // (no copy of the logs anywhere yet)

  @override
  void initState() {
    super.initState();
    unawaited(_load());
  }

  Future<void> _load() async {
    try {
      final p = await SharedPreferences.getInstance();
      final a = p.getString(_kAddress);
      if (a != null && mounted && _address.text.isEmpty) _address.text = a;
      final dir = await widget.storage();
      await moveOldFolders(dir);
      final f = await newestKeptLogs(dir);
      if (mounted && _logs == null) setState(() => _kept = f);
    } catch (_) {}
  }

  @override
  void dispose() {
    unawaited(_remote?.cancel());
    if (_busy) unawaited(WifiKeepAlive.stop());
    _address.dispose();
    _key.dispose();
    super.dispose();
  }

  void _show(String stage, {String? detail, double? fraction}) {
    if (!mounted) return;
    setState(() {
      _stage = stage;
      _detail = detail;
      _fraction = fraction;
    });
  }

  // One job on one connection: connect, [work], close. One try: a key that's refused isn't sent again.
  Future<void> _job(Future<String> Function(WifiRemote r) work, {bool update = false}) async {
    final address = cleanAddress(_address.text);
    setState(() {
      _addressError = address == null ? 'The Address on the board\'s screen, like 192.168.43.77' : null;
      _keyError = keyProblem(_key.text) ??
          (cleanKey(_key.text) == _stuckKey
              ? 'The last update was cut off. Switch Remote access off and on on the board, then type its new Key.'
              : null);
      _result = null;
      _updating = update;
    });
    if (_addressError != null || _keyError != null || _busy) return;
    FocusScope.of(context).unfocus();
    final key = cleanKey(_key.text);
    _stopping = false;
    _show('Connecting to $address');
    await WifiKeepAlive.start();
    WifiRemote? r;
    var ok = false;
    String text;
    try {
      r = await widget.connect(address!, key, (s) {
        _remote = s;
        if (_stopping || !mounted) unawaited(s.cancel());
      });
      _remote = r;
      try {
        await (await SharedPreferences.getInstance()).setString(_kAddress, address);
      } catch (_) {}
      text = await work(r);
      ok = true;
    } on WifiRemoteException catch (e) {
      text = _explain(e, r?.updateOpen ?? false, r?.board);
    } catch (e) {
      text = r?.updateOpen ?? false ? _cutOff('Something went wrong: $e', r?.board) : 'Something went wrong: $e';
    }
    if (r?.updateOpen ?? false) _stuckKey = key;
    await r?.close();
    _remote = null;
    await WifiKeepAlive.stop();
    if (!mounted) return;
    setState(() {
      _stage = _detail = _fraction = null;
      _sending = _checking = false;
      _ok = ok;
      _result = text;
      if (ok && update) {
        // (restarted: that key is used up, and the file's on it)
        _key.clear();
        _picked = null;
      }
    });
    WidgetsBinding.instance.addPostFrameCallback((_) {
      final c = _outcomeKey.currentContext;
      if (c != null) unawaited(Scrollable.ensureVisible(c, alignment: 0.3, duration: const Duration(milliseconds: 250)));
    });
  }

  static String _cutOff(String why, WifiBoard? b) => '$why\n\n${_cap(_nameOf(b))} still runs the firmware it had: it only switches '
      'after a whole update checks out. To start again: on ${_nameOf(b)} switch Remote access off and on, type the new Key here, read the '
      'logs and install again.';

  static const _reachHelp = 'Check that:\n'
      '• the hotspot is on (or both are on the same Wi-Fi)\n'
      '• the Address here is the one on the board\'s screen now, and Remote access is still on\n'
      '• Tailscale\'s exit node is off, or Tailscale is paused';

  static String _explain(WifiRemoteException e, bool updateOpen, WifiBoard? b) => switch (e.kind) {
        WifiRemoteError.unsure => '$e\n\nIf it doesn\'t restart, it still has the firmware it had: switch Remote access off '
            'and on, type the new Key, and start again.',
        _ when updateOpen => _cutOff('$e', b),
        WifiRemoteError.unreachable => '$e\n\n$_reachHelp',
        WifiRemoteError.dropped => '$e\n\n$_reachHelp',
        WifiRemoteError.timeout =>
          '$e Try again. If it keeps happening, switch Remote access off and on on the board, and type the new Key.',
        _ => '$e',
      };

  Future<void> _stop() async {
    _stopping = true;
    _show('Stopping');
    await _remote?.cancel();
  }

  // ---- logs ----
  Future<void> _readLogs() => _job((r) async {
        final from = _here;
        Future<void> have(BoardLogs logs) async {
          var kept = true;
          try {
            await logs.keep(logsFolder(await widget.storage(), logs.board));
          } catch (_) {
            kept = false; // (still on the screen, to save)
          }
          if (!mounted) return;
          setState(() {
            _logs = logs;
            _logsFrom = from;
            _saved = false;
            _keptCopy = kept;
            _kept = null;
          });
        }

        // (its own storage's logs are shown and kept before the card is tried)
        final logs = await BoardLogs.read(r, progress: (what, f) => _show('Reading $what', fraction: f), flash: have);
        await have(logs);
        return [
          logs.freeze != null ? 'Logs read. There\'s a freeze note.' : 'Logs read. No freeze is noted.',
          if (logs.cardProblem != null) 'The microSD card\'s logs couldn\'t all be read: ${logs.cardProblem}',
        ].join('\n\n');
      });

  void _snack(String t) => ScaffoldMessenger.of(context).showSnackBar(SnackBar(content: Text(t)));

  Future<void> _save(String name, Uint8List bytes) async {
    try {
      final done = await widget.saveFile(name, bytes);
      if (!mounted || !done) return;
      setState(() => _saved = true);
      _snack('Saved as $name');
    } catch (e) {
      if (mounted) _snack('Couldn\'t save it: $e');
    }
  }

  Future<void> _saveLogs() => _save(_logs!.fileName, utf8.encode(_logs!.report()));

  Future<void> _copyLogs() async {
    // (Android's clipboard holds under 1 MB: the ends of the card's logs only)
    await Clipboard.setData(ClipboardData(text: _logs!.report(cardTail: 30000)));
    if (!mounted) return;
    setState(() => _saved = true);
    _snack(_logs!.hasCard ? 'Copied, with the newest of the microSD card\'s logs' : 'Copied');
  }

  Future<void> _saveKept() async {
    final f = _kept!;
    try {
      await _save(f.path.split('/').last, await f.readAsBytes());
    } catch (e) {
      if (mounted) _snack('Couldn\'t read it: $e');
    }
  }

  // ---- update ----
  Future<void> _pick() async {
    try {
      final f = await widget.pickFile();
      if (f == null || !mounted) return;
      final c = await checkUpdate(f.$2, publicKey: widget.publicKey);
      if (!mounted) return;
      setState(() {
        _pickedName = f.$1;
        _picked = c;
        _result = null;
      });
    } catch (e) {
      if (!mounted) return;
      setState(() {
        _picked = CheckedUpdate.bad('Couldn\'t read it: $e');
        _pickedName = null;
      });
    }
  }

  static String _mb(int b) => (b / 1048576).toStringAsFixed(1);

  Future<void> _install() async {
    final c = _picked, p = c?.package, b = _board;
    if (c == null || p == null || b == null || _busy || _saveFirst || whyNotFor(p, b) != null) return;
    final go = await showDialog<bool>(
      context: context,
      builder: (d) => AlertDialog(
        title: Text('Install Vesper ${p.version}?'),
        scrollable: true,
        content: Text([
          if (b.version == null || b.build == null)
            'This is the ${buildName(p.variant)} of Vesper ${p.version}. It replaces whichever version and build is on '
                '$_it now: its firmware is too old to say which that is.'
          else
            '${_cap(_it)} gets Vesper ${p.version}, the ${buildName(p.variant)}. It has ${b.version}, the '
                '${buildName(b.build)}, now.',
          if (b.build != null && b.build != p.variant) 'This SWITCHES it to another build.',
          if (b.version != null && compareVersions(p.version, b.version!) < 0) 'This is OLDER than the Vesper on it.',
          if (b.version != null && compareVersions(p.version, b.version!) == 0) 'This is the same version as it has.',
          if (_logs!.cardProblem != null) 'The microSD card\'s logs aren\'t all in what was read. They stay on the card.',
          if (!_saved) 'You haven\'t saved the logs to a file yet. The app has kept its own copy.',
          'First its files are backed up to this phone. Then the update is sent: a few minutes in all.',
          'Until it\'s done: keep $_it plugged in, the hotspot on, the phone near it and this screen open.',
        ].join('\n\n')),
        actions: [
          TextButton(onPressed: () => Navigator.pop(d, false), child: const Text('Cancel')),
          FilledButton(onPressed: () => Navigator.pop(d, true), child: const Text('Install')),
        ],
      ),
    );
    if (go != true || !mounted) return;
    await _job((r) => _send(r, p, c.sha256), update: true);
  }

  Future<String> _send(WifiRemote r, UpdatePackage p, List<int> sha) async {
    // (this connection's board, not only the one whose logs were read)
    final no = whyNotFor(p, r.board);
    if (no != null) throw WifiRemoteException(WifiRemoteError.refused, '$no Nothing was sent.');
    final it = _nameOf(r.board);
    _show('Backing up $it', detail: 'Reading its list of files. On older firmware this takes over a minute.');
    final BoardBackup b;
    try {
      b = await BoardBackup.make(r, backupsFolder(await widget.storage(), r.board),
          listing: (n) => _show('Backing up $it', detail: '$n files found'),
          progress: (i, n) => _show('Backing up $it', detail: 'File ${i + 1} of $n', fraction: i / n));
    } on WifiRemoteException catch (e) {
      if (e.kind == WifiRemoteError.cancelled) rethrow;
      throw WifiRemoteException(e.kind, 'The backup failed, so nothing was installed. $e');
    } on FileSystemException catch (e) {
      throw WifiRemoteException(
          WifiRemoteError.badData, 'The backup couldn\'t be written to this phone, so nothing was installed: ${e.message}.');
    }
    _sending = true;
    final stage = 'Sending Vesper ${p.version}';
    _show(stage, fraction: 0);
    var shown = -1;
    await r.update(p.image, sha, sent: (sent, total) {
      final pct = sent * 100 ~/ total;
      if (pct == shown) return;
      shown = pct;
      _show(stage, detail: '$pct% · ${_mb(sent)} of ${_mb(total)} MB', fraction: sent / total);
    }, checking: () {
      _checking = true;
      _show('${_cap(it)} is checking it', detail: 'This can take over a minute.');
    });
    return 'Installed. ${_cap(it)} is restarting into Vesper ${p.version} (${buildName(p.variant)}).\n\n'
        'For its first minute the new firmware is on trial: if it crashes, $it goes back to the one before by '
        'itself. Leave it on for that minute.\n\n'
        'Remote access is off after the restart. To connect again, switch it on and type the new Key.\n\n'
        'Backed up to this phone first: ${b.saved} file${b.saved == 1 ? '' : 's'}.';
  }

  // ---- the screen ----
  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    return PopScope(
      canPop: !_busy, // (Stop first)
      child: Scaffold(
        appBar: AppBar(title: Text('${_board?.id == null ? 'Board' : _board!.name} over Wi-Fi')),
        // (always in sight while something's going on, wherever the page is scrolled to)
        bottomNavigationBar: _busy ? SafeArea(child: _progress(theme)) : null,
        body: SingleChildScrollView(
            child: Column(crossAxisAlignment: CrossAxisAlignment.stretch, children: [
          _steps(theme),
          _fields(),
          if (_kept != null && _logs == null)
            ListTile(
              leading: const Icon(Icons.history),
              title: const Text('Logs read before'),
              subtitle: Text(_keptWhen),
              trailing: TextButton(onPressed: _busy ? null : _saveKept, child: const Text('Save')),
            ),
          _heading(theme, '1. Read the logs'),
          _pad(Text('Its event log, freeze note and battery history, and the logs on its microSD card. Nothing on '
              '$_it is changed.')),
          _pad(Align(
            alignment: Alignment.centerLeft,
            child: FilledButton.icon(
              onPressed: _busy ? null : _readLogs,
              icon: const Icon(Icons.article_outlined),
              label: Text(_logsRead ? 'Read them again' : 'Read logs'),
            ),
          )),
          if (_result != null && !_updating) _outcome(theme),
          if (_logs != null) ..._logRows(theme),
          _heading(theme, '2. Update its firmware'),
          _pad(const Text('From a Vesper update file (.vup) on this phone. The app checks that it\'s genuine before '
              'anything is sent.')),
          _pad(Align(
            alignment: Alignment.centerLeft,
            child: OutlinedButton.icon(
              onPressed: _busy ? null : _pick,
              icon: const Icon(Icons.folder_open),
              label: Text(_picked == null ? 'Choose a file' : 'Choose another file'),
            ),
          )),
          if (_picked != null) ..._packageRows(theme),
          if (_result != null && _updating) _outcome(theme),
          const SizedBox(height: 32),
        ])),
      ),
    );
  }

  String get _keptWhen {
    final m = RegExp(r'(\d{4})-(\d\d)-(\d\d)_(\d\d)(\d\d)').firstMatch(_kept!.path.split('/').last);
    if (m == null) return 'On this phone';
    final t = DateTime(int.parse(m[1]!), int.parse(m[2]!), int.parse(m[3]!), int.parse(m[4]!), int.parse(m[5]!));
    return '${shortDay(t)}, ${clockTime(t)}';
  }

  static Widget _pad(Widget child) => Padding(padding: const EdgeInsets.fromLTRB(16, 4, 16, 8), child: child);

  static Widget _heading(ThemeData theme, String t) => Padding(
        padding: const EdgeInsets.fromLTRB(16, 24, 16, 4),
        child: Text(t, style: theme.textTheme.titleMedium?.copyWith(color: theme.colorScheme.primary)),
      );

  Widget _steps(ThemeData theme) {
    Widget step(IconData i, String t) => Padding(
          padding: const EdgeInsets.fromLTRB(16, 0, 16, 12),
          child: Row(crossAxisAlignment: CrossAxisAlignment.start, children: [
            Icon(i, size: 22, color: theme.colorScheme.primary),
            const SizedBox(width: 12),
            Expanded(child: Text(t, style: theme.textTheme.bodyLarge)),
          ]),
        );
    return ExpansionTile(
      title: const Text('Get the board ready'),
      initiallyExpanded: true,
      shape: const Border(),
      childrenPadding: const EdgeInsets.only(top: 4),
      children: [
        step(
            Icons.wifi_tethering,
            onIos
                ? 'In Settings > Personal Hotspot, turn on Allow Others to Join and Maximize Compatibility (most boards have '
                    'no 5 GHz), and stay on that page until the board has joined. (Or have both on the same Wi-Fi.)'
                : 'On this phone, turn on the hotspot and set its band to 2.4 GHz: most boards have no 5 GHz. '
                    '(Or have both on the same Wi-Fi.)'),
        step(Icons.wifi, 'On the board: Settings > Connections > Wi-Fi > Networks > Add network, and pick the hotspot.'),
        step(Icons.lock_open, 'On the same Wi-Fi page, switch Remote access on. It shows an Address and a Key.'),
        step(Icons.power, 'Keep the board plugged in: on a low battery its Wi-Fi may not start.'),
      ],
    );
  }

  Widget _fields() => Padding(
        padding: const EdgeInsets.fromLTRB(16, 8, 16, 0),
        child: Column(children: [
          TextField(
            controller: _address,
            enabled: !_busy,
            keyboardType: const TextInputType.numberWithOptions(decimal: true),
            autocorrect: false,
            onChanged: (_) => setState(() => _addressError = null),
            decoration: InputDecoration(
              labelText: 'Address',
              hintText: onIos ? '172.20.10.…' : '192.168.…',
              errorText: _addressError,
              errorMaxLines: 3,
              border: const OutlineInputBorder(),
            ),
          ),
          const SizedBox(height: 12),
          TextField(
            controller: _key,
            enabled: !_busy,
            autocorrect: false,
            enableSuggestions: false,
            enableIMEPersonalizedLearning: false,
            textCapitalization: TextCapitalization.characters,
            onChanged: (_) => setState(() => _keyError = null),
            decoration: InputDecoration(
              labelText: 'Key',
              hintText: 'ABCD-EFGH-JKMN',
              helperText: 'It changes each time Remote access is switched on. The app doesn\'t keep it.',
              helperMaxLines: 3,
              helperStyle: TextStyle(fontSize: 14, color: Theme.of(context).colorScheme.onSurface),
              errorText: _keyError,
              errorMaxLines: 4,
              border: const OutlineInputBorder(),
            ),
          ),
        ]),
      );

  Widget _progress(ThemeData theme) => Material(
        color: theme.colorScheme.surfaceContainer,
        child: Padding(
            padding: const EdgeInsets.fromLTRB(16, 16, 16, 12),
            child: Column(mainAxisSize: MainAxisSize.min, crossAxisAlignment: CrossAxisAlignment.start, children: [
          Text(_stage!, style: theme.textTheme.titleMedium),
          const SizedBox(height: 8),
          LinearProgressIndicator(value: _fraction),
          if (_detail != null) ...[const SizedBox(height: 6), Text(_detail!)],
          if (_updating) ...[
            const SizedBox(height: 6),
            Text(_sending
                ? 'Don\'t turn the hotspot off or leave this screen. If the link drops, $_it keeps the firmware it has.'
                : 'Keep the hotspot on and this screen open.'),
          ],
          if (!_checking)
            Align(
              alignment: Alignment.centerRight,
              child: TextButton(onPressed: _stopping ? null : _stop, child: const Text('Stop')),
            ),
        ])),
      );

  final _outcomeKey = GlobalKey();
  Widget _outcome(ThemeData theme) => Padding(
        key: _outcomeKey,
        padding: const EdgeInsets.fromLTRB(16, 16, 16, 0),
        child: Row(crossAxisAlignment: CrossAxisAlignment.start, children: [
          Icon(_ok ? Icons.check_circle : Icons.error_outline, color: _ok ? theme.colorScheme.primary : theme.colorScheme.error),
          const SizedBox(width: 12),
          Expanded(child: Text(_result!, style: theme.textTheme.bodyLarge)),
        ]),
      );

  static const _eventsFirst = 6; // (then a button for the rest: the update is below them)
  bool _allEvents = false;

  List<Widget> _logRows(ThemeData theme) {
    final logs = _logs!, events = logs.events, freeze = logs.freeze;
    return [
      _pad(Row(children: [
        Expanded(
          child: FilledButton.icon(onPressed: _busy ? null : _saveLogs, icon: const Icon(Icons.save_alt), label: const Text('Save to a file')),
        ),
        const SizedBox(width: 12),
        Expanded(
          child: OutlinedButton.icon(onPressed: _busy ? null : _copyLogs, icon: const Icon(Icons.copy), label: const Text('Copy')),
        ),
      ])),
      _pad(const Text('One text file with all the logs, to send to a chat. Only the logs: no settings, contacts, channels, '
          'keys or Wi-Fi details. Names of nodes you met can be in them.')),
      if (freeze != null)
        Card(
          margin: const EdgeInsets.fromLTRB(16, 8, 16, 8),
          child: Padding(
            padding: const EdgeInsets.all(14),
            child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
              Row(children: [
                Icon(Icons.ac_unit, color: theme.colorScheme.primary),
                const SizedBox(width: 10),
                Text('Freeze note', style: theme.textTheme.titleMedium),
              ]),
              const SizedBox(height: 8),
              SelectableText(freeze, style: theme.textTheme.bodyMedium?.copyWith(fontFamily: 'monospace', height: 1.4)),
            ]),
          ),
        ),
      _pad(Text(
          events.isEmpty
              ? 'The event log is empty.'
              : 'Event log, the newest first',
          style: theme.textTheme.titleSmall)),
      for (final e in _allEvents ? events : events.take(_eventsFirst))
        ListTile(
          visualDensity: VisualDensity.compact,
          title: Text(e.text, style: theme.textTheme.bodyLarge),
          subtitle: Text([
            [if (e.when != null) '${shortDay(e.when!)}, ${clockTime(e.when!)}' else 'No time', e.stateText]
                .where((s) => s.isNotEmpty)
                .join(' · '),
            if (e.more.isNotEmpty) e.more,
          ].join('\n')),
        ),
      if (events.length > _eventsFirst)
        Align(
          alignment: Alignment.centerLeft,
          child: Padding(
            padding: const EdgeInsets.only(left: 4),
            child: TextButton(
              onPressed: () => setState(() => _allEvents = !_allEvents),
              child: Text(_allEvents ? 'Show fewer' : 'Show all ${events.length}'),
            ),
          ),
        ),
      _pad(Text(
          [
            logs.battery == null ? 'No battery history.' : 'Battery history: in the file.',
            if (logs.hasCard) 'microSD card: ${logs.cardLines} lines, in the file.',
            if (logs.cardProblem != null)
              'The microSD card\'s logs couldn\'t all be read.'
            else if (!logs.hasCard)
              'No logs on a microSD card.',
          ].join(' '),
          style: theme.textTheme.bodyLarge)),
    ];
  }

  List<Widget> _packageRows(ThemeData theme) {
    final p = _picked!.package;
    if (p == null) {
      return [
        ListTile(
          leading: Icon(Icons.error_outline, color: theme.colorScheme.error),
          title: Text(_picked!.problem!),
          subtitle: Text(_pickedName ?? ''),
        ),
      ];
    }
    final b = _board, no = b == null ? null : whyNotFor(p, b);
    final other = b?.build != null && b!.build != p.variant;
    return [
      ListTile(
        leading: Icon(Icons.verified_outlined, color: theme.colorScheme.primary),
        title: Text('Vesper ${p.version}, ${buildName(p.variant)}'),
        subtitle: Text('Genuine (signed by Vesper), for ${b != null && b.id == p.board ? _it : 'the board "${p.board}"'}'
            ' · ${_mb(p.size)} MB'),
      ),
      if (no != null)
        ListTile(leading: Icon(Icons.error_outline, color: theme.colorScheme.error), title: Text(no))
      else if (b?.build == null || other)
        _pad(Row(crossAxisAlignment: CrossAxisAlignment.start, children: [
          Icon(Icons.warning_amber, color: theme.colorScheme.error),
          const SizedBox(width: 12),
          Expanded(
            child: Text(other
                ? '${_cap(_it)} has the ${buildName(b.build)} now: this switches it to the ${buildName(p.variant)}.'
                : 'It replaces whichever build is on the board. This is the ${buildName(p.variant)}.'),
          ),
        ])),
      if (!_logsRead && !_busy)
        _pad(Text('Read the logs first (above, with this Key): an update could lose a freeze note.',
            style: theme.textTheme.bodyLarge))
      else if (_saveFirst && !_busy)
        _pad(Text('Save or copy the logs first (above): the app couldn\'t keep its own copy.',
            style: theme.textTheme.bodyLarge)),
      _pad(Align(
        alignment: Alignment.centerLeft,
        child: FilledButton.icon(
          onPressed: _busy || !_logsRead || _saveFirst || no != null ? null : _install,
          icon: const Icon(Icons.system_update),
          label: Text('Install ${p.version}'),
        ),
      )),
    ];
  }
}
