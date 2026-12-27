// The theme colors' dots are the board's own colors

import 'dart:io';

import 'package:flutter_test/flutter_test.dart';
import 'package:vesper/board_themes.dart';

void main() {
  test('every theme of the board has its dot, in its accent', () {
    final src = File('../src/companion_ui/ui_screens.inc').readAsStringSync();
    final table = src.substring(src.indexOf('static const UITheme THEMES[] = {'), src.indexOf('static const int NUM_THEMES'));
    final rows = RegExp(r'^  \{"([^"]+)",\s*RGB\(0x(\w\w), 0x(\w\w), 0x(\w\w)\)', multiLine: true).allMatches(table).toList();
    expect(rows.length, '\n  {"'.allMatches(table).length);
    expect(rows.length, greaterThan(15));
    for (final r in rows) {
      final name = r[1]!;
      expect(themeDot(name), isNotNull, reason: name);
      if (name == 'Rainbow') continue;
      expect(boardThemes[name]?.toARGB32(), int.parse('FF${r[2]}${r[3]}${r[4]}', radix: 16), reason: name);
    }
    expect(boardThemes.length, rows.length - 1); // (Rainbow: a hue a page)
    expect(themeDot('Something new'), isNull);
  });
}
