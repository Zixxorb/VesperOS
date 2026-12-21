// Settings > About > Update firmware (and the dashboard's "Update available" banner): the
// latest release's update for this board, or one from a file, sent over Bluetooth (update.dart).
// Nothing is sent until Install is tapped in the confirmation.

import 'dart:async';
import 'dart:typed_data';

import 'package:file_picker/file_picker.dart';
import 'package:material_ui/material_ui.dart';

import '../session.dart';
import '../update.dart';

class UpdateScreen extends StatefulWidget {
  final BoardSession session;
  const UpdateScreen({super.key, required this.session});

  @override
  State<UpdateScreen> createState() => _UpdateScreenState();
}

class _UpdateScreenState extends State<UpdateScreen> {
  BoardSession get _s => widget.session;
  bool _checking = false;
  String? _stage; // what's happening ("Downloading", "Sending"); null: nothing
  double? _fraction;
  String? _detail;
  String? _result; // the last update's outcome
  bool _ok = false;
  UpdateSender? _sender;

  @override
  void initState() {
    super.initState();
    if (_s.takesUpdates && _s.release == null) _check(false);
  }

  Future<void> _check(bool force) async {
    setState(() => _checking = true);
    await _s.checkRelease(force: force);
    if (mounted) setState(() => _checking = false);
  }

  static String _mb(int b) => (b / 1048576).toStringAsFixed(1);

  static String _buildName(String? v) => switch (v) {
        'pm' => 'battery-saving build',
        'arduino' => 'standard build',
        _ => 'build ${v ?? '?'}',
      };

  Future<void> _fromRelease() async {
    final r = _s.release;
    if (r == null) return;
    setState(() {
      _stage = 'Downloading Vesper ${r.version}';
      _fraction = null;
      _detail = null;
      _result = null;
    });
    try {
      final b = await download(r.url, progress: (got, total) {
        if (!mounted) return;
        setState(() {
          _fraction = total > 0 ? got / total : null;
          _detail = '${_mb(got)} of ${_mb(total > 0 ? total : r.size)} MB';
        });
      });
      await _install(b, 'the latest release');
    } catch (e) {
      _finish(false, 'Couldn\'t download it: $e');
    }
  }

  Future<void> _fromFile() async {
    final files = await FilePicker.pickFiles(dialogTitle: 'Choose a Vesper update (.vup)');
    if (files.isEmpty || !mounted) return;
    final f = files.first;
    setState(() {
      _stage = 'Reading ${f.name}';
      _result = null;
    });
    try {
      await _install(await f.readAsBytes(), f.name);
    } catch (e) {
      _finish(false, 'Couldn\'t read it: $e');
    }
  }

  Future<void> _install(Uint8List bytes, String from) async {
    if (!mounted) return; // (left the screen while it downloaded)
    final p = UpdatePackage.parse(bytes);
    final info = _s.info;
    if (p == null || info == null) return _finish(false, 'That isn\'t a Vesper update file.');
    final wrong = p.mismatch(info);
    if (wrong != null) return _finish(false, wrong);
    setState(() => _stage = null);
    final older = compareVersions(p.version, info.version);
    final go = await showDialog<bool>(
      context: context,
      builder: (c) => AlertDialog(
        title: Text('Install Vesper ${p.version}?'),
        content: Text([
          '${_s.name} gets Vesper ${p.version} from $from (it has ${info.version} now).',
          if (older < 0) 'This is OLDER than the Vesper on the board.',
          if (older == 0) 'This is the same version as the board has.',
          'Sending takes a few minutes: keep the phone near the board and this app open. The board '
              'then backs up to its microSD card (if one is in) and restarts.',
          'If the new firmware doesn\'t start properly, the board goes back to this one by itself.',
        ].join('\n\n')),
        actions: [
          TextButton(onPressed: () => Navigator.pop(c, false), child: const Text('Cancel')),
          FilledButton(onPressed: () => Navigator.pop(c, true), child: const Text('Install')),
        ],
      ),
    );
    if (go != true || !mounted) return;
    final sender = _sender = UpdateSender(_s.link);
    setState(() {
      _stage = 'Sending Vesper ${p.version}';
      _fraction = 0;
      _detail = null;
    });
    _s.updating = true;
    await _s.link.setFast(true);
    try {
      await sender.send(p, (sent, total) {
        if (!mounted) return;
        setState(() {
          _fraction = sent / total;
          _detail = '${(sent * 100 / total).floor()}% · ${_mb(sent)} of ${_mb(total)} MB';
        });
      });
      _finish(true, 'Installed. ${_s.name} is restarting into Vesper ${p.version}: the app reconnects by itself.');
    } catch (e) {
      _finish(false, '$e${_s.link.isOpen ? '' : '\n\nThe link dropped: tap install again to carry on where it stopped.'}');
    } finally {
      _s.updating = false;
      _sender = null;
      await _s.link.setFast(false);
    }
  }

