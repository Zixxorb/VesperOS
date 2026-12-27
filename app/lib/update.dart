// Firmware updates over Bluetooth (2026-12-21; any board that says it takes them): a Vesper update package (.vup,
// made and signed by tools/vup.py) from the latest GitHub release or a file on the phone, sent to
// the board's update service (firmware: src/tdeck/TDeckUpdate.h has the protocol). The board checks
// everything that matters (what it's for, Vesper's signature, the image's hash) before it installs;
// the app only checks it's a package for this board, so a wrong file is turned away before sending.
// Nothing is sent unless the user taps Install.

import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';

import 'package:shared_preferences/shared_preferences.dart';
import 'package:universal_ble/universal_ble.dart';

import 'link.dart';
import 'vesper.dart';

const vupService = '7b3c0001-5e1a-4f3b-9c2d-56e59e5f7a10';
const vupCtrl = '7b3c0002-5e1a-4f3b-9c2d-56e59e5f7a10';
const vupData = '7b3c0003-5e1a-4f3b-9c2d-56e59e5f7a10';

const releaseRepo = 'Zixxorb/VesperOS';
const _headerLen = 184;

// The board as packages name it: what it says itself ("vesper info", id=). The T-Deck's firmware
// from before that (2026-12-26) only gives the name people read.
String? updateBoardId(VesperInfo i) => i.id ?? (i.board == 'T-Deck' ? 'tdeck' : null);

// A build, in words (the package's, or the board's)
String buildName(String? variant) => switch (variant) {
      'pm' => 'battery-saving build',
      'arduino' => 'standard build',
      null => 'unknown build',
      _ => 'build "$variant"',
    };

// "1.6.0" > "1.5.10"? Numbers compared in turn; a beta comes before its release, and betas in
// their order: 1.6.0-beta.2 < 1.6.0-beta.10 < 1.6.0
int compareVersions(String a, String b) {
  (List<int>, List<String>) parts(String v) {
    final dash = v.indexOf('-');
    final nums = (dash < 0 ? v : v.substring(0, dash)).split('.');
    return (
      [for (final p in nums) int.tryParse(p.replaceAll(RegExp(r'[^0-9]'), '')) ?? 0],
      dash < 0 ? const [] : v.substring(dash + 1).split('.')
    );
  }

  final (x, xb) = parts(a);
  final (y, yb) = parts(b);
  for (var i = 0; i < x.length || i < y.length; i++) {
    final d = (i < x.length ? x[i] : 0) - (i < y.length ? y[i] : 0);
    if (d != 0) return d.sign;
  }
  if (xb.isEmpty || yb.isEmpty) return yb.length.sign - xb.length.sign;
  for (var i = 0; i < xb.length && i < yb.length; i++) {
    final m = int.tryParse(xb[i]), n = int.tryParse(yb[i]);
    final d = m != null && n != null ? m.compareTo(n) : xb[i].compareTo(yb[i]);
    if (d != 0) return d.sign;
  }
  return (xb.length - yb.length).sign;
}

class UpdatePackage {
  final String board, kind, variant, version;
  final int size;
  final Uint8List header; // (sent as it is: the board checks its signature)
  final Uint8List image;
  UpdatePackage._(this.board, this.kind, this.variant, this.version, this.size, this.header, this.image);

  // null if [b] isn't a whole package
  static UpdatePackage? parse(Uint8List b) {
    if (b.length < _headerLen) return null;
    final d = ByteData.sublistView(b);
    if (d.getUint32(0, Endian.little) != 0x31505556 || d.getUint16(4, Endian.little) != _headerLen) return null;
    if (d.getUint16(6, Endian.little) != 1) return null;
    String name(int o) {
      final f = b.sublist(o, o + 16);
      final end = f.indexOf(0);
      return utf8.decode(end < 0 ? f : f.sublist(0, end), allowMalformed: true);
    }

    final size = d.getUint32(72, Endian.little);
    if (b.length != _headerLen + size) return null;
    return UpdatePackage._(name(8), name(24), name(40), name(56), size, Uint8List.sublistView(b, 0, _headerLen),
        Uint8List.sublistView(b, _headerLen));
  }

  // Why it isn't for this board (null: it is)
  String? mismatch(VesperInfo info) {
    if (board != updateBoardId(info)) return 'This update is for another board.';
    if (kind != 'companion') return 'This update is for another kind of firmware.';
    if (variant != info.ota) return 'This update is for another build of this board.';
    return null;
  }
}

