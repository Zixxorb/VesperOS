// What the app does differently on an iPhone or iPad. (Its Swift side is checked on a Mac: ios/RunnerTests.)

import 'dart:async';
import 'dart:io';

import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
// ignore: depend_on_referenced_packages
import 'package:path_provider_platform_interface/path_provider_platform_interface.dart';
import 'package:universal_ble/universal_ble.dart';
import 'package:vesper/keep_alive.dart';
import 'package:vesper/link.dart';
import 'package:vesper/map/compass.dart';
import 'package:vesper/platform.dart';
import 'package:vesper/session.dart';

import 'reconnect_test.dart' show FlakyBoard, until;

class _Paths extends PathProviderPlatform {
  final Directory d;
  _Paths(this.d);
  @override
  Future<String?> getApplicationSupportPath() async => d.path;
}

// A board that connects, and then pairs or doesn't
class _Pairing extends UniversalBlePlatform {
  bool pairs = true;
  Duration typing = Duration.zero; // (the PIN)
  int paired = 0, subscribed = 0;
  final written = <List<int>>[];
  @override
  Future<void> connect(String deviceId, {bool autoConnect = false, Duration? connectionTimeout, ConnectionPlatformConfig? platformConfig}) async =>
      updateConnection(deviceId, true);
  @override
  Future<void> disconnect(String deviceId) async => updateConnection(deviceId, false);
  @override
  Future<BleConnectionState> getConnectionState(String deviceId) async => BleConnectionState.connected;
  @override
  Future<List<BleService>> discoverServices(String deviceId, bool withDescriptors, {DiscoverServicesPlatformConfig? platformConfig}) async => [];
  @override
  Future<int> requestMtu(String deviceId, int expectedMtu) async => 185;
  @override
  Future<void> setNotifiable(String deviceId, String service, String characteristic, BleInputProperty bleInputProperty) async {
    subscribed++; // (open, as on both of Vesper's boards)
  }

  // the first command is what needs the PIN
  @override
  Future<void> writeValue(String deviceId, String service, String characteristic, Uint8List value, BleOutputProperty bleOutputProperty) async {
    written.add(value);
    await Future<void>.delayed(typing);
    if (!pairs) throw Exception('Authentication is insufficient');
  }

  @override
  Future<bool> pair(String deviceId) async {
    paired++;
    return true;
  }

  @override
  dynamic noSuchMethod(Invocation i) => Future<void>.value();
}

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();
  const system = MethodChannel('vesper/system');
  final calls = <MethodCall>[];
  late Directory dir;
  final messenger = TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger;

  setUp(() async {
    dir = await Directory.systemTemp.createTemp('vesper-ios');
    PathProviderPlatform.instance = _Paths(dir);
    calls.clear();
    messenger.setMockMethodCallHandler(system, (c) async {
      calls.add(c);
      return true;
    });
    debugDefaultTargetPlatformOverride = TargetPlatform.iOS;
  });
  tearDown(() async {
    debugDefaultTargetPlatformOverride = null;
    messenger.setMockMethodCallHandler(system, null);
    await dir.delete(recursive: true);
  });

  test('passwords, board backups and saved maps: a folder kept out of iOS backups', () async {
    final d = await privateStorage();
    expect(d.path, '${dir.path}/private');
    expect(d.existsSync(), true);
    expect([for (final c in calls) (c.method, c.arguments)], [('keepOutOfBackups', d.path)]);
  });

  test('it can\'t be kept out of them: no folder to write in', () async {
    messenger.setMockMethodCallHandler(system, (c) async => throw PlatformException(code: 'backup'));
    await expectLater(privateStorage(), throwsA(isA<PlatformException>()));
  });

  test('on Android they stay where they were', () async {
    debugDefaultTargetPlatformOverride = TargetPlatform.android;
    expect((await privateStorage()).path, dir.path);
    expect(calls, isEmpty);
  });

  test('the screen stays on for a board over Wi-Fi', () async {
    await WifiKeepAlive.start();
    await WifiKeepAlive.stop();
    expect([for (final c in calls) (c.method, c.arguments)], [('keepScreenOn', true), ('keepScreenOn', false)]);
  });

  test('reconnecting: waits for the board from the first try, never iOS\'s own reconnecting', () async {
    final board = FlakyBoard()..failures = 5;
    final s = BoardSession(board, 'Board',
        reconnectFor: const Duration(seconds: 5), retryGaps: const [Duration(milliseconds: 5)]);
    board.loseForTest();
    await Future<void>.delayed(Duration.zero);
    await until(() => !s.lost);
    expect(board.tries, 6);
    expect(board.waited, everyElement(false));
    expect(board.timeouts, everyElement(greaterThan(const Duration(seconds: 4)))); // (all of what's left)
    s.dispose();
  });

  test('pairing is left to iOS; refused, it says what to do', () async {
    final ble = _Pairing();
    UniversalBle.setInstance(ble);
    final link = VesperLink('board');
    await link.open();
    expect([link.isOpen, ble.subscribed, ble.paired], [true, 1, 0]);
    expect(ble.written, [
      [cmdDeviceQuery, 3]
    ]);
    await link.close();
    ble.pairs = false;
    await expectLater(VesperLink('board').open(),
        throwsA(isA<LinkException>().having((e) => e.message, 'message', contains('Settings > Bluetooth'))));
    expect(ble.paired, 0);
  });

  testWidgets('40 seconds to type the PIN are fine', (t) async {
    final ble = _Pairing()..typing = const Duration(seconds: 40);
    UniversalBle.setInstance(ble);
    final link = VesperLink('board');
    var done = false;
    unawaited(link.open().then((_) => done = true));
    await t.pump(const Duration(seconds: 39));
    expect([done, link.isOpen], [false, false]);
    await t.pump(const Duration(seconds: 2));
    await t.pump();
    expect([done, link.isOpen], [true, true]);
    unawaited(link.close());
    await t.pump(const Duration(seconds: 90));
    debugDefaultTargetPlatformOverride = null; // (checked before tearDown)
  });

  // (the same numbers as ios/RunnerTests: the two sides agree)
  test('the compass reads what the Swift side sends', () {
    final f = facingFrom(Float64List.fromList([1, 0, 0, 0, 0, -1, 0, 1, 0, 0, -1, 3, 0]))!;
    expect(f.bearing, closeTo(0, 1e-9));
    expect(f.pitch, closeTo(90, 1e-9));
    expect(f.unsure, false);
  });
}
