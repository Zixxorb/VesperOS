// The T-Deck over Wi-Fi screen: what it asks for, that nothing is installed without the logs, a
// genuine file and the confirmation, and what it says when an update is cut off.

import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';

import 'package:cryptography/cryptography.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';
import 'package:shared_preferences/shared_preferences.dart';
import 'package:vesper/screens/wifi_screen.dart';
import 'package:vesper/wifi_remote.dart';

import 'vup_check_test.dart' show signed;

class FakeRemote implements WifiRemote {
  final done = <String>[];
  WifiRemoteException? updateFails, listFails, cardFails;
  @override
  bool updateOpen = false;

  @override
  Future<RemoteFile> file(String command, {void Function(int, int)? progress}) async {
    done.add(command);
    return switch (command) {
      'cat /sf32_log' => RemoteFile(utf8.encode('1798300000|Froze: whole chip (RTC watchdog)\x1f4,3870,-1,-1,34,1,1,80,at: sd\n')),
      'cat /sf32_froze' => RemoteFile(utf8.encode('Froze: whole chip, at: sd\n-1.2 sleep on\n')),
      'cat /contacts3' => RemoteFile(Uint8List(10)),
      'cat /sf32_wifi' => const RemoteFile(null, 'ERR refused'),
      _ => const RemoteFile(null),
    };
  }

  @override
  Future<List<String>> lines(String command, {void Function(int)? progress}) async {
    done.add(command);
    if (command == 'ls' && listFails != null) throw listFails!;
    if (command == 'sdls /vesper' && cardFails != null) throw cardFails!;
    return command == 'ls' ? ['/contacts3 10', '/sf32_wifi 90'] : [];
  }

  @override
  Future<void> update(Uint8List image, List<int> sha256, {void Function(int, int)? sent, void Function()? checking}) async {
    done.add('ota ${image.length}');
    if (updateFails != null) {
      updateOpen = true;
      throw updateFails!;
    }
  }

  @override
  Future<void> close({bool polite = true}) async => done.add('close');
  @override
  Future<void> cancel() async {}
  @override
  dynamic noSuchMethod(Invocation i) => super.noSuchMethod(i);
}

