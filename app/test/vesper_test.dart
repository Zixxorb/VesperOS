// The settings protocol against a fake board that answers as the firmware does
// (src/companion_ui/ui_vesper_cli.inc), including option lists split over several replies.

import 'package:flutter_test/flutter_test.dart';
import 'package:vesper/link.dart';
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
    return 'err vesper: info, key, opt, get, set';
  }
}

void main() {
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

  test('changes a setting', () async {
    final board = FakeBoard();
    final v = Vesper(board);
    final s = await v.loadSettings(4);
    expect(await v.set(s[1], 1), 1);
    expect(board.values['style'], 1);
  });

  test('an old board without the commands says so', () async {
    final v = Vesper(_OldBoard());
    expect(v.info(), throwsA(isA<VesperException>()));
  });
}

class _OldBoard extends VesperLink {
  _OldBoard() : super('old');
  @override
  Future<String> cli(String command) async => 'Unknown command';
}
