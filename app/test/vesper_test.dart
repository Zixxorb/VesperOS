// The settings protocol against a fake board that answers as the firmware does
// (src/companion_ui/ui_vesper_cli.inc), including option lists split over several replies.

import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:vesper/link.dart';
import 'package:vesper/session.dart';
import 'package:vesper/vesper.dart';

class FakeBoard extends VesperLink {
  FakeBoard() : super('fake');
  final sent = <String>[];
  final colors = List.generate(30, (i) => 'Color number $i');
  final values = {'style': 0, 'color': 3, 'brightness': 80, 'aod': 1};

  @override
  Future<String> cli(String command) async {
    sent.add(command);
    final c = command.substring('vesper '.length);
    if (c == 'info') return 'api=1 ver=1.5.0 board=T-Display-SF32 n=5';
    final p = c.split(' ');
    if (p[0] == 'key') {
      switch (int.parse(p[1])) {
        case 0:
          return '0|color|Screen|Theme color|e|${values['color']}|${colors.length}';
        case 1:
          return '1|style|Screen|Style|e|${values['style']}|2';
        case 2:
          return '2|brightness|Screen|Brightness|p|${values['brightness']}|10-100';
        case 3:
          return '3|aod|Screen|Always-on display|b|${values['aod']}|2';
        case 4:
          return '4|rotation|-'; // not on this board
      }
    }
    if (p[0] == 'opt') {
      final names = p[1] == '0' ? colors : ['Normal', 'Glass'];
      final from = int.parse(p[2]);
      var reply = '$from|';
      for (var k = from; k < names.length; k++) {
        final add = (k > from ? ';' : '') + names[k];
        if (reply.length + add.length >= 150) break;
        reply += add;
      }
      return reply;
    }
    if (p[0] == 'set') {
      if (!values.containsKey(p[1])) return 'err no such setting';
      values[p[1]] = int.parse(p[2]);
      return 'ok ${p[2]}';
    }
    if (p[0] == 'get' && values.containsKey(p[1])) return '${values[p[1]]}';
    return 'err vesper: info, key, opt, get, set';
  }
}

void main() {
  test('Settings groups follow the board\'s order, unknown ones last', () {
    final session = BoardSession(FakeBoard(), 'Fake');
    Setting st(String key, String group) =>
        Setting(index: 0, key: key, group: group, label: key, type: SettingType.toggle, value: 0, min: 0, max: 1);
    session.settings = [st('a', 'Display'), st('b', 'Later'), st('c', 'Radio'), st('d', 'Display')];
    expect(session.groups, ['Radio', 'Display', 'Later']);
    expect(session.inGroup('Display').map((s) => s.key), ['a', 'd']);
  });

  test('reads the board\'s settings, options over several replies', () async {
    final board = FakeBoard();
    final v = Vesper(board);
    final info = await v.info();
    expect(info.api, 1);
    expect(info.version, '1.5.0');
    expect(info.count, 5);
    final s = await v.loadSettings(info.count);
    expect(s.map((x) => x.key), ['color', 'style', 'brightness', 'aod']); // rotation: not on it
    expect(s[0].type, SettingType.choice);
    expect(s[0].options, board.colors); // all 30, in order
    expect(board.sent.where((c) => c.startsWith('vesper opt 0')).length, greaterThan(1));
    expect(s[0].valueLabel, 'Color number 3');
    expect(s[2].type, SettingType.percent);
    expect([s[2].min, s[2].max], [10, 100]);
    expect(s[3].valueLabel, 'On');
  });

  test('reads a setting again after it was changed on the board', () async {
    final board = FakeBoard();
    final v = Vesper(board);
    final s = await v.loadSettings(4);
    expect(await v.refresh(s[2]), false); // unchanged
    board.values['brightness'] = 40; // changed on the board itself
    board.values['aod'] = 0;
    expect(await v.refresh(s[2]), true);
    expect(s[2].value, 40);
    expect(await v.refresh(s[3]), true);
    expect(s[3].valueLabel, 'Off');
  });

    test('changes a setting', () async {
    final board = FakeBoard();
    final v = Vesper(board);
    final s = await v.loadSettings(4);
    expect(await v.set(s[1], 1), 1);
    expect(board.values['style'], 1);
  });

  test('text and lists: read, typed, added and removed', () async {
    final board = _TextBoard();
    final v = Vesper(board);
    final s = await v.loadSettings(3);
    expect(s.map((x) => x.key), ['name', 'spam_words']); // key 2: a type this app doesn't know, skipped
    expect(s[0].type, SettingType.text);
    expect([s[0].text, s[0].max], ['My Node', 31]);
    await v.setText(s[0], 'New name here');
    expect([s[0].text, board.name], ['New name here', 'New name here']); // spaces and all
    expect(v.setText(s[0], 'bad,name'), throwsA(isA<VesperException>()));
    expect(s[1].type, SettingType.list);
    expect(s[1].items, ['spam|word', 'buy now']); // (an item may hold a '|')
    await v.addItem(s[1], 'free coins');
    expect(s[1].items, ['spam|word', 'buy now', 'free coins']);
    await v.removeItem(s[1], 0);
    expect(s[1].items, ['buy now', 'free coins']);
    expect(s[1].valueLabel, '2 of 16');
  });

  test('info: a board that takes Bluetooth updates says its build (ota=)', () async {
    final v = Vesper(_OtaBoard());
    final i = await v.info();
    expect([i.version, i.board, i.count, i.ota], ['1.6.0', 'T-Deck', 3, 'pm']);
    expect([i.id, i.wifi], [null, true]); // (a T-Deck from before id= and wifi=)
    final n = await Vesper(_OtaBoard(' id=pocketmesh wifi=1', 'PocketMesh')).info();
    expect([n.board, n.id, n.wifi], ['PocketMesh', 'pocketmesh', true]);
    expect((await Vesper(_OtaBoard(' id=pocketmesh', 'PocketMesh')).info()).wifi, isFalse);
    expect((await Vesper(FakeBoard()).info()).wifi, isFalse);
    expect((await Vesper(FakeBoard()).info()).ota, isNull);
  });

  test('an old board without the commands says so', () async {
    final v = Vesper(_OldBoard());
    expect(v.info(), throwsA(isA<NoVesperException>()));
    // a MeshCore from before the app's CLI command: an error frame
    expect(Vesper(_RefusingBoard()).info(), throwsA(isA<NoVesperException>()));
  });

  test('a board without Vesper: MeshCore\'s own settings, no error', () async {
    final s = BoardSession(_PlainBoard(), 'Tracker');
    await s.load();
    expect([s.plain, s.error, s.info], [true, null, null]);
    expect(s.settings, isEmpty);
    expect(s.groups, [...meshGroups, 'About']); // (About: the firmware, Update firmware)
    expect(s.takesUpdates, false);
    s.dispose();
  });
}

