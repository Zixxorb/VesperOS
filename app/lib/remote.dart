// Repeaters and room servers from the phone: log in, then ask for status, telemetry, neighbours,
// or (admin) send commands (docs/companion-protocol.md section 10). Each request is a tap: the
// board answers SENT at once and the node's answer comes later as a push, or never (no timeout
// push: the wait ends at SENT's estimate plus a margin). The board tracks one request at a time
// (a new one cancels the last), so they're serialized here. Passwords are kept per node in the
// app's own storage when the user asks for it (Remember on this phone).

import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:math';

import 'package:flutter/foundation.dart';
import 'package:path_provider/path_provider.dart';

import 'link.dart';
import 'mesh.dart';

class RemoteException implements Exception {
  final String message;
  RemoteException(this.message);
  @override
  String toString() => message;
}

// ---- What the nodes answer ----

class LoginResult {
  final bool admin;
  final int role; // the permissions' low 2 bits: 0 guest, 1 read-only, 2 read-write, 3 admin
  LoginResult(this.admin, this.role);

  String get roleName => admin
      ? 'admin'
      : switch (role) {
          1 => 'read-only',
          2 => 'read-write',
          3 => 'admin',
          _ => 'guest',
        };

  // 0x85 [is_admin][prefix 6][u32 server time][permissions][fw level] (legacy: 8 bytes)
  static LoginResult parse(Uint8List f) {
    final admin = f.length > 1 && f[1] != 0;
    final role = f.length >= 13 ? f[12] & 3 : (admin ? 3 : 0);
    return LoginResult(admin || role == 3, role);
  }
}

// A repeater's or room server's status (0x87's stats: 56 bytes from a repeater, 52 from a room)
class RemoteStatus {
  final int battMv, txQueue, noiseFloor, lastRssi;
  final int recv, sent, airTimeS, uptimeS, sentFlood, sentDirect, recvFlood, recvDirect;
  final int errEvents;
  final double lastSnr;
  final int directDups, floodDups;
  final int? rxAirTimeS, recvErrors; // repeater
  final int? posted, postPushes; // room

  RemoteStatus({
    required this.battMv,
    required this.txQueue,
    required this.noiseFloor,
    required this.lastRssi,
    required this.recv,
    required this.sent,
    required this.airTimeS,
    required this.uptimeS,
    required this.sentFlood,
    required this.sentDirect,
    required this.recvFlood,
    required this.recvDirect,
    required this.errEvents,
    required this.lastSnr,
    required this.directDups,
    required this.floodDups,
    this.rxAirTimeS,
    this.recvErrors,
    this.posted,
    this.postPushes,
  });

  // [stats]: from offset 8 of the push; null if too short
  static RemoteStatus? parse(Uint8List stats) {
    if (stats.length < 48) return null;
    final d = ByteData.sublistView(stats);
    int u16(int o) => d.getUint16(o, Endian.little);
    int i16(int o) => d.getInt16(o, Endian.little);
    int u32(int o) => d.getUint32(o, Endian.little);
    final room = stats.length >= 52 && stats.length < 56;
    return RemoteStatus(
      battMv: u16(0),
      txQueue: u16(2),
      noiseFloor: i16(4),
      lastRssi: i16(6),
      recv: u32(8),
      sent: u32(12),
      airTimeS: u32(16),
      uptimeS: u32(20),
      sentFlood: u32(24),
      sentDirect: u32(28),
      recvFlood: u32(32),
      recvDirect: u32(36),
      errEvents: u16(40),
      lastSnr: i16(42) / 4,
      directDups: u16(44),
      floodDups: u16(46),
      rxAirTimeS: stats.length >= 56 ? u32(48) : null,
      recvErrors: stats.length >= 56 ? u32(52) : null,
      posted: room ? u16(48) : null,
      postPushes: room ? u16(50) : null,
    );
  }
}

// One CayenneLPP reading (telemetry). Positions are kept as "included", never as numbers.
class Reading {
  final int channel, type;
  final String label, value;
  Reading(this.channel, this.type, this.label, this.value);
}

String _num(double v, int places) => v.toStringAsFixed(places);

