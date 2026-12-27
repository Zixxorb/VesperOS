// Is a .vup safe to send to a board over Wi-Fi? Over Bluetooth the board checks the package itself;
// over Wi-Fi it gets the bare image and only checks its hash, so the app has to check what the
// board's updateCheckHeader does (src/vesper/UpdatePackage.cpp). In two parts, for any board:
// [checkUpdate], the file alone (whole, Vesper's signature, the image against the signed hash), when
// it's chosen; and [whyNotFor], against what the connected board says it is, before anything is sent.

import 'dart:typed_data';

import 'package:cryptography/cryptography.dart';

import 'update.dart';
import 'wifi_remote.dart' show WifiBoard;

// Vesper's release key, the public half (src/vesper/UpdateKey.h: the same bytes, tested)
const vesperUpdateKey = [
  0xd7, 0xfd, 0x9c, 0x9c, 0xb3, 0x12, 0x9f, 0xee, 0x71, 0xb0, 0x8e, 0xa4, 0xce, 0x86, 0xa7, 0x38, //
  0x82, 0x48, 0x0b, 0xc5, 0x5b, 0xf6, 0x38, 0x4c, 0xc3, 0x35, 0xa5, 0x20, 0x68, 0xba, 0xfe, 0x31,
];

const updateFileMax = 64 * 1024 * 1024; // (bigger than any board's: not looked into)
const _signedLen = 120;

class CheckedUpdate {
  final UpdatePackage? package; // null: don't send it, [problem] says why
  final List<int> sha256;
  final String? problem;
  const CheckedUpdate._(this.package, this.sha256, this.problem);
  const CheckedUpdate.bad(String why) : this._(null, const [], why);
}

Future<CheckedUpdate> checkUpdate(Uint8List file, {List<int> publicKey = vesperUpdateKey}) async {
  if (file.length > updateFileMax) return const CheckedUpdate.bad('That\'s too big to be a Vesper update.');
  final p = UpdatePackage.parse(file);
  if (p == null || p.size == 0) return const CheckedUpdate.bad('That isn\'t a whole Vesper update file (.vup).');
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
  return CheckedUpdate._(p, sha, null);
}

// Why a genuine package can't go on this board (null: it can). Another build of the same firmware
// may: over Wi-Fi that's allowed, and the screen says so.
String? whyNotFor(UpdatePackage p, WifiBoard b) {
  if (b.id == null) return 'This board doesn\'t say what it is, so the app won\'t send it an update.';
  if (p.board != b.id) return 'This update is for another board (${p.board}), not the ${b.name}.';
  if (p.kind != b.kind) return 'This update is for another kind of firmware (${p.kind}).';
  if (b.slot <= 0) return 'The ${b.name} doesn\'t take updates over Wi-Fi.';
  if (p.size > b.slot) return 'This update is too big for the ${b.name}.';
  if ((b.chip ?? '').startsWith('esp32') && p.image[0] != 0xE9) return 'What\'s in this update isn\'t firmware for the ${b.name}.';
  return null;
}
