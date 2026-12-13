// The phone's position for the map ("you": distances, directions, line of sight). Asked for when
// the Map opens, followed only while the Map is open, never stored, sent or logged.

import 'dart:async';

import 'package:flutter/foundation.dart';
import 'package:geolocator/geolocator.dart';
import 'package:latlong2/latlong.dart';

enum LocState { starting, off, denied, deniedForever, approximate, ok }

class MyLocation extends ChangeNotifier {
  LocState state = LocState.starting;
  LatLng? position;
  double? accuracyM;
  StreamSubscription<Position>? _sub;
  bool _disposed = false;

  bool get usable => position != null && state == LocState.ok;

  void _set(LocState s) {
    state = s;
    if (!_disposed) notifyListeners();
  }

  Future<void> start() async {
    try {
      if (!await Geolocator.isLocationServiceEnabled()) return _set(LocState.off);
      var p = await Geolocator.checkPermission();
      if (p == LocationPermission.denied) p = await Geolocator.requestPermission();
      if (p == LocationPermission.deniedForever) return _set(LocState.deniedForever);
      if (p == LocationPermission.denied || p == LocationPermission.unableToDetermine) return _set(LocState.denied);
      final precise = await Geolocator.getLocationAccuracy();
      // (approximate is off by a km or more: fine for the map, not for line of sight)
      _set(precise == LocationAccuracyStatus.reduced ? LocState.approximate : LocState.ok);
      final last = await Geolocator.getLastKnownPosition();
      if (last != null) _take(last);
      await _sub?.cancel();
      _sub = Geolocator.getPositionStream(
        locationSettings: const LocationSettings(accuracy: LocationAccuracy.best, distanceFilter: 5),
      ).listen(_take, onError: (_) {});
    } catch (_) {
      _set(LocState.denied);
    }
  }

  void _take(Position p) {
    position = LatLng(p.latitude, p.longitude);
    accuracyM = p.accuracy;
    if (!_disposed) notifyListeners();
  }

  static Future<void> openSettings() => Geolocator.openAppSettings();
  static Future<void> openLocationSettings() => Geolocator.openLocationSettings();

  @override
  void dispose() {
    _disposed = true;
    _sub?.cancel();
    super.dispose();
  }
}