// CayenneLPP: [channel][type][value, big-endian], one after another; an unknown type ends it, and
// so do zeros to the end (the encryption's padding, not a "digital input 0" on channel 0).
List<Reading> parseLpp(Uint8List b) {
  final out = <Reading>[];
  final d = ByteData.sublistView(b);
  var i = 0;
  while (i + 2 <= b.length) {
    if (b.skip(i).every((x) => x == 0)) break;
    final ch = b[i], type = b[i + 1];
    i += 2;
    int u(int n) {
      var v = 0;
      for (var k = 0; k < n; k++) {
        v = (v << 8) | b[i + k];
      }
      return v;
    }

    int s16() => d.getInt16(i, Endian.big);
    final (int size, String label, String Function() value) = switch (type) {
      0 => (1, 'Digital input', () => '${u(1)}'),
      1 => (1, 'Digital output', () => '${u(1)}'),
      2 => (2, 'Analog input', () => _num(s16() / 100, 2)),
      3 => (2, 'Analog output', () => _num(s16() / 100, 2)),
      100 => (4, 'Sensor', () => '${u(4)}'),
      101 => (2, 'Light', () => '${u(2)} lux'),
      102 => (1, 'Presence', () => u(1) != 0 ? 'yes' : 'no'),
      103 => (2, 'Temperature', () => '${_num(s16() / 10, 1)} °C'),
      104 => (1, 'Humidity', () => '${_num(u(1) / 2, 1)} %'),
      113 => (6, 'Acceleration', () => 'measured'),
      115 => (2, 'Pressure', () => '${_num(u(2) / 10, 1)} hPa'),
      116 => (2, 'Voltage', () => '${_num(u(2) / 100, 2)} V'),
      117 => (2, 'Current', () => '${_num(u(2) / 1000, 3)} A'),
      118 => (4, 'Frequency', () => '${u(4)} Hz'),
      120 => (1, 'Percentage', () => '${u(1)} %'),
      121 => (2, 'Altitude', () => '${s16()} m'),
      125 => (2, 'Concentration', () => '${u(2)} ppm'),
      128 => (2, 'Power', () => '${u(2)} W'),
      130 => (4, 'Distance', () => '${_num(u(4) / 1000, 3)} m'),
      131 => (4, 'Energy', () => '${_num(u(4) / 1000, 3)} kWh'),
      132 => (2, 'Direction', () => '${u(2)}°'),
      133 => (4, 'Time', () => '${u(4)}'),
      134 => (6, 'Rotation', () => 'measured'),
      135 => (3, 'Colour', () => '#${hexOf(b.sublist(i, i + 3))}'),
      136 => (9, 'Position', () => 'included'),
      142 => (1, 'Switch', () => u(1) != 0 ? 'on' : 'off'),
      _ => (-1, '', () => ''),
    };
    if (size < 0 || i + size > b.length) break;
    var name = label;
    if (ch == 1 && type == 116) name = 'Battery';
    if (ch == 1 && type == 103) name = 'Temperature (chip)';
    out.add(Reading(ch, type, name, value()));
    i += size;
  }
  return out;
}

class Neighbour {
  final String prefixHex;
  final int heardSecsAgo;
  final double snr;
  Neighbour(this.prefixHex, this.heardSecsAgo, this.snr);
}

class NeighbourPage {
  final int total;
  final List<Neighbour> list;
  NeighbourPage(this.total, this.list);

  // 0x8C's data after the tag: [u16 total][u16 count] then count x [prefix][u32 secs ago][snr x4]
  static NeighbourPage? parse(Uint8List data, int prefixLen) {
    if (data.length < 4) return null;
    final d = ByteData.sublistView(data);
    final total = d.getUint16(0, Endian.little), count = d.getUint16(2, Endian.little);
    final list = <Neighbour>[];
    var o = 4;
    for (var k = 0; k < count && o + prefixLen + 5 <= data.length; k++) {
      list.add(Neighbour(hexOf(data.sublist(o, o + prefixLen)), d.getUint32(o + prefixLen, Endian.little),
          d.getInt8(o + prefixLen + 4) / 4));
      o += prefixLen + 5;
    }
    return NeighbourPage(total, list);
  }
}

// A command typed on the Commands tab and the node's reply (null: waiting; [failed]: none came)
class CliLine {
  final String command;
  String? reply;
  bool failed = false;
  CliLine(this.command);
}

// ---- The controller: one per connection ----

class RemoteController extends ChangeNotifier {
  final VesperLink link;
  final Duration margin; // added to SENT's estimate
  // The least wait for an answer: ZixxRepeater3's status came well after the board's estimate
  // plus 6 s (the MeshCore app waits longer too)
  final Duration slowNode;
  final Map<String, LoginResult> loggedIn = {}; // by key hex, this connection only
  final Map<String, List<CliLine>> console = {}; // by key hex
  Future<void> _queue = Future.value();
  StreamSubscription<Uint8List>? _pushSub;
  StreamSubscription<void>? _lostSub;
  final List<Uint8List> _recent = []; // pushes that came in while a SENT was still on its way
  Completer<Uint8List>? _waiting;
  bool Function(Uint8List f)? _wants;
  bool _disposed = false;

