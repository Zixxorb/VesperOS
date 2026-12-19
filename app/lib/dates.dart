// Dates the way the phone's region writes them: month first in the US (12/18, Dec 18), day first
// almost everywhere else (18/12, 18 Dec). (Until 2026-12-19 always day first: "backwards" in the US.)
// Times as the phone's clock shows them: 12 or 24 hours (its Date and time setting; until
// 2026-12-19 always 24).

import 'dart:ui' show PlatformDispatcher;

// the regions that write the month first
const _monthFirstRegions = {'US', 'PH', 'FM', 'MH', 'PW', 'GU', 'AS', 'MP', 'PR', 'VI', 'UM'};

bool get monthFirst => _monthFirstRegions.contains(PlatformDispatcher.instance.locale.countryCode ?? 'US');

const _months = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];

// "12/18" or "18/12"
String numericDay(DateTime t, {bool? monthFirstOverride}) =>
    (monthFirstOverride ?? monthFirst) ? '${t.month}/${t.day}' : '${t.day}/${t.month}';

// "Dec 18" or "18 Dec"
String shortDay(DateTime t, {bool? monthFirstOverride}) =>
    (monthFirstOverride ?? monthFirst) ? '${_months[t.month - 1]} ${t.day}' : '${t.day} ${_months[t.month - 1]}';

// "12/18/2026" or "18/12/2026"
String numericDate(DateTime t, {bool? monthFirstOverride}) =>
    '${numericDay(t, monthFirstOverride: monthFirstOverride)}/${t.year}';

// the phone's 24-hour setting
bool get use24h => PlatformDispatcher.instance.alwaysUse24HourFormat;

// "19:11" or "7:11 PM" (seconds: "7:11:05 PM")
String clockTime(DateTime t, {bool seconds = false, bool? use24Override}) {
  String two(int v) => v.toString().padLeft(2, '0');
  final s = seconds ? ':${two(t.second)}' : '';
  if (use24Override ?? use24h) return '${two(t.hour)}:${two(t.minute)}$s';
  final h = t.hour % 12 == 0 ? 12 : t.hour % 12;
  return '$h:${two(t.minute)}$s ${t.hour < 12 ? 'AM' : 'PM'}';
}
