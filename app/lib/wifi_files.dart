// What the app reads from a board over Wi-Fi (wifi_remote.dart): its logs, made readable and put
// in one text file to send on, and the backup made before an update. No screens, no Flutter here.
//
// The logs file holds the logs only: never settings, contacts, channels, keys or Wi-Fi details
// (addresses and the time zone in log lines are blanked). The backup does hold the contacts and
// channels: it stays in the app's private storage, out of Android's own backups
// (android/app/src/main/res/xml).

import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';

import 'wifi_remote.dart';

String _two(int v) => v.toString().padLeft(2, '0');

// "2026-12-26 16:05:09", as the board's own logs write it
String logTime(DateTime t) =>
    '${t.year}-${_two(t.month)}-${_two(t.day)} ${_two(t.hour)}:${_two(t.minute)}:${_two(t.second)}';

String _stamp(DateTime t) => '${t.year}-${_two(t.month)}-${_two(t.day)}_${_two(t.hour)}${_two(t.minute)}${_two(t.second)}';

DateTime? _epoch(int s) => s > 0 ? DateTime.fromMillisecondsSinceEpoch(s * 1000) : null;

String _blank(String t) => t
    .replaceAll(RegExp(r'\b\d{1,3}(\.\d{1,3}){3}\b'), '(address)')
    .replaceAllMapped(RegExp(r'(Time zone from Wi-Fi(?:[\x1f| ]*(?:-?\d+,){7}-?\d+)?).*'), (m) => '${m[1]},(zone not included)');

// ---- the event log ----
// One line of /sf32_log: "epoch|text<US>uptime s,battery mV,-1,-1,chip C,free heap,least free heap,
// MHz[,more]" (TDeckBoard::logEvent)
class LogEvent {
  final DateTime? when; // (null: its clock wasn't set)
  final String text;
  final String more; // "at: sd; t=... sl=1 ..." ('': nothing)
  final String state; // the numbers as they are
  final int? uptimeS, millivolts, chipC;
  const LogEvent(this.when, this.text, this.more, this.state, this.uptimeS, this.millivolts, this.chipC);

  static LogEvent parse(String line) {
    final bar = line.indexOf('|');
    final t = bar > 0 ? int.tryParse(line.substring(0, bar)) : null;
    final rest = _blank(t == null ? line : line.substring(bar + 1));
    final sep = rest.indexOf('\x1f');
    final text = sep < 0 ? rest : rest.substring(0, sep);
    final state = sep < 0 ? '' : rest.substring(sep + 1);
    final f = state.split(',');
    int? at(int i) => i < f.length ? int.tryParse(f[i]) : null;
    return LogEvent(t == null ? null : _epoch(t), text, f.length > 8 ? f.sublist(8).join(',').trim() : '', state, at(0),
        at(1), at(4));
  }

  // "up 3 h 12 min · 3.87 V · 34 °C"
  String get stateText => [
        if (uptimeS != null) 'up ${_span(uptimeS!)}',
        if (millivolts != null && millivolts! > 0) '${(millivolts! / 1000).toStringAsFixed(2)} V',
        if (chipC != null) '$chipC °C',
      ].join(' · ');

  static String _span(int s) {
    if (s < 60) return '$s s';
    if (s < 3600) return '${s ~/ 60} min';
    if (s < 86400) return '${s ~/ 3600} h ${s % 3600 ~/ 60} min';
    return '${s ~/ 86400} d ${s % 86400 ~/ 3600} h';
  }

  String get line => '${when == null ? '(no time)' : logTime(when!)} | $text | $state';
}

// ---- the freeze note ----
// /sf32_froze (TDeckBoard.cpp's trace_save): what froze and where, then the last things done before
// it. Its "t=1798311909" is given as a time too.
String freezeText(String raw) => _blank(raw.trimRight()).replaceAllMapped(RegExp(r'\bt=(\d{9,10})\b'), (m) {
      final t = _epoch(int.parse(m[1]!));
      return t == null ? m[0]! : 't=${m[1]} (${logTime(t)})';
    });