  void _finish(bool ok, String text) {
    if (!mounted) return;
    setState(() {
      _stage = null;
      _ok = ok;
      _result = text;
    });
  }

  Future<void> _cancel() async {
    await _sender?.cancel();
  }

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: _s,
      builder: (context, _) {
        final theme = Theme.of(context);
        final info = _s.info;
        final busy = _stage != null;
        final r = _s.release;
        final children = <Widget>[];
        if (info == null) {
          children.add(const ListTile(title: Text('This board runs MeshCore without Vesper.')));
        } else {
          children.add(ListTile(
            leading: const Icon(Icons.memory),
            title: Text('Vesper ${info.version}'),
            subtitle: Text(_s.takesUpdates ? '${info.board} · ${_buildName(info.ota)}' : info.board),
          ));
          if (!_s.takesUpdates) {
            children.add(const ListTile(
              leading: Icon(Icons.info_outline),
              title: Text('Bluetooth updates aren\'t on this board yet'),
              subtitle: Text('Update it by USB (the flasher on the release page).'),
            ));
          } else {
            final String status;
            if (_checking) {
              status = 'Checking the latest release…';
            } else if (_s.releaseError != null && r == null) {
              status = 'Couldn\'t reach GitHub to check.';
            } else if (r == null) {
              status = 'The latest release has no Bluetooth update for this build.';
            } else if (_s.updateAvailable) {
              status = 'Vesper ${r.version} is available (${_mb(r.size)} MB).';
            } else {
              status = 'Up to date: the latest release is ${r.version}.';
            }
            children.add(ListTile(
              leading: Icon(_s.updateAvailable ? Icons.system_update : Icons.check_circle_outline),
              title: Text(status),
              trailing: TextButton(onPressed: busy || _checking ? null : () => _check(true), child: const Text('Check')),
            ));
            children.add(Padding(
              padding: const EdgeInsets.fromLTRB(16, 8, 16, 0),
              child: Row(children: [
                if (r != null)
                  Expanded(
                    child: FilledButton.icon(
                      onPressed: busy || !_s.link.isOpen ? null : _fromRelease,
                      icon: const Icon(Icons.download),
                      label: Text(_s.updateAvailable ? 'Install ${r.version}' : 'Reinstall ${r.version}'),
                    ),
                  ),
                if (r != null) const SizedBox(width: 12),
                Expanded(
                  child: OutlinedButton.icon(
                    onPressed: busy || !_s.link.isOpen ? null : _fromFile,
                    icon: const Icon(Icons.folder_open),
                    label: const Text('From a file'),
                  ),
                ),
              ]),
            ));
          }
        }
        if (busy) {
          children.add(Padding(
            padding: const EdgeInsets.fromLTRB(16, 24, 16, 0),
            child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
              Text(_stage!, style: theme.textTheme.titleMedium),
              const SizedBox(height: 8),
              LinearProgressIndicator(value: _fraction),
              if (_detail != null) ...[const SizedBox(height: 6), Text(_detail!)],
              if (_sender != null) ...[
                const SizedBox(height: 6),
                Text('Keep the phone near the board and this app open.',
                    style: theme.textTheme.bodySmall?.copyWith(color: theme.colorScheme.onSurfaceVariant)),
                Align(alignment: Alignment.centerRight, child: TextButton(onPressed: _cancel, child: const Text('Stop'))),
              ],
            ]),
          ));
        }
        if (_result != null) {
          children.add(Padding(
            padding: const EdgeInsets.fromLTRB(16, 24, 16, 0),
            child: Row(crossAxisAlignment: CrossAxisAlignment.start, children: [
              Icon(_ok ? Icons.check_circle : Icons.error_outline,
                  color: _ok ? theme.colorScheme.primary : theme.colorScheme.error),
              const SizedBox(width: 12),
              Expanded(child: Text(_result!)),
            ]),
          ));
        }
        return PopScope(
          canPop: _sender == null, // (not while it's sending: Stop first)
          child: Scaffold(
            appBar: AppBar(title: const Text('Update firmware')),
            body: ListView(padding: const EdgeInsets.only(bottom: 24), children: children),
          ),
        );
      },
    );
  }
}
