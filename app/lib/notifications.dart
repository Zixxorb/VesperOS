// The phone's notifications for new messages (the rules in notify_rules.dart), the phone-side
// settings for them (kept on the phone, not the board), and a tap on one (it opens that
// conversation). Nothing here sends: a notification has no reply button.

import 'dart:async';

import 'package:flutter/services.dart' show MethodChannel;
import 'package:flutter_foreground_task/flutter_foreground_task.dart';
import 'package:flutter_local_notifications/flutter_local_notifications.dart';
import 'package:flutter/foundation.dart' show defaultTargetPlatform;
import 'package:material_ui/material_ui.dart';
import 'package:shared_preferences/shared_preferences.dart';

import 'chats.dart';
import 'mesh.dart';
import 'notify_rules.dart';
import 'platform.dart';

// A tap's payload for the summary (a conversation's is its id)
const tapChats = 'chats';

class Notifications extends ChangeNotifier with WidgetsBindingObserver implements ChatEvents {
  Notifications._();
  static final instance = Notifications._();

  final rules = NotifyRules();
  final _plugin = FlutterLocalNotificationsPlugin();
  final _taps = StreamController<String>.broadcast();
  bool _ready = false, _asked = false;
  SharedPreferences? _prefs;

  static bool get _android => defaultTargetPlatform == TargetPlatform.android;

  // A tapped notification's conversation id (or [tapChats]); the dashboard opens it.
  Stream<String> get taps => _taps.stream;

  bool get notifyDirect => rules.directOn;
  bool get notifyChannels => rules.channelsOn;
  bool get foreground => rules.foreground;

  Future<void> init() async {
    WidgetsBinding.instance.addObserver(this);
    try {
      final p = _prefs = await SharedPreferences.getInstance();
      rules.directOn = p.getBool('notify_dm') ?? true;
      rules.channelsOn = p.getBool('notify_channel') ?? true;
      notifyListeners();
    } catch (_) {
      // (no settings store: both stay on)
    }
    if (!_android && !onIos) return;
    try {
      await _plugin.initialize(
        // (the mark alone, on transparent: the launcher icon has a solid background, a white square
        // in the status bar)
        settings: const InitializationSettings(
            android: AndroidInitializationSettings('@drawable/ic_launcher_foreground'),
            // (asked for in askPermission, not at the start)
            iOS: DarwinInitializationSettings(
                requestAlertPermission: false, requestSoundPermission: false, requestBadgePermission: false)),
        // (a tap while the app runs; a killed app just opens)
        onDidReceiveNotificationResponse: (r) {
          final p = r.payload;
          if (p != null && p.isNotEmpty) _taps.add(p);
        },
      );
      // (made now, so they're in Android's settings for the app before the first message)
      final a = _plugin.resolvePlatformSpecificImplementation<AndroidFlutterLocalNotificationsPlugin>();
      await a?.createNotificationChannel(_dmChannel);
      await a?.createNotificationChannel(_channelChannel);
      await a?.createNotificationChannel(_lostChannel);
      _ready = true;
    } catch (_) {
      // (notifications unavailable: the chats work without them)
    }
  }

  // Android 13+: asked once a run (the first screen); a no is kept quietly. Settings > Messages
  // shows whether they're allowed and opens the phone's page for them. (iOS asks only once ever.)
  bool? allowed; // null: not known yet

  Future<bool> checkPermission() async {
    if (onIos) {
      try {
        allowed = (await _ios?.checkPermissions())?.isEnabled;
      } catch (_) {}
      notifyListeners();
      return allowed ?? false;
    }
    if (!_android) return true;
    try {
      allowed = await FlutterForegroundTask.checkNotificationPermission() == NotificationPermission.granted;
    } catch (_) {
      try {
        allowed = await _plugin
            .resolvePlatformSpecificImplementation<AndroidFlutterLocalNotificationsPlugin>()
            ?.areNotificationsEnabled();
      } catch (_) {}
    }
    notifyListeners();
    return allowed ?? false;
  }

  Future<void> askPermission({bool again = false}) async {
    if ((!_android && !onIos) || (_asked && !again)) return;
    _asked = true;
    if (await checkPermission()) return;
    if (onIos) {
      try {
        await _ios?.requestPermissions(alert: true, sound: true);
      } catch (_) {}
      await checkPermission();
      return;
    }
    try {
      // (the foreground service package's request: answers with the result, unlike a request
      // made while another permission prompt was still open)
      await FlutterForegroundTask.requestNotificationPermission();
    } catch (_) {
      try {
        await _plugin
            .resolvePlatformSpecificImplementation<AndroidFlutterLocalNotificationsPlugin>()
            ?.requestNotificationsPermission();
      } catch (_) {}
    }
    await checkPermission();
  }

  static IOSFlutterLocalNotificationsPlugin? get _ios =>
      instance._plugin.resolvePlatformSpecificImplementation<IOSFlutterLocalNotificationsPlugin>();