  RemoteController(this.link, {this.margin = const Duration(seconds: 6), this.slowNode = const Duration(seconds: 30)}) {
    _pushSub = link.pushes.listen(_onPush);
    _lostSub = link.onDisconnected.listen((_) {
      loggedIn.clear();
      _waiting?.completeError(RemoteException('The board disconnected'));
      _waiting = null;
      _notify();
    });
  }

  void _notify() {
    if (!_disposed) notifyListeners();
  }

  @override
  void dispose() {
    _disposed = true;
    _pushSub?.cancel();
    _lostSub?.cancel();
    super.dispose();
  }

  static const _answers = {pushLoginSuccess, pushLoginFail, pushStatusResponse, pushTelemetryResponse, pushBinaryResponse};

  // What the board pushed during the current wait (frame type and size only), for the timeout text
  final List<String> _seen = [];

  void _onPush(Uint8List f) {
    final w = _wants;
    if (w != null && _seen.length < 12) {
      final code = '0x${f[0].toRadixString(16).toUpperCase()}';
      _seen.add(_answers.contains(f[0]) && !w(f) ? '$code ${f.length} B, not ours' : '$code ${f.length} B');
    }
    if (!_answers.contains(f[0])) return;
    if (w != null && w(f)) {
      _wants = null;
      final c = _waiting;
      _waiting = null;
      c?.complete(f);
      return;
    }
    _recent.add(f);
    if (_recent.length > 8) _recent.removeAt(0);
  }

  // One request: [send] (the command, answered by SENT), then the push [match] picks, by SENT's
  // estimate plus [margin] at the latest.
  Future<Uint8List> _ask(Future<SentInfo> Function() send, bool Function(Uint8List f, SentInfo sent) match,
      {String? noAnswer, Duration minWait = Duration.zero}) {
    final run = _queue.then((_) async {
      _recent.clear();
      _seen.clear();
      final t0 = DateTime.now();
      final sent = await send();
      bool wants(Uint8List f) => match(f, sent);
      final early = _recent.where(wants).firstOrNull;
      if (early != null) return early;
      final c = Completer<Uint8List>();
      _waiting = c;
      _wants = wants;
      var wait = Duration(milliseconds: min(sent.timeoutMs, 60000)) + margin;
      if (wait < minWait) wait = minWait;
      try {
        return await c.future.timeout(wait, onTimeout: () {
          final secs = DateTime.now().difference(t0).inSeconds;
          final heard = _seen.isEmpty ? 'nothing' : _seen.join(', ');
          final detail = '\n\n(Sent ${sent.flood ? 'to the whole mesh' : 'direct'}, board estimate '
              '${(sent.timeoutMs / 1000).toStringAsFixed(1)} s, waited $secs s. The board sent: $heard.)';
          throw RemoteException((noAnswer ??
                  (sent.flood
                      ? 'No answer. It may be out of range (the request went to the whole mesh).'
                      : 'No answer. It may be out of range, or its route changed: try Reset route.')) +
              detail);
        });
      } finally {
        if (identical(_waiting, c)) {
          _waiting = null;
          _wants = null;
        }
      }
    });
    _queue = run.then((_) {}, onError: (_) {});
    return run;
  }

  // 0x8C with SENT's tag
  static bool _tagged(Uint8List f, SentInfo sent) =>
      f[0] == pushBinaryResponse && f.length >= 6 && ByteData.sublistView(f).getUint32(2, Endian.little) == sent.expectedAck;

  static bool _fromNode(Uint8List f, Contact c) =>
      f.length >= 8 && hexOf(f.sublist(2, 8)) == hexOf(c.publicKey.sublist(0, 6));

  Future<LoginResult> login(Contact c, String password) async {
    // (a wrong password gets no answer at all from 1.19 nodes: the wait just ends; 0x86 is older ones')
    final f = await _ask(() => link.sendLogin(c.publicKey, password),
        (f, _) => (f[0] == pushLoginSuccess || f[0] == pushLoginFail) && _fromNode(f, c),
        noAnswer: 'No answer: the password may be wrong, or it\'s out of range.');
    if (f[0] == pushLoginFail) throw RemoteException('Wrong password');
    final r = LoginResult.parse(f);
    loggedIn[c.keyHex] = r;
    _notify();
    return r;
  }

  Future<void> logout(Contact c) async {
    loggedIn.remove(c.keyHex);
    _notify();
    await link.logout(c.publicKey);
  }

