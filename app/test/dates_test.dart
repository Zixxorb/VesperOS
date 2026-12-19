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
    expect(numericDate(t, monthFirstOverride: true), '12/18/2026');
    expect(numericDate(t, monthFirstOverride: false), '18/12/2026');
  });

  test('times as the phone\'s clock: 12 or 24 hours', () {
    expect(clockTime(DateTime(2026, 12, 18, 19, 11), use24Override: true), '19:11');
    expect(clockTime(DateTime(2026, 12, 18, 19, 11), use24Override: false), '7:11 PM');
    expect(clockTime(DateTime(2026, 12, 18, 0, 5), use24Override: false), '12:05 AM'); // midnight
    expect(clockTime(DateTime(2026, 12, 18, 12, 0), use24Override: false), '12:00 PM'); // noon
    expect(clockTime(DateTime(2026, 12, 18, 9, 3, 7), seconds: true, use24Override: false), '9:03:07 AM');
    expect(clockTime(DateTime(2026, 12, 18, 9, 3, 7), seconds: true, use24Override: true), '09:03:07');
  });
}
