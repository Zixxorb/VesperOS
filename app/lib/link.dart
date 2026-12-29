// The Bluetooth link to a Vesper board: MeshCore's companion protocol over the Nordic UART
// service (one write = one frame to the board, one notification = one frame back).
//
// The app asks the board things (device info, battery, the "vesper ..." CLI commands) and runs
// the chats: it syncs the board's waiting messages, reads contacts and channels, and sends text
// (only when the user presses Send). One command is in flight at a time (the board drops frames
// when flooded); pushes (0x80 and up) come out on [VesperLink.pushes].

import 'dart:async';
import 'dart:convert';
import 'dart:typed_data';

import 'package:flutter/foundation.dart' show visibleForTesting;
import 'package:universal_ble/universal_ble.dart';

import 'platform.dart';

const nusService = '6e400001-b5a3-f393-e0a9-e50e24dcca9e';
const nusRx = '6e400002-b5a3-f393-e0a9-e50e24dcca9e'; // the phone writes
const nusTx = '6e400003-b5a3-f393-e0a9-e50e24dcca9e'; // the board notifies

// MeshCore companion protocol (examples/companion_radio/MyMesh.cpp)
const cmdAppStart = 1;
const cmdSendTxtMsg = 2;
const cmdSendChannelTxtMsg = 3;
const cmdGetContacts = 4;
const cmdGetDeviceTime = 5;
const cmdSetDeviceTime = 6;
const cmdSendSelfAdvert = 7;
const cmdAddUpdateContact = 9;
const cmdSyncNextMessage = 10;
const cmdSetRadioParams = 11;
const cmdSetRadioTxPower = 12;
const cmdResetPath = 13;
const cmdSetAdvertLatLon = 14;
const cmdRemoveContact = 15;
const cmdShareContact = 16;
const cmdExportContact = 17;
const cmdSendLogin = 26;
const cmdSendStatusReq = 27;
const cmdLogout = 29;
const cmdGetContactByKey = 30;
const cmdGetChannel = 31;
const cmdSetOtherParams = 38;
const cmdSendTelemetryReq = 39;
const cmdSendBinaryReq = 50;
const cmdGetBattAndStorage = 20;
const cmdDeviceQuery = 22;
const cmdRunCliCommand = 66; // v14+ (MeshCore 1.18 and later)
const respOk = 0;
const respErr = 1;
const respContactsStart = 2;
const respContact = 3;
const respEndOfContacts = 4;
const respSelfInfo = 5;
const respSent = 6;
const respContactMsgRecv = 7;
const respChannelMsgRecv = 8;
const respCurrTime = 9;
const respNoMoreMessages = 10;
const respExportContact = 11;
const respBattAndStorage = 12;
const respDeviceInfo = 13;
const respContactMsgRecvV3 = 16;
const respChannelMsgRecvV3 = 17;
const respChannelInfo = 18;
const respChannelDataRecv = 27;
const respCliReply = 29;
const pushAdvert = 0x80; // [pubkey]: a contact in the table advertised (or was just auto-added)
const pushPathUpdated = 0x81; // [pubkey]
const pushSendConfirmed = 0x82; // [ack 4][round trip ms 4]
const pushMsgWaiting = 0x83;
const pushNewAdvert = 0x8A; // a full contact record: heard, not stored
const pushContactDeleted = 0x8F; // [pubkey]: the oldest was overwritten
const pushLoginSuccess = 0x85; // [is_admin][prefix 6][u32 server time][permissions][fw level]
const pushLoginFail = 0x86; // [0][prefix 6]
const pushStatusResponse = 0x87; // [0][prefix 6][stats]
const pushTelemetryResponse = 0x8B; // [0][prefix 6][CayenneLPP]
const pushBinaryResponse = 0x8C; // [0][tag 4][data]
const pushContactsFull = 0x90; // the table is full (auto-add overwrites the oldest, or refuses)

const errIllegalArg = 6;

