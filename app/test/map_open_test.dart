// Opening the Map: sharp where you are, whenever the phone says where that is; and without a board,
// the nodes saved from the last one, with nothing of them changed.

import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:flutter_map/flutter_map.dart';
// ignore: implementation_imports
import 'package:flutter_map/src/layer/tile_layer/tile.dart';
import 'package:flutter_test/flutter_test.dart';
// ignore: depend_on_referenced_packages
import 'package:geolocator_platform_interface/geolocator_platform_interface.dart';
import 'package:material_ui/material_ui.dart';
// ignore: depend_on_referenced_packages
import 'package:path_provider_platform_interface/path_provider_platform_interface.dart';
import 'package:shared_preferences/shared_preferences.dart';
import 'package:universal_ble/universal_ble.dart';
import 'package:vesper/link.dart';
import 'package:vesper/map/store_tile_provider.dart';
import 'package:vesper/map/tiles.dart';
import 'package:vesper/screens/connect_screen.dart';
import 'package:vesper/screens/map_screen.dart';
import 'package:vesper/session.dart';
import 'package:vesper/store.dart';

class _Paths extends PathProviderPlatform {
  final Directory d;
  _Paths(this.d);
  Future<String> _p(String n) async => (Directory('${d.path}/$n')..createSync(recursive: true)).path;
  @override
  Future<String?> getApplicationDocumentsPath() => _p('docs');
  @override
  Future<String?> getApplicationSupportPath() => _p('support');
  @override
  Future<String?> getApplicationCachePath() => _p('cache');
}

class _Here extends GeolocatorPlatform {
  Duration wait = Duration.zero;
  Future<Position> _p() async {
    if (wait > Duration.zero) await Future<void>.delayed(wait);
    return Position(
        latitude: 40.02, longitude: -105.28, timestamp: DateTime(2026), accuracy: 6, altitude: 1650, altitudeAccuracy: 5,
        heading: 0, headingAccuracy: 0, speed: 0, speedAccuracy: 0);
  }

  @override
  Future<LocationPermission> checkPermission() async => LocationPermission.whileInUse;
  @override
  Future<LocationAccuracyStatus> getLocationAccuracy() async => LocationAccuracyStatus.precise;
  @override
  Future<bool> isLocationServiceEnabled() async => true;
  @override
  Future<Position?> getLastKnownPosition({bool forceLocationManager = false}) => _p();
  @override
  Stream<Position> getPositionStream({LocationSettings? locationSettings}) => const Stream.empty();
}

class _NoBluetooth extends UniversalBlePlatform {
  @override
  Future<AvailabilityState> getBluetoothAvailabilityState() async => AvailabilityState.poweredOff;
  @override
  dynamic noSuchMethod(Invocation i) => Future<void>.value();
}

// A board that never answers
class _Connecting extends _NoBluetooth {
  final _done = Completer<void>();
  bool get given => _done.isCompleted;
  @override
  Future<AvailabilityState> getBluetoothAvailabilityState() async => AvailabilityState.poweredOn;
  @override
  Future<void> connect(String deviceId, {bool autoConnect = false, Duration? connectionTimeout, ConnectionPlatformConfig? platformConfig}) =>
      _done.future;
  @override
  Future<void> disconnect(String deviceId) async {
    if (!given) _done.completeError(Exception('given up'));
  }

  // (as Android says of a board that isn't there: universal_ble then ends the try itself)
  @override
  Future<BleConnectionState> getConnectionState(String deviceId) async => BleConnectionState.disconnected;
}

final _here = _Here();

