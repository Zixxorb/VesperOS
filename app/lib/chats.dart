// The chats: the board's contacts and channels, its waiting messages synced to the phone, and
// sending (only when the user presses Send: nothing here sends on its own). Screens listen
// (ChangeNotifier). It holds no widgets, so a foreground service can keep one running later.
//
// A direct message is tried up to three times on the contact's known path (attempt 0, 1, 2, each
// waiting the board's estimate + a margin for its ack), then the path is reset and it goes once
// more by flood (attempt 3). With no path known the board floods every try, so floods are
// capped at two a message (the user's mesh has few repeaters: four floods for one message is a
// lot of airtime); a path learned meanwhile still lets the direct tries run.

import 'dart:async';
import 'dart:collection';
import 'dart:convert';
import 'dart:io';

import 'package:flutter/foundation.dart';

import 'link.dart';
import 'mesh.dart';
import 'store.dart';

class ChatsController extends ChangeNotifier {
  final VesperLink link;
  final Directory? storeRoot; // (tests: a temp folder)
  final Duration ackMargin;

  ChatStore? store;
  SelfInfo? self;
  String? openId; // the conversation on screen: what comes in there is read at once
  bool syncing = false;
  String? error;

  StreamSubscription<Uint8List>? _pushSub;
  StreamSubscription<void>? _lostSub;
  bool _draining = false, _drainAgain = false, _disposed = false;
  String? _boardHex;
  final Queue<int> _recentAcks = Queue(); // acks that came before their SENT was handled
  final LinkedHashMap<int, (Conversation, ChatMessage)> _ackOwner = LinkedHashMap();
  final Map<ChatMessage, Completer<bool>> _waiters = {};

  ChatsController(this.link, {this.storeRoot, this.ackMargin = const Duration(seconds: 3)}) {
    _pushSub = link.pushes.listen(_onPush);
    _lostSub = link.onDisconnected.listen((_) => _onLost());
  }

  void _notify() {
    if (!_disposed) notifyListeners();
  }

  static int get _nowS => DateTime.now().millisecondsSinceEpoch ~/ 1000;
  static int get _nowMs => DateTime.now().millisecondsSinceEpoch;

  bool get ready => store != null;

  // ---- What the screens show ----

  int get totalUnread => store?.conversations.values.fold<int>(0, (n, c) => n + c.unread) ?? 0;

  int unreadIn({required bool channels}) =>
      store?.conversations.values.where((c) => c.isChannel == channels).fold<int>(0, (n, c) => n + c.unread) ?? 0;

  // The board's channels, newest activity first (then by slot).
  List<(Channel, Conversation?)> get channelRows {
    final s = store;
    if (s == null) return const [];
    final rows = [for (final ch in s.channels) (ch, s.conversations[Conversation.channelId(ch)])];
    rows.sort((a, b) {
      final t = (b.$2?.lastActivity ?? 0).compareTo(a.$2?.lastActivity ?? 0);
      return t != 0 ? t : a.$1.index.compareTo(b.$1.index);
    });
    return rows;
  }

  // Contacts that take messages (chat nodes, room servers) and any conversation with someone no
  // longer (or not yet) known; newest activity first, then the latest advert.
  List<(Contact?, Conversation?)> get directRows {
    final s = store;
    if (s == null) return const [];
    final rows = <(Contact?, Conversation?)>[];
    final shown = <String>{};
    for (final c in s.contacts) {
      if (!c.canChat) continue;
      final id = Conversation.dmId(c.keyHex);
      shown.add(id);
      rows.add((c, s.conversations[id]));
    }
    for (final conv in s.conversations.values) {
      if (!conv.isChannel && !shown.contains(conv.id) && conv.messages.isNotEmpty) rows.add((null, conv));
    }
    rows.sort((a, b) {
      final t = (b.$2?.lastActivity ?? 0).compareTo(a.$2?.lastActivity ?? 0);
      return t != 0 ? t : (b.$1?.lastAdvert ?? 0).compareTo(a.$1?.lastAdvert ?? 0);
    });
    return rows;
  }

  Conversation conversationForChannel(Channel ch) => store!.conversation(Conversation.channelId(ch), ch.name);
  Conversation conversationForContact(Contact c) => store!.conversation(Conversation.dmId(c.keyHex), c.name);