// The replies SYNC_NEXT_MESSAGE can give (one queued frame, or none left)
const syncReplies = {
  respContactMsgRecv, respChannelMsgRecv, respContactMsgRecvV3, respChannelMsgRecvV3, respChannelDataRecv,
  respNoMoreMessages,
};

class LinkException implements Exception {
  final String message;
  LinkException(this.message);
  @override
  String toString() => message;
}

// The board answered with an error frame: it got the command and said no (or doesn't know it).
class BoardRefused extends LinkException {
  BoardRefused(super.message);
}

class DeviceInfo {
  final int protocolVersion;
  final String firmwareVersion; // MeshCore's
  final String manufacturer;
  final int maxContacts, maxChannels;
  final int repeat; // client repeat on (1) / off (0): echoed when the radio is set (left out = off)
  final int hashSize; // bytes of its id in its messages' routes, 1-3 (0: an older MeshCore, not said)
  DeviceInfo(this.protocolVersion, this.firmwareVersion, this.manufacturer,
      {this.maxContacts = 0, this.maxChannels = 0, this.repeat = 0, this.hashSize = 0});
}

class SelfInfo {
  final String name;
  final Uint8List publicKey;
  final int txPower, maxTxPower; // dBm
  final int latE6, lonE6; // the node's position, millionths of a degree (0, 0: none)
  final int multiAcks, advertLocPolicy, telemetryModes, manualAddContacts;
  final int freqKhz, bwHz, sf, cr;
  SelfInfo(this.name, this.publicKey,
      {this.txPower = 0,
      this.maxTxPower = 0,
      this.latE6 = 0,
      this.lonE6 = 0,
      this.multiAcks = 0,
      this.advertLocPolicy = 0,
      this.telemetryModes = 0,
      this.manualAddContacts = 0,
      this.freqKhz = 0,
      this.bwHz = 0,
      this.sf = 0,
      this.cr = 0});

  double get freqMhz => freqKhz / 1000.0;
  double get bwKhz => bwHz / 1000.0;
}

// SEND_TXT_MSG's reply: how it went out, the ack to look for, the board's time estimate.
class SentInfo {
  final bool flood;
  final int expectedAck; // uint32 (0: none expected)
  final int timeoutMs;
  SentInfo(this.flood, this.expectedAck, this.timeoutMs);
}

// GET_CONTACTS: the board's total (all contacts, not only the changed ones), the records, and the
// newest lastmod among them (0: none sent).
class ContactsReply {
  final int total;
  final List<Uint8List> records;
  final int mostRecentLastmod;
  ContactsReply(this.total, this.records, this.mostRecentLastmod);
}

class Battery {
  final int millivolts;
  Battery(this.millivolts);
}

String _cString(Uint8List b, int start, int maxLen) {
  var end = start;
  while (end < b.length && end < start + maxLen && b[end] != 0) {
    end++;
  }
  return utf8.decode(b.sublist(start, end), allowMalformed: true);
}

class VesperLink {
  final String deviceId;
  StreamSubscription<Uint8List>? _notes;
  StreamSubscription<bool>? _conn;
  _Waiter? _waiting;
  Future<void> _queue = Future.value(); // one request at a time
  final _disconnected = StreamController<void>.broadcast();
  final _pushes = StreamController<Uint8List>.broadcast();
  bool _open = false;

  VesperLink(this.deviceId);

  Stream<void> get onDisconnected => _disconnected.stream;
  bool get isOpen => _open;

  // The board's unsolicited frames (0x80 and up), as they come.
  Stream<Uint8List> get pushes => _pushes.stream;