// The latest release's package for a board (GitHub)
class ReleaseOffer {
  final String version; // "1.6.0"
  final String url;
  final int size;
  ReleaseOffer(this.version, this.url, this.size);
}

// Asks GitHub for the latest release, at most once a day (the answer is kept); [force]: now.
// Sends nothing about the user or the board: a plain request for the public release list.
Future<ReleaseOffer?> latestRelease(VesperInfo info, {bool force = false}) async {
  final board = updateBoardId(info), variant = info.ota;
  if (board == null || variant == null) return null;
  final prefs = await SharedPreferences.getInstance();
  final now = DateTime.now().millisecondsSinceEpoch;
  String? body = prefs.getString('release.body');
  final at = prefs.getInt('release.at') ?? 0;
  if (force || body == null || now - at > const Duration(hours: 24).inMilliseconds) {
    try {
      body = await _get('https://api.github.com/repos/$releaseRepo/releases/latest');
      await prefs.setString('release.body', body);
      await prefs.setInt('release.at', now);
    } catch (_) {
      if (body == null || force) rethrow; // (offline: the last answer will do)
    }
  }
  return releaseFromJson(body, board, variant);
}

ReleaseOffer? releaseFromJson(String body, String board, String variant) {
  final j = jsonDecode(body);
  if (j is! Map) return null;
  final tag = '${j['tag_name'] ?? ''}';
  final version = tag.startsWith('v') ? tag.substring(1) : tag;
  final want = 'vesper-$board-companion-$variant-$version.vup';
  for (final a in (j['assets'] as List?) ?? const []) {
    if (a is Map && a['name'] == want) {
      return ReleaseOffer(version, '${a['browser_download_url']}', (a['size'] as num?)?.toInt() ?? 0);
    }
  }
  return null;
}

Future<String> _get(String url) async => utf8.decode(await download(url));

Future<Uint8List> download(String url, {void Function(int got, int total)? progress}) async {
  final client = HttpClient()..userAgent = 'Vesper-app';
  try {
    final req = await client.getUrl(Uri.parse(url));
    req.headers.set(HttpHeaders.acceptHeader, url.contains('api.github.com') ? 'application/vnd.github+json' : '*/*');
    final res = await req.close().timeout(const Duration(seconds: 30));
    if (res.statusCode != 200) throw HttpException('GitHub answered ${res.statusCode}');
    final out = BytesBuilder(copy: false);
    await for (final chunk in res.timeout(const Duration(seconds: 30))) {
      out.add(chunk);
      progress?.call(out.length, res.contentLength);
    }
    return out.takeBytes();
  } finally {
    client.close();
  }
}

// What the board says when it refuses (UpdateResult in src/vesper/UpdatePackage.h; 100+: TDeckUpdate.cpp)
String updateResultText(int r) {
  const t = {
    1: 'it isn\'t a Vesper update',
    2: 'it\'s for another board',
    3: 'it\'s for another kind of firmware',
    4: 'it\'s for another build of this board',
    5: 'it\'s the wrong size',
    6: 'it\'s signed with another key',
    7: 'its signature doesn\'t match',
    8: 'no update was going',
    9: 'not all of it came',
    10: 'it was damaged on the way',
    100: 'the board couldn\'t write it',
    101: 'it\'s a debug build',
  };
  return t[r] ?? 'error $r';
}

class UpdateException implements Exception {
  final String message;
  UpdateException(this.message);
  @override
  String toString() => message;
}

// Sends a package to the board. The board keeps an update that was cut off (the link dropped):
// sending the same package again carries on where it stopped.
class UpdateSender {
  final VesperLink link;
  UpdateSender(this.link);
  String get deviceId => link.deviceId;

  static const _window = 8192; // at most this far ahead of what the board has said it has
  static const _piece = 160; // image bytes a write (+4 for the offset: under the link's 173)

  StreamSubscription<Uint8List>? _sub;
  final _notes = StreamController<Uint8List>.broadcast();

