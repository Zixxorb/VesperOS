// Repeaters and rooms: the answers parsed as MeshCore 1.19 sends them (status 56 / 52 bytes,
// CayenneLPP telemetry, neighbours), and the controller's requests: SENT, then the right push or
// a timeout, one at a time.

import 'dart:async';
import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:vesper/link.dart';
import 'package:vesper/mesh.dart';
import 'package:vesper/remote.dart';

Uint8List key(int first) => Uint8List.fromList([first, ...List.generate(31, (i) => (i * 5 + first) & 0xFF)]);

Uint8List repeaterStats({bool room = false}) {
  final b = ByteData(room ? 52 : 56);
  b.setUint16(0, 4012, Endian.little); // mV
  b.setUint16(2, 1, Endian.little);
  b.setInt16(4, -118, Endian.little); // noise floor
  b.setInt16(6, -97, Endian.little); // last rssi
  b.setUint32(8, 1500, Endian.little); // recv
  b.setUint32(12, 700, Endian.little); // sent
  b.setUint32(16, 321, Endian.little); // air time s
  b.setUint32(20, 90061, Endian.little); // uptime s
  b.setUint32(24, 600, Endian.little);
  b.setUint32(28, 100, Endian.little);
  b.setUint32(32, 1200, Endian.little);
  b.setUint32(36, 300, Endian.little);
  b.setUint16(40, 0, Endian.little);
  b.setInt16(42, -26, Endian.little); // snr x4
  b.setUint16(44, 3, Endian.little);
  b.setUint16(46, 44, Endian.little);
  if (room) {
    b.setUint16(48, 12, Endian.little);
    b.setUint16(50, 30, Endian.little);
  } else {
    b.setUint32(48, 999, Endian.little);
    b.setUint32(52, 5, Endian.little);
  }
  return b.buffer.asUint8List();
}

class FakeNodeBoard extends VesperLink {
  FakeNodeBoard() : super('fake') {
    openForTest = true;
  }
  final log = <String>[];
  int timeoutMs = 50;
  int tag = 0x01020304;
  void Function(List<int> key)? onLogin, onStatus, onTelemetry;
  void Function(List<int> key, List<int> data)? onBinary;
  void Function(List<int> prefix, String text)? onText;

  SentInfo get _s => SentInfo(false, tag, timeoutMs);

  @override
  Future<SentInfo> sendLogin(List<int> publicKey, String password) async {
    log.add('login $password');
    scheduleMicrotask(() => onLogin?.call(publicKey));
    return _s;
  }

  @override
  Future<SentInfo> sendStatusReq(List<int> publicKey) async {
    log.add('status');
    scheduleMicrotask(() => onStatus?.call(publicKey));
    return _s;
  }

  @override
  Future<SentInfo> sendTelemetryReq(List<int> publicKey) async {
    log.add('telemetry');
    scheduleMicrotask(() => onTelemetry?.call(publicKey));
    return _s;
  }

  @override
  Future<SentInfo> sendBinaryReq(List<int> publicKey, List<int> data) async {
    log.add('binary ${data[0]} offset ${data[3] | data[4] << 8}');
    scheduleMicrotask(() => onBinary?.call(publicKey, data));
    return _s;
  }

  @override
  Future<void> logout(List<int> publicKey) async => log.add('logout');

  @override
  Future<SentInfo> sendText(List<int> keyPrefix, String text,
      {required int attempt, required int unixSeconds, int txtType = 0}) async {
    log.add('text $txtType $text');
    scheduleMicrotask(() => onText?.call(keyPrefix, text));
    return SentInfo(false, 0, timeoutMs);
  }
}

Uint8List push(int code, List<int> key, List<int> rest) => Uint8List.fromList([code, 0, ...key.take(6), ...rest]);

