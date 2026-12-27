// A board over Wi-Fi (wifi_remote.dart, wifi_files.dart): the exchange and the frames against
// vectors made with Python's cryptography (what tdeck/wremote.py uses), and whole jobs against a
// small board written here from src/tdeck/TDeckNetRemote.cpp, on this computer only.

import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';

import 'package:cryptography/cryptography.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:vesper/wifi_files.dart';
import 'package:vesper/wifi_remote.dart';

List<int> unhex(String h) => [for (var i = 0; i < h.length; i += 2) int.parse(h.substring(i, i + 2), radix: 16)];
String hex(List<int> b) => b.map((v) => v.toRadixString(16).padLeft(2, '0')).join();

const goodKey = 'ABCD-EFGH-JKMN';

// (as tests/host/test_board_info.cpp has it)
const tdeckInfo = 'INFO 1\nid=tdeck\nname=T-Deck\nkind=companion\nbuild=pm\nver=1.6.0-beta.1\nslot=6553600\nchip=esp32s3';
// a board nobody has made yet: nothing in the app knows it
const futureInfo = 'INFO 1\nid=pocketmesh\nname=PocketMesh 2\nkind=companion\nbuild=std\nver=2.0.0\nslot=1000000\nchip=nrf54\ncolour=red';

// The board's end: one connection at a time, as the firmware
class FakeBoard {
  final Map<String, List<int>> files, card;
  final ServerSocket server;
  final commands = <String>[];
  String greeting = 'OK Vesper T-Deck', info = tdeckInfo; // ('ERR unknown': firmware from before "info")
  bool oldLs = false; // firmware from before "ls data"
  bool bare = false; // no logs and no card slot: it doesn't know those commands
  int wrongKeys = 0;
  List<int>? image; // the last whole update
  int dropAfter = 0; // an update: the link goes after this many bytes
  bool shortFiles = false, silentEnd = false, shortCard = false, dropCard = false;
  String? missing; // "ls" has it, "cat" can't open it
  int missingTimes = 99;

  FakeBoard._(this.server, this.files, this.card) {
    server.listen((s) => _serve(s).catchError((_) {}));
  }
  static Future<FakeBoard> start({Map<String, List<int>> files = const {}, Map<String, List<int>> card = const {}}) async =>
      FakeBoard._(await ServerSocket.bind(InternetAddress.loopbackIPv4, 0), files, card);
  Future<void> stop() => server.close();

  Future<WifiRemote> connect({String key = goodKey}) => WifiRemote.connect('127.0.0.1', key,
      allowLoopback: true,
      port: server.port,
      limits: const WifiRemoteTimeouts(hello: Duration(seconds: 3), answer: Duration(seconds: 3), finish: Duration(seconds: 3)));

