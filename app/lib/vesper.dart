// Vesper's own settings, read and changed through the board's "vesper ..." commands
// (firmware: src/companion_ui/ui_vesper_cli.inc). The board says which settings it has, their
// names, groups and options, so a new firmware setting shows up here without an app update.

import 'link.dart';

enum SettingType { toggle, choice, percent, text, list }

class Setting {
  final int index;
  final String key;
  final String group;
  final String label;
  final SettingType type;
  int value;
  final int min;
  final int max; // choice: options - 1; toggle: 1; percent: the most; text: its most bytes; list: its most items
  List<String> options; // choice only
  String text; // text only
  List<String> items; // list only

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
    this.text = '',
    this.items = const [],
  });

  String get valueLabel {
    switch (type) {
      case SettingType.toggle:
        return value != 0 ? 'On' : 'Off';
      case SettingType.percent:
        return '$value%';
      case SettingType.choice:
        return value >= 0 && value < options.length ? options[value] : '$value';
      case SettingType.text:
        return text.isEmpty ? 'None' : text;
      case SettingType.list:
        return items.isEmpty ? 'None' : '${items.length} of $max';
    }
  }
}

class VesperInfo {
  final int api;
  final String version;
  final String board;
  final int count;
  final String? ota; // the board's build, when it takes firmware updates over Bluetooth (update.dart)
  final String? id; // the board as update packages name it (newer firmware)
  final bool battery; // it says its charge in % ("batt")
  final bool wifi; // it can be reached over Wi-Fi (wifi_remote.dart)
  VesperInfo(this.api, this.version, this.board, this.count, {this.ota, this.id, bool? wifi, this.battery = false})
      : wifi = wifi ?? (id == null && board == 'T-Deck'); // (a T-Deck from before id= and wifi=)
}

class VesperException implements Exception {
  final String message;
  VesperException(this.message);
  @override
  String toString() => message;
}

// The board has no Vesper commands: plain MeshCore (or a Vesper from before 1.5.0). The app then
// shows MeshCore's own settings only.
class NoVesperException extends VesperException {
  NoVesperException() : super('This board runs MeshCore without Vesper.');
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
    final String r;
    try {
      r = (await link.cli('vesper info')).trim();
    } on BoardRefused {
      throw NoVesperException(); // a MeshCore from before the app's CLI command
    }
    // MeshCore's own "Unknown command": a board without these commands
    if (!r.startsWith('api=')) throw NoVesperException();
    final kv = <String, String>{};
    for (final part in r.split(' ')) {
      final eq = part.indexOf('=');
      if (eq > 0) kv[part.substring(0, eq)] = part.substring(eq + 1);
    }
    return VesperInfo(int.tryParse(kv['api'] ?? '') ?? 0, kv['ver'] ?? '?', kv['board'] ?? '?',
        int.tryParse(kv['n'] ?? '') ?? 0,
        ota: kv['ota'],
        id: kv['id'],
        battery: kv['batt'] == '1',
        wifi: kv['id'] == null ? null : kv['wifi'] == '1');
  }

  // The charge in %, as the board's own screen shows it (it knows its battery and its charger)
  Future<int?> batteryPercent() async {
    final v = int.tryParse(await _cmd('batt'));
    return v != null && v >= 0 && v <= 100 ? v : null;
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
      } else if (t == 't') {
        s = Setting(index: i, key: f[1], group: f[2], label: f[3], type: SettingType.text,
            value: value, min: 0, max: int.tryParse(f[6]) ?? 0, text: await _cmd('get ${f[1]}'));
      } else if (t == 'l') {
        s = Setting(index: i, key: f[1], group: f[2], label: f[3], type: SettingType.list,
            value: value, min: 0, max: int.tryParse(f[6]) ?? 0, items: await _items(i, value));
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

  // A list's items, one question each (an item may hold any character).
  Future<List<String>> _items(int index, int n) async {
    final out = <String>[];
    for (var k = 0; k < n; k++) {
      final r = await _cmd('item $index $k');
      final bar = r.indexOf('|');
      if (bar < 0) throw VesperException('Unexpected reply: $r');
      _checkEcho(r.substring(0, bar), k);
      out.add(r.substring(bar + 1));
    }
    return out;
  }

  // Replies start with what was asked for: a late reply to an earlier question (after its
  // timeout) must not be taken for this one's.
  static void _checkEcho(String got, int want) {
    if (int.tryParse(got) != want) throw VesperException('Mixed-up reply from the board: read again');
  }

  // A setting as the board has it now (changed on the board itself meanwhile): its value, a
  // text's text, a list's items. True if anything differs from what was shown.
  Future<bool> refresh(Setting s) async {
    final was = '${s.value}|${s.text}|${s.items.join('\u0001')}';
    switch (s.type) {
      case SettingType.toggle:
      case SettingType.percent:
      case SettingType.choice:
        s.value = int.tryParse(await _cmd('get ${s.key}')) ?? s.value;
        break;
      case SettingType.text:
        s.text = await _cmd('get ${s.key}');
        s.value = s.text.length;
        break;
      case SettingType.list:
        final f = (await _cmd('key ${s.index}')).split('|');
        _checkEcho(f.first, s.index);
        if (f.length >= 7) {
          s.value = int.tryParse(f[5]) ?? s.value;
          s.items = await _items(s.index, s.value);
        }
        break;
    }
    return was != '${s.value}|${s.text}|${s.items.join('\u0001')}';
  }

  // A setting's value read again (another one changed it: Style picks which Color shows).
  Future<void> reloadValue(Setting s) async {
    s.value = int.tryParse(await _cmd('get ${s.key}')) ?? s.value;
  }

  // A choice's option names read again (the night hours follow the 12 / 24 h format).
  Future<void> reloadOptions(Setting s) async {
    if (s.type == SettingType.choice) s.options = await _options(s.index, s.max + 1);
  }

  // Text: the board checks it as its own keyboard does (an "err" says why not); its text after.
  Future<void> setText(Setting s, String text) async {
    final r = await _cmd('set ${s.key} $text');
    if (r != 'ok' && !r.startsWith('ok ')) throw VesperException('Unexpected reply: $r');
    s.text = r.length > 3 ? r.substring(3) : '';
  }

  // A list: one added, or item k removed; the list read again after.
  Future<void> addItem(Setting s, String text) async {
    final r = await _cmd('add ${s.key} $text');
    if (!r.startsWith('ok ')) throw VesperException('Unexpected reply: $r');
    s.items = await _items(s.index, int.tryParse(r.substring(3)) ?? 0);
  }

  Future<void> removeItem(Setting s, int k) async {
    final r = await _cmd('del ${s.key} $k');
    if (!r.startsWith('ok ')) throw VesperException('Unexpected reply: $r');
    s.items = await _items(s.index, int.tryParse(r.substring(3)) ?? 0);
  }

  // Changes a setting; the board's value after it.
  Future<int> set(Setting s, int value) async {
    final r = await _cmd('set ${s.key} $value');
    if (!r.startsWith('ok ')) throw VesperException('Unexpected reply: $r');
    return int.tryParse(r.substring(3)) ?? value;
  }
}
