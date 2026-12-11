// Which received messages make a phone notification, and what it says (notifications.dart shows
// them). Plain Dart, no plugin: the rules are tested without a phone.
//
// One notification per conversation, updated with the latest message and the unread count. What
// comes in while a sync with the board runs (its queue, right after connecting) is held: a few
// are shown one by one at the end, more become one "12 new messages" instead of a burst. Never for
// own messages, for a kind the user turned off, or for the conversation on screen.

// More than this from one sync: one summary instead
const notifyBatchLimit = 3;

// The lines a conversation's notification shows (the newest last)
const notifyKeepLines = 5;

// Fixed notification ids; a conversation's (notifyIdFor) are 1000 and up
const notifySummaryId = 1;
const notifyDisconnectedId = 2;
const notifyKeepAliveId = 3;

// A conversation's notification id: the same on every run (FNV-1a of its id: String.hashCode
// isn't stable across runs), clear of the fixed ones.
int notifyIdFor(String conversationId) {
  var h = 0x811C9DC5;
  for (final u in conversationId.codeUnits) {
    h = ((h ^ u) * 0x01000193) & 0xFFFFFFFF;
  }
  h &= 0x7FFFFFFF;
  return h < 1000 ? h + 1000 : h;
}

// A received message as the rules need it.
class Incoming {
  final String conversationId;
  final String title; // a DM: the contact's name; a channel: its name ("#zixx", "Public")
  final bool isChannel;
  final String? sender; // a channel's sender, a room post's author
  final String text;
  final bool fromSelf; // this node's own (a room post sent back)
  final bool onScreen; // its conversation is open
  final int unread; // the conversation's unread count, this one included
  Incoming(
      {required this.conversationId,
      required this.title,
      required this.isChannel,
      this.sender,
      required this.text,
      this.fromSelf = false,
      this.onScreen = false,
      this.unread = 1});

  // A channel's (or a room's) "Sender: text"; a DM's text
  String get line => sender != null ? '$sender: $text' : text;
}

sealed class NotifyAction {}

// Show (or update) a conversation's notification.
class ShowConversation extends NotifyAction {
  final String conversationId;
  final bool isChannel;
  final String title;
  final List<String> lines; // the newest last
  final int count; // unread
  ShowConversation(this.conversationId, this.isChannel, this.title, this.lines, this.count);
  int get id => notifyIdFor(conversationId);
  String get body => lines.last;
}

// One "N new messages" for a sync's batch.
class ShowSummary extends NotifyAction {
  final int messages, conversations;
  final bool anyDirect; // (shown on the "Direct messages" channel then, else on "Channel messages")
  ShowSummary(this.messages, this.conversations, {this.anyDirect = false});
}

class CancelConversation extends NotifyAction {
  final String conversationId;
  CancelConversation(this.conversationId);
  int get id => notifyIdFor(conversationId);
}

class CancelSummary extends NotifyAction {}

class NotifyRules {
  bool directOn = true, channelsOn = true; // the phone's settings
  bool foreground = true; // the app on screen

  bool _batching = false;
  final List<Incoming> _held = [];
  final Map<String, List<String>> _lines = {};

  List<NotifyAction> syncStarted() {
    _batching = true;
    _held.clear(); // (a sync cut off before its end: what it held is not this one's)
    return const [];
  }

  // The board left (or another one comes): nothing held or remembered carries over (channel ids,
  // "c0:Public", are the same on every board).
  void reset() {
    _batching = false;
    _held.clear();
    _lines.clear();
  }

  List<NotifyAction> received(Incoming m) {
    if (m.fromSelf) return const [];
    if (!(m.isChannel ? channelsOn : directOn)) return const [];
    if (foreground && m.onScreen) return const [];
    if (_batching) {
      _held.add(m);
      return const [];
    }
    return [_show(m)];
  }

  List<NotifyAction> syncEnded() {
    if (!_batching) return const [];
    _batching = false;
    final held = List.of(_held);
    _held.clear();
    if (held.length <= notifyBatchLimit) {
      // (a conversation's last one shows them all: one update for it)
      final out = <String, NotifyAction>{};
      for (final m in held) {
        out.remove(m.conversationId);
        out[m.conversationId] = _show(m);
      }
      return out.values.toList();
    }
    // (their lines kept: a later message's notification shows them too)
    for (final m in held) {
      _remember(m);
    }
    final chats = {for (final m in held) m.conversationId}.length;
    return [ShowSummary(held.length, chats, anyDirect: held.any((m) => !m.isChannel))];
  }

  // A conversation opened: its notification cleared, its lines forgotten.
  List<NotifyAction> opened(String conversationId) {
    _lines.remove(conversationId);
    _held.removeWhere((m) => m.conversationId == conversationId);
    return [CancelConversation(conversationId)];
  }

  // The chats list opened: the summary cleared.
  List<NotifyAction> chatsOpened() => [CancelSummary()];

  List<String> _remember(Incoming m) {
    final lines = _lines.putIfAbsent(m.conversationId, () => [])..add(m.line);
    if (lines.length > notifyKeepLines) lines.removeRange(0, lines.length - notifyKeepLines);
    return lines;
  }

  ShowConversation _show(Incoming m) =>
      ShowConversation(m.conversationId, m.isChannel, m.title, List.of(_remember(m)), m.unread);
}
