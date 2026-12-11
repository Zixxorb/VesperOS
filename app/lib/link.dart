// The Bluetooth link to a Vesper board: MeshCore's companion protocol over the Nordic UART
// service (one write = one frame to the board, one notification = one frame back).
//
// The Vesper app only asks the board things (device info, battery, and the "vesper ..." CLI
// commands). It never syncs messages: those stay on the board for the official MeshCore app.

import 'dart:async';
import 'dart:convert';
import 'dart:typed_data';

import 'package:universal_ble/universal_ble.dart';

const nusService = '6e400001-b5a3-f393-e0a9-e50e24dcca9e';
const nusRx = '6e400002-b5a3-f393-e0a9-e50e24dcca9e'; // the phone writes
const nusTx = '6e400003-b5a3-f393-e0a9-e50e24dcca9e'; // the board notifies

// MeshCore companion protocol (examples/companion_radio/MyMesh.cpp)
const cmdAppStart = 1;
const cmdSendSelfAdvert = 7;
const cmdSetRadioParams = 11;
const cmdSetRadioTxPower = 12;
const cmdSetAdvertLatLon = 14;
const cmdSetOtherParams = 38;
const cmdGetBattAndStorage = 20;
const cmdDeviceQuery = 22;
const cmdRunCliCommand = 66; // v14+ (MeshCore 1.18 and later)
const respOk = 0;
const respErr = 1;
const respSelfInfo = 5;
const respBattAndStorage = 12;
const respDeviceInfo = 13;
const respCliReply = 29;

class LinkException implements Exception {
  final String message;
  LinkException(this.message);
  @override
  String toString() => message;
}

class DeviceInfo {
  final int protocolVersion;
  final String firmwareVersion; // MeshCore's
  final String manufacturer;
  final int maxContacts, maxChannels;
  final int repeat; // client repeat on (1) / off (0): echoed when the radio is set (left out = off)
  DeviceInfo(this.protocolVersion, this.firmwareVersion, this.manufacturer,
      {this.maxContacts = 0, this.maxChannels = 0, this.repeat = 0});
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
  Completer<Uint8List>? _waiting;
  Set<int> _waitingFor = {};
  Future<void> _queue = Future.value(); // one request at a time
  final _disconnected = StreamController<void>.broadcast();
  bool _open = false;

  VesperLink(this.deviceId);

  Stream<void> get onDisconnected => _disconnected.stream;
  bool get isOpen => _open;

  Future<void> open() async {
    await UniversalBle.connect(deviceId, timeout: const Duration(seconds: 15));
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
    try {
      await UniversalBle.subscribeNotifications(deviceId, nusService, nusTx);
    } catch (_) {
      // MeshCore needs a paired (encrypted) link: pair (the phone asks for the board's PIN), then again
      await UniversalBle.pair(deviceId, timeout: const Duration(seconds: 60));
      await UniversalBle.subscribeNotifications(deviceId, nusService, nusTx);
    }
    _open = true;
  }

  Future<void> close() async {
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
    _waiting?.completeError(LinkException('The board disconnected'));
    _waiting = null;
    _disconnected.add(null);
  }

  void _onFrame(Uint8List f) {
    if (f.isEmpty) return;
    // pushes (0x80 and up: new message waiting, adverts heard, ...) aren't ours to handle
    if (f[0] >= 0x80) return;
    final w = _waiting;
    if (w != null && (_waitingFor.contains(f[0]) || f[0] == respErr)) {
      _waiting = null;
      w.complete(f);
    }
  }

  // Sends a frame and waits for the reply with one of [expect] (or an error frame).
  Future<Uint8List> request(List<int> frame, Set<int> expect,
      {Duration timeout = const Duration(seconds: 6)}) {
    final run = _queue.then((_) async {
      if (!_open) throw LinkException('Not connected');
      final c = Completer<Uint8List>();
      _waiting = c;
      _waitingFor = expect;
      await UniversalBle.write(deviceId, nusService, nusRx, Uint8List.fromList(frame));
      try {
        final r = await c.future.timeout(timeout);
        if (r[0] == respErr && !expect.contains(respErr)) {
          throw LinkException('The board refused the command (error ${r.length > 1 ? r[1] : '?'})');
        }
        return r;
      } on TimeoutException {
        if (identical(_waiting, c)) _waiting = null;
        throw LinkException('No answer from the board');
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
        repeat: r.length > 80 ? r[80] : 0);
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

  // A MeshCore CLI command; the board's text reply.
  Future<String> cli(String command) async {
    final r = await request([cmdRunCliCommand, ...utf8.encode(command)], {respCliReply});
    return utf8.decode(r.sublist(1), allowMalformed: true);
  }
}