  Contact? contactOf(Conversation c) {
    if (c.isChannel) return null;
    final key = c.keyHex;
    for (final x in store?.contacts ?? <Contact>[]) {
      if (x.keyHex == key) return x;
    }
    return null;
  }

  // The longest text that fits: 160 bytes; a channel's also carries "<node name>: ".
  int maxBytesFor(Conversation c) =>
      c.isChannel ? maxTextBytes - (utf8.encode(self?.name ?? '').length + 2) : maxTextBytes;

  // On screen: read now, and what comes in while it stays open.
  void open(Conversation c) {
    openId = c.id;
    markRead(c);
  }

  void close(Conversation c) {
    if (openId == c.id) openId = null;
  }

  void markRead(Conversation c) {
    c.lastRead = _nowMs;
    if (c.unread != 0) {
      c.unread = 0;
      _notify();
    }
    store?.stateChanged();
  }

  // ---- Connect ----

  // The phone's history for this board (by its key), shown at once while the board is still read.
  Future<void> openStore(SelfInfo me) async {
    if (_disposed || me.publicKey.length < 8) return; // (no key read: nothing to keep the chats under)
    self = me;
    final hex = hexOf(me.publicKey);
    if (store != null && _boardHex == hex) return;
    await store?.flush();
    _ackOwner.clear();
    store = await ChatStore.forBoard(hex, root: storeRoot);
    _boardHex = hex;
    _notify();
  }

  // After the board's details are read: the time, the contacts and channels, then every message
  // waiting on the board.
  Future<void> start(SelfInfo me, DeviceInfo? device) async {
    await openStore(me);
    if (store == null || _disposed) return;
    if (syncing) return; // (already going: "Read again" pressed mid-way)
    syncing = true;
    error = null;
    _notify();
    try {
      await link.setDeviceTime(_nowS);
    } catch (_) {
      // (the board keeps its own time: messages still go)
    }
    try {
      await _syncContacts();
      await _syncChannels(device != null && device.maxChannels > 0 ? device.maxChannels : 8);
      await drain();
    } catch (e) {
      error = '$e';
    }
    syncing = false;
    _notify();
  }

  Future<void> _syncContacts() async {
    final s = store!;
    final since = s.contactsLastmod;
    var r = await link.getContacts(since: since);
    final byKey = <String, Contact>{if (since > 0) for (final c in s.contacts) c.keyHex: c};
    for (final rec in r.records) {
      final c = Contact.parse(rec);
      if (c != null) byKey[c.keyHex] = c;
    }
    var lastmod = r.mostRecentLastmod;
    if (since > 0 && byKey.length != r.total) {
      // (some were removed while the app was away: read them all again)
      r = await link.getContacts();
      byKey.clear();
      for (final rec in r.records) {
        final c = Contact.parse(rec);
        if (c != null) byKey[c.keyHex] = c;
      }
      lastmod = r.mostRecentLastmod;
    }
    s.contacts = byKey.values.toList();
    if (lastmod > 0) s.contactsLastmod = lastmod;
    _adoptKnown();
    s.stateChanged();
    _notify();
  }

  Future<void> _syncChannels(int count) async {
    final s = store!;
    final old = {for (final c in s.channels) c.index: c};
    final out = <Channel>[];
    for (var i = 0; i < count; i++) {
      try {
        final ch = Channel.parse(await link.getChannel(i));
        if (ch != null) out.add(ch);
      } catch (_) {
        if (!link.isOpen) rethrow;
        if (old[i] != null) out.add(old[i]!); // (missed: keep what was read before)
      }
    }
    s.channels = out;
    s.stateChanged();
    _notify();
  }

  // Every waiting message, one at a time until the board has none. Asked again while running:
  // it goes round once more instead of a second run.
  Future<void> drain() async {
    if (store == null || _disposed) return;
    if (_draining) {
      _drainAgain = true;
      return;
    }
    _draining = true;
    try {
      do {
        _drainAgain = false;
        while (link.isOpen && !_disposed) {
          final f = await link.syncNextMessage();
          if (f[0] == respNoMoreMessages) break;
          _onMessage(f);
        }
      } while (_drainAgain && link.isOpen && !_disposed);
    } catch (_) {
      // (a reply missed: the next MSG_WAITING or connect picks up the rest)
    } finally {
      _draining = false;
    }
  }

  // ---- From the board ----

