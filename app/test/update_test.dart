// Firmware updates (update.dart): a package read as tools/vup.py writes it, checked against the
// board's "vesper info", versions compared, and the latest release's file for a board's build found.

import 'dart:convert';
import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:vesper/update.dart';
import 'package:vesper/vesper.dart';

Uint8List package({String board = 'tdeck', String kind = 'companion', String variant = 'pm', String version = '1.6.0',
    int size = 300, int? sizeField, int magic = 0x31505556, int format = 1}) {
  final b = Uint8List(184 + size);
  final d = ByteData.sublistView(b);
  d.setUint32(0, magic, Endian.little);
  d.setUint16(4, 184, Endian.little);
  d.setUint16(6, format, Endian.little);
  void name(int o, String s) => b.setRange(o, o + utf8.encode(s).length, utf8.encode(s));
  name(8, board);
  name(24, kind);
  name(40, variant);
  name(56, version);
  d.setUint32(72, sizeField ?? size, Endian.little);
  for (var i = 0; i < size; i++) {
    b[184 + i] = i & 0xFF;
  }
  return b;
}

void main() {
  final tdeck = VesperInfo(1, '1.5.0', 'T-Deck', 90, ota: 'pm');

  test('a package read', () {
    final p = UpdatePackage.parse(package())!;
    expect([p.board, p.kind, p.variant, p.version, p.size], ['tdeck', 'companion', 'pm', '1.6.0', 300]);
    expect(p.header.length, 184);
    expect(p.image.length, 300);
    expect(p.image[257], 1);
    expect(p.mismatch(tdeck), isNull);
    // 16 bytes used whole (no 0 after)
    expect(UpdatePackage.parse(package(version: '1.6.0-abcdefghij'))!.version, '1.6.0-abcdefghij');
  });

  test('not a package, or not whole', () {
    expect(UpdatePackage.parse(Uint8List(100)), isNull);
    expect(UpdatePackage.parse(package(magic: 0x31505557)), isNull);
    expect(UpdatePackage.parse(package(format: 2)), isNull);
    expect(UpdatePackage.parse(package(sizeField: 301)), isNull); // (cut short)
    expect(UpdatePackage.parse(package(sizeField: 299)), isNull); // (more after it)
    expect(UpdatePackage.parse(Uint8List.fromList(package().sublist(0, 183))), isNull);
  });

  test('for this board?', () {
    expect(UpdatePackage.parse(package(board: 'sf32'))!.mismatch(tdeck), contains('another board'));
    expect(UpdatePackage.parse(package(kind: 'repeater'))!.mismatch(tdeck), contains('another kind'));
    expect(UpdatePackage.parse(package(variant: 'arduino'))!.mismatch(tdeck), contains('another build'));
    // a board that doesn't say ota= (older firmware, or not one that takes updates)
    expect(UpdatePackage.parse(package())!.mismatch(VesperInfo(1, '1.5.0', 'T-Deck', 90)), contains('another build'));
    expect(UpdatePackage.parse(package())!.mismatch(VesperInfo(1, '1.5.0', 'T-Display-SF32', 90, ota: 'pm')),
        contains('another board'));
  });

  test('versions', () {
    expect(compareVersions('1.6.0', '1.5.0'), 1);
    expect(compareVersions('1.5.0', '1.6.0'), -1);
    expect(compareVersions('1.5.10', '1.5.9'), 1);
    expect(compareVersions('1.6', '1.6.0'), 0);
    // a beta: before its release (it's offered the release), after the version before
    expect(compareVersions('1.6.0-beta.1', '1.6.0'), -1);
    expect(compareVersions('1.6.0', '1.6.0-beta.1'), 1);
    expect(compareVersions('1.6.0-beta.1', '1.5.0'), 1);
    expect(compareVersions('1.6.0-beta.1', '1.6.0-beta.1'), 0);
    expect(compareVersions('1.6.0-beta.10', '1.6.0-beta.2'), 1);
    expect(compareVersions('1.6.0-beta', '1.6.0-beta.1'), -1);
    expect(compareVersions('1.6.0-rc.1', '1.6.0-beta.2'), 1);
    expect(compareVersions('2.0.0', '1.99.99'), 1);
    expect(compareVersions('?', '1.0.0'), -1);
  });

  test('the board names', () {
    expect(updateBoardId(tdeck), 'tdeck'); // (firmware from before id=)
    expect(updateBoardId(VesperInfo(1, '1.5.0', 'T-Display-SF32', 90)), isNull); // (not yet: it needs a USB update first)
    final future = VesperInfo(1, '2.0.0', 'PocketMesh 2', 90, ota: 'std', id: 'pocketmesh');
    expect(updateBoardId(future), 'pocketmesh');
    expect(UpdatePackage.parse(package(board: 'pocketmesh', variant: 'std'))!.mismatch(future), isNull);
    expect(UpdatePackage.parse(package())!.mismatch(future), contains('another board'));
  });

  test('the latest release: this build\'s file', () {
    final body = jsonEncode({
      'tag_name': 'v1.6.0',
      'assets': [
        {'name': 'tdeck.zip', 'browser_download_url': 'https://x/tdeck.zip', 'size': 9},
        {'name': 'vesper-tdeck-companion-arduino-1.6.0.vup', 'browser_download_url': 'https://x/a.vup', 'size': 2},
        {'name': 'vesper-tdeck-companion-pm-1.6.0.vup', 'browser_download_url': 'https://x/pm.vup', 'size': 3},
      ],
    });
    final pm = releaseFromJson(body, 'tdeck', 'pm')!;
    expect([pm.version, pm.url, pm.size], ['1.6.0', 'https://x/pm.vup', 3]);
    expect(releaseFromJson(body, 'tdeck', 'arduino')!.url, 'https://x/a.vup');
    expect(releaseFromJson(body, 'sf32', 'pm'), isNull);
    // another version's file in it: not this release's
    final old = jsonEncode({
      'tag_name': 'v1.6.0',
      'assets': [
        {'name': 'vesper-tdeck-companion-pm-1.5.0.vup', 'browser_download_url': 'https://x/o.vup', 'size': 1},
      ],
    });
    expect(releaseFromJson(old, 'tdeck', 'pm'), isNull);
    expect(releaseFromJson('{"message": "Not Found"}', 'tdeck', 'pm'), isNull);
    expect(releaseFromJson('[]', 'tdeck', 'pm'), isNull);
  });

  test('the board\'s refusals named', () {
    for (final r in [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 100, 101]) {
      expect(updateResultText(r), isNot(startsWith('error')));
    }
    expect(updateResultText(42), 'error 42');
  });

  test('info: ota= read, older boards without it', () {
    // (vesper_test.dart covers info() itself; the field here)
    expect(VesperInfo(1, '1.5.0', 'T-Deck', 90).ota, isNull);
  });
}