void main() {
  late Directory dir;
  setUp(() async {
    dir = await Directory.systemTemp.createTemp('vesper-map-open');
    PathProviderPlatform.instance = _Paths(dir);
    GeolocatorPlatform.instance = _here;
    UniversalBle.setInstance(_NoBluetooth());
    SharedPreferences.setMockInitialValues({});
  });
  tearDown(() => dir.delete(recursive: true));

  Future<void> settle(WidgetTester t, {int ms = 600}) async {
    for (var i = 0; i < ms ~/ 20; i++) {
      await t.runAsync(() => Future<void>.delayed(const Duration(milliseconds: 2)));
      await t.pump(const Duration(milliseconds: 20));
    }
  }

  // A tile that can't be had (there's no internet in a test), let go of before it said so: not a failure here
  void testMap(String name, Future<void> Function(WidgetTester) body) => testWidgets(name, (t) async {
        final was = FlutterError.onError;
        FlutterError.onError = (d) => '${d.exception}'.contains('No tile') ? null : was!(d);
        try {
          await body(t);
        } finally {
          FlutterError.onError = was;
        }
      });

  Future<Finder> open(WidgetTester t, Finder f) async {
    for (var i = 0; i < 100 && f.evaluate().isEmpty; i++) {
      await settle(t, ms: 20);
    }
    return f;
  }

  // (a tile on screen that was never asked for stays blurry until the map is moved)
  for (final ms in [0, 50, 300]) {
    testMap('every tile on screen is asked for, your place known after $ms ms', (t) async {
      _here.wait = Duration(milliseconds: ms);
      final session = BoardSession(VesperLink('fake'), 'Fake');
      await t.pumpWidget(MaterialApp(home: MapScreen(session: session)));
      final map = t.widget<FlutterMap>(await open(t, find.byType(FlutterMap))).mapController!;
      await settle(t);
      expect(map.camera.zoom, 12);
      expect(map.camera.center.latitude, closeTo(40.02, 1e-6));
      final tiles = [for (final w in t.widgetList<Tile>(find.byType(Tile))) w.tileImage].where((i) => i.coordinates.z == 12);
      expect(tiles, isNotEmpty);
      expect(tiles.where((i) => i.loadStarted == null), isEmpty);
      await t.pumpWidget(const SizedBox());
      session.dispose();
      await settle(t, ms: 100);
    });
  }

  testWidgets('a tile missed with no signal is asked for again', (t) async {
    var asked = 0;
    final store = TileStore(Directory('${dir.path}/c'), Directory('${dir.path}/o'), fetch: (_) async {
      asked++;
      return null;
    });
    Future<bool> missed() async {
      final said = Completer<bool>();
      final l = ImageStreamListener((_, _) => said.complete(false), onError: (_, _) => said.complete(true));
      final i = StoreTileProvider(store, topoSource)
          .getImage(const TileCoordinates(1, 2, 12), TileLayer(urlTemplate: ''))
          .resolve(ImageConfiguration.empty)
        ..addListener(l);
      final r = await said.future;
      i.removeListener(l);
      await Future<void>.delayed(const Duration(milliseconds: 20));
      return r;
    }

    await t.runAsync(() async {
      expect(await missed(), isTrue);
      expect(await missed(), isTrue);
    });
    expect(asked, 2);
  });

  // Two boards' chats: the one used last has a repeater with a position
  Future<Map<String, String>> saved() async {
    Map<String, Object?> state(String name) => {
          'v': 1,
          'since': 5,
          'contacts': [
            {'k': 'ab' * 32, 'n': name, 't': 2, 'f': 0, 'p': -1, 'a': 1790000000, 'la': 40030000, 'lo': -105270000, 'm': 5}
          ],
          'channels': <Object>[],
          'convs': <String, Object>{},
        };
    for (final (id, name, days) in [('11' * 8, 'Old Tower', 9), ('22' * 8, 'Summit Relay', 1)]) {
      final f = File('${dir.path}/docs/chats/$id/state.json')..createSync(recursive: true);
      f.writeAsStringSync(jsonEncode(state(name)));
      f.setLastModifiedSync(DateTime.now().subtract(Duration(days: days)));
    }
    return files(dir);
  }

  testMap('without a board: the nodes saved from the last one, nothing written', (t) async {
    _here.wait = Duration.zero;
    SharedPreferences.setMockInitialValues({'last_board_id': 'x', 'last_board_name': 'Trail Deck', 'last_board_auto': false});
    final before = (await t.runAsync(saved))!;
    await t.pumpWidget(const MaterialApp(home: ConnectScreen()));
    await t.tap(await open(t, find.text('Map')));
    expect(await open(t, find.text('Summit Relay')), findsOneWidget);
    expect(find.text('Old Tower'), findsNothing);
    await t.tap(find.text('Summit Relay'));
    await settle(t);
    expect(find.text('Line of sight'), findsOneWidget);
    expect(find.text('Contact'), findsNothing); // (its page needs the board)
    await t.tapAt(const Offset(20, 100));
    await settle(t);
    await t.pageBack();
    await settle(t, ms: 1500);
    expect(find.text('Board over Wi-Fi'), findsOneWidget);
    expect(await t.runAsync(() async => files(dir)), before);
    expect(t.takeException(), isNull);
    await t.pumpWidget(const SizedBox());
  });

  testMap('opened while it connects to the last board: that is given up, and tried again next time', (t) async {
    _here.wait = Duration.zero;
    final ble = _Connecting();
    UniversalBle.setInstance(ble);
    SharedPreferences.setMockInitialValues({'last_board_id': 'x', 'last_board_name': 'Trail Deck', 'last_board_auto': true});
    await t.runAsync(saved);
    await t.pumpWidget(const MaterialApp(home: ConnectScreen()));
    await open(t, find.text('Connecting…'));
    await t.tap(find.text('Map'));
    await open(t, find.text('Summit Relay'));
    await settle(t, ms: 2000);
    expect(find.byType(MapScreen), findsOneWidget); // (no dashboard on top of it)
    expect(ble.given, isTrue);
    expect((await SharedPreferences.getInstance()).getBool('last_board_auto'), isTrue);
    await t.pageBack();
    await settle(t);
    expect(find.text('Connecting…'), findsNothing);
    await t.pumpWidget(const SizedBox());
  });

  testMap('no board yet: no Map row', (t) async {
    await t.pumpWidget(const MaterialApp(home: ConnectScreen()));
    await settle(t);
    expect(find.text('Board over Wi-Fi'), findsOneWidget);
    expect(find.text('Map'), findsNothing);
    await t.pumpWidget(const SizedBox());
  });

  test('no chats saved: none', () async => expect(await ChatStore.latest(root: dir), isNull));
}

// Every saved file and what's in it
Map<String, String> files(Directory d) => {
      for (final f in Directory('${d.path}/docs').listSync(recursive: true).whereType<File>()) f.path: f.readAsStringSync()
    };