  void _onPush(Uint8List f) {
    if (store == null || _disposed) return;
    switch (f[0]) {
      case pushMsgWaiting:
        drain();
      case pushSendConfirmed:
        if (f.length >= 5) {
          final d = ByteData.sublistView(f);
          _acked(d.getUint32(1, Endian.little), f.length >= 9 ? d.getUint32(5, Endian.little) : null);
        }
      case pushAdvert:
      case pushPathUpdated:
        if (f.length >= 33) _refetch(f.sublist(1, 33));
      case pushContactDeleted:
        if (f.length >= 33) {
          final hex = hexOf(f.sublist(1, 33));
          store!.contacts.removeWhere((c) => c.keyHex == hex);
          store!.stateChanged();
          _notify();
        }
      // (0x8A, heard but not stored: not handled yet; 0x88 and the rest: not for the chats)
    }
  }

  Future<void> _refetch(Uint8List key) async {
    try {
      final r = await link.getContactByKey(key);
      final c = r == null ? null : Contact.parse(r);
      if (c == null || store == null) return;
      final s = store!;
      final i = s.contacts.indexWhere((x) => x.keyHex == c.keyHex);
      if (i >= 0) {
        s.contacts[i] = c;
      } else {
        s.contacts.add(c);
      }
      _adoptKnown();
      s.stateChanged();
      _notify();
    } catch (_) {}
  }

  Contact? _byPrefix(List<int> prefix) {
    final hex = hexOf(prefix);
    for (final c in store!.contacts) {
      if (c.keyHex.startsWith(hex)) return c;
    }
    return null;
  }

  // Conversations with someone known only by a key prefix, moved to the contact once known; and
  // a contact's new name on its conversation.
  void _adoptKnown() {
    final s = store!;
    for (final conv in s.conversations.values.toList()) {
      if (conv.isChannel) continue;
      if (conv.keyHex.length < 64) {
        final c = _byPrefix(bytesOfHex(conv.keyHex));
        if (c != null) {
          final id = Conversation.dmId(c.keyHex);
          if (openId == conv.id) openId = id;
          s.rename(conv, id);
          s.conversations[id]!.name = c.name;
        }
      } else {
        final c = contactOf(conv);
        if (c != null && c.name != conv.name) {
          conv.name = c.name;
          s.stateChanged();
        }
      }
    }
  }

  void _onMessage(Uint8List f) {
    final r = Received.parse(f);
    if (r == null) return; // (channel data, 27: not shown)
    final s = store!;
    if (r.isChannel) {
      if (r.txtType != txtPlain) return;
      final ch = s.channels.where((c) => c.index == r.channel).firstOrNull ?? Channel(r.channel, 'Channel ${r.channel}');
      final (sender, text) = splitSender(r.text);
      _add(conversationForChannel(ch),
          ChatMessage(outgoing: false, text: text, sender: sender, time: r.time, arrived: _nowMs, pathLen: r.pathLen, snr: r.snr));
      return;
    }
    // CLI replies and commands (1, 3) are not chat
    if (r.txtType != txtPlain && r.txtType != txtSignedPlain) return;
    final c = _byPrefix(r.keyPrefix!);
    final conv = c != null
        ? conversationForContact(c)
        : s.conversation(Conversation.dmId(hexOf(r.keyPrefix!)), 'Unknown ${hexOf(r.keyPrefix!.sublist(0, 3))}');
    String? sender;
    if (r.author != null) {
      final me = self?.publicKey;
      if (me != null && me.length >= 4 && hexOf(me.sublist(0, 4)) == hexOf(r.author!)) {
        sender = self!.name;
      } else {
        sender = _byPrefix(r.author!)?.name ?? hexOf(r.author!);
      }
    }
    _add(conv,
        ChatMessage(outgoing: false, text: r.text, sender: sender, time: r.time, arrived: _nowMs, pathLen: r.pathLen, snr: r.snr));
  }

  void _add(Conversation c, ChatMessage m) {
    c.messages.add(m);
    if (!m.outgoing) {
      if (openId == c.id) {
        c.lastRead = _nowMs;
      } else {
        c.unread++;
      }
    }
    store!.changed(c);
    _notify();
  }

  void _acked(int ack, int? roundTripMs) {
    if (ack == 0) return;
    final owner = _ackOwner[ack];
    if (owner == null) {
      _recentAcks.addLast(ack);
      while (_recentAcks.length > 16) {
        _recentAcks.removeFirst();
      }
      return;
    }
    final (conv, m) = owner;
    if (m.status != MsgStatus.delivered) {
      m.status = MsgStatus.delivered;
      m.roundTripMs = roundTripMs;
      store?.changed(conv);
      _notify();
    }
    final w = _waiters.remove(m);
    if (w != null && !w.isCompleted) w.complete(true);
  }