  // [autoConnect]: Android's Bluetooth waits for the board itself (up to [timeout]) and connects
  // when it shows up, even with the phone asleep (reconnecting: an app timer could stall there).
  Future<void> open({bool autoConnect = false, Duration timeout = const Duration(seconds: 15)}) async {
    // Android's GATT error 133 (a link the phone or the board still thinks is open, e.g. the app
    // updated while connected: 2026-12-11) usually goes on a second try after a moment.
    for (var tries = 1;; tries++) {
      try {
        await UniversalBle.connect(deviceId, timeout: timeout, autoConnect: autoConnect);
        _ble = true;
        break;
      } catch (e) {
        if (tries >= 3 || !'$e'.contains('133')) rethrow;
        try {
          await UniversalBle.disconnect(deviceId);
        } catch (_) {}
        await Future<void>.delayed(Duration(milliseconds: 1500 * tries));
      }
    }
    _conn = UniversalBle.connectionStream(deviceId).listen((up) {
      if (!up) _lost();
    });
    await UniversalBle.discoverServices(deviceId);
    try {
      await UniversalBle.requestMtu(deviceId, 185); // MeshCore frames are up to 176 bytes
    } catch (_) {
      // (iOS picks its own; others keep the default and long replies just take longer)
    }
    _notes = UniversalBle.characteristicValueStream(deviceId, nusTx, serviceId: nusService).listen(_onFrame);
    if (onIos) {
      // iOS has no pairing of its own to ask for: it shows the PIN prompt itself at the first thing
      // that needs an encrypted link, and carries on once it's typed. On Vesper's boards that isn't
      // the notifications (open, as on MeshCore's ESP32 ones) but the first command: so one that only
      // asks about the board goes out here, with time to type a PIN. (Its reply is let go of: nothing
      // waits for it yet.)
      const typing = Duration(seconds: 60);
      try {
        await UniversalBle.subscribeNotifications(deviceId, nusService, nusTx, timeout: typing);
        await UniversalBle.write(deviceId, nusService, nusRx, Uint8List.fromList([cmdDeviceQuery, 3]), timeout: typing);
      } catch (e) {
        throw LinkException('The board didn\'t pair. Type the PIN it shows when asked. If you aren\'t asked, forget the board '
            'in Settings > Bluetooth and try again. ($e)');
      }
      _open = true;
      return;
    }
    try {
      await UniversalBle.subscribeNotifications(deviceId, nusService, nusTx);
    } catch (_) {
      // MeshCore needs a paired (encrypted) link: pair (the phone asks for the board's PIN), then again
      await UniversalBle.pair(deviceId, timeout: const Duration(seconds: 60));
      await UniversalBle.subscribeNotifications(deviceId, nusService, nusTx);
    }
    _open = true;
  }

  // MeshCore's notifications asked for again (after Android's list of the board's services was read
  // afresh: update.dart, the first update after a firmware that added its service)
  Future<void> resubscribe() => UniversalBle.subscribeNotifications(deviceId, nusService, nusTx);

  // The same board again after the link dropped (session.dart's reconnecting): the old
  // subscriptions go, then open() as at first. Everything listening to this link (pushes,
  // onDisconnected) carries on. Throws if the board can't be reached.
  Future<void> reopen({bool autoConnect = false, Duration timeout = const Duration(seconds: 15)}) async {
    if (_open) return;
    if (_closed) throw LinkException('Left the board');
    await _notes?.cancel();
    await _conn?.cancel();
    _notes = null;
    _conn = null;
    // (no disconnect() first: its "disconnected" report came just after the new connect() began
    // listening and ended it at once, every try, 2026-12-13 logcat; the library clears a dropped
    // link itself. A failed try's disconnect below is followed by the session's wait.)
    try {
      await open(autoConnect: autoConnect, timeout: timeout);
      if (_closed) throw LinkException('Left the board'); // (left while it connected)
    } catch (_) {
      _open = false;
      await _notes?.cancel();
      await _conn?.cancel();
      _notes = null;
      _conn = null;
      try {
        await UniversalBle.disconnect(deviceId);
      } catch (_) {}
      rethrow;
    }
  }

  bool _closed = false; // close(): for good (reopen() refuses)
  bool _ble = false; // a real Bluetooth link (not a test's)

