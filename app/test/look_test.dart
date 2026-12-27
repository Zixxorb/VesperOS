// The app's looks: readable, kept, and picked from the sheet

import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';
import 'package:shared_preferences/shared_preferences.dart';
import 'package:vesper/look.dart';
import 'package:vesper/screens/evening.dart';
import 'package:vesper/screens/look_picker.dart';

double contrast(Color a, Color b) {
  final x = a.computeLuminance(), y = b.computeLuminance();
  return ((x > y ? x : y) + 0.05) / ((x > y ? y : x) + 0.05);
}

void main() {
  setUp(() => SharedPreferences.setMockInitialValues({}));
  tearDown(() => Look.now.value = Look.night);

  test('text is easy to read on every surface of every look', () {
    for (final l in Look.all) {
      for (final on in [l.background, l.card, l.bubble]) {
        expect(contrast(l.text, on), greaterThan(7), reason: '${l.name}: text');
        expect(contrast(l.text2, on), greaterThan(4.5), reason: '${l.name}: second text');
      }
      expect(contrast(l.accent, l.card), greaterThan(4.5), reason: '${l.name}: accent');
      expect(contrast(l.onAccent, l.accent), greaterThan(4.5), reason: '${l.name}: on the accent');
      expect(contrast(l.onAccent, l.alert), greaterThan(4.5), reason: '${l.name}: a badge');
    }
  });

  test('Night at first; a pick is kept; an unknown one is Night', () async {
    await Look.load();
    expect(Look.now.value, Look.night);
    await Look.pick(Look.afterglow);
    Look.now.value = Look.night;
    await Look.load();
    expect(Look.now.value, Look.afterglow);
    SharedPreferences.setMockInitialValues({'look': 'gone'});
    await Look.load();
    expect(Look.now.value, Look.night);
  });

  for (final text in [1.0, 2.0]) {
    testWidgets('the sheet: a tap switches it, text x$text', (t) async {
      t.view.physicalSize = const Size(360, 640);
      t.view.devicePixelRatio = 1;
      t.platformDispatcher.textScaleFactorTestValue = text;
      addTearDown(t.view.reset);
      addTearDown(t.platformDispatcher.clearTextScaleFactorTestValue);
      await t.pumpWidget(ValueListenableBuilder<Look>(
        valueListenable: Look.now,
        builder: (_, l, _) => MaterialApp(
          theme: l.theme,
          home: Builder(
              builder: (c) => Scaffold(body: TextButton(onPressed: () => showLookPicker(c), child: const Text('open')))),
        ),
      ));
      await t.tap(find.text('open'));
      await t.pumpAndSettle();
      await t.ensureVisible(find.text('Dusk'));
      await t.tap(find.text('Dusk'));
      await t.pumpAndSettle();
      expect(Look.now.value, Look.dusk);
      expect(Theme.of(t.element(find.text('App colors'))).colorScheme.surface, Look.dusk.background);
      expect(find.byIcon(Icons.check), findsOneWidget);
      expect(t.takeException(), isNull);
    });
  }

  testWidgets('the evening draws, small and wide', (t) async {
    for (final size in [const Size(320, 200), const Size(900, 330)]) {
      await t.pumpWidget(MaterialApp(home: Center(child: SizedBox.fromSize(size: size, child: const EveningScene(look: Look.dusk)))));
      expect(t.takeException(), isNull);
    }
  });
}
