// The notification rules (no phone needed): a message as it comes, a sync's batch, what is never
// notified, the phone's settings, and the ids.

import 'package:flutter_test/flutter_test.dart';
import 'package:vesper/notify_rules.dart';

Incoming dm(String text, {String who = 'Friend', int unread = 1, bool onScreen = false, bool fromSelf = false}) =>
    Incoming(
        conversationId: 'd${who.hashCode}',
        title: who,
        isChannel: false,
        text: text,
        unread: unread,
        onScreen: onScreen,
        fromSelf: fromSelf);

Incoming ch(String text, {String channel = '#zixx', String? sender = 'Ann', int unread = 1, bool onScreen = false}) =>
    Incoming(
        conversationId: 'c4:$channel',
        title: channel,
        isChannel: true,
        sender: sender,
        text: text,
        unread: unread,
        onScreen: onScreen);

void main() {
  test('a DM: the contact and the text; a channel message: the channel and "Sender: text"', () {
    final r = NotifyRules();
    final a = r.received(dm('hello')).single as ShowConversation;
    expect([a.title, a.body, a.count, a.isChannel], ['Friend', 'hello', 1, false]);
    expect(a.conversationId, dm('').conversationId);
    final b = r.received(ch('radio check')).single as ShowConversation;
    expect([b.title, b.body, b.isChannel], ['#zixx', 'Ann: radio check', true]);
    final c = r.received(ch('no sender', channel: 'Public', sender: null)).single as ShowConversation;
    expect([c.title, c.body], ['Public', 'no sender']);
  });

  test('one per conversation: updated with the latest, the count, the newest five lines', () {
    final r = NotifyRules();
    ShowConversation? last;
    for (var i = 1; i <= 7; i++) {
      last = r.received(dm('m$i', unread: i)).single as ShowConversation;
    }
    expect(last!.id, notifyIdFor(dm('').conversationId)); // (the same notification each time)
    expect([last.body, last.count], ['m7', 7]);
    expect(last.lines, ['m3', 'm4', 'm5', 'm6', 'm7']);

    // opened: cleared, and its lines start again
    final cleared = r.opened(dm('').conversationId).single as CancelConversation;
    expect(cleared.id, last.id);
    expect((r.received(dm('after')).single as ShowConversation).lines, ['after']);
  });

  test('a sync with many: held, then one summary; the lines kept for the next one', () {
    final r = NotifyRules();
    expect(r.syncStarted(), isEmpty);
    final out = <NotifyAction>[];
    for (var i = 0; i < 8; i++) {
      out.addAll(r.received(dm('d$i', who: 'P${i % 3}', unread: i ~/ 3 + 1)));
    }
    for (var i = 0; i < 4; i++) {
      out.addAll(r.received(ch('c$i')));
    }
    expect(out, isEmpty); // (nothing during the sync)
    final s = r.syncEnded().single as ShowSummary;
    expect([s.messages, s.conversations, s.anyDirect], [12, 4, true]);
    expect(r.syncEnded(), isEmpty); // (once)

    // after it: as they come, with what the sync brought
    final next = r.received(ch('c4', unread: 5)).single as ShowConversation;
    expect(next.lines, ['Ann: c0', 'Ann: c1', 'Ann: c2', 'Ann: c3', 'Ann: c4']);
    expect(next.count, 5);
  });

  test('a sync with a few: each conversation once, with all its lines', () {
    final r = NotifyRules()..syncStarted();
    r.received(dm('one'));
    r.received(dm('two', unread: 2));
    r.received(ch('three'));
    final out = r.syncEnded();
    expect(out.length, 2);
    final a = out.whereType<ShowConversation>().firstWhere((x) => !x.isChannel);
    expect([a.lines, a.count], [['one', 'two'], 2]);
    final b = out.whereType<ShowConversation>().firstWhere((x) => x.isChannel);
    expect(b.body, 'Ann: three');
  });

  test('a sync with only channel messages: the summary on the channels\' channel', () {
    final r = NotifyRules()..syncStarted();
    for (var i = 0; i < notifyBatchLimit + 1; i++) {
      r.received(ch('c$i'));
    }
    final s = r.syncEnded().single as ShowSummary;
    expect([s.messages, s.conversations, s.anyDirect], [notifyBatchLimit + 1, 1, false]);
  });

  test('never: the open conversation while on screen, own messages', () {
    final r = NotifyRules();
    expect(r.received(dm('on screen', onScreen: true)), isEmpty);
    expect(r.received(dm('own post', fromSelf: true)), isEmpty);
    r.foreground = false; // (the app in the background: the screen isn't seen)
    expect(r.received(dm('on screen, app away', onScreen: true)), hasLength(1));
    expect(r.received(dm('own post', fromSelf: true)), isEmpty);
    // (and none held in a sync either)
    r
      ..foreground = true
      ..syncStarted();
    r.received(dm('x', fromSelf: true));
    r.received(dm('y', onScreen: true));
    expect(r.syncEnded(), isEmpty);
  });

  test('the phone\'s settings: a kind turned off gives nothing, not even in a summary', () {
    final r = NotifyRules()..directOn = false;
    expect(r.received(dm('quiet')), isEmpty);
    expect(r.received(ch('still on')), hasLength(1));
    r.channelsOn = false;
    expect(r.received(ch('quiet too')), isEmpty);
    r.syncStarted();
    for (var i = 0; i < 10; i++) {
      r.received(dm('d$i'));
      r.received(ch('c$i'));
    }
    expect(r.syncEnded(), isEmpty);
    r.channelsOn = true;
    r.syncStarted();
    for (var i = 0; i < 10; i++) {
      r.received(dm('d$i'));
      r.received(ch('c$i'));
    }
    final s = r.syncEnded().single as ShowSummary;
    expect([s.messages, s.anyDirect], [10, false]); // (the DMs left out)
  });

  test('a sync cut off (the board left mid-way): nothing it held carries into the next', () {
    final r = NotifyRules()..syncStarted();
    r.received(dm('old one'));
    r.received(ch('old two'));
    r.syncStarted(); // (a new sync, the old one never ended)
    r.received(dm('new', who: 'Other'));
    final out = r.syncEnded();
    expect(out.map((a) => (a as ShowConversation).lines), [['new']]);

    // left the board: not batching, no lines remembered
    r
      ..received(ch('seen'))
      ..syncStarted()
      ..reset();
    final next = r.received(ch('next board')).single as ShowConversation;
    expect(next.lines, ['Ann: next board']);
  });

  test('the chats list opened: the summary cleared', () {
    expect(NotifyRules().chatsOpened().single, isA<CancelSummary>());
  });

  test('ids: the same on every run, clear of the fixed ones', () {
    expect(notifyIdFor('c0:Public'), notifyIdFor('c0:Public'));
    expect(notifyIdFor('c0:Public'), isNot(notifyIdFor('c1:Public')));
    // FNV-1a 32 of "a" is 0xE40C292C, masked to 31 bits
    expect(notifyIdFor('a'), 0xE40C292C & 0x7FFFFFFF);
    for (final id in ['', 'a', 'c0:Public', 'd0123456789abcdef', 'dffeeddccbbaa']) {
      final n = notifyIdFor(id);
      expect(n >= 1000 && n <= 0x7FFFFFFF, true);
      expect([notifySummaryId, notifyDisconnectedId, notifyKeepAliveId].contains(n), false);
    }
  });
}
