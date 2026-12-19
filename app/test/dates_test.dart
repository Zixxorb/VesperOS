// Dates as the phone's region writes them (dates.dart): month first in the US.

import 'package:flutter_test/flutter_test.dart';
import 'package:vesper/dates.dart';

void main() {
  test('month first in the US, day first elsewhere', () {
    final t = DateTime(2026, 12, 18, 19, 11);
    expect(numericDay(t, monthFirstOverride: true), '12/18');
    expect(numericDay(t, monthFirstOverride: false), '18/12');
    expect(shortDay(DateTime(2026, 12, 3), monthFirstOverride: true), 'Dec 3');
    expect(shortDay(DateTime(2026, 12, 3), monthFirstOverride: false), '3 Dec');
    // the test runner's region is the US's (en_US)
    expect(numericDay(t), '12/18');
  });
}