// ---- the battery history ----
// /sf32_batt (src/vesper/Battery.h, BatteryHistory::Data): a sample every 15 minutes for 48 h, in
// a ring. As lines "time,percent,usb,battery_mv,chip_c", the oldest first; null: not that format.
List<String>? batteryLines(Uint8List b) {
  const n = 192, header = 12;
  if (b.length < header + n) return null;
  final d = ByteData.sublistView(b);
  final magic = d.getUint32(0, Endian.little);
  final v2 = magic == 0x53464232 && b.length >= header + 3 * n; // "SFB2"; "SFB1": percent only
  if (!v2 && magic != 0x53464231) return null;
  final last = d.getUint32(4, Endian.little), head = d.getUint16(8, Endian.little), count = d.getUint16(10, Endian.little);
  if (head >= n || count > n) return null;
  final out = <String>[];
  for (var i = 0; i < count; i++) {
    final k = (head + n - count + i) % n;
    final ago = (count - 1 - i) * 15 * 60;
    final when = last > 0 ? logTime(_epoch(last - ago)!) : '-${ago ~/ 60} min';
    final s = b[header + k];
    if (s == 0xFF) {
      out.add('$when,off or no sample');
      continue;
    }
    final mv = v2 ? b[header + n + k] : 0, c = v2 ? d.getInt8(header + 2 * n + k) : -128;
    out.add('$when,${s & 0x7F},${s >> 7},${mv == 0 ? '' : 2900 + (mv - 1) * 6 + 3},${c == -128 ? '' : c}');
  }
  return out;
}

// ---- all of them ----
class BoardLogs {
  final WifiBoard board; // whose
  final DateTime readAt;
  final Uint8List? log, froze, battery; // (null: no such file, which is normal)
  final Uint8List? cardEvents, cardBattery;
  final String? cardProblem; // why the microSD card's logs aren't all here
  const BoardLogs(
      {required this.board, required this.readAt, this.log, this.froze, this.battery, this.cardEvents, this.cardBattery, this.cardProblem});

  // Its own storage's logs first, given to [flash] at once: the freeze note is among them, and the
  // microSD card can be the very thing that's failing. The card's then don't have to work: what
  // went wrong is in [cardProblem]. (Stopped by the user: that's thrown.)
  static Future<BoardLogs> read(WifiRemote r,
      {void Function(String what, double? fraction)? progress, Future<void> Function(BoardLogs logs)? flash}) async {
    Future<Uint8List?> get(String cmd, String what) async {
      progress?.call(what, null);
      final f = await r.file(cmd, progress: (got, total) => progress?.call(what, total > 0 ? got / total : null));
      if (f.refused == 'ERR unknown') return null; // (a board without that)
      if (f.refused != null) throw WifiRemoteException(WifiRemoteError.refused, 'The board wouldn\'t give $what: ${f.refused}');
      return f.data;
    }

    // (the freeze note first: it's the one that matters most)
    final froze = await get('cat /sf32_froze', 'the freeze note');
    final log = await get('cat /sf32_log', 'the event log');
    final battery = await get('cat /sf32_batt', 'the battery history');
    final at = DateTime.now();
    BoardLogs all({Uint8List? events, Uint8List? volts, String? problem}) => BoardLogs(
        board: r.board, readAt: at, log: log, froze: froze, battery: battery, cardEvents: events, cardBattery: volts, cardProblem: problem);
    await flash?.call(all(problem: 'not read yet'));
    Uint8List? events, volts;
    try {
      progress?.call('the microSD card', null);
      final card = {for (final l in await r.lines('sdls /vesper', unknownIsEmpty: true)) l.split(' ').first.split('/').last};
      if (card.contains('events.log')) events = await get('sdcat /vesper/events.log', 'the microSD card\'s event log');
      if (card.contains('battery.csv')) volts = await get('sdcat /vesper/battery.csv', 'the microSD card\'s battery log');
    } on WifiRemoteException catch (e) {
      if (e.kind == WifiRemoteError.cancelled) rethrow;
      return all(events: events, volts: volts, problem: e.message);
    }
    return all(events: events, volts: volts);
  }

  static String _text(Uint8List? b) => b == null ? '' : utf8.decode(b, allowMalformed: true);