  // false: the board has no update service (a firmware from before it, or not this board)
  // [clearCache]: Android's kept list of the board's services thrown away and read again (it can
  // hold the one from before a firmware that added the update service); MeshCore's notifications
  // are then asked for again.
  Future<bool> available({bool clearCache = false}) async {
    final services = await UniversalBle.discoverServices(deviceId,
        platformConfig: clearCache
            ? DiscoverServicesPlatformConfig(android: AndroidDiscoverServicesOptions(clearGattCache: true))
            : null);
    if (clearCache) {
      try {
        await link.resubscribe();
      } catch (_) {}
    }
    return services.any((s) => s.uuid.toLowerCase() == vupService);
  }

  Future<void> send(UpdatePackage p, void Function(int sent, int total) progress) async {
    if (!await available() && !await available(clearCache: true)) {
      throw UpdateException('This board\'s firmware has no Bluetooth update. Update it by USB once first.');
    }
    _sub = UniversalBle.characteristicValueStream(deviceId, vupCtrl, serviceId: vupService).listen(_notes.add);
    try {
      await UniversalBle.subscribeNotifications(deviceId, vupService, vupCtrl);
      await _run(p, progress);
    } finally {
      await _sub?.cancel();
      _sub = null;
      try {
        await UniversalBle.unsubscribe(deviceId, vupService, vupCtrl);
      } catch (_) {}
    }
  }

  Future<void> _ctrl(List<int> b) => UniversalBle.write(deviceId, vupService, vupCtrl, Uint8List.fromList(b));

  static int _u32(Uint8List b, int o) => ByteData.sublistView(b).getUint32(o, Endian.little);

  Future<void> _run(UpdatePackage p, void Function(int, int) progress) async {
    final total = p.size;
    // the header in two parts, then begin
    await _ctrl([0x48, 0, ...p.header.sublist(0, 92)]);
    await _ctrl([0x48, 1, ...p.header.sublist(92, 184)]);
    final begun = _notes.stream.firstWhere((n) => n.isNotEmpty && n[0] == 0x42).timeout(const Duration(seconds: 15));
    await _ctrl([0x42]);
    final b = await begun;
    if (b.length < 6) throw UpdateException('The board didn\'t answer as expected.');
    if (b[1] != 0) throw UpdateException('The board refused it: ${updateResultText(b[1])}.');
    var next = _u32(b, 2); // where to send from
    var acked = next;
    var failed = 0;
    Completer<void>? wake;
    final sub = _notes.stream.listen((n) {
      if (n.isEmpty) return;
      if ((n[0] == 0x4B || n[0] == 0x4E) && n.length >= 5) {
        final at = _u32(n, 1);
        if (n[0] == 0x4E) next = at; // a piece went missing: from there again
        if (at > acked || n[0] == 0x4E) acked = at;
      } else if (n[0] == 0x58) {
        failed = n.length > 1 ? n[1] : 255;
      }
      wake?.complete();
      wake = null;
    });
    var shown = -1;
    void report() {  // (only as the board says it has more: every 4 KB, not every write)
      if (acked == shown) return;
      shown = acked;
      progress(acked, total);
    }

    try {
      final piece = Uint8List(4 + _piece);
      final bd = ByteData.sublistView(piece);
      while (acked < total) {
        if (failed != 0) throw UpdateException('The board stopped the update: ${updateResultText(failed)}.');
        if (next < total && next - acked < _window) {
          final n = total - next < _piece ? total - next : _piece;
          bd.setUint32(0, next, Endian.little);
          piece.setRange(4, 4 + n, p.image, next);
          await UniversalBle.write(deviceId, vupService, vupData, Uint8List.sublistView(piece, 0, 4 + n),
              withoutResponse: true);
          next += n;
          report();
          continue;
        }
        // the window's full (or all sent): wait for the board; nothing for 10 s: send again from
        // what it has
        final w = wake = Completer<void>();
        try {
          await w.future.timeout(const Duration(seconds: 10));
        } on TimeoutException {
          next = acked;
        }
        report();
      }
      final ended = _notes.stream.firstWhere((n) => n.isNotEmpty && n[0] == 0x45).timeout(const Duration(seconds: 30));
      await _ctrl([0x45]);
      final e = await ended;
      if (e.length < 2 || e[1] != 0) {
        throw UpdateException('The board refused it: ${updateResultText(e.length > 1 ? e[1] : 255)}.');
      }
    } finally {
      await sub.cancel();
    }
  }

  // Stops an update going (the board throws away what came)
  Future<void> cancel() async {
    try {
      await _ctrl([0x41]);
    } catch (_) {}
  }
}
