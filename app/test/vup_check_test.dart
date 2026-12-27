// The checks on a .vup before it goes to a board over Wi-Fi (vup_check.dart): a good one, and each
// thing that can be wrong. Signed here with a key made for the test.

import 'dart:io';
import 'dart:typed_data';

import 'package:cryptography/cryptography.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:vesper/vup_check.dart';
import 'package:vesper/wifi_remote.dart' show WifiBoard;

import 'update_test.dart' show package;

// As tools/vup.py pack makes it
Future<Uint8List> signed(SimpleKeyPair key, {String board = 'tdeck', String kind = 'companion', String variant = 'pm', int first = 0xE9, int size = 5000}) async {
  final b = package(board: board, kind: kind, variant: variant, size: size);
  if (size > 0) b[184] = first;
  b.setRange(80, 112, (await Sha256().hash(b.sublist(184))).bytes);
  b.setRange(112, 120, (await key.extractPublicKey()).bytes);
  b.setRange(120, 184, (await Ed25519().sign(b.sublist(0, 120), keyPair: key)).bytes);
  return b;
}

void main() {
  late SimpleKeyPair key;
  late List<int> pub;
  setUpAll(() async {
    key = await Ed25519().newKeyPair();
    pub = (await key.extractPublicKey()).bytes;
  });

  test('a good one', () async {
    final f = await signed(key);
    final c = await checkUpdate(f, publicKey: pub);
    expect(c.problem, isNull);
    expect([c.package!.version, c.package!.variant, c.package!.size], ['1.6.0', 'pm', 5000]);
    expect(c.sha256, f.sublist(80, 112));
  });

  test('each thing wrong', () async {
    Future<void> bad(Uint8List f, String says, {List<int>? with_}) async {
      final c = await checkUpdate(f, publicKey: with_ ?? pub);
      expect(c.package, isNull);
      expect(c.problem, contains(says));
    }

    await bad(Uint8List(50), 'isn\'t a whole');
    final cut = await signed(key);
    await bad(cut.sublist(0, cut.length - 1), 'isn\'t a whole');
    await bad(await signed(key, size: 0), 'isn\'t a whole');
    final sig = await signed(key)..[150] ^= 1;
    await bad(sig, 'signature doesn\'t match');
    final variant = await signed(key)..[40] = 0x71; // (a signed field changed)
    await bad(variant, 'signature doesn\'t match');
    final image = await signed(key)..[184 + 4000] ^= 1;
    await bad(image, 'damaged');
    // another key's, its id made to look like ours too
    final other = await Ed25519().newKeyPair();
    final forged = await signed(other);
    await bad(forged, 'isn\'t signed with Vesper');
    forged.setRange(112, 120, pub);
    await bad(forged, 'signature doesn\'t match');
    // the app's own key is the default: a test key's package isn't genuine
    expect((await checkUpdate(await signed(key))).problem, contains('isn\'t signed with Vesper'));
  });

  test('for this board? any board, by what it says', () async {
    Future<String?> why(WifiBoard b, {String board = 'tdeck', String kind = 'companion', int first = 0xE9, int size = 5000}) async =>
        whyNotFor((await checkUpdate(await signed(key, board: board, kind: kind, first: first, size: size), publicKey: pub)).package!, b);
    const tdeck = WifiBoard(id: 'tdeck', name: 'T-Deck', kind: 'companion', build: 'arduino', chip: 'esp32s3', slot: 5000);
    const other = WifiBoard(id: 'pocketmesh', name: 'PocketMesh 2', kind: 'companion', build: 'std', chip: 'nrf54', slot: 9000);
    expect(await why(tdeck), isNull); // (another build of it: allowed, the screen says so)
    expect(await why(WifiBoard.oldTDeck), isNull);
    expect(await why(other, board: 'pocketmesh', first: 0x7F, size: 9000), isNull);
    expect(await why(other), allOf(contains('another board'), contains('PocketMesh 2')));
    expect(await why(tdeck, board: 'pocketmesh'), contains('another board'));
    expect(await why(WifiBoard.oldTDeck, board: 'pocketmesh'), contains('another board'));
    expect(await why(tdeck, kind: 'repeater'), contains('another kind'));
    expect(await why(tdeck, size: 5001), contains('too big'));
    expect(await why(tdeck, first: 0x7F), contains('isn\'t firmware for the T-Deck'));
    expect(await why(WifiBoard.unknown), contains('doesn\'t say what it is'));
    expect(await why(const WifiBoard(id: 'tdeck', name: 'T-Deck', kind: 'companion')), contains('doesn\'t take updates'));
  });

  test('the app\'s key is the firmware\'s', () {
    final h = File('../src/vesper/UpdateKey.h');
    if (!h.existsSync()) return markTestSkipped('no firmware source beside the app');
    final t = h.readAsStringSync();
    final bytes = RegExp(r'0x([0-9a-f]{2})').allMatches(t.substring(t.indexOf('{0x'))).map((m) => int.parse(m[1]!, radix: 16));
    expect(vesperUpdateKey, bytes.toList());
  });
}