  // Android's fast Bluetooth rhythm (~7.5-15 ms between turns) while there's a lot to read (the
  // sync: a request and its reply each time), then its normal one (~30-50 ms), not the fast one
  // all day. A board left to itself can be slow to answer: a T1000-E asks for 15-30 ms and may skip
  // 4 turns in a row when idle, which every request then waited for (the sync was slow there,
  // 2026-12-19). The normal rhythm replaces that request for the rest of the link (no skipped
  // turns: a little more of a T1000-E's battery). A Vesper board asks again by itself (low power
  // mode: a slow one after 30 s of quiet). Other systems pick their own: nothing happens there.
  Future<void> setFast(bool on) async {
    if (!_ble || !_open) return;
    try {
      await UniversalBle.requestConnectionPriority(
          deviceId, on ? BleConnectionPriority.highPerformance : BleConnectionPriority.balanced);
    } catch (_) {}
  }

  Future<void> close() async {
    _closed = true;
    _open = false;
    await _notes?.cancel();
    await _conn?.cancel();
    _notes = null;
    _conn = null;
    try {
      await UniversalBle.disconnect(deviceId);
    } catch (_) {}
  }

  void _lost() {
    if (!_open) return;
    _open = false;
    _waiting?.fail(LinkException('The board disconnected'));
    _waiting = null;
    _disconnected.add(null);
  }

  void _onFrame(Uint8List f) {
    if (f.isEmpty) return;
    if (f[0] >= 0x80) {
      _pushes.add(f); // (a new message waiting, an ack, an advert heard, ...)
      return;
    }
    final w = _waiting;
    if (w != null && w.take(f)) _waiting = null;
  }

  // A frame from the board as if it came over the air (tests).
  @visibleForTesting
  void injectFrame(Uint8List f) => _onFrame(f);

  // Writes one frame to the board (tests replace this to answer as a board would).
  @visibleForTesting
  Future<void> writeFrame(Uint8List frame) => UniversalBle.write(deviceId, nusService, nusRx, frame);

  @visibleForTesting
  set openForTest(bool v) => _open = v;

  // The link dropping, as the phone would report it (tests)
  @visibleForTesting
  void loseForTest() => _lost();

  // Sends a frame and waits for the reply with one of [expect] (or an error frame).
  Future<Uint8List> request(List<int> frame, Set<int> expect, {Duration timeout = const Duration(seconds: 6)}) async {
    final frames = await exchange(frame, (f) => expect.contains(f[0]) ? true : null,
        idleTimeout: timeout, okErr: expect.contains(respErr));
    return frames.last;
  }

  // Sends a frame and collects the replies until [accept] says done: it returns true (the last
  // one), false (keep it, more to come) or null (not ours: left alone). An error frame ends it
  // (thrown, unless [okErr]). The queue stays held until the end so no other command cuts in
  // (APP_START would stop a contacts listing half way). [idleTimeout] counts from the last frame.
  Future<List<Uint8List>> exchange(List<int> frame, bool? Function(Uint8List f) accept,
      {Duration idleTimeout = const Duration(seconds: 6), bool okErr = false}) {
    final run = _queue.then((_) async {
      if (!_open) throw LinkException('Not connected');
      final w = _Waiter(accept, idleTimeout);
      _waiting = w;
      try {
        await writeFrame(Uint8List.fromList(frame));
        final r = await w.done.future;
        if (r.last[0] == respErr && !okErr) {
          throw BoardRefused('The board refused the command (error ${r.last.length > 1 ? r.last[1] : '?'})');
        }
        return r;
      } finally {
        w.stop();
        if (identical(_waiting, w)) _waiting = null;
      }
    });
    _queue = run.then((_) {}, onError: (_) {});
    return run;
  }

  Future<DeviceInfo> deviceQuery() async {
    final r = await request([cmdDeviceQuery, 3], {respDeviceInfo});
    // code, ver, max contacts/2, max channels, pin(4), build date(12), manufacturer(40), version(20)
    final ver = r.length > 1 ? r[1] : 0;
    final manufacturer = r.length > 20 ? _cString(r, 20, 40) : '';
    final fw = r.length > 60 ? _cString(r, 60, 20) : '';
    // (bytes 4-7 hold the board's PIN: never read here)
    return DeviceInfo(ver, fw, manufacturer,
        maxContacts: r.length > 2 ? r[2] * 2 : 0,
        maxChannels: r.length > 3 ? r[3] : 0,
        repeat: r.length > 80 ? r[80] : 0,
        hashSize: r.length > 81 ? r[81] + 1 : 0);
  }

