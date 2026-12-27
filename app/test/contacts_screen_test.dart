// The Contacts screen's four tabs on a phone's width, at normal and large text

import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';
import 'package:vesper/link.dart';
import 'package:vesper/screens/contacts_screen.dart';
import 'package:vesper/session.dart';

void main() {
  for (final text in [1.0, 1.3, 2.0]) {
    testWidgets('the tabs fit, text x$text', (t) async {
      t.view.physicalSize = const Size(360, 780);
      t.view.devicePixelRatio = 1;
      t.platformDispatcher.textScaleFactorTestValue = text;
      addTearDown(t.view.reset);
      addTearDown(t.platformDispatcher.clearTextScaleFactorTestValue);
      final session = BoardSession(VesperLink('fake'), 'Fake');
      await t.pumpWidget(MaterialApp(home: ContactsScreen(session: session)));
      await t.pump();
      expect(t.takeException(), isNull); // (an overflow is one)
      final tabs = t.widgetList(find.byType(Tab)).length;
      expect(tabs, 4);
      final name = t.getRect(find.text('Repeaters')), next = t.getRect(find.text('Rooms'));
      expect(name.right, lessThan(next.left));
      await t.pumpWidget(const SizedBox());
      session.dispose();
    });
  }
}
