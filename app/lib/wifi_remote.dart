// A Vesper board reached over Wi-Fi (its Settings > Connections > Wi-Fi > Remote access on), from a
// phone on the same network: usually the phone's own hotspot. The protocol is in the firmware
// (src/tdeck/TDeckNetRemote.cpp, its header comment); tdeck/wremote.py is the PC's client. No
// screens here and no Flutter, so it also runs on a PC against a fake board.
//
// Nothing here is for one kind of board: each says what it is ([WifiBoard]), and the app goes by
// that. A new board needs the same protocol and its "info" answer (src/vesper/BoardInfo.h), and no
// change here.
//
// One connection does one job (read the logs, or an update) and is closed: the board serves one
// at a time. The key is never kept, and a refused one is never tried again by itself: 5 wrong
// keys switch Remote access off.

import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:math';
import 'dart:typed_data';

import 'package:cryptography/cryptography.dart';

import 'platform.dart';

const wifiRemotePort = 7337;
const wifiFrameMax = 4096;
const _tagLen = 16;
const _keyChars = 'ABCDEFGHJKMNPQRSTUVWXYZ23456789'; // (as the board makes it: no 0/O, 1/I/L)

enum WifiRemoteError {
  unreachable, // no connection at all
  noHello, // connected, but nothing (or the end) came
  notVesper,
  login, // closed after the key: wrong, or too slow for its 5 s
  dropped, // the link went in the middle
  timeout, // nothing came for too long
  refused, // the board said ERR
  badData, // an answer that makes no sense, or a file cut short
  cancelled,
  unsure, // the whole update was sent, but the board's answer never came
}

class WifiRemoteException implements Exception {
  final WifiRemoteError kind;
  final String message;
  const WifiRemoteException(this.kind, this.message);
  @override
  String toString() => message;
}

// "192.168.43.77" as typed (spaces, a comma for the point) to its plain form; null: not a private
// (home, hotspot) address. [allowLoopback]: tests only.
String? cleanAddress(String typed, {bool allowLoopback = false}) {
  final parts = typed.trim().replaceAll(' ', '').replaceAll(',', '.').split('.');
  if (parts.length != 4) return null;
  final n = <int>[];
  for (final p in parts) {
    if (!RegExp(r'^[0-9]{1,3}$').hasMatch(p)) return null;
    final v = int.parse(p);
    if (v > 255) return null;
    n.add(v);
  }
  final private = n[0] == 10 || (n[0] == 172 && n[1] >= 16 && n[1] <= 31) || (n[0] == 192 && n[1] == 168);
  if (!private && !(allowLoopback && n[0] == 127)) return null;
  return n.join('.');
}

// The key as the board counts it: 12 capitals and digits, without the dashes
String cleanKey(String typed) => typed.replaceAll(RegExp(r'[\s\-–—]'), '').toUpperCase();

// What's wrong with a typed key (null: it could be one), so a slip doesn't cost one of the 5 tries
String? keyProblem(String typed) {
  final k = cleanKey(typed);
  if (k.isEmpty) return 'Type the Key the board shows.';
  for (final c in k.split('')) {
    if ('01IOL'.contains(c)) return 'The Key never has 0, 1, I, L or O in it: check it on the board.';
    if (!_keyChars.contains(c)) return 'The Key is only letters and digits: check it on the board.';
  }
  if (k.length != 12) return 'The Key is 12 characters (this is ${k.length}): check it on the board.';
  return null;
}

// What the board at the other end is: its answer to "info", or worked out for firmware from before it
class WifiBoard {
  final String? id; // as update packages name it ("tdeck"); null: it can't say
  final String name; // as people read it ("T-Deck")
  final String? kind, build, version, chip;
  final int slot; // the biggest update it takes (0: none, or it can't say)
  const WifiBoard({this.id, this.name = 'board', this.kind, this.build, this.version, this.chip, this.slot = 0});

  // The T-Deck's firmware from before "info" (2026-12-26): only its greeting says it's one
  static const oldTDeck = WifiBoard(id: 'tdeck', name: 'T-Deck', kind: 'companion', chip: 'esp32s3', slot: 0x640000);
  // Something else that has no "info": its logs can be read, but nothing can be sent to it
  static const unknown = WifiBoard();

