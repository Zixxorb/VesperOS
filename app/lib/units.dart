// Heights and distances in words: feet and miles, or meters and kilometers. Only the words: every
// number the app keeps, reads from the maps or works with stays in meters.

import 'package:flutter/foundation.dart';
import 'package:shared_preferences/shared_preferences.dart';

const _mPerFt = 0.3048, _mPerMi = 1609.344;

class Units {
  // At first by the phone's region, as the date order (dates.dart)
  static bool get _regionFeet => const {'US', 'LR', 'MM'}.contains(PlatformDispatcher.instance.locale.countryCode ?? 'US');

  static final ValueNotifier<bool> feet = ValueNotifier(_regionFeet);
  static const _key = 'units_feet';

  static Future<void> load() async {
    try {
      feet.value = (await SharedPreferences.getInstance()).getBool(_key) ?? _regionFeet;
    } catch (e) {
      debugPrint('Units: $e');
    }
  }

  static Future<void> pick(bool ft) async {
    feet.value = ft;
    await (await SharedPreferences.getInstance()).setBool(_key, ft);
  }
}

String get heightUnit => Units.feet.value ? 'ft' : 'm';

// meters -> the number shown, and back (what's typed for an antenna)
double heightShown(double m) => Units.feet.value ? m / _mPerFt : m;
double heightMeters(double shown) => Units.feet.value ? shown * _mPerFt : shown;

// A height without its unit, whole; [fine]: a decimal when it has one (an antenna's)
String heightNumber(double m, {bool fine = false}) {
  final s = heightShown(m).toStringAsFixed(fine ? 1 : 0);
  return s.endsWith('.0') ? s.substring(0, s.length - 2) : (s == '-0' ? '0' : s);
}

String heightText(double m, {bool fine = false}) => '${heightNumber(m, fine: fine)} $heightUnit';

String distanceText(double m) {
  if (Units.feet.value) {
    final mi = m / _mPerMi;
    if (mi < 0.1) return '${(m / _mPerFt).round()} ft';
    return '${mi.toStringAsFixed(mi < 9.995 ? 2 : 1)} mi';
  }
  if (m < 999.5) return '${m.round()} m';
  return '${(m / 1000).toStringAsFixed(m < 9995 ? 2 : 1)} km';
}