void main() {
  late Directory dir;
  late FakeRemote remote;
  late Uint8List vup;
  late List<int> pub;
  var connects = 0;
  final saved = <String, String>{};

  setUp(() async {
    SharedPreferences.setMockInitialValues({});
    dir = await Directory.systemTemp.createTemp('vesper-test');
    remote = FakeRemote();
    connects = 0;
    saved.clear();
    final key = await Ed25519().newKeyPair();
    pub = (await key.extractPublicKey()).bytes;
    vup = await signed(key, variant: 'arduino');
  });
  tearDown(() => dir.delete(recursive: true));

  Future<void> settle(WidgetTester t) async {
    for (var i = 0; i < 25; i++) {
      await t.runAsync(() => Future<void>.delayed(const Duration(milliseconds: 8)));
      await t.pump(const Duration(milliseconds: 50));
    }
  }

  Future<void> open(WidgetTester t, {bool noStorage = false}) async {
    t.view.physicalSize = const Size(1080, 7000); // (tall: the whole list is built)
    t.view.devicePixelRatio = 2.6;
    addTearDown(t.view.reset);
    await t.pumpWidget(MaterialApp(
      home: WifiScreen(
        connect: (a, k, onSocket) async {
          connects++;
          onSocket(remote);
          return remote;
        },
        pickFile: () async => ('vesper.vup', vup),
        saveFile: (n, b) async {
          saved[n] = utf8.decode(b);
          return true;
        },
        storage: () async => noStorage ? throw const FileSystemException('full') : dir,
        publicKey: pub,
      ),
    ));
    await settle(t);
  }

  Future<void> tap(WidgetTester t, String label) async {
    await t.tap(find.text(label));
    await settle(t);
  }

  Future<void> type(WidgetTester t, {String address = '192.168.43.77', String key = 'ABCD-EFGH-JKMN'}) async {
    await t.enterText(find.byType(TextField).at(0), address);
    await t.enterText(find.byType(TextField).at(1), key);
    await t.pump();
  }

  FilledButton install(WidgetTester t) =>
      t.widget<FilledButton>(find.ancestor(of: find.text('Install 1.6.0'), matching: find.bySubtype<FilledButton>()));

  testWidgets('a wrong address or key isn\'t tried', (t) async {
    await open(t);
    await type(t, address: '8.8.8.8', key: 'ABCD-EFGH-JKM0');
    await tap(t, 'Read logs');
    expect(connects, 0);
    expect(find.textContaining('The Address on the T-Deck'), findsOneWidget);
    expect(find.textContaining('The Key never has'), findsOneWidget);
  });

  testWidgets('the logs first, then a genuine file, then the confirmation', (t) async {
    await open(t);
    await type(t);
    await tap(t, 'Choose a file');
    expect(find.text('Vesper 1.6.0, standard build'), findsOneWidget);
    expect(install(t).onPressed, isNull); // (no logs yet)
    await tap(t, 'Read logs');
    expect(find.text('Froze: whole chip (RTC watchdog)'), findsOneWidget);
    expect(find.text('Freeze note'), findsOneWidget);
    await tap(t, 'Save to a file');
    expect(saved.values.single, contains('-1.2 sleep on'));
    // the key isn't kept anywhere; the address is
    final prefs = await SharedPreferences.getInstance();
    expect(prefs.getKeys(), {'wifi_remote_address'});

    await tap(t, 'Install 1.6.0');
    expect(find.textContaining('standard build'), findsWidgets);
    await tap(t, 'Cancel');
    expect(remote.done, isNot(contains('ls')));
    expect(connects, 1);
    await tap(t, 'Install 1.6.0');
    await tap(t, 'Install');
    expect(remote.done.sublist(remote.done.indexOf('ls')), ['ls', 'cat /contacts3', 'cat /sf32_wifi', 'ota 5000', 'close']);
    expect(find.textContaining('on trial'), findsOneWidget);
    expect(Directory('${dir.path}/tdeck_backups').listSync().length, 1);

    // a new key (it has restarted since): the logs again first
    expect(find.text('Install 1.6.0'), findsNothing);
    expect(t.widget<TextField>(find.byType(TextField).at(1)).controller!.text, isEmpty);
    await type(t, key: 'PQRS-TUVW-XYZ2');
    await tap(t, 'Choose a file');
    expect(install(t).onPressed, isNull);
  });

  testWidgets('a failing microSD card: said, and it can still be updated', (t) async {
    remote.cardFails = const WifiRemoteException(WifiRemoteError.timeout, 'The T-Deck stopped answering.');
    await open(t);
    await type(t);
    await tap(t, 'Read logs');
    expect(find.text('Freeze note'), findsOneWidget);
    expect(find.textContaining('couldn\'t all be read: The T-Deck stopped answering.'), findsOneWidget);
    await tap(t, 'Choose a file');
    expect(install(t).onPressed, isNotNull);
    await tap(t, 'Install 1.6.0');
    expect(find.textContaining('They stay on the card'), findsOneWidget);
  });

  testWidgets('no copy of the logs kept: saved by hand before an update', (t) async {
    await open(t, noStorage: true);
    await type(t);
    await tap(t, 'Read logs');
    await tap(t, 'Choose a file');
    expect(install(t).onPressed, isNull);
    expect(find.textContaining('Save or copy the logs first'), findsOneWidget);
    await tap(t, 'Save to a file');
    expect(install(t).onPressed, isNotNull);
  });

  testWidgets('no backup, no update', (t) async {
    await open(t);
    await type(t);
    await tap(t, 'Read logs');
    await tap(t, 'Choose a file');
    remote.listFails = const WifiRemoteException(WifiRemoteError.dropped, 'Lost.');
    await tap(t, 'Install 1.6.0');
    await tap(t, 'Install');
    expect(find.textContaining('The backup failed, so nothing was installed'), findsOneWidget);
    expect(remote.done.any((c) => c.startsWith('ota')), isFalse);
  });

  testWidgets('cut off: says what to do, and won\'t use that key again', (t) async {
    await open(t);
    await type(t);
    await tap(t, 'Read logs');
    await tap(t, 'Choose a file');
    remote.updateFails = const WifiRemoteException(WifiRemoteError.dropped, 'The connection to the T-Deck was lost.');
    await tap(t, 'Install 1.6.0');
    await tap(t, 'Install');
    expect(find.textContaining('still runs the firmware it had'), findsOneWidget);
    final before = connects;
    await tap(t, 'Read them again');
    expect(connects, before);
    expect(find.textContaining('The last update was cut off'), findsOneWidget);
  });

  testWidgets('a file that isn\'t genuine can\'t be installed', (t) async {
    vup[300] ^= 1;
    await open(t);
    await type(t);
    await tap(t, 'Read logs');
    await tap(t, 'Choose a file');
    expect(find.textContaining('damaged'), findsOneWidget);
    expect(find.text('Install 1.6.0'), findsNothing);
  });

  testWidgets('logs from before are offered again', (t) async {
    await open(t);
    await type(t);
    await tap(t, 'Read logs');
    await t.pumpWidget(const SizedBox());
    await open(t);
    expect(find.text('Logs read before'), findsOneWidget);
    await tap(t, 'Save');
    expect(saved.values.single, contains('-1.2 sleep on'));
  });
}