  static WifiBoard parse(String info) {
    final kv = <String, String>{};
    for (final l in const LineSplitter().convert(info).skip(1)) {
      final eq = l.indexOf('=');
      if (eq > 0) kv[l.substring(0, eq)] = l.substring(eq + 1).trim();
    }
    // (they end up in file names and on the screen: plain and short, or not at all)
    String? plain(String k, String chars, int most) {
      final v = kv[k] ?? '';
      return RegExp('^[$chars]{1,$most}\$').hasMatch(v) ? v : null;
    }

    final id = plain('id', 'a-z0-9_-', 16);
    return WifiBoard(
      id: id,
      name: plain('name', 'A-Za-z0-9 ._+()-', 32) ?? id ?? 'board',
      kind: plain('kind', 'a-z0-9_-', 16),
      build: plain('build', 'a-z0-9_-', 16),
      version: plain('ver', 'A-Za-z0-9.+-', 16),
      chip: plain('chip', 'a-z0-9_-', 16),
      slot: int.tryParse(kv['slot'] ?? '') ?? 0,
    );
  }
}

class WifiRemoteTimeouts {
  final Duration connect, hello, login, answer, send, finish;
  const WifiRemoteTimeouts({
    this.connect = const Duration(seconds: 12),
    this.hello = const Duration(seconds: 20),
    this.login = const Duration(seconds: 20),
    // (between two frames, not for a whole job: with many files a list can stop for over a minute)
    this.answer = const Duration(seconds: 120),
    this.send = const Duration(seconds: 60),
    // (after an update's last piece: some of it can still be on its way, then the board checks it)
    this.finish = const Duration(seconds: 90),
  });
}

// A file asked for: its bytes; or neither (there's no such file), or why the board won't give it
class RemoteFile {
  final Uint8List? data;
  final String? refused;
  const RemoteFile(this.data, [this.refused]);
}

// The connection's secrets worked out from the exchange (apart, for the tests' fixed vectors)
class WifiHandshake {
  static final _hmac = Hmac.sha256();

  static Future<List<int>> authMac(List<int> key, List<int> sn, List<int> cn, List<int> sp, List<int> cp) async =>
      (await _hmac.calculateMac([...ascii.encode('auth'), ...sn, ...cn, ...sp, ...cp], secretKey: SecretKey(key))).bytes;

  static Future<List<int>> sessionKey(List<int> key, List<int> sn, List<int> cn, List<int> shared) async =>
      (await _hmac.calculateMac([...ascii.encode('sess'), ...sn, ...cn, ...shared], secretKey: SecretKey(key))).bytes;
}

// Frames: 2-byte length + ChaCha20-Poly1305(data) + 16-byte tag. The nonce: the direction (0 to
// the board, 1 from it), three 0s, the frame's number (each way counts its own).
class WifiSeal {
  final SecretKey _key;
  final _aead = Chacha20.poly1305Aead();
  int _tx = 0, _rx = 0;
  WifiSeal(List<int> key) : _key = SecretKey(key);

  static Uint8List nonce(int direction, int counter) {
    final n = Uint8List(12)..[0] = direction;
    ByteData.sublistView(n).setUint64(4, counter, Endian.little);
    return n;
  }

  Future<Uint8List> seal(List<int> data) async {
    if (data.length > wifiFrameMax) throw ArgumentError('a frame holds $wifiFrameMax bytes');
    final box = await _aead.encrypt(data, secretKey: _key, nonce: nonce(0, _tx++));
    final n = data.length + _tagLen;
    return Uint8List(2 + n)
      ..[0] = n & 0xFF
      ..[1] = n >> 8
      ..setRange(2, 2 + data.length, box.cipherText)
      ..setRange(2 + data.length, 2 + n, box.mac.bytes);
  }

  // (throws SecretBoxAuthenticationError if it isn't genuine)
  Future<Uint8List> open(Uint8List sealed) async {
    final cut = sealed.length - _tagLen;
    final box = SecretBox(Uint8List.sublistView(sealed, 0, cut),
        nonce: nonce(1, _rx++), mac: Mac(Uint8List.sublistView(sealed, cut)));
    final plain = await _aead.decrypt(box, secretKey: _key);
    return plain is Uint8List ? plain : Uint8List.fromList(plain);
  }
}

// What's come in and not been taken yet (one reader at a time)
class _Incoming {
  final _chunks = <Uint8List>[];
  int _skip = 0, _have = 0;
  bool ended = false;
  Completer<void>? _wake;

  void add(Uint8List b) {
    _chunks.add(b);
    _have += b.length;
    _signal();
  }

  void end() {
    ended = true;
    _signal();
  }

  void _signal() {
    _wake?.complete();
    _wake = null;
  }