  void _onLost() {
    for (final w in _waiters.values) {
      if (!w.isCompleted) w.complete(false);
    }
    _waiters.clear();
    _notify();
  }

  // ---- Sending (only from the Send button and a tap on a failed message) ----

  Future<void> send(Conversation c, String text) async {
    if (text.isEmpty || store == null) return;
    final m = ChatMessage(
        outgoing: true,
        text: text,
        sender: c.isChannel ? self?.name : null,
        time: _nowS,
        arrived: _nowMs,
        status: MsgStatus.sending);
    _add(c, m);
    await (c.isChannel ? _sendChannel(c, m) : _sendDirect(c, m));
  }

  // A failed one again, as a new message (a new time: the same packet again would be dropped
  // as already seen), moved to the end.
  Future<void> resend(Conversation c, ChatMessage old) async {
    if (!old.outgoing || old.status != MsgStatus.failed) return;
    c.messages.remove(old);
    final m = ChatMessage(
        outgoing: true, text: old.text, sender: old.sender, time: _nowS, arrived: _nowMs, status: MsgStatus.sending);
    _add(c, m);
    await (c.isChannel ? _sendChannel(c, m) : _sendDirect(c, m));
  }

  void _set(Conversation c, ChatMessage m, MsgStatus st) {
    if (m.status == MsgStatus.delivered) return; // (an ack already came: it stays delivered)
    m.status = st;
    store?.changed(c);
    _notify();
  }

  Future<void> _sendChannel(Conversation c, ChatMessage m) async {
    try {
      await link.sendChannelText(c.channelIndex, m.text, unixSeconds: m.time);
      _set(c, m, MsgStatus.sent);
    } catch (_) {
      _set(c, m, MsgStatus.failed);
    }
  }

  Future<void> _sendDirect(Conversation c, ChatMessage m) async {
    m.awaiting = true;
    try {
      await _tryDirect(c, m);
    } finally {
      m.awaiting = false;
      store?.changed(c);
    }
  }

  Future<void> _tryDirect(Conversation c, ChatMessage m) async {
    final key = bytesOfHex(c.keyHex);
    var attempt = 0;
    var reset = false;
    var floods = 0;
    while (true) {
      if (reset && key.length == 32) {
        try {
          await link.resetPath(key);
        } catch (_) {}
      }
      final SentInfo sent;
      try {
        sent = await link.sendText(key, m.text, attempt: attempt, unixSeconds: m.time);
      } catch (_) {
        _set(c, m, MsgStatus.failed);
        return;
      }
      m.attempt = attempt;
      if (sent.flood) floods++;
      if (sent.expectedAck == 0) {
        _set(c, m, MsgStatus.sent);
        return;
      }
      m.acks.add(sent.expectedAck);
      _ackOwner[sent.expectedAck] = (c, m);
      while (_ackOwner.length > 256) {
        _ackOwner.remove(_ackOwner.keys.first);
      }
      if (_recentAcks.remove(sent.expectedAck)) _acked(sent.expectedAck, null);
      if (m.status == MsgStatus.delivered) return;
      _set(c, m, MsgStatus.sent);
      final got = await _waitAck(m, Duration(milliseconds: sent.timeoutMs) + ackMargin);
      if (got || m.status == MsgStatus.delivered) return;
      if (attempt >= 3 || floods >= 2 || !link.isOpen || _disposed) {
        _set(c, m, MsgStatus.failed);
        return;
      }
      attempt++;
      reset = attempt == 3;
    }
  }

  Future<bool> _waitAck(ChatMessage m, Duration timeout) {
    final w = Completer<bool>();
    _waiters[m] = w;
    final t = Timer(timeout, () {
      if (!w.isCompleted) w.complete(false);
    });
    return w.future.whenComplete(() {
      t.cancel();
      if (identical(_waiters[m], w)) _waiters.remove(m);
    });
  }

  // Writes what's left now (the app going to the background).
  Future<void> flush() => store?.flush() ?? Future.value();

  @override
  void dispose() {
    _disposed = true;
    _pushSub?.cancel();
    _lostSub?.cancel();
    _onLost();
    store?.flush();
    super.dispose();
  }
}
