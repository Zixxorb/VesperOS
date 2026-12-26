// Is a .vup safe to send to a T-Deck over Wi-Fi? Over Bluetooth the board checks the package
// itself; over Wi-Fi it gets the bare image and only checks its hash, so the app has to check
// what the board's updateCheckHeader does (src/vesper/UpdatePackage.cpp): what it's for, Vesper's
// signature, and the image against the signed hash. All before anything is sent.

import 'dart:typed_data';

import 'package:cryptography/cryptography.dart';

import 'update.dart';

// Vesper's release key, the public half (src/vesper/UpdateKey.h: the same bytes, tested)
const vesperUpdateKey = [
  0xd7, 0xfd, 0x9c, 0x9c, 0xb3, 0x12, 0x9f, 0xee, 0x71, 0xb0, 0x8e, 0xa4, 0xce, 0x86, 0xa7, 0x38, //
  0x82, 0x48, 0x0b, 0xc5, 0x5b, 0xf6, 0x38, 0x4c, 0xc3, 0x35, 0xa5, 0x20, 0x68, 0xba, 0xfe, 0x31,
];

const tdeckSlotSize = 0x640000; // (its program slot: tools/vup.py)
const _signedLen = 120;

class CheckedUpdate {
  final UpdatePackage? package; // null: don't send it, [problem] says why
  final List<int> sha256;
  final String? problem;
  const CheckedUpdate._(this.package, this.sha256, this.problem);
  const CheckedUpdate.bad(String why) : this._(null, const [], why);
}

Future<CheckedUpdate> checkTDeckUpdate(Uint8List file, {List<int> publicKey = vesperUpdateKey}) async {
  final p = UpdatePackage.parse(file);
  if (p == null) return const CheckedUpdate.bad('That isn\'t a whole Vesper update file (.vup).');
  if (p.board != 'tdeck') return const CheckedUpdate.bad('This update is for another board, not the T-Deck.');
  if (p.kind != 'companion') return const CheckedUpdate.bad('This update is for another kind of firmware.');
  if (p.size == 0 || p.size > tdeckSlotSize) return const CheckedUpdate.bad('This update is the wrong size for a T-Deck.');
  bool same(List<int> a, List<int> b) {
    if (a.length != b.length) return false;
    for (var i = 0; i < a.length; i++) {
      if (a[i] != b[i]) return false;
    }
    return true;
  }

  final h = p.header;
  if (!same(h.sublist(112, 120), publicKey.sublist(0, 8))) {
    return const CheckedUpdate.bad('This update isn\'t signed with Vesper\'s release key.');
  }
  final genuine = await Ed25519().verify(h.sublist(0, _signedLen),
      signature: Signature(h.sublist(_signedLen, 184), publicKey: SimplePublicKey(publicKey, type: KeyPairType.ed25519)));
  if (!genuine) return const CheckedUpdate.bad('This update\'s signature doesn\'t match: it isn\'t a genuine Vesper update.');
  final sha = (await Sha256().hash(p.image)).bytes;
  if (!same(sha, h.sublist(80, 112))) {
    return const CheckedUpdate.bad('This update file is damaged. Get it again.');
  }
  if (p.image[0] != 0xE9) return const CheckedUpdate.bad('What\'s in this update isn\'t T-Deck firmware.');
  return CheckedUpdate._(p, sha, null);
}

// The build, in words (the package's: the T-Deck can't say over Wi-Fi which one it runs)
String buildName(String variant) => switch (variant) {
      'pm' => 'battery-saving build',
      'arduino' => 'standard build',
      _ => 'build "$variant"',
    };