  // As a binary request (type 1, the reply matched by SENT's tag, like neighbours): the older
  // STATUS_REQ (27, matched by the node's prefix) got no reply from a v1317 repeater whose
  // telemetry and neighbours worked.
  Future<RemoteStatus> status(Contact c) async {
    final rnd = Random();
    final req = [1, 0, 0, 0, 0, for (var k = 0; k < 4; k++) rnd.nextInt(256)];
    final f = await _ask(() => link.sendBinaryReq(c.publicKey, req), _tagged, minWait: slowNode);
    final s = RemoteStatus.parse(Uint8List.sublistView(f, 6));
    if (s == null) throw RemoteException('A status reply too short to read');
    return s;
  }

  Future<List<Reading>> telemetry(Contact c) async {
    final f =
        await _ask(() => link.sendTelemetryReq(c.publicKey), (f, _) => f[0] == pushTelemetryResponse && _fromNode(f, c),
            minWait: slowNode);
    return parseLpp(Uint8List.sublistView(f, 8));
  }

  static const neighbourPrefix = 6;
  static const neighboursPerPage = 11; // (the repeater's 130-byte reply: 11 entries of 6 + 5)

  // Strongest first, from [offset].
  Future<NeighbourPage> neighbours(Contact c, {int offset = 0}) async {
    final rnd = Random();
    final req = [
      6, 0, neighboursPerPage, offset & 0xFF, offset >> 8, 2, neighbourPrefix, //
      for (var k = 0; k < 4; k++) rnd.nextInt(256),
    ];
    final f = await _ask(() => link.sendBinaryReq(c.publicKey, req), _tagged, minWait: slowNode);
    final p = NeighbourPage.parse(Uint8List.sublistView(f, 6), neighbourPrefix);
    if (p == null) throw RemoteException('A neighbors reply too short to read');
    return p;
  }

  // ---- Commands (admin): a txt_type 1 message; the reply comes as one (ChatsController hands
  // them here, see [cliReply]), to the node's oldest waiting command. Sent as typed: a "NN|" tag
  // (which 1.19 reflects) made a v1317 repeater answer nothing usable. The page sends one at a
  // time, so a reply has only one place to go. ----

  final Map<String, List<Completer<String>>> _cliWaiting = {}; // by node prefix hex

  Future<void> command(Contact c, String text) async {
    final line = CliLine(text);
    (console[c.keyHex] ??= []).add(line);
    _notify();
    final prefix = hexOf(c.publicKey.sublist(0, 6));
    final w = Completer<String>();
    (_cliWaiting[prefix] ??= []).add(w);
    try {
      final sent = await link.sendText(c.publicKey.sublist(0, 6), text,
          attempt: 0, unixSeconds: DateTime.now().millisecondsSinceEpoch ~/ 1000, txtType: txtCliData);
      var wait = Duration(milliseconds: min(sent.timeoutMs, 60000)) + margin;
      if (wait < slowNode) wait = slowNode;
      line.reply = await w.future.timeout(wait, onTimeout: () => throw RemoteException('No reply'));
    } catch (e) {
      line.failed = true;
      line.reply = '$e';
    } finally {
      _cliWaiting[prefix]?.remove(w);
      _notify();
    }
  }

  // A txt_type 1 message (a command's reply) from the node with this 6-byte prefix (a reflected
  // "NN|" from some other app's command is cut off)
  void cliReply(List<int> prefix, String text) {
    final list = _cliWaiting[hexOf(prefix)];
    if (list == null || list.isEmpty) return;
    final tagged = text.length >= 3 && text[2] == '|' && int.tryParse(text.substring(0, 2)) != null;
    list.removeAt(0).complete(tagged ? text.substring(3) : text);
  }

  // ---- Remembered passwords: their own file in the app's private storage, left out of Android's
  // backups (res/xml/backup_rules.xml, data_extraction_rules.xml) so they stay on this phone ----

  static Map<String, String>? _pw;

  static Future<File> _pwFile() async => File('${(await getApplicationSupportDirectory()).path}/node_passwords.json');

  static Future<Map<String, String>> _passwords() async {
    if (_pw != null) return _pw!;
    try {
      final f = await _pwFile();
      _pw = f.existsSync() ? Map<String, String>.from(jsonDecode(await f.readAsString()) as Map) : {};
    } catch (_) {
      _pw = {};
    }
    return _pw!;
  }

  static Future<void> _writePasswords() async {
    final f = await _pwFile();
    final tmp = File('${f.path}.tmp');
    await tmp.writeAsString(jsonEncode(_pw ?? {}), flush: true);
    await tmp.rename(f.path);
  }

  static Future<String?> savedPassword(Contact c) async => (await _passwords())[c.keyHex];

  static Future<void> savePassword(Contact c, String password) async {
    (await _passwords())[c.keyHex] = password;
    await _writePasswords();
  }

  static Future<void> forgetPassword(Contact c) async {
    if ((await _passwords()).remove(c.keyHex) != null) await _writePasswords();
  }
}