  Future<void> _serve(Socket s) async {
    s.done.then((_) {}, onError: (_) {});
    final x = X25519(), k = ascii.encode(cleanKey(goodKey));
    final mine = await x.newKeyPair(), sp = (await mine.extractPublicKey()).bytes;
    final sn = List.generate(16, (i) => i * 3);
    s.add([...ascii.encode('VSPR2'), ...sn, ...sp]);
    final aead = Chacha20.poly1305Aead();
    late SecretKey sess;
    var tx = 0, rx = 0, authed = false, left = 0;
    List<int> want = const [];
    final img = <int>[], buf = <int>[];

    Future<void> send(List<int> d) async {
      final b = await aead.encrypt(d, secretKey: sess, nonce: WifiSeal.nonce(1, tx++));
      final n = d.length + 16;
      s.add([n & 0xFF, n >> 8, ...b.cipherText, ...b.mac.bytes]);
    }

    Future<void> text(String t) => send(utf8.encode(t));
    Future<void> file(String head, List<int>? d) async {
      await text('$head ${d?.length ?? -1}');
      final give = d == null ? const <int>[] : shortFiles ? d.sublist(0, d.length ~/ 2) : d;
      for (var at = 0; at < give.length; at += 4096) {
        await send(give.sublist(at, at + 4096 < give.length ? at + 4096 : give.length));
      }
      await text('END');
    }

    await for (final chunk in s) {
      buf.addAll(chunk);
      while (true) {
        if (!authed) {
          if (buf.length < 80) break;
          final cn = buf.sublist(0, 16), cp = buf.sublist(16, 48), mac = buf.sublist(48, 80);
          buf.removeRange(0, 80);
          if (hex(mac) != hex(await WifiHandshake.authMac(k, sn, cn, sp, cp))) {
            wrongKeys++;
            s.destroy();
            return;
          }
          final shared = await x.sharedSecretKey(
              keyPair: mine, remotePublicKey: SimplePublicKey(cp, type: KeyPairType.x25519));
          sess = SecretKey(await WifiHandshake.sessionKey(k, sn, cn, await shared.extractBytes()));
          authed = true;
          await text(greeting);
          continue;
        }
        if (buf.length < 2 || buf.length < 2 + (buf[0] | buf[1] << 8)) break;
        final n = buf[0] | buf[1] << 8;
        final ct = buf.sublist(2, 2 + n);
        buf.removeRange(0, 2 + n);
        final d = await aead.decrypt(SecretBox(ct.sublist(0, n - 16), nonce: WifiSeal.nonce(0, rx++), mac: Mac(ct.sublist(n - 16))),
            secretKey: sess);
        if (left > 0) {
          img.addAll(d);
          left -= d.length;
          if (dropAfter > 0 && img.length >= dropAfter) {
            s.destroy();
            return;
          }
          if (left > 0) continue;
          if (hex((await Sha256().hash(img)).bytes) != hex(want)) {
            await text('ERR checksum');
            continue;
          }
          image = img;
          if (!silentEnd) await text('OK restarting');
          await s.flush();
          s.destroy();
          return;
        }
        final c = utf8.decode(d);
        if (c == 'info') {
          await text(info);
          continue;
        }
        commands.add(c);
        if (bare && (c.startsWith('sd') || c.startsWith('cat /sf32_'))) {
          await text('ERR unknown');
        } else if (c == 'ls data' && oldLs) {
          await text('ERR unknown');
        } else if (c == 'ls' || c == 'ls data') {
          for (final f in files.entries) {
            if (c == 'ls data' && f.key.startsWith('/bl/')) continue;
            await text('${f.key} ${f.value.length}');
          }
          await text('END');
        } else if (c.startsWith('cat ')) {
          final p = c.substring(4);
          if (p == missing && missingTimes-- > 0) {
            await file('CAT', null);
            continue;
          }
          p.startsWith('/identity') || p == '/sf32_wifi' ? await text('ERR refused') : await file('CAT', files[p]);
        } else if (c.startsWith('sdls ')) {
          for (final f in card.entries) {
            await text('${f.key.split('/').last} ${f.value.length}');
          }
          await text('END');
        } else if (c.startsWith('sdcat ')) {
          if (dropCard) {
            s.destroy();
            return;
          }
          final was = shortFiles;
          shortFiles = shortCard;
          await file('SDCAT', card[c.substring(6)]);
          shortFiles = was;
        } else if (c.startsWith('ota ')) {
          left = int.parse(c.split(' ')[1]);
          want = unhex(c.split(' ')[2]);
          await text('OK send');
        } else if (c == 'bye') {
          await text('OK');
        } else {
          await text('ERR unknown');
        }
      }
    }
  }
}

Matcher fails(WifiRemoteError kind) => throwsA(isA<WifiRemoteException>().having((e) => e.kind, 'kind', kind));