  // null: the connection ended first. (The time limit counts from the last bytes that came.)
  Future<Uint8List?> take(int n, Duration limit) async {
    while (_have < n) {
      if (ended) return null;
      final w = _wake = Completer<void>();
      await w.future.timeout(limit);
    }
    final out = Uint8List(n);
    var at = 0;
    while (at < n) {
      final c = _chunks.first;
      final k = min(n - at, c.length - _skip);
      out.setRange(at, at + k, c, _skip);
      at += k;
      _skip += k;
      if (_skip == c.length) {
        _chunks.removeAt(0);
        _skip = 0;
      }
    }
    _have -= n;
    return out;
  }
}

class WifiRemote {
  final Socket _socket;
  final WifiRemoteTimeouts _limits;
  final _in = _Incoming();
  late final WifiSeal _seal;
  WifiBoard _board = WifiBoard.unknown;
  WifiBoard get board => _board; // (known once connected)
  bool _closed = false, _cancelled = false;

  // An update was started and the board hasn't said how it ended. Its firmware only forgets a
  // half-sent update when it closes the connection itself: after the phone's side goes, the next
  // connection's commands would be taken as more of the image, unanswered, until Remote access is
  // switched off and on.
  bool get updateOpen => _updateOpen;
  bool _updateOpen = false;

  WifiRemote._(this._socket, this._limits) {
    _socket.listen(_in.add, onError: (_) => _in.end(), onDone: _in.end, cancelOnError: true);
    _socket.done.then((_) {}, onError: (_) => _in.end());
  }

  // (iOS asks about the local network at the first try, which fails while it's asking)
  static String get _unreachable => onIos
      ? 'Can\'t reach the board at that address. If you were just asked about devices on your local network, allow it '
          'and try again (it\'s also in Settings > Privacy & Security > Local Network).'
      : 'Can\'t reach the board at that address.';

  // Connects and proves the key. [allowLoopback], [port], [random], [keyPair]: tests only.
  // [onSocket]: called as soon as there's something to cancel.
  static Future<WifiRemote> connect(
    String address,
    String key, {
    bool allowLoopback = false,
    int port = wifiRemotePort,
    WifiRemoteTimeouts limits = const WifiRemoteTimeouts(),
    List<int>? clientNonce,
    SimpleKeyPair? keyPair,
    void Function(WifiRemote)? onSocket,
  }) async {
    final ip = cleanAddress(address, allowLoopback: allowLoopback);
    if (ip == null) {
      throw const WifiRemoteException(
          WifiRemoteError.unreachable, 'That isn\'t an address on a home network or hotspot, like 192.168.43.77.');
    }
    final wrong = keyProblem(key);
    if (wrong != null) throw WifiRemoteException(WifiRemoteError.login, wrong);
    final k = ascii.encode(cleanKey(key));
    // (this connection's one-time key made first: the board gives a login 5 seconds)
    final x = X25519();
    final mine = keyPair ?? await x.newKeyPair();
    final cp = (await mine.extractPublicKey()).bytes;
    final rnd = Random.secure();
    final cn = clientNonce ?? List<int>.generate(16, (_) => rnd.nextInt(256));

    // (a plain connect: a socket bound to one of the phone's networks can miss its hotspot's)
    final Socket s;
    try {
      s = await Socket.connect(ip, port, timeout: limits.connect);
    } catch (_) {
      throw WifiRemoteException(WifiRemoteError.unreachable, _unreachable);
    }
    final r = WifiRemote._(s, limits);
    onSocket?.call(r);
    try {
      s.setOption(SocketOption.tcpNoDelay, true);
      if (Platform.isAndroid || Platform.isLinux) {
        // (SO_SNDBUF small: what's been "sent" is then nearly what the board has, for the progress)
        s.setRawOption(RawSocketOption.fromInt(1, 7, 32768));
      } else if (Platform.isIOS || Platform.isMacOS) {
        s.setRawOption(RawSocketOption.fromInt(0xffff, 0x1001, 32768)); // (the same, by its numbers there)
      }
    } catch (_) {}
    try {
      await r._login(k, x, mine, cp, cn);
      return r;
    } catch (_) {
      await r.close(polite: false);
      rethrow;
    }
  }

