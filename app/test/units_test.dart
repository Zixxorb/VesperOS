// Feet and miles, or meters: the words change, the numbers kept don't

import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';
import 'package:shared_preferences/shared_preferences.dart';
import 'package:vesper/screens/map_screen.dart';
import 'package:vesper/units.dart';

void main() {
  setUp(() => SharedPreferences.setMockInitialValues({}));
  tearDown(() => Units.feet.value = true);

  test('in words', () {
    Units.feet.value = false;
    expect([0.0, 950.0, 999.7, 1234.0, 12345.0].map(distanceText), ['0 m', '950 m', '1.00 km', '1.23 km', '12.3 km']);
    expect([heightText(1.5, fine: true), heightText(2, fine: true), heightText(1609.4), heightText(-0.2)],
        ['1.5 m', '2 m', '1609 m', '0 m']);
    Units.feet.value = true;
    expect([0.0, 100.0, 160.0, 1609.344, 16093.44, 16086.0].map(distanceText),
        ['0 ft', '328 ft', '525 ft', '1.00 mi', '10.0 mi', '10.0 mi']);
    expect([heightText(1.5, fine: true), heightText(3.048, fine: true), heightText(1609.344)], ['4.9 ft', '10 ft', '5280 ft']);
  });

  test('the choice is kept', () async {
    await Units.pick(false);
    Units.feet.value = true;
    await Units.load();
    expect(Units.feet.value, false);
  });

  // what the dialog gives back, in meters
  Future<double?> ask(WidgetTester t, double current, String? typed) async {
    double? got = -1;
    await t.pumpWidget(MaterialApp(
      home: Builder(
          builder: (c) => TextButton(onPressed: () async => got = await askAntennaHeight(c, 'Summit', current), child: const Text('go'))),
    ));
    await t.tap(find.text('go'));
    await t.pumpAndSettle();
    if (typed != null) await t.enterText(find.byType(TextField), typed);
    await t.tap(find.text('Save'));
    await t.pumpAndSettle();
    return got;
  }

  testWidgets('an antenna in feet is kept in meters', (t) async {
    Units.feet.value = true;
    expect(await ask(t, 1.5, '30'), closeTo(9.144, 1e-9));
    expect(await ask(t, 1.5, null), 1.5); // (just Save: not 4.9 ft's 1.494)
    expect(await ask(t, 1.5, '984'), closeTo(299.92, 0.01));
    expect(await ask(t, 1.5, '985'), -1); // (over 300 m: still asking)
    expect(find.text('A height from 0 to 984 ft'), findsOneWidget);
    await t.tap(find.text('Cancel'));
    await t.pumpAndSettle();
  });

  testWidgets('and in meters', (t) async {
    Units.feet.value = false;
    expect(await ask(t, 1.5, '9,5'), 9.5);
    expect(await ask(t, 7, null), 7);
  });
}