  // The phone's notification page for this app (after a refusal it won't ask again)
  static const _system = MethodChannel('vesper/system');
  Future<void> openSettings() async {
    try {
      await _system.invokeMethod('openNotificationSettings');
    } catch (_) {}
  }

  Future<void> setNotifyDirect(bool v) async {
    rules.directOn = v;
    notifyListeners();
    try {
      await _prefs?.setBool('notify_dm', v);
    } catch (_) {}
  }

  Future<void> setNotifyChannels(bool v) async {
    rules.channelsOn = v;
    notifyListeners();
    try {
      await _prefs?.setBool('notify_channel', v);
    } catch (_) {}
  }

  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    // (inactive: the notification shade pulled down over the app, still on screen behind it)
    rules.foreground = state == AppLifecycleState.resumed || state == AppLifecycleState.inactive;
  }

  // ---- From the chats (ChatEvents) ----

  @override
  void syncStarted() => _run(rules.syncStarted());

  @override
  void syncEnded() => _run(rules.syncEnded());

  @override
  void received(Conversation c, ChatMessage m, {required bool fromSelf, required bool onScreen}) {
    _run(rules.received(Incoming(
        conversationId: c.id,
        title: c.name,
        isChannel: c.isChannel,
        sender: m.sender,
        text: m.text,
        fromSelf: fromSelf,
        onScreen: onScreen,
        unread: c.unread)));
  }

  @override
  void opened(Conversation c) => _run(rules.opened(c.id));

  void chatsOpened() => _run(rules.chatsOpened());

  // Leaving a board (keep_alive.dart): a sync cut off mid-way leaves nothing held.
  void boardLeft() => rules.reset();

  // The link dropped while the app was in the background (keep_alive.dart): told once.
  Future<void> disconnected(String board) async {
    if (!_ready) return;
    try {
      await _plugin.show(
        id: notifyDisconnectedId,
        title: 'Disconnected from $board',
        body: 'Open Vesper to connect again',
        notificationDetails: NotificationDetails(
          android: AndroidNotificationDetails(_lostChannel.id, _lostChannel.name,
              channelDescription: _lostChannel.description, category: AndroidNotificationCategory.status),
          iOS: const DarwinNotificationDetails(threadIdentifier: 'connection_lost'),
        ),
      );
    } catch (_) {}
  }

  Future<void> clearDisconnected() async {
    if (!_ready) return;
    try {
      await _plugin.cancel(id: notifyDisconnectedId);
    } catch (_) {}
  }

  // ---- Shown ----

  static const _dmChannel = AndroidNotificationChannel('direct_messages', 'Direct messages',
      description: 'A message sent to you', importance: Importance.high);
  static const _channelChannel = AndroidNotificationChannel('channel_messages', 'Channel messages',
      description: 'A message on one of the board\'s channels');
  static const _lostChannel = AndroidNotificationChannel('connection_lost', 'Connection lost',
      description: 'The board disconnected while the app was in the background');

  void _run(List<NotifyAction> actions) {
    if (!_ready || actions.isEmpty) return;
    for (final a in actions) {
      unawaited(_apply(a).catchError((_) {})); // (one failed: the chats go on)
    }
  }

  Future<void> _apply(NotifyAction a) async {
    switch (a) {
      case ShowConversation():
        final ch = a.isChannel ? _channelChannel : _dmChannel;
        final many = a.count > 1 ? '${a.count} new messages' : null;
        await _plugin.show(
          id: a.id,
          title: a.title,
          body: onIos && a.lines.length > 1 ? a.lines.join('\n') : a.body, // (iOS has no list style)
          payload: a.conversationId,
          notificationDetails: NotificationDetails(
            android: AndroidNotificationDetails(ch.id, ch.name,
                channelDescription: ch.description,
                importance: ch.importance,
                priority: a.isChannel ? Priority.defaultPriority : Priority.high,
                category: AndroidNotificationCategory.message,
                number: a.count,
                subText: many,
                styleInformation: a.lines.length > 1
                    ? InboxStyleInformation(a.lines, contentTitle: a.title, summaryText: many)
                    : BigTextStyleInformation(a.body)),
            iOS: DarwinNotificationDetails(threadIdentifier: a.conversationId),
          ),
        );
      case ShowSummary():
        final ch = a.anyDirect ? _dmChannel : _channelChannel;
        await _plugin.show(
          id: notifySummaryId,
          title: '${a.messages} new messages',
          body: a.conversations == 1 ? 'In 1 chat' : 'In ${a.conversations} chats',
          payload: tapChats,
          notificationDetails: NotificationDetails(
            android: AndroidNotificationDetails(ch.id, ch.name,
                channelDescription: ch.description,
                importance: ch.importance,
                category: AndroidNotificationCategory.message,
                number: a.messages),
            iOS: const DarwinNotificationDetails(threadIdentifier: tapChats),
          ),
        );
      case CancelConversation():
        await _plugin.cancel(id: a.id);
      case CancelSummary():
        await _plugin.cancel(id: notifySummaryId);
    }
  }
}