  Future<void> _login(List<int> k, X25519 x, SimpleKeyPair mine, List<int> cp, List<int> cn) async {
    const silent = WifiRemoteException(
        WifiRemoteError.noHello,
        'Something is at that address, but it didn\'t answer. The board takes one connection at a time: close any '
        'other one (a PC, say). If it still doesn\'t answer, switch Remote access off and on, and type the new Key.');
    Future<Uint8List> hello(int n) async {
      try {
        final b = await _in.take(n, _limits.hello);
        if (b != null) return b;
      } on TimeoutException {
        // (as closed)
      }
      throw _cancelled ? _cancel : silent;
    }

    const magic = 'VSPR2';
    if (String.fromCharCodes(await hello(magic.length)) != magic) {
      throw const WifiRemoteException(
          WifiRemoteError.notVesper, 'What\'s at that address isn\'t a Vesper board (or its firmware is too old for this).');
    }
    final sn = await hello(16), sp = await hello(32);
    _socket.add([...cn, ...cp, ...await WifiHandshake.authMac(k, sn, cn, sp, cp)]);
    final shared = await x.sharedSecretKey(keyPair: mine, remotePublicKey: SimplePublicKey(sp, type: KeyPairType.x25519));
    _seal = WifiSeal(await WifiHandshake.sessionKey(k, sn, cn, await shared.extractBytes()));
    final String first;
    try {
      first = await text(limit: _limits.login);
      if (!first.startsWith('OK')) throw WifiRemoteException(WifiRemoteError.badData, 'The board answered: $first');
    } on WifiRemoteException catch (e) {
      if (e.kind != WifiRemoteError.dropped && e.kind != WifiRemoteError.timeout) rethrow;
      throw const WifiRemoteException(
          WifiRemoteError.login,
          'The board closed the connection: a wrong Key, or the connection was too slow. Check the Key on its screen '
          'before trying again: after 5 wrong ones Remote access switches itself off.');
    }
    final info = await ask('info');
    _board = info.startsWith('INFO ')
        ? WifiBoard.parse(info)
        : first == 'OK Vesper T-Deck'
            ? WifiBoard.oldTDeck
            : WifiBoard.unknown;
  }

  static const _cancel = WifiRemoteException(WifiRemoteError.cancelled, 'Stopped.');

  WifiRemoteException get _dropped => _cancelled
      ? _cancel
      : const WifiRemoteException(WifiRemoteError.dropped, 'The connection to the board was lost.');

  // ---- frames ----
  Future<void> _send(List<int> data) async {
    if (_closed) throw _dropped;
    final sealed = await _seal.seal(data);
    if (_closed) throw _dropped;
    try {
      _socket.add(sealed);
      await _socket.flush().timeout(_limits.send); // (add alone only queues it)
    } on TimeoutException {
      throw const WifiRemoteException(WifiRemoteError.timeout, 'The board stopped taking data.');
    } catch (_) {
      throw _dropped;
    }
  }

  Future<Uint8List> _frame({Duration? limit}) async {
    final t = limit ?? _limits.answer;
    try {
      final len = await _in.take(2, t);
      if (len == null) throw _dropped;
      final n = len[0] | len[1] << 8;
      if (n < _tagLen || n > wifiFrameMax + _tagLen) {
        throw const WifiRemoteException(WifiRemoteError.badData, 'The board\'s answer was garbled.');
      }
      final sealed = await _in.take(n, t);
      if (sealed == null) throw _dropped;
      return await _seal.open(sealed);
    } on TimeoutException {
      throw _cancelled ? _cancel : const WifiRemoteException(WifiRemoteError.timeout, 'The board stopped answering.');
    } on SecretBoxAuthenticationError {
      throw const WifiRemoteException(WifiRemoteError.badData, 'The board\'s answer was garbled.');
    }
  }

  Future<String> text({Duration? limit}) async => utf8.decode(await _frame(limit: limit), allowMalformed: true);

  Future<String> ask(String command) async {
    await _send(utf8.encode(command));
    return text();
  }

  // ---- lists and files ----
  // "ls", "sdls /PATH": lines "name size" (a folder's name ends in /)
  // [unknownIsEmpty]: a board that doesn't have the command (no microSD card slot, say) has nothing to list
  Future<List<String>> lines(String command, {void Function(int count)? progress, bool unknownIsEmpty = false}) async {
    await _send(utf8.encode(command));
    final out = <String>[];
    while (true) {
      final t = await text();
      if (t == 'END') return out;
      if (unknownIsEmpty && t == 'ERR unknown') return out;
      if (t.startsWith('ERR')) throw WifiRemoteException(WifiRemoteError.refused, 'The board refused: $t');
      out.add(t);
      progress?.call(out.length);
    }
  }

  static const _fileMax = 32 * 1024 * 1024; // (its logs stop at 4 MB, its data partition is smaller)

