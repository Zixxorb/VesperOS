// Dates the way the phone's region writes them: month first in the US (12/18, Dec 18), day first
// almost everywhere else (18/12, 18 Dec). (Until 2026-12-19 always day first: "backwards" in the US.)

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