  // the newest first
  List<LogEvent> get events =>
      [for (final l in const LineSplitter().convert(_text(log)).reversed) if (l.trim().isNotEmpty) LogEvent.parse(l)];

  String? get freeze {
    final t = freezeText(_text(froze));
    return t.trim().isEmpty ? null : t;
  }

  bool get hasCard => cardEvents != null || cardBattery != null;
  int get cardLines => _lines(cardEvents) + _lines(cardBattery);
  static int _lines(Uint8List? b) => b == null ? 0 : b.where((c) => c == 10).length;

  String get fileName => '${board.folder}-logs-${_stamp(readAt)}.txt';

  // One file with all of them. [cardTail]: only the end of the microSD card's logs, about this
  // many characters of each (for the clipboard, which can't hold megabytes).
  String report({int? cardTail}) {
    final o = StringBuffer()
      ..writeln('${board.id == null ? 'Board' : board.name} logs, read over Wi-Fi ${logTime(readAt)} (times are the phone\'s, unless said)')
      ..writeln('Only the logs: no settings, contacts, channels, keys or Wi-Fi details.');
    void part(String title, String? body, String none) => o
      ..writeln()
      ..writeln('==== $title ====')
      ..writeln(body == null || body.trim().isEmpty ? none : body.trimRight());
    String? card(Uint8List? b) {
      if (b == null) return null;
      var t = _text(b);
      if (cardTail != null && t.length > cardTail) {
        final nl = t.indexOf('\n', t.length - cardTail);
        t = '(only the newest: the saved file has it all)\n${t.substring(nl < 0 ? t.length - cardTail : nl + 1)}';
      }
      return _blank(t);
    }

    part('Freeze note (/sf32_froze)', freeze, '(none: no freeze noted)');
    part(
        'Event log (/sf32_log), the newest last',
        log == null
            ? null
            : 'time | event | uptime s, battery mV, -, -, chip C, free memory, least free, MHz, more\n'
                '${events.reversed.map((e) => e.line).join('\n')}',
        '(none)');
    final b = battery;
    part(
        'Battery history (/sf32_batt): every 15 minutes',
        b == null
            ? null
            : '${batteryLines(b)?.fold('time,percent,usb,battery_mv,chip_c', (a, l) => '$a\n$l') ?? '(not a format this app knows)'}'
                '\nraw: ${b.map((v) => v.toRadixString(16).padLeft(2, '0')).join()}',
        '(none)');
    final noCard = cardProblem == null
        ? '(none: no microSD card in, or nothing on it yet)'
        : '(couldn\'t be read: $cardProblem)';
    part('microSD card: events.log (the board\'s own times)', card(cardEvents), noCard);
    part('microSD card: battery.csv (the board\'s own times)', card(cardBattery), noCard);
    return o.toString();
  }

  // A copy in the app's private storage, so a freeze note outlives the app being closed
  Future<File> keep(Directory dir) async {
    await dir.create(recursive: true);
    final f = File('${dir.path}/$fileName');
    await f.writeAsString(report(), flush: true);
    await _prune(dir);
    return f;
  }
}

// The newest logs kept by [BoardLogs.keep] (null: none)
// from any board, [storage] being the app's own folder
Future<File?> newestKeptLogs(Directory storage) async {
  final dir = Directory('${storage.path}/$_logsRoot');
  if (!await dir.exists()) return null;
  String when(File f) => RegExp(r'\d{4}-\d\d-\d\d_\d{6}').stringMatch(f.path.split('/').last) ?? '';
  final all = [await for (final e in dir.list(recursive: true)) if (e is File && e.path.endsWith('.txt')) e]
    ..sort((a, b) => when(a).compareTo(when(b)));
  return all.isEmpty ? null : all.last;
}

Future<void> _prune(Directory dir, {int keep = 5}) async {
  final all = await dir.list().toList()
    ..sort((a, b) => a.path.compareTo(b.path)); // (named by their time)
  for (var i = 0; i < all.length - keep; i++) {
    try {
      await all[i].delete(recursive: true);
    } catch (_) {}
  }
}