  // "cat PATH" (its own storage), "sdcat PATH" (the microSD card)
  Future<RemoteFile> file(String command, {void Function(int got, int total)? progress}) async {
    await _send(utf8.encode(command));
    final head = await text();
    if (head.startsWith('ERR')) return RemoteFile(null, head); // (no END after it)
    final n = int.tryParse(head.split(' ').last);
    if (n == null || n > _fileMax || !(head.startsWith('CAT ') || head.startsWith('SDCAT '))) {
      throw const WifiRemoteException(WifiRemoteError.badData, 'The board\'s answer was garbled.');
    }
    final out = BytesBuilder(copy: false);
    while (true) {
      final f = await _frame();
      final end = f.length == 3 && f[0] == 0x45 && f[1] == 0x4E && f[2] == 0x44; // "END"
      if (end && out.length >= n) return RemoteFile(n < 0 ? null : out.takeBytes());
      // (a file whose own last 3 bytes are "END" is told apart by how much is still to come)
      if (end && n - out.length != 3) {
        throw const WifiRemoteException(WifiRemoteError.badData, 'A file from the board was cut short.');
      }
      out.add(f);
      if (out.length > _fileMax) {
        throw const WifiRemoteException(WifiRemoteError.badData, 'The board\'s answer was garbled.');
      }
      progress?.call(out.length, n);
    }
  }

  // ---- a firmware update ----
  // The raw image, whose SHA-256 [sha256] is: the board writes it beside its firmware, and only
  // when all of it has come and checks out switches to it and restarts. Returns once it says so.
  // [sent]: how much has left the phone; [checking]: all of it has.
  Future<void> update(Uint8List image, List<int> sha256,
      {void Function(int sent, int total)? sent, void Function()? checking}) async {
    final hex = sha256.map((b) => b.toRadixString(16).padLeft(2, '0')).join();
    _updateOpen = true;
    final ready = await ask('ota ${image.length} $hex');
    if (ready != 'OK send') {
      _updateOpen = false;
      throw WifiRemoteException(WifiRemoteError.refused, 'The board refused the update: ${_plain(ready)}');
    }
    // Anything it says while the image goes out is a refusal: stop at once (it would take the
    // rest of the image for commands).
    String? said;
    Object? lost;
    final answered = _frame(limit: const Duration(hours: 6)).then<void>(
        (f) => said = utf8.decode(f, allowMalformed: true),
        onError: (Object e) => lost = e);
    try {
      for (var at = 0; at < image.length && said == null; at += wifiFrameMax) {
        if (lost != null) throw lost!;
        await _send(Uint8List.sublistView(image, at, min(at + wifiFrameMax, image.length)));
        sent?.call(min(at + wifiFrameMax, image.length), image.length);
      }
    } catch (_) {
      if (said == null) rethrow;
    }
    if (said == null) {
      checking?.call();
      await answered.timeout(_limits.finish, onTimeout: () {});
    }
    final s = said;
    if (s == null) {
      // (stopped, the link gone or no answer: with all of it sent, it can still go through)
      throw const WifiRemoteException(
          WifiRemoteError.unsure,
          'All of the update was sent, but the board\'s answer didn\'t come. It may have worked: look at the board. '
          'If it restarts by itself, it did.');
    }
    _updateOpen = false; // (either way it's over on the board too)
    if (!s.startsWith('OK')) {
      throw WifiRemoteException(WifiRemoteError.refused, 'The board refused the update: ${_plain(s)}');
    }
  }

  static String _plain(String err) => switch (err) {
        'ERR write' => 'it couldn\'t write it.',
        'ERR checksum' => 'it was damaged on the way.',
        'ERR no room' => 'there\'s no room for it, or an earlier update is still open. Switch Remote access off and on, '
            'and type the new Key.',
        'ERR not accepted' => 'it isn\'t firmware it can start.',
        'ERR a debug build: not over Wi-Fi' => 'it\'s a debug build.',
        _ => err,
      };

  // Stops whatever is going on: it fails with [WifiRemoteError.cancelled]
  Future<void> cancel() {
    _cancelled = true;
    return close(polite: false);
  }

  // [polite]: says "bye" first (never with an update open: it would be taken as part of the image)
  Future<void> close({bool polite = true}) async {
    if (_closed) return;
    if (polite && !_updateOpen && !_in.ended) {
      try {
        await _send(ascii.encode('bye'));
        await text(limit: const Duration(seconds: 3));
      } catch (_) {}
    }
    if (_closed) return;
    _closed = true;
    _in.end();
    _socket.destroy();
  }
}
