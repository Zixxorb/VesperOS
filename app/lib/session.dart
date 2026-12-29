// A connected board, shared by every screen: what it said about itself, Vesper's settings, and
// the changes sent to it. Screens listen (ChangeNotifier) and ask for a fresh reading when they
// come up (the board doesn't tell the app when something is changed on the board itself).

import 'dart:async';
import 'dart:math';

import 'package:material_ui/material_ui.dart';

import 'chats.dart';
import 'platform.dart';
import 'remote.dart';
import 'update.dart';
import 'link.dart';
import 'vesper.dart';

// The board's Settings groups, in the board's order (2026-12-10): the app's Settings shows the
// same ones, so a setting is where it is on the board. A group the board adds later goes at the end.
const settingsGroups = [
  'Radio', 'Connections', 'Messages', 'Sound', 'Display', 'Clock', 'Modes', 'Battery', 'Safety',
  'Extras', 'System', 'About',
];

// The groups that hold MeshCore's own settings (the radio, position, adding contacts)
const meshGroups = ['Radio', 'Connections', 'Messages'];

class BoardSession extends ChangeNotifier {
  final VesperLink link;
  final String fallbackName;
  late final Vesper vesper = Vesper(link);
  late final ChatsController chats = ChatsController(link)..cliReplies = (p, t) => remote.cliReply(p, t);
  late final RemoteController remote = RemoteController(link); // (repeaters and rooms: log in, status, ...)

  DeviceInfo? device;
  SelfInfo? self;
  VesperInfo? info; // null on a board without Vesper ([plain])
  bool plain = false; // the board runs MeshCore without Vesper: MeshCore's own settings only
  Battery? battery;
  int? batteryPercent; // (null: the board says only its voltage)
  List<Setting>? settings;
  String? error; // loading failed (null while fine)
  bool lost = false; // the link is down
  bool reconnecting = false; // ...and being tried again (up to [reconnectFor])
  bool gaveUp = false; // ...and the tries ran out ("Disconnected", Try again)
  bool leaving = false; // the user left the board: nothing reconnects
  final Duration reconnectFor; // the user's choice, 2026-12-13: 5 minutes, then "Disconnected"
  final List<Duration> retryGaps; // between tries; the last one repeats
  int done = 0, total = 0; // settings read so far
  final Set<String> busy = {}; // settings being sent
  bool _refreshing = false;
  StreamSubscription<void>? _lostSub;

  BoardSession(this.link, this.fallbackName,
      {this.reconnectFor = const Duration(minutes: 5),
      this.retryGaps = const [
        Duration(seconds: 1), Duration(seconds: 3), Duration(seconds: 5), Duration(seconds: 10), Duration(seconds: 15),
        Duration(seconds: 20),
      ]}) {
    _lostSub = link.onDisconnected.listen((_) {
      lost = true;
      // (one notice, already "reconnecting": lost && !reconnecting is what keep_alive.dart once
      // took for giving up, stopping the service on every drop)
      if (leaving || _disposed) {
        notifyListeners();
      } else {
        reconnect();
      }
    });
  }

  // ---- Reconnecting (the link dropped: out of range, the board restarted or was flashed) ----

  int _reconnectRun = 0;

  static const quickTries = 3; // then Android's Bluetooth waits for the board (autoConnect)