  Future<SelfInfo> appStart() async {
    final name = utf8.encode('Vesper');
    final r = await request([cmdAppStart, 3, 0, 0, 0, 0, 0, 0, ...name], {respSelfInfo});
    // code, type, tx power, max tx, pubkey(32), lat(4), lon(4), 4 flags, freq(4), bw(4), sf, cr, name
    const nameAt = 1 + 1 + 1 + 1 + 32 + 4 + 4 + 4 + 4 + 4 + 1 + 1;
    final key = r.length >= 36 ? r.sublist(4, 36) : Uint8List(0);
    final nm = r.length > nameAt ? utf8.decode(r.sublist(nameAt), allowMalformed: true) : '';
    if (r.length < nameAt) return SelfInfo(nm, key);
    final d = ByteData.sublistView(r);
    return SelfInfo(nm, key,
        txPower: d.getInt8(2),
        maxTxPower: r[3],
        latE6: d.getInt32(36, Endian.little),
        lonE6: d.getInt32(40, Endian.little),
        multiAcks: r[44],
        advertLocPolicy: r[45],
        telemetryModes: r[46],
        manualAddContacts: r[47],
        freqKhz: d.getUint32(48, Endian.little),
        bwHz: d.getUint32(52, Endian.little),
        sf: r[56],
        cr: r[57]);
  }

  Future<Battery> battery() async {
    final r = await request([cmdGetBattAndStorage], {respBattAndStorage});
    final mv = r.length >= 3 ? ByteData.sublistView(r).getUint16(1, Endian.little) : 0;
    return Battery(mv);
  }

  // ---- MeshCore's node settings (docs/companion-protocol.md section 6) ----

  // Frequency in kHz, bandwidth in Hz, SF 5-12, CR 5-8; [repeat] as the board has it (DEVICE_INFO).
  Future<void> setRadio(int freqKhz, int bwHz, int sf, int cr, int repeat) async {
    final b = ByteData(12)
      ..setUint8(0, cmdSetRadioParams)
      ..setUint32(1, freqKhz, Endian.little)
      ..setUint32(5, bwHz, Endian.little)
      ..setUint8(9, sf)
      ..setUint8(10, cr)
      ..setUint8(11, repeat);
    await request(b.buffer.asUint8List(), {respOk});
  }

  Future<void> setTxPower(int dbm) async {
    await request([cmdSetRadioTxPower, dbm & 0xFF], {respOk});
  }

  // An advert: to the nodes in range only, or [flood]: across the mesh.
  Future<void> sendAdvert({bool flood = false}) async {
    await request(flood ? [cmdSendSelfAdvert, 1] : [cmdSendSelfAdvert], {respOk});
  }

  // Millionths of a degree (0, 0: none).
  Future<void> setPosition(int latE6, int lonE6) async {
    final b = ByteData(9)
      ..setUint8(0, cmdSetAdvertLatLon)
      ..setInt32(1, latE6, Endian.little)
      ..setInt32(5, lonE6, Endian.little);
    await request(b.buffer.asUint8List(), {respOk});
  }

  // All four together (each is applied only if present: send them all, the others as they are).
  Future<void> setOtherParams(
      {required int manualAddContacts, required int telemetryModes, required int advertLocPolicy, required int multiAcks}) async {
    await request([cmdSetOtherParams, manualAddContacts, telemetryModes, advertLocPolicy, multiAcks], {respOk});
  }

  // ---- Chats (docs/companion-protocol.md sections 7-9) ----

