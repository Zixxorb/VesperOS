// Vesper's own settings, read and changed through the board's "vesper ..." commands
// (firmware: src/companion_ui/ui_vesper_cli.inc). The board says which settings it has, their
// names, groups and options, so a new firmware setting shows up here without an app update.

import 'link.dart';

enum SettingType { toggle, choice, percent }

class Setting {
  final int index;
  final String key;
  final String group;
  final String label;
  final SettingType type;
  int value;
  final int min;
  final int max; // choice: options - 1; toggle: 1; percent: the most
  List<String> options; // choice only

  Setting({
    required this.index,
    required this.key,
    required this.group,
    required this.label,
    required this.type,
    required this.value,
    required this.min,
    required this.max,
    this.options = const [],
  });

  String get valueLabel {
    switch (type) {
      case SettingType.toggle:
        return value != 0 ? 'On' : 'Off';
      case SettingType.percent:
        return '$value%';
      case SettingType.choice:
        return value >= 0 && value < options.length ? options[value] : '$value';
    }
  }
}

class VesperInfo {
  final int api;
  final String version;
  final String board;
  final int count;
  VesperInfo(this.api, this.version, this.board, this.count);
}

class VesperException implements Exception {
  final String message;
  VesperException(this.message);
  @override
  String toString() => message;
}

class Vesper {
  final VesperLink link;
  Vesper(this.link);

  static const supportedApi = 1;

  Future<String> _cmd(String c) async {
    final r = (await link.cli('vesper $c')).trim();
    if (r.startsWith('err ')) throw VesperException(r.substring(4));
    return r;
  }

  Future<VesperInfo> info() async {
    final r = (await link.cli('vesper info')).trim();
    if (!r.startsWith('api=')) {
      // MeshCore's own "Unknown command": a board without these commands
      throw VesperException('This board\'s firmware has no Vesper app support yet '
          '(Vesper 1.5.0 or later is needed).');
    }
    final kv = <String, String>{};
    for (final part in r.split(' ')) {
      final eq = part.indexOf('=');
      if (eq > 0) kv[part.substring(0, eq)] = part.substring(eq + 1);
    }
    return VesperInfo(int.tryParse(kv['api'] ?? '') ?? 0, kv['ver'] ?? '?', kv['board'] ?? '?',
        int.tryParse(kv['n'] ?? '') ?? 0);
  }

  // All the board's settings, in its order; [progress] gets (done, total).
  Future<List<Setting>> loadSettings(int count, {void Function(int, int)? progress}) async {
    final out = <Setting>[];
    for (var i = 0; i < count; i++) {
      progress?.call(i, count);
      final f = (await _cmd('key $i')).split('|');
      _checkEcho(f.first, i);
      if (f.length < 3 || f[2] == '-') continue; // not on this board
      if (f.length < 7) throw VesperException('Unexpected reply for setting $i');
      final t = f[4];
      final value = int.tryParse(f[5]) ?? 0;
      late Setting s;
      if (t == 'b') {
        s = Setting(index: i, key: f[1], group: f[2], label: f[3], type: SettingType.toggle,
            value: value, min: 0, max: 1);
      } else if (t == 'p') {
        final r = f[6].split('-');
        s = Setting(index: i, key: f[1], group: f[2], label: f[3], type: SettingType.percent,
            value: value, min: int.tryParse(r.first) ?? 0, max: int.tryParse(r.last) ?? 100);
      } else if (t == 'e') {
        final n = int.tryParse(f[6]) ?? 0;
        s = Setting(index: i, key: f[1], group: f[2], label: f[3], type: SettingType.choice,
            value: value, min: 0, max: n - 1, options: await _options(i, n));
      } else {
        continue; // a kind this app doesn't know yet
      }
      out.add(s);
    }
    progress?.call(count, count);
    return out;
  }

  Future<List<String>> _options(int index, int n) async {
    final opts = <String>[];
    while (opts.length < n) {
      final r = await _cmd('opt $index ${opts.length}');
      final bar = r.indexOf('|');
      if (bar < 0) throw VesperException('Unexpected reply: $r');
      _checkEcho(r.substring(0, bar), opts.length);
      final body = r.substring(bar + 1);
      if (body.isEmpty) break; // (shouldn't happen: at least one fits)
      opts.addAll(body.split(';'));
    }
    return opts;
  }

  // Replies start with what was asked for: a late reply to an earlier question (after its
  // timeout) must not be taken for this one's.
  static void _checkEcho(String got, int want) {
    if (int.tryParse(got) != want) throw VesperException('Mixed-up reply from the board: read again');
  }

  // A setting's value read again (another one changed it: Style picks which Color shows).
  Future<void> reloadValue(Setting s) async {
    s.value = int.tryParse(await _cmd('get ${s.key}')) ?? s.value;
  }

  // A choice's option names read again (the night hours follow the 12 / 24 h format).
  Future<void> reloadOptions(Setting s) async {
    if (s.type == SettingType.choice) s.options = await _options(s.index, s.max + 1);
  }

  // Changes a setting; the board's value after it.
  Future<int> set(Setting s, int value) async {
    final r = await _cmd('set ${s.key} $value');
    if (!r.startsWith('ok ')) throw VesperException('Unexpected reply: $r');
    return int.tryParse(r.substring(3)) ?? value;
  }
}