  // Tries the same board again until it's back or [reconnectFor] has gone by ("Try again" starts
  // a new round): a few quick tries (a restart), then Android waits for the board itself for the
  // rest of the time. Back: everything read again (the chats only what changed).
  Future<void> reconnect() async {
    if (leaving || !lost || reconnecting || _disposed) return;
    final run = ++_reconnectRun;
    reconnecting = true;
    gaveUp = false;
    notifyListeners();
    final end = DateTime.now().add(reconnectFor);
    var n = 0;
    var back = false;
    while (!back && run == _reconnectRun && !leaving && !_disposed) {
      final gap = retryGaps[min(n++, retryGaps.length - 1)];
      if (DateTime.now().add(gap).isAfter(end)) break;
      await Future<void>.delayed(gap);
      if (run != _reconnectRun || leaving || _disposed) return;
      final left = end.difference(DateTime.now());
      final wait = n > quickTries;
      try {
        // (iOS keeps looking for as long as it's let, and wakes the app when the board shows up; the
        // app's own timers stop in the background, so it waits from the first try on. Not autoConnect
        // there: iOS would then reconnect by itself later, without the board's services.)
        await link.reopen(autoConnect: wait && !onIos, timeout: wait || onIos ? left : const Duration(seconds: 15));
        back = true;
      } catch (e) {
        // (the reason, in the phone's log for a USB look; the board's address left out)
        debugPrint('Vesper reconnect: try $n failed: ${'$e'.replaceAll(RegExp(r'([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}'), '<board>')}');
        if (DateTime.now().isAfter(end)) break;
      }
    }
    if (run != _reconnectRun || _disposed) return;
    reconnecting = false;
    if (!back || leaving) {
      gaveUp = !leaving;
      notifyListeners(); // (given up: "Disconnected", Try again)
      return;
    }
    lost = false;
    error = null;
    notifyListeners();
    await _readAgain();
  }

  // The user left (Back) or gave up: no more tries
  void stopReconnecting() {
    _reconnectRun++;
    if (reconnecting) {
      reconnecting = false;
      notifyListeners();
    }
  }

  // After a reconnect: the board's details, the chats (what changed), Vesper's info; the
  // settings already read are kept (each Settings page reads its group again when opened).
  Future<void> _readAgain() async {
    await link.setFast(true); // (the fast rhythm while it reads: link.dart)
    try {
      device = await link.deviceQuery();
      self = await link.appStart();
      try {
        await chats.start(self!, device);
      } catch (_) {}
      final i = info = await _readInfo();
      unawaited(checkRelease());
      try {
        await _readBattery();
      } catch (_) {}
      if (i == null) {
        settings = [];
      } else if (settings == null || settings!.isEmpty) {
        // (empty: it was a board without Vesper until now)
        total = i.count;
        notifyListeners();
        settings = await vesper.loadSettings(i.count, progress: (d, t) {
          done = d;
          notifyListeners();
        });
      }
    } catch (e) {
      if (link.isOpen) error = '$e';
    }
    await link.setFast(false);
    if (!_disposed) notifyListeners();
  }

  String get name => self?.name ?? fallbackName;

  // The groups that have something in them, in the board's order.
  List<String> get groups {
    final out = <String>[];
    final have = {for (final s in settings ?? <Setting>[]) s.group};
    if (self != null) have.addAll(meshGroups); // (MeshCore's own rows: settings_screen.dart)
    if (self != null) have.add('About'); // (the firmware and its updates: settings_screen.dart)
    for (final g in settingsGroups) {
      if (have.contains(g)) out.add(g);
    }
    for (final s in settings ?? <Setting>[]) {
      if (!out.contains(s.group)) out.add(s.group);
    }
    return out;
  }

  List<Setting> inGroup(String g) => [for (final s in settings ?? <Setting>[]) if (s.group == g) s];

  bool _disposed = false;

  @override
  void notifyListeners() {
    if (!_disposed) super.notifyListeners();
  }

  @override
  void dispose() {
    _disposed = true;
    leaving = true;
    _reconnectRun++;
    _lostSub?.cancel();
    chats.dispose();
    remote.dispose();
    super.dispose();
  }

  Future<void> load() async {
    error = null;
    settings = null;
    done = 0;
    total = 0;
    notifyListeners();
    await link.setFast(true); // (the fast rhythm while it reads: link.dart)
    try {
      device = await link.deviceQuery();
      self = await link.appStart();
      // the chats first (what the user is waiting for; its progress shows on the dashboard and in
      // Chats), then Vesper's settings. (Read after the settings, the sync had usually finished
      // unseen by the time Chats was opened, 2026-12-11.)
      try {
        await chats.start(self!, device);
      } catch (_) {}
      final i = await _readInfo();
      if (i != null && i.api > Vesper.supportedApi) {
        throw VesperException('This board\'s Vesper is newer than this app: update the app.');
      }
      info = i;
      unawaited(checkRelease());
      try {
        await _readBattery();
      } catch (_) {}
      if (i == null) {
        settings = []; // (MeshCore's own settings only)
      } else {
        total = i.count;
        notifyListeners();
        settings = await vesper.loadSettings(i.count, progress: (d, t) {
          done = d;
          notifyListeners();
        });
      }
    } catch (e) {
      error = '$e';
    }
    await link.setFast(false);
    notifyListeners();
  }

  // ---- Firmware updates (update.dart): the latest release, checked once a day after connecting ----

  ReleaseOffer? release; // the latest release's package for this board's build (null: none, or not checked)
  String? releaseError; // the check failed (offline)
  bool updateBannerClosed = false; // "Later" on the dashboard's banner (until the app's restarted)
  bool updating = false; // an update being sent (update_screen.dart)

  // A newer Vesper for this board in the latest release
  bool get updateAvailable {
    final r = release, i = info;
    return r != null && i != null && compareVersions(r.version, i.version) > 0;
  }

  // Board takes Bluetooth updates (its build says ota=)
  bool get takesUpdates => info?.ota != null && updateBoardId(info!) != null;

  Future<void> checkRelease({bool force = false}) async {
    final i = info;
    if (i == null || !takesUpdates) return;
    try {
      release = await latestRelease(i, force: force);
      releaseError = null;
    } catch (e) {
      releaseError = '$e';
    }
    if (!_disposed) notifyListeners();
  }

  // Vesper's info, or null for a board running MeshCore without Vesper ([plain]).
  Future<VesperInfo?> _readInfo() async {
    try {
      final i = await vesper.info();
      plain = false;
      return i;
    } on NoVesperException {
      plain = true;
      return null;
    }
  }

  // Its voltage, and from a Vesper that says it, the charge in %
  Future<void> _readBattery() async {
    battery = await link.battery();
    batteryPercent = info?.battery == true ? await vesper.batteryPercent() : null;
  }

  // The board's own details again: name, radio, battery (the dashboard, coming back to it).
  Future<void> refreshSelf() async {
    if (!link.isOpen || _refreshing) return;
    _refreshing = true;
    try {
      self = await link.appStart();
      await _readBattery();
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

  // ---- MeshCore's own settings (the node's, not Vesper's): sent, then SELF_INFO read again ----
  Future<void> _mesh(Future<void> Function() f) async {
    try {
      await f();
    } finally {
      try {
        self = await link.appStart();
      } catch (_) {}
      notifyListeners();
    }
  }

  Future<void> setRadio({required int freqKhz, required int bwHz, required int sf, required int cr, required int txPower}) =>
      _mesh(() async {
        final me = self!;
        if (freqKhz != me.freqKhz || bwHz != me.bwHz || sf != me.sf || cr != me.cr) {
          await link.setRadio(freqKhz, bwHz, sf, cr, device?.repeat ?? 0);
        }
        if (txPower != me.txPower) await link.setTxPower(txPower);
      });

  Future<void> setPosition(int latE6, int lonE6) => _mesh(() => link.setPosition(latE6, lonE6));

  Future<void> setOther({bool? autoAdd, bool? sharePosition}) => _mesh(() {
        final me = self!;
        return link.setOtherParams(
          manualAddContacts: autoAdd == null ? me.manualAddContacts : (autoAdd ? me.manualAddContacts & ~1 : me.manualAddContacts | 1),
          telemetryModes: me.telemetryModes,
          advertLocPolicy: sharePosition == null ? me.advertLocPolicy : (sharePosition ? 1 : 0),
          multiAcks: me.multiAcks,
        );
      });

  Future<void> sendAdvert({required bool flood}) => link.sendAdvert(flood: flood);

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

// Calls [onResume] when the app comes back to the front (a screen's fresh reading), and [onPause]
// when it goes to the back (the chats written out: the phone may stop the app there).
class ResumeWatcher with WidgetsBindingObserver {
  final VoidCallback onResume;
  final VoidCallback? onPause;
  ResumeWatcher(this.onResume, {this.onPause}) {
    WidgetsBinding.instance.addObserver(this);
  }
  void dispose() => WidgetsBinding.instance.removeObserver(this);
  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    if (state == AppLifecycleState.resumed) onResume();
    if (state == AppLifecycleState.paused) onPause?.call();
  }
}
