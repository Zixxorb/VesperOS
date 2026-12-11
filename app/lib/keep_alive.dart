// Staying connected in the background: while a board is connected, an Android foreground service
// ("Connected to <board>", a silent notification) keeps the app's process running, so the BLE
// link, held by the app itself (not by the service), stays up and messages keep coming in.
//
// The service runs no code of its own (no task callback): it only keeps the process alive. Swiping
// the app away from the recent apps ends it, and the link with it (stopWithTask: fine for now). If
// the link drops while the app is in the background, a "Disconnected" notification says so once;
// nothing reconnects on its own and nothing is ever sent from here.

import 'dart:async';

import 'package:flutter_foreground_task/flutter_foreground_task.dart';
import 'package:flutter/foundation.dart' show defaultTargetPlatform;
import 'package:material_ui/material_ui.dart';

import 'notifications.dart';
import 'notify_rules.dart';
import 'session.dart';

class BoardKeepAlive {
  final BoardSession session;
  StreamSubscription<void>? _lostSub;
  String _shown = '';
  bool _running = false, _stopped = false;

  static bool _inited = false;
  static bool get _android => defaultTargetPlatform == TargetPlatform.android;

  // Started at once (the app is on screen now: Android 12+ refuses a start from the background).
  BoardKeepAlive(this.session) {
    final n = Notifications.instance;
    session.chats.events = n;
    _lostSub = session.link.onDisconnected.listen((_) => _onLost());
    session.addListener(_onSession);
    unawaited(_start());
  }

  static void _init() {
    if (_inited) return;
    _inited = true;
    FlutterForegroundTask.init(
      androidNotificationOptions: AndroidNotificationOptions(
        channelId: 'connection',
        channelName: 'Connection',
        channelDescription: 'Shown while the app stays connected to a board',
        channelImportance: NotificationChannelImportance.LOW,
        priority: NotificationPriority.LOW,
        onlyAlertOnce: true,
      ),
      iosNotificationOptions: const IOSNotificationOptions(showNotification: false, playSound: false),
      foregroundTaskOptions: ForegroundTaskOptions(
        eventAction: ForegroundTaskEventAction.nothing(),
        autoRunOnBoot: false,
        autoRunOnMyPackageReplaced: false,
        // (BLE wakes the phone for each frame: no wake lock held all the time)
        allowWakeLock: false,
        // (a restarted service would say "Connected" with no link behind it)
        allowAutoRestart: false,
        // (false here: this option, in flutter_foreground_task 11, stops the service as soon as no
        // activity is resumed, i.e. on going to the background, the very time it's for: the
        // "Connected" notice went and no message came in, 2026-12-11. Swiping the app away still
        // ends it: android:stopWithTask in AndroidManifest.xml.)
        stopWithTask: false,
      ),
    );
  }

  Future<void> _start() async {
    await Notifications.instance.askPermission(); // (the "Connected" notice needs it on Android 13+)
    if (!_android || _stopped || !session.link.isOpen) return;
    unawaited(Notifications.instance.clearDisconnected());
    _init();
    try {
      _shown = session.name;
      final ServiceRequestResult r;
      if (await FlutterForegroundTask.isRunningService) {
        r = await FlutterForegroundTask.updateService(notificationTitle: _title, notificationText: _text);
      } else {
        r = await FlutterForegroundTask.startService(
          serviceId: notifyKeepAliveId,
          serviceTypes: [ForegroundServiceTypes.connectedDevice],
          notificationTitle: _title,
          notificationText: _text,
          notificationIcon: _icon,
        );
      }
      _running = r is ServiceRequestSuccess;
      if (_stopped) await _stopService(); // (left the board while it started)
    } catch (_) {
      // (refused, e.g. no Bluetooth permission: the app still works while on screen)
    }
  }

  String get _title => 'Connected to ${session.name}';
  static const _text = 'Messages keep coming in while the app is in the background';
  // (the mark alone: AndroidManifest.xml's meta-data, as for the message notifications)
  static const _icon = NotificationIcon(metaDataName: 'io.github.zixxorb.vesper.NOTIFICATION_ICON');

  // The board's name read (the service started with the name it advertised)
  void _onSession() {
    if (!_running || _stopped || session.name == _shown) return;
    _shown = session.name;
    unawaited(FlutterForegroundTask.updateService(notificationTitle: _title, notificationText: _text)
        .then((_) {}, onError: (_) {}));
  }

  void _onLost() {
    if (_stopped) return;
    final background = !Notifications.instance.foreground;
    final name = session.name;
    stop();
    // (stopped first: the notice has its own id, so the service going doesn't take it along)
    if (background) unawaited(Notifications.instance.disconnected(name));
  }

  // Leaving the board (or it's gone): the service ends.
  void stop() {
    if (_stopped) return;
    _stopped = true;
    _lostSub?.cancel();
    session.removeListener(_onSession);
    Notifications.instance.boardLeft();
    session.chats.events = null;
    unawaited(_stopService());
  }

  Future<void> _stopService() async {
    if (!_running) return;
    _running = false;
    try {
      await FlutterForegroundTask.stopService();
    } catch (_) {}
  }
}
