// Staying connected in the background: while a board is connected, an Android foreground service
// ("Connected to <board>", a silent notification) keeps the app's process running, so the BLE
// link, held by the app itself (not by the service), stays up and messages keep coming in.
//
// The service runs no code of its own (no task callback): it only keeps the process alive. Swiping
// the app away from the recent apps ends it, and the link with it. If the link drops, the session
// tries the board again for up to 5 minutes (session.dart): the notice says "Reconnecting to
// <board>" meanwhile (the service staying up keeps the app alive to do it). Given up: the service
// ends and, in the background, a "Disconnected" notification says so once. Nothing is ever sent
// from here.
//
// iOS has no such service: it wakes the app for the board's Bluetooth by itself (Info.plist's
// bluetooth-central) and shows nothing. Given up in the background: the same notification.

import 'dart:async';

import 'package:flutter_foreground_task/flutter_foreground_task.dart';
import 'package:flutter/foundation.dart' show defaultTargetPlatform;
import 'package:flutter/services.dart' show MethodChannel;
import 'package:material_ui/material_ui.dart';
import 'package:universal_ble/universal_ble.dart';

import 'notifications.dart';
import 'notify_rules.dart';
import 'platform.dart';
import 'session.dart';

class BoardKeepAlive {
  final BoardSession session;
  String _shown = '';
  bool _shownTrying = false;
  bool _gaveUp = false;
  bool _running = false, _stopped = false;

  static bool _inited = false;
  static bool get _android => defaultTargetPlatform == TargetPlatform.android;

  // Started at once (the app is on screen now: Android 12+ refuses a start from the background).
  BoardKeepAlive(this.session) {
    final n = Notifications.instance;
    session.chats.events = n;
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
    if (_stopped || !session.link.isOpen) return;
    unawaited(Notifications.instance.clearDisconnected());
    if (!_android) return; // (iOS: see the top)
    _init();
    try {
      _shown = session.name;
      _shownTrying = false;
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

  String get _titleTrying => 'Reconnecting to ${session.name}…';
  static const _textTrying = 'Trying for up to 5 minutes';

  // The link's state (connected, reconnecting, given up) and the board's name (the service
  // started with the name it advertised) shown in the notice.
  void _onSession() {
    if (_stopped) return;
    final s = session;
    if (s.gaveUp) {
      if (_gaveUp) return;
      _gaveUp = true;
      final background = !Notifications.instance.foreground;
      unawaited(_stopService());
      // (stopped first: the notice has its own id, so the service going doesn't take it along)
      if (background) unawaited(Notifications.instance.disconnected(s.name));
      return;
    }
    if (_gaveUp) {
      // Try again (on screen): back to trying, then connected
      _gaveUp = false;
      if (!s.lost) {
        unawaited(_start());
      } else {
        unawaited(_startTrying());
      }
      return;
    }
    if (!_running) return;
    final trying = s.lost;
    if (trying == _shownTrying && s.name == _shown) return;
    _shownTrying = trying;
    _shown = s.name;
    unawaited(FlutterForegroundTask.updateService(
      notificationTitle: trying ? _titleTrying : _title,
      notificationText: trying ? _textTrying : _text,
    ).then((_) {}, onError: (_) {}));
    if (!trying) unawaited(Notifications.instance.clearDisconnected());
  }

  // Try again pressed after giving up (the app on screen): the notice while it tries
  Future<void> _startTrying() async {
    if (!_android || _stopped) return;
    _init();
    try {
      final r = await FlutterForegroundTask.startService(
        serviceId: notifyKeepAliveId,
        serviceTypes: [ForegroundServiceTypes.connectedDevice],
        notificationTitle: _titleTrying,
        notificationText: _textTrying,
        notificationIcon: _icon,
      );
      _running = r is ServiceRequestSuccess;
      _shownTrying = true;
      if (_stopped) await _stopService();
    } catch (_) {}
  }

  // Leaving the board (or it's gone): the service ends.
  void stop() {
    if (_stopped) return;
    _stopped = true;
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

// The same service while a board is being read or updated over Wi-Fi (wifi_screen.dart), and the
// screen kept on: with it off the phone may sleep and the transfer stop. With a board connected
// over Bluetooth its service is already running: left alone, both ways.
class WifiKeepAlive {
  static bool busy = false; // (home_screen.dart: a tapped notification waits)
  static bool _mine = false;
  static const _system = MethodChannel('vesper/system');

  static Future<void> start() async {
    busy = true;
    if (!BoardKeepAlive._android && !onIos) return;
    try {
      await _system.invokeMethod<void>('keepScreenOn', true);
    } catch (_) {}
    if (onIos) return;
    try {
      if (await FlutterForegroundTask.isRunningService) return;
      // (Android 14+ refuses this kind of service without the Bluetooth permission, and may close the
      // app over it: then only the screen is kept on)
      if (!await UniversalBle.hasPermissions()) return;
      BoardKeepAlive._init();
      final r = await FlutterForegroundTask.startService(
        serviceId: notifyKeepAliveId,
        serviceTypes: [ForegroundServiceTypes.connectedDevice],
        notificationTitle: 'Connected to a board over Wi-Fi',
        notificationText: 'Keep the hotspot on and the app open',
        notificationIcon: BoardKeepAlive._icon,
      );
      _mine = r is ServiceRequestSuccess;
    } catch (_) {
      // (refused: it still works while on screen)
    }
  }

  static Future<void> stop() async {
    busy = false;
    if (!BoardKeepAlive._android && !onIos) return;
    try {
      await _system.invokeMethod<void>('keepScreenOn', false);
    } catch (_) {}
    if (!_mine) return;
    _mine = false;
    try {
      await FlutterForegroundTask.stopService();
    } catch (_) {}
  }
}