  // The board's clock (unix seconds)
  Future<int> getDeviceTime() async {
    final r = await request([cmdGetDeviceTime], {respCurrTime});
    if (r.length < 5) throw LinkException('The board sent a short time');
    return ByteData.sublistView(r).getUint32(1, Endian.little);
  }

  // The board's clock; one earlier than the board's own is refused (ERR 6: it never goes back), fine.
  Future<void> setDeviceTime(int unixSeconds) async {
    final b = ByteData(5)
      ..setUint8(0, cmdSetDeviceTime)
      ..setUint32(1, unixSeconds, Endian.little);
    final r = await request(b.buffer.asUint8List(), {respOk, respErr});
    if (r[0] == respErr && (r.length < 2 || r[1] != errIllegalArg)) {
      throw LinkException('The board refused the time (error ${r.length > 1 ? r[1] : '?'})');
    }
  }

  // The contacts changed since [since] (the board's lastmod clock; 0: all). Other pushes may come
  // in between; each record waits up to 6 s (350 contacts take about 20 s on the SF32). [progress]:
  // records so far and CONTACTS_START's total (the board's whole count, also when [since] is set).
  Future<ContactsReply> getContacts({int since = 0, void Function(int got, int total)? progress}) async {
    final b = ByteData(since > 0 ? 5 : 1)..setUint8(0, cmdGetContacts);
    if (since > 0) b.setUint32(1, since, Endian.little);
    var got = 0, total = 0;
    final frames = await exchange(b.buffer.asUint8List(), (f) {
      switch (f[0]) {
        case respContactsStart:
          if (f.length >= 5) total = ByteData.sublistView(f).getUint32(1, Endian.little);
          progress?.call(got, total);
          return false;
        case respContact:
          progress?.call(++got, total);
          return false;
        case respEndOfContacts:
          return true;
      }
      return null;
    });
    var lastmod = 0;
    final records = <Uint8List>[];
    for (final f in frames) {
      final d = ByteData.sublistView(f);
      if (f[0] == respContact) records.add(f);
      if (f[0] == respEndOfContacts && f.length >= 5) lastmod = d.getUint32(1, Endian.little);
    }
    return ContactsReply(total, records, lastmod);
  }

  // One contact's record (RESP_CONTACT), or null if the board doesn't have it.
  Future<Uint8List?> getContactByKey(List<int> publicKey) async {
    final r = await request([cmdGetContactByKey, ...publicKey], {respContact, respErr});
    return r[0] == respContact ? r : null;
  }

  // CHANNEL_INFO for slot [index].
  Future<Uint8List> getChannel(int index) => request([cmdGetChannel, index], {respChannelInfo});

  // The next waiting message frame (7, 8, 16, 17 or 27), or NO_MORE_MESSAGES (10).
  Future<Uint8List> syncNextMessage() => request([cmdSyncNextMessage], syncReplies);

  // A direct message (txt_type 0) to the contact with this key prefix (6 bytes used). [attempt]
  // 0..3 (2 bits on air); the same [unixSeconds] for every attempt of one message. [txtType] 1: a
  // command to a repeater or room after an admin login (its reply comes as a txt_type 1 message).
  Future<SentInfo> sendText(List<int> keyPrefix, String text,
      {required int attempt, required int unixSeconds, int txtType = 0}) async {
    final b = ByteData(13)
      ..setUint8(0, cmdSendTxtMsg)
      ..setUint8(1, txtType)
      ..setUint8(2, attempt)
      ..setUint32(3, unixSeconds, Endian.little);
    final frame = [...b.buffer.asUint8List(0, 7), ...keyPrefix.take(6), ...utf8.encode(text)];
    final r = await request(frame, {respSent});
    if (r.length < 10) throw LinkException('A short reply from the board');
    final d = ByteData.sublistView(r);
    return SentInfo(r[1] == 1, d.getUint32(2, Endian.little), d.getUint32(6, Endian.little));
  }