void main() {
  group('the protocol, against Python\'s', () {
    final k = ascii.encode('ABCDEFGHJKMN');
    final sn = List.generate(16, (i) => i), cn = List.generate(16, (i) => 200 + i);
    final sp = unhex('5714769d116bf76436ae74bc793d2c30ad1903c59ac5273805c7e2698b410c36');
    const sess = 'b9f9cf5bbbb6568dc5060f47d411ab1322acdc38385ac204b82584e1bf954597';

    test('the key exchange', () async {
      final x = X25519();
      final mine = await x.newKeyPairFromSeed(List.generate(32, (i) => 1 + i));
      final cp = (await mine.extractPublicKey()).bytes;
      expect(hex(cp), '07a37cbc142093c8b755dc1b10e86cb426374ad16aa853ed0bdfc0b2b86d1c7c');
      final shared = await (await x.sharedSecretKey(
              keyPair: mine, remotePublicKey: SimplePublicKey(sp, type: KeyPairType.x25519)))
          .extractBytes();
      expect(hex(shared), 'c9ea6a3f79a000b60b076d4afc990b272f3f0b5aaa3f0b8713c209273e363863');
      expect(hex(await WifiHandshake.authMac(k, sn, cn, sp, cp)),
          '00eb7f9cda0001c2b849812a0bd1e924023e18cf3add878e5cc54db471bcf0b2');
      expect(hex(await WifiHandshake.sessionKey(k, sn, cn, shared)), sess);
    });

    test('frames each way, counted', () async {
      final s = WifiSeal(unhex(sess));
      expect(hex(await s.seal(utf8.encode('ls'))), '1200707f52e7d89a194842db024b1497a098d721');
      expect(hex(await s.seal(utf8.encode('cat /sf32_log'))), '1d00398b019807540e5705969d44971904e9e167c720e8210f52c28575c281');
      Uint8List body(String h) => Uint8List.fromList(unhex(h).sublist(2)); // (without the length)
      expect(utf8.decode(await s.open(body('2000ae2aed56386cd3fd7acb30aae39bea91f891412de0466c78d106542f5b2d2536'))),
          'OK Vesper T-Deck');
      expect(utf8.decode(await s.open(body('1300bbc8aee3db3368159e8cf14d3a94d367041d76'))), 'END');
      // the same frame again (its number is used up): refused
      await expectLater(s.open(body('1300bbc8aee3db3368159e8cf14d3a94d367041d76')), throwsA(isA<SecretBoxAuthenticationError>()));
      expect(() => s.seal(Uint8List(4097)), throwsArgumentError);
    });
  });

  test('addresses: private ones only', () {
    expect(cleanAddress(' 192.168.43.77 '), '192.168.43.77');
    expect(cleanAddress('10,0,0,7'), '10.0.0.7'); // (a keyboard with a comma for the point)
    expect(cleanAddress('172.20.10.2'), '172.20.10.2');
    for (final a in ['', '8.8.8.8', '172.32.0.1', '100.64.0.1', '127.0.0.1', '192.168.1', '192.168.1.256', 'tdeck.local', '192.168.1.1:80']) {
      expect(cleanAddress(a), isNull, reason: a);
    }
  });

  test('keys: a slip is caught before it costs a try', () {
    expect(keyProblem('ABCD-EFGH-JKMN'), isNull);
    expect(keyProblem('abcd efgh jkmn'), isNull);
    expect(cleanKey(' abcd-efgh-jkmn '), 'ABCDEFGHJKMN');
    expect(keyProblem(''), contains('Type the Key'));
    expect(keyProblem('ABCD-EFGH-JKM0'), contains('never has'));
    expect(keyProblem('ABCD-EFGH-JK'), contains('12 characters'));
    expect(keyProblem('ABCD-EFGH-JKM!'), contains('letters and digits'));
  });

  group('jobs', () {
    late FakeBoard t;
    final files = {
      '/sf32_log': utf8.encode('0|Started\x1f3,3900,-1,-1,30,1,1,80\n'
          '1798300000|Froze: whole chip (RTC watchdog)\x1f4,3870,-1,-1,34,1,1,80,at: sd; t=1798299990 sl=1\n'
          '1798300100|Time zone from Wi-Fi\x1f90000,0,-1,-1,34,1,1,80,America/Chicago: GMT-6, DST US\n'),
      '/sf32_froze': utf8.encode('Froze: whole chip, at: sd; t=1798299990 sl=1\nlast 24 things\n-1.2 sleep on\n'),
      '/empty': <int>[],
      '/endlike': [...List.filled(4096, 1), ...utf8.encode('END')],
      '/big': List.generate(300000, (i) => i * 7 & 0xFF),
      '/channels2': utf8.encode('SECRET'),
      '/bl/0313801F25D554B2': [1, 2, 3],
      '/vm/a b': [1, 2, 3],
      '/sf32_wifi': utf8.encode('PASSWORD'),
      '/identity/_main.id': utf8.encode('PRIVATE'),
    };
    final card = {'/vesper/events.log': utf8.encode('2026-12-26 10:00:00 | Remote access: connected (192.168.43.77) | \n')};
    setUp(() async => t = await FakeBoard.start(files: files, card: card));
    tearDown(() => t.stop());

    test('files: big, empty, one ending in "END", none, refused, cut short', () async {
      final r = await t.connect();
      for (final f in ['/big', '/empty', '/endlike', '/vm/a b']) {
        expect((await r.file('cat $f')).data, files[f], reason: f);
      }
      final none = await r.file('cat /nope');
      expect([none.data, none.refused], [null, null]);
      expect((await r.file('cat /sf32_wifi')).refused, 'ERR refused');
      t.shortFiles = true;
      await expectLater(r.file('cat /big'), fails(WifiRemoteError.badData));
      await r.close(polite: false);
    });

    test('a wrong key: said so, and tried once', () async {
      await expectLater(t.connect(key: 'ZZZZ-ZZZZ-ZZZZ'), fails(WifiRemoteError.login));
      expect(t.wrongKeys, 1);
      await expectLater(t.connect(key: 'ZZZZ-ZZZZ-ZZZ0'), fails(WifiRemoteError.login)); // (never sent)
      expect(t.wrongKeys, 1);
    });

    test('nothing there, not a Vesper board, one that says nothing', () async {
      final port = t.server.port;
      await t.stop();
      await expectLater(WifiRemote.connect('127.0.0.1', goodKey, allowLoopback: true, port: port), fails(WifiRemoteError.unreachable));
      await expectLater(WifiRemote.connect('127.0.0.1', goodKey), fails(WifiRemoteError.unreachable)); // (not a private address)
      final other = await ServerSocket.bind(InternetAddress.loopbackIPv4, 0);
      var speak = true;
      other.listen((s) {
        if (speak) s.add(utf8.encode('HTTP/1.1 400 Bad Request\r\n\r\n'));
      });
      Future<WifiRemote> go() => WifiRemote.connect('127.0.0.1', goodKey,
          allowLoopback: true, port: other.port, limits: const WifiRemoteTimeouts(hello: Duration(milliseconds: 300)));
      await expectLater(go(), fails(WifiRemoteError.notVesper));
      speak = false;
      await expectLater(go(), fails(WifiRemoteError.noHello));
      await other.close();
    });

    test('what the board is: told, worked out, or not known', () async {
      var r = await t.connect();
      expect([r.board.id, r.board.name, r.board.kind, r.board.build, r.board.version, r.board.slot, r.board.chip],
          ['tdeck', 'T-Deck', 'companion', 'pm', '1.6.0-beta.1', 6553600, 'esp32s3']);
      await r.close();
      t.info = futureInfo;
      t.greeting = 'OK Vesper PocketMesh 2';
      r = await t.connect();
      expect([r.board.id, r.board.name, r.board.build, r.board.slot], ['pocketmesh', 'PocketMesh 2', 'std', 1000000]);
      await r.close();
      t.info = 'ERR unknown';
      r = await t.connect();
      expect([r.board.id, r.board.slot], [null, 0]);
      await r.close();
      t.greeting = 'OK Vesper T-Deck';
      r = await t.connect();
      expect(r.board, same(WifiBoard.oldTDeck));
      await r.close();
    });

    test('what a board says ends up in file names: only plain names taken', () {
      final b = WifiBoard.parse('INFO 1\nid=../../x\nname=<b>\nbuild=\nslot=lots\nver=1.0.0');
      expect([b.id, b.name, b.build, b.slot, b.version, b.folder], [null, 'board', null, 0, '1.0.0', 'board']);
      expect(WifiBoard.parse('INFO 1').id, isNull);
    });

    test('a board without logs or a card slot: read, and backed up in a folder of its own', () async {
      final root = await Directory.systemTemp.createTemp('vesper-test');
      addTearDown(() => root.delete(recursive: true));
      // the T-Deck's, as app 1.1.0 left them: found again
      await Directory('${root.path}/tdeck_logs').create();
      await File('${root.path}/tdeck_logs/tdeck-logs-2026-12-26_100000.txt').writeAsString('old');
      await moveOldFolders(root);
      expect((await newestKeptLogs(root))!.path, '${root.path}/wifi_logs/tdeck/tdeck-logs-2026-12-26_100000.txt');
      await t.stop();
      t = await FakeBoard.start(files: {'/contacts3': [1, 2, 3]});
      t.info = futureInfo;
      t.bare = true;
      final r = await t.connect();
      final logs = await BoardLogs.read(r);
      expect([logs.log, logs.freeze, logs.cardProblem, logs.hasCard], [null, null, null, false]);
      expect(logs.report(), startsWith('PocketMesh 2 logs'));
      await logs.keep(logsFolder(root, logs.board));
      expect((await newestKeptLogs(root))!.path, startsWith('${root.path}/wifi_logs/pocketmesh/pocketmesh-logs-'));
      final b = await BoardBackup.make(r, backupsFolder(root, r.board));
      expect(b.dir.path, startsWith('${root.path}/wifi_backups/pocketmesh/'));
      expect(b.saved, 1);
      expect(await File('${root.path}/wifi_logs/tdeck/tdeck-logs-2026-12-26_100000.txt').exists(), isTrue);
      await r.close();
    });

    test('the logs: read, readable, and only the logs', () async {
      final r = await t.connect();
      final logs = await BoardLogs.read(r);
      await r.close();
      expect(t.commands, ['cat /sf32_froze', 'cat /sf32_log', 'cat /sf32_batt', 'sdls /vesper', 'sdcat /vesper/events.log', 'bye']);
      final e = logs.events; // (the newest first)
      expect(e.length, 3);
      expect(e[1].text, 'Froze: whole chip (RTC watchdog)');
      expect(e[1].more, 'at: sd; t=1798299990 sl=1');
      expect(e[1].stateText, 'up 4 s · 3.87 V · 34 °C');
      expect(e[0].stateText, 'up 1 d 1 h · 34 °C');
      expect(e[2].when, isNull);
      expect(logs.freeze, contains('t=1798299990 (${logTime(DateTime.fromMillisecondsSinceEpoch(1798299990000))})'));
      expect(logs.battery, isNull); // (no such file: normal)
      final all = logs.report();
      expect(all, contains('-1.2 sleep on'));
      expect(all, contains('connected ((address))'));
      for (final secret in ['192.168', 'Chicago', 'SECRET', 'PASSWORD', 'PRIVATE', 'ABCD']) {
        expect(all, isNot(contains(secret)));
      }
    });

    test('a failing microSD card doesn\'t cost the freeze note', () async {
      for (final drop in [false, true]) {
        t.shortCard = !drop;
        t.dropCard = drop;
        final r = await t.connect();
        BoardLogs? first;
        final logs = await BoardLogs.read(r, flash: (l) async => first = l);
        expect(first!.freeze, contains('sleep on')); // (had before the card was tried)
        expect(logs.freeze, contains('sleep on'));
        expect(logs.cardProblem, contains(drop ? 'lost' : 'cut short'));
        expect(logs.report(), contains('(couldn\'t be read: ${logs.cardProblem})'));
        await r.close(polite: false);
      }
    });

    test('a backup: a listed file that won\'t open', () async {
      final root = await Directory.systemTemp.createTemp('vesper-test');
      addTearDown(() => root.delete(recursive: true));
      final r = await t.connect();
      t.missing = '/channels2';
      t.missingTimes = 1; // (once: tried again)
      expect((await BoardBackup.make(r, root)).saved, 7);
      t.missingTimes = 99;
      await expectLater(BoardBackup.make(r, root), fails(WifiRemoteError.badData));
      expect(await root.list().length, 1);
      await r.close();
    });

    test('a backup: what it gives, never half of one', () async {
      final root = await Directory.systemTemp.createTemp('vesper-test');
      addTearDown(() => root.delete(recursive: true));
      var r = await t.connect();
      final b = await BoardBackup.make(r, root);
      expect([b.saved, b.refused], [7, 2]);
      expect(await File('${b.dir.path}/vm/a b').readAsBytes(), [1, 2, 3]);
      // not the saved adverts: hundreds of files that come back by themselves
      expect(await Directory('${b.dir.path}/bl').exists(), isFalse);
      expect(t.commands, isNot(contains('ls')));
      final old = await Directory.systemTemp.createTemp('vesper-test');
      addTearDown(() => old.delete(recursive: true));
      t.oldLs = true;
      expect((await BoardBackup.make(r, old)).saved, 7);
      expect(t.commands, contains('ls'));
      expect(t.commands.any((c) => c.startsWith('cat /bl/')), isFalse);
      expect(await File('${b.dir.path}/big').readAsBytes(), files['/big']);
      expect(await File('${b.dir.path}/sf32_wifi').exists(), isFalse);
      t.shortFiles = true;
      await expectLater(BoardBackup.make(r, root), fails(WifiRemoteError.badData));
      expect(await root.list().length, 1); // (the first one only)
      await r.close(polite: false);
    });

    final image = Uint8List.fromList([0xE9, ...List.generate(200000, (i) => i * 13 & 0xFF)]);

    test('an update: sent whole, checked, restarting', () async {
      final r = await t.connect();
      final sent = <int>[];
      var checking = false;
      await r.update(image, (await Sha256().hash(image)).bytes, sent: (n, _) => sent.add(n), checking: () => checking = true);
      expect(t.image, image);
      expect(sent.last, image.length);
      expect(checking, isTrue);
      expect(r.updateOpen, isFalse);
      await r.close();
    });

    test('an update that goes wrong', () async {
      var r = await t.connect();
      await expectLater(r.update(image, List.filled(32, 9)), fails(WifiRemoteError.refused)); // (damaged on the way)
      expect(r.updateOpen, isFalse);
      await r.close();
      t.dropAfter = 50000;
      r = await t.connect();
      final sha = (await Sha256().hash(image)).bytes;
      await expectLater(r.update(image, sha), fails(WifiRemoteError.dropped));
      expect(r.updateOpen, isTrue); // (the board may still be waiting for the rest)
      await r.close();
      expect(t.commands.where((c) => c == 'bye').length, 1); // (none into a half-sent update)
      t.dropAfter = 0;
      r = await t.connect();
      await expectLater(r.update(image, sha, sent: (n, _) => n > 50000 ? r.cancel() : null), fails(WifiRemoteError.cancelled));
      t.silentEnd = true; // all sent, then nothing: it may have worked
      r = await t.connect();
      await expectLater(r.update(image, sha), fails(WifiRemoteError.unsure));
    });
  });

  test('the battery history, as Battery.h keeps it', () {
    final b = Uint8List(12 + 3 * 192);
    final d = ByteData.sublistView(b);
    d.setUint32(0, 0x53464232, Endian.little);
    d.setUint32(4, 1798300000, Endian.little);
    d.setUint16(8, 1, Endian.little); // head: the ring has wrapped
    d.setUint16(10, 3, Endian.little);
    b[12 + 190] = 80;
    b[12 + 192 + 190] = 101; // 3503 mV
    b[12 + 384 + 190] = 30;
    b[12 + 191] = 0xFF;
    b[12] = 0x80 | 55;
    d.setInt8(12 + 384, -128);
    String at(int ago) => logTime(DateTime.fromMillisecondsSinceEpoch((1798300000 - ago) * 1000));
    expect(batteryLines(b), ['${at(1800)},80,0,3503,30', '${at(900)},off or no sample', '${at(0)},55,1,,']);
    expect(batteryLines(Uint8List(588)), isNull);
    expect(batteryLines(Uint8List(3)), isNull);
  });
}