class _RefusingBoard extends VesperLink {
  _RefusingBoard() : super('older');
  @override
  Future<String> cli(String command) async => throw BoardRefused('The board refused the command (error 1)');
}

// MeshCore's own companion (a T1000-E, say): answers the app but not Vesper's commands
class _PlainBoard extends VesperLink {
  _PlainBoard() : super('plain') {
    openForTest = true;
  }
  @override
  Future<DeviceInfo> deviceQuery() async => DeviceInfo(9, 'v1.11.0', 'Seeed Tracker T1000-E');
  @override
  Future<SelfInfo> appStart() async => SelfInfo('Tracker', Uint8List(32));
  @override
  Future<String> cli(String command) async => 'Unknown command';
  // (the chats and the battery: no board behind this one)
  @override
  Future<void> writeFrame(Uint8List frame) async => throw LinkException('fake');
}

class _OldBoard extends VesperLink {
  _OldBoard() : super('old');
  @override
  Future<String> cli(String command) async => 'Unknown command';
}

class _OtaBoard extends VesperLink {
  final String more, board;
  _OtaBoard([this.more = '', this.board = 'T-Deck']) : super('ota');
  @override
  Future<String> cli(String command) async => 'api=1 ver=1.6.0 board=$board n=3 ota=pm$more';
}

// a board with a text setting, a list, and a setting of a kind this app doesn't know
class _TextBoard extends VesperLink {
  _TextBoard() : super('text');
  String name = 'My Node';
  final words = ['spam|word', 'buy now'];
  @override
  Future<String> cli(String command) async {
    final c = command.substring('vesper '.length);
    final sp = c.indexOf(' ');
    final verb = sp < 0 ? c : c.substring(0, sp);
    final rest = sp < 0 ? '' : c.substring(sp + 1);
    if (verb == 'key') {
      switch (int.parse(rest)) {
        case 0:
          return '0|name|System|Node name|t|${name.length}|31';
        case 1:
          return '1|spam_words|Messages|Hidden words|l|${words.length}|16';
        case 2:
          return '2|future|Extras|Something new|z|0|0';
      }
    }
    if (c == 'get name') return name;
    if (verb == 'set' && rest.startsWith('name ')) {
      final t = rest.substring(5).trim();
      if (t.contains(',')) return 'err Not allowed: [ ] \\ : , ? *';
      name = t;
      return 'ok $name';
    }
    if (verb == 'item') {
      final k = int.parse(rest.split(' ')[1]);
      return '$k|${words[k]}';
    }
    if (verb == 'add' && rest.startsWith('spam_words ')) {
      words.add(rest.substring(11));
      return 'ok ${words.length}';
    }
    if (verb == 'del' && rest.startsWith('spam_words ')) {
      words.removeAt(int.parse(rest.substring(11)));
      return 'ok ${words.length}';
    }
    return 'err vesper: info, key, opt, get, set, item, add, del';
  }
}