  // A channel message (the board puts "<node name>: " in front). OK once it is on its way: no ack.
  Future<void> sendChannelText(int channel, String text, {required int unixSeconds}) async {
    final b = ByteData(7)
      ..setUint8(0, cmdSendChannelTxtMsg)
      ..setUint8(1, 0)
      ..setUint8(2, channel)
      ..setUint32(3, unixSeconds, Endian.little);
    await request([...b.buffer.asUint8List(), ...utf8.encode(text)], {respOk});
  }

  // Forgets the contact's path: the next message floods.
  Future<void> resetPath(List<int> publicKey) async {
    await request([cmdResetPath, ...publicKey], {respOk});
  }

  // ADD_UPDATE_CONTACT (9): adds the contact, or overwrites every field of the one with its key.
  Future<void> addUpdateContact(Uint8List record) async {
    await request(record, {respOk});
  }

  // Off the board's contact list.
  Future<void> removeContact(List<int> publicKey) async {
    await request([cmdRemoveContact, ...publicKey], {respOk});
  }

  // Sends the contact's advert again, zero-hop: the nodes in range hear it.
  Future<void> shareContact(List<int> publicKey) async {
    await request([cmdShareContact, ...publicKey], {respOk});
  }

  // The contact's advert as a packet (the bytes behind a meshcore:// link).
  Future<Uint8List> exportContact(List<int> publicKey) async {
    final r = await request([cmdExportContact, ...publicKey], {respExportContact});
    return Uint8List.fromList(r.sublist(1));
  }

  // ---- Repeaters and rooms (docs/companion-protocol.md section 10): each answered by SENT, the
  // result comes later as a push (or never: no timeout push) ----

  Future<SentInfo> _sent(List<int> frame) async {
    final r = await request(frame, {respSent});
    if (r.length < 10) throw LinkException('A short reply from the board');
    final d = ByteData.sublistView(r);
    return SentInfo(r[1] == 1, d.getUint32(2, Endian.little), d.getUint32(6, Endian.little));
  }

  // Password: 15 bytes at most. Answered by 0x85 / 0x86.
  Future<SentInfo> sendLogin(List<int> publicKey, String password) {
    final pw = utf8.encode(password);
    return _sent([cmdSendLogin, ...publicKey, ...pw.take(15)]);
  }

  Future<SentInfo> sendStatusReq(List<int> publicKey) => _sent([cmdSendStatusReq, ...publicKey]);

  Future<SentInfo> sendTelemetryReq(List<int> publicKey) => _sent([cmdSendTelemetryReq, 0, 0, 0, ...publicKey]);

  // [data]: the request (its first byte the type); answered by 0x8C with SENT's tag.
  Future<SentInfo> sendBinaryReq(List<int> publicKey, List<int> data) => _sent([cmdSendBinaryReq, ...publicKey, ...data]);

  Future<void> logout(List<int> publicKey) async {
    await request([cmdLogout, ...publicKey], {respOk});
  }

  // A MeshCore CLI command; the board's text reply.
  Future<String> cli(String command) async {
    final r = await request([cmdRunCliCommand, ...utf8.encode(command)], {respCliReply});
    return utf8.decode(r.sublist(1), allowMalformed: true);
  }
}

// The one command in flight: its replies so far, ended by its last one, an error, or a quiet spell.
class _Waiter {
  final bool? Function(Uint8List f) accept;
  final Duration idle;
  final done = Completer<List<Uint8List>>();
  final frames = <Uint8List>[];
  Timer? _timer;

  _Waiter(this.accept, this.idle) {
    _arm();
  }

  void _arm() {
    _timer?.cancel();
    _timer = Timer(idle, () => fail(LinkException('No answer from the board')));
  }

  // true when this was the last frame for it
  bool take(Uint8List f) {
    if (done.isCompleted) return true;
    final a = f[0] == respErr ? true : accept(f);
    if (a == null) return false; // (not ours)
    frames.add(f);
    if (!a) {
      _arm();
      return false;
    }
    stop();
    done.complete(frames);
    return true;
  }

  void fail(Object e) {
    stop();
    if (!done.isCompleted) done.completeError(e);
  }

  void stop() => _timer?.cancel();
}
