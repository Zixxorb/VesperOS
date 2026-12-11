// A connected board, shared by every screen: what it said about itself, Vesper's settings, and
// the changes sent to it. Screens listen (ChangeNotifier) and ask for a fresh reading when they
// come up (the board doesn't tell the app when something is changed on the board itself).

import 'dart:async';

import 'package:material_ui/material_ui.dart';

import 'link.dart';
import 'vesper.dart';

// The board's Settings groups, in the board's order (2026-12-10): the app's Settings shows the
// same ones, so a setting is where it is on the board. A group the board adds later goes at the end.
const settingsGroups = [
  'Radio', 'Connections', 'Messages', 'Sound', 'Display', 'Clock', 'Modes', 'Battery', 'Safety',
  'Extras', 'System',
];

class BoardSession extends ChangeNotifier {
  final VesperLink link;
  final String fallbackName;
  late final Vesper vesper = Vesper(link);

  DeviceInfo? device;
  SelfInfo? self;
  VesperInfo? info;
  Battery? battery;
  List<Setting>? settings;
  String? error; // loading failed (null while fine)
  bool lost = false; // the link dropped
  int done = 0, total = 0; // settings read so far
  final Set<String> busy = {}; // settings being sent
  bool _refreshing = false;
  StreamSubscription<void>? _lostSub;

  BoardSession(this.link, this.fallbackName) {
    _lostSub = link.onDisconnected.listen((_) {
      lost = true;
      notifyListeners();
    });
  }

  String get name => self?.name ?? fallbackName;

  // The groups that have something in them, in the board's order.
  List<String> get groups {
    final out = <String>[];
    final have = {for (final s in settings ?? <Setting>[]) s.group};
    for (final g in settingsGroups) {
      if (have.contains(g)) out.add(g);
    }
    for (final s in settings ?? <Setting>[]) {
      if (!out.contains(s.group)) out.add(s.group);
    }
    return out;
  }

  List<Setting> inGroup(String g) => [for (final s in settings ?? <Setting>[]) if (s.group == g) s];

  @override
  void dispose() {
    _lostSub?.cancel();
    super.dispose();
  }

  Future<void> load() async {
    error = null;
    settings = null;
    done = 0;
    total = 0;
    notifyListeners();
    try {
      device = await link.deviceQuery();
      self = await link.appStart();
      final i = await vesper.info();
      if (i.api > Vesper.supportedApi) {
        throw VesperException('This board\'s Vesper is newer than this app: update the app.');
      }
      info = i;
      try {
        battery = await link.battery();
      } catch (_) {}
      total = i.count;
      notifyListeners();
      settings = await vesper.loadSettings(i.count, progress: (d, t) {
        done = d;
        notifyListeners();
      });
    } catch (e) {
      error = '$e';
    }
    notifyListeners();
  }

  // The board's own details again: name, radio, battery (the dashboard, coming back to it).
  Future<void> refreshSelf() async {
    if (!link.isOpen || _refreshing) return;
    _refreshing = true;
    try {
      self = await link.appStart();
      battery = await link.battery();
    } catch (_) {
      // (missed: the next look reads again; a lost link shows its own message)
    } finally {
      _refreshing = false;
      notifyListeners();
    }
  }

  // One group's settings as the board has them now. A setting being sent is left alone.
  Future<void> refreshGroup(String group) async {
    if (settings == null || _refreshing || !link.isOpen) return;
    _refreshing = true;
    var hours = false;
    try {
      for (final s in inGroup(group)) {
        if (busy.contains(s.key)) continue;
        final changed = await vesper.refresh(s);
        if (changed && s.key == 'format') hours = true; // the night hours' labels follow 12 / 24 h
      }
      if (hours) await _reloadHourOptions();
    } catch (_) {
      // (as above)
    } finally {
      _refreshing = false;
      notifyListeners();
    }
  }

  // A value change: shown at once, put back if the board says no. Throws the board's reason.
  Future<void> change(Setting s, int value) async {
    final old = s.value;
    s.value = value;
    busy.add(s.key);
    notifyListeners();
    try {
      s.value = await vesper.set(s, value);
      if (s.key == 'format') await _reloadHourOptions();
      if (s.key == 'style') await _reloadValue('color'); // each style keeps its own colour
    } catch (e) {
      s.value = old;
      rethrow;
    } finally {
      busy.remove(s.key);
      notifyListeners();
    }
  }

  // A text or list change; throws the board's reason.
  Future<void> run(Setting s, Future<void> Function() f) async {
    busy.add(s.key);
    notifyListeners();
    try {
      await f();
      if (s.key == 'name') self = await link.appStart(); // (the dashboard's title)
    } finally {
      busy.remove(s.key);
      notifyListeners();
    }
  }

  Future<void> _reloadValue(String key) async {
    for (final s in settings ?? <Setting>[]) {
      if (s.key == key) await vesper.reloadValue(s);
    }
  }

  Future<void> _reloadHourOptions() async {
    for (final s in settings ?? <Setting>[]) {
      if (s.key == 'night_from' || s.key == 'night_until') await vesper.reloadOptions(s);
    }
  }
}

// Calls [onResume] when the app comes back to the front (a screen's fresh reading).
class ResumeWatcher with WidgetsBindingObserver {
  final VoidCallback onResume;
  ResumeWatcher(this.onResume) {
    WidgetsBinding.instance.addObserver(this);
  }
  void dispose() => WidgetsBinding.instance.removeObserver(this);
  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    if (state == AppLifecycleState.resumed) onResume();
  }
}