void main() {
  group('parsing', () {
    test('status: a repeater\'s 56 bytes, a room\'s 52', () {
      final r = RemoteStatus.parse(repeaterStats())!;
      expect([r.battMv, r.noiseFloor, r.lastRssi, r.recv, r.sent, r.uptimeS, r.floodDups], [4012, -118, -97, 1500, 700, 90061, 44]);
      expect(r.lastSnr, -6.5);
      expect([r.rxAirTimeS, r.recvErrors, r.posted], [999, 5, null]);
      final room = RemoteStatus.parse(repeaterStats(room: true))!;
      expect([room.posted, room.postPushes, room.rxAirTimeS], [12, 30, null]);
      expect(RemoteStatus.parse(Uint8List(20)), isNull);
    });

    test('login: admin, guest, legacy', () {
      final admin = LoginResult.parse(Uint8List.fromList([pushLoginSuccess, 1, 1, 2, 3, 4, 5, 6, 0, 0, 0, 0, 3, 1]));
      expect([admin.admin, admin.roleName], [true, 'admin']);
      final guest = LoginResult.parse(Uint8List.fromList([pushLoginSuccess, 0, 1, 2, 3, 4, 5, 6, 0, 0, 0, 0, 0, 1]));
      expect([guest.admin, guest.roleName], [false, 'guest']);
      final ro = LoginResult.parse(Uint8List.fromList([pushLoginSuccess, 0, 1, 2, 3, 4, 5, 6, 0, 0, 0, 0, 1, 1]));
      expect(ro.roleName, 'read-only');
      expect(LoginResult.parse(Uint8List.fromList([pushLoginSuccess, 0, 1, 2, 3, 4, 5, 6])).roleName, 'guest');
    });

    test('CayenneLPP: battery, chip temperature, humidity, position kept as "included"; unknown type ends it', () {
      final r = parseLpp(Uint8List.fromList([
        1, 116, 0x01, 0x9C, // 4.12 V
        1, 103, 0xFF, 0x38, // -20.0 C
        2, 104, 0x5F, // 47.5 %
        3, 136, 1, 2, 3, 4, 5, 6, 7, 8, 9, // GPS
        4, 250, 1, 2, // unknown
      ]));
      // the reply's zero padding isn't a reading
      expect(parseLpp(Uint8List.fromList([1, 116, 0x01, 0x9C, 0, 0, 0, 0, 0])).length, 1);
      expect([for (final x in r) '${x.label}=${x.value}'],
          ['Battery=4.12 V', 'Temperature (chip)=-20.0 °C', 'Humidity=47.5 %', 'Position=included']);
    });

    test('neighbours: total, entries with prefix, seconds ago, SNR', () {
      final d = ByteData(4 + 2 * 11);
      d.setUint16(0, 5, Endian.little);
      d.setUint16(2, 2, Endian.little);
      final b = d.buffer.asUint8List();
      b.setRange(4, 10, [0xAA, 1, 2, 3, 4, 5]);
      d.setUint32(10, 120, Endian.little);
      d.setInt8(14, 22);
      b.setRange(15, 21, [0xBB, 1, 2, 3, 4, 5]);
      d.setUint32(21, 3600, Endian.little);
      d.setInt8(25, -10);
      final p = NeighbourPage.parse(b, 6)!;
      expect(p.total, 5);
      expect([for (final n in p.list) '${n.prefixHex} ${n.heardSecsAgo} ${n.snr}'],
          ['aa0102030405 120 5.5', 'bb0102030405 3600 -2.5']);
    });
  });

  group('controller', () {
    final node = Contact(key(0x61), 'Hilltop', type: contactRepeater);
    final other = Contact(key(0x62), 'Elsewhere', type: contactRepeater);

    test('login: success after a push from another node is ignored; then status, telemetry, neighbours', () async {
      final board = FakeNodeBoard();
      final r = RemoteController(board, margin: const Duration(milliseconds: 200), slowNode: Duration.zero);
      board.onLogin = (k) {
        board.injectFrame(push(pushLoginSuccess, other.publicKey, [0, 0, 0, 0, 0, 1])); // not ours
        board.injectFrame(Uint8List.fromList([pushLoginSuccess, 1, ...node.publicKey.take(6), 0, 0, 0, 0, 3, 1]));
      };
      final res = await r.login(node, 'secret');
      expect(res.admin, true);
      expect(r.loggedIn.keys, [node.keyHex]);

      board.onBinary = (k, data) {
        expect(data[0], 1); // status, as a binary request
        final t = ByteData(4)..setUint32(0, board.tag, Endian.little);
        board.injectFrame(push(pushStatusResponse, node.publicKey, repeaterStats())); // (the old reply: ignored)
        board.injectFrame(Uint8List.fromList([pushBinaryResponse, 0, ...t.buffer.asUint8List(), ...repeaterStats(), 0, 0, 0, 0]));
      };
      expect((await r.status(node)).battMv, 4012);

      board.onTelemetry = (k) => board.injectFrame(push(pushTelemetryResponse, node.publicKey, [1, 116, 0x01, 0x9C]));
      expect((await r.telemetry(node)).single.value, '4.12 V');

      board.onBinary = (k, data) {
        expect(data.sublist(0, 7), [6, 0, 11, 0, 0, 2, 6]);
        final d = ByteData(4)
          ..setUint16(0, 0, Endian.little)
          ..setUint16(2, 0, Endian.little);
        // wrong tag first, then the right one
        board.injectFrame(Uint8List.fromList([pushBinaryResponse, 0, 9, 9, 9, 9, ...d.buffer.asUint8List()]));
        final t = ByteData(4)..setUint32(0, board.tag, Endian.little);
        board.injectFrame(Uint8List.fromList([pushBinaryResponse, 0, ...t.buffer.asUint8List(), ...d.buffer.asUint8List()]));
      };
      expect((await r.neighbours(node)).total, 0);

      await r.logout(node);
      expect(r.loggedIn, isEmpty);
      expect(board.log, ['login secret', 'binary 1 offset 0', 'telemetry', 'binary 6 offset 0', 'logout']);
      r.dispose();
    });

    test('wrong password, and no answer (timeout from SENT\'s estimate)', () async {
      final board = FakeNodeBoard();
      final r = RemoteController(board, margin: const Duration(milliseconds: 100), slowNode: Duration.zero);
      // older nodes: LOGIN_FAIL
      board.onLogin = (k) => board.injectFrame(push(pushLoginFail, node.publicKey, []));
      await expectLater(r.login(node, 'nope'), throwsA(isA<RemoteException>().having((e) => e.message, 'msg', 'Wrong password')));
      // 1.19: a wrong password gets no answer: the wait ends, the text says so
      board.onLogin = null;
      final t0 = DateTime.now();
      board.onLogin = (k) => board.injectFrame(push(pushStatusResponse, other.publicKey, [1, 2])); // something else
      await expectLater(
          r.login(node, 'x'),
          throwsA(isA<RemoteException>().having((e) => e.message, 'msg',
              allOf(contains('password may be wrong'), contains('The board sent: 0x87 10 B, not ours')))));
      expect(DateTime.now().difference(t0).inMilliseconds, greaterThanOrEqualTo(140));
      expect(r.loggedIn, isEmpty);
      r.dispose();
    });

    test('one at a time: a second request waits for the first', () async {
      final board = FakeNodeBoard();
      final r = RemoteController(board, margin: const Duration(milliseconds: 300), slowNode: Duration.zero);
      board.onBinary = (k, d) => Timer(const Duration(milliseconds: 30), () {
            final t = ByteData(4)..setUint32(0, board.tag, Endian.little);
            board.injectFrame(Uint8List.fromList([pushBinaryResponse, 0, ...t.buffer.asUint8List(), ...repeaterStats()]));
          });
      board.onTelemetry = (k) => board.injectFrame(push(pushTelemetryResponse, node.publicKey, [1, 116, 0x01, 0x9C]));
      final a = r.status(node), b = r.telemetry(node);
      await Future<void>.delayed(const Duration(milliseconds: 5));
      expect(board.log, ['binary 1 offset 0']); // telemetry not sent yet
      await a;
      await b;
      expect(board.log, ['binary 1 offset 0', 'telemetry']);
      r.dispose();
    });

    test('commands: sent as txt_type 1, the reply (from the chats) lands on the line', () async {
      final board = FakeNodeBoard();
      final r = RemoteController(board, margin: const Duration(milliseconds: 200), slowNode: Duration.zero);
      // sent as typed; the reply (from that node only) lands on the line
      board.onText = (prefix, text) {
        r.cliReply(other.publicKey.sublist(0, 6), 'not this node');
        r.cliReply(prefix, 'v1317.1');
      };
      await r.command(node, 'ver');
      final line = r.console[node.keyHex]!.single;
      expect([line.command, line.reply, line.failed], ['ver', 'v1317.1', false]);
      expect(board.log, ['text 1 ver']);
      board.onText = (prefix, text) => r.cliReply(prefix, '07|OK'); // a reflected tag is cut off
      await r.command(node, 'get af');
      expect(r.console[node.keyHex]!.last.reply, 'OK');
      board.onText = null;
      await r.command(node, 'clock');
      expect(r.console[node.keyHex]!.last.failed, true);
      r.dispose();
    });
  });
}