// ---- where they're kept ----
// A folder for each kind of board in the app's private storage, so one board's never push out
// another's (each keeps its newest 5). Both are kept out of Android's own backups, by name:
// android/app/src/main/res/xml.
const _logsRoot = 'wifi_logs', _backupsRoot = 'wifi_backups';

extension WifiBoardFolder on WifiBoard {
  String get folder => id ?? 'board'; // (plain letters and digits: WifiBoard.parse)
}

Directory logsFolder(Directory storage, WifiBoard b) => Directory('${storage.path}/$_logsRoot/${b.folder}');
Directory backupsFolder(Directory storage, WifiBoard b) => Directory('${storage.path}/$_backupsRoot/${b.folder}');

// App 1.1.0 kept the T-Deck's in folders of its own: moved to where they belong now
Future<void> moveOldFolders(Directory storage) async {
  for (final (from, to) in [('tdeck_logs', logsFolder), ('tdeck_backups', backupsFolder)]) {
    try {
      final old = Directory('${storage.path}/$from'), now = to(storage, WifiBoard.oldTDeck);
      if (!await old.exists() || await now.exists()) continue;
      await now.parent.create(recursive: true);
      await old.rename(now.path);
    } catch (_) {} // (they stay where they are, still out of Android's backups)
  }
}

// ---- the backup before an update ----
class BoardBackup {
  final Directory dir;
  final int saved, refused;
  const BoardBackup(this.dir, this.saved, this.refused);

  // The board's data files (contacts, channels, messages, settings, logs), into a new folder in [root]. The
  // identity and the Wi-Fi passwords it refuses, always. Throws if the link drops, a file comes
  // cut short or can't be opened (tried twice), or nothing could be saved: then there's no backup,
  // and no update. The newest 5 kept.
  static Future<BoardBackup> make(WifiRemote r, Directory root,
      {void Function(int done, int total)? progress, void Function(int count)? listing}) async {
    // Not /bl/: MeshCore's copy of each contact's last advert, a small file for each. They come back
    // as the nodes are heard, and were nearly all of the wait (2026-12-26, a T-Deck: 350 of its 379
    // files, 3 min 43 s; everything else 7 s). "ls data" leaves them out of the list too; firmware
    // from before it lists them all.
    List<String> list;
    try {
      list = await r.lines('ls data', progress: listing);
    } on WifiRemoteException catch (e) {
      if (e.kind != WifiRemoteError.refused) rethrow;
      list = await r.lines('ls', progress: listing);
    }
    final names = <String>[];
    for (final l in list) {
      final sp = l.lastIndexOf(' ');
      if (sp > 0 && !l.startsWith('/bl/')) names.add(l.substring(0, sp));
    }
    final name = _stamp(DateTime.now());
    final part = Directory('${root.path}/.$name.part');
    try {
      await part.create(recursive: true);
      var saved = 0, refused = 0;
      for (final (i, path) in names.indexed) {
        progress?.call(i, names.length);
        final steps = path.split('/').where((s) => s.isNotEmpty).toList();
        if (steps.isEmpty || steps.any((s) => s == '.' || s == '..' || s.contains('\x00'))) {
          throw const WifiRemoteException(WifiRemoteError.badData, 'The board\'s list of files was garbled.');
        }
        var f = await r.file('cat $path');
        if (f.data == null && f.refused == null) f = await r.file('cat $path'); // (an open can fail once)
        if (f.refused == 'ERR refused') {
          refused++;
          continue;
        }
        final data = f.data;
        if (data == null) {
          throw WifiRemoteException(WifiRemoteError.badData, 'The board couldn\'t open $path${f.refused == null ? '' : ' (${f.refused})'}.');
        }
        final to = File('${part.path}/${steps.join('/')}');
        await to.parent.create(recursive: true);
        await to.writeAsBytes(data, flush: true);
        saved++;
      }
      if (saved == 0) throw const WifiRemoteException(WifiRemoteError.badData, 'The board gave no files to back up.');
      final dir = await part.rename('${root.path}/$name'); // (whole, or not there)
      await _prune(root);
      return BoardBackup(dir, saved, refused);
    } catch (_) {
      try {
        await part.delete(recursive: true);
      } catch (_) {}
      rethrow;
    }
  }
}
