// The chats: frames parsed as the 1.19 firmware sends them (docs/companion-protocol.md), the
// link's multi-frame replies with pushes in between, a direct message's retries, and the history
// kept on the phone.

import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:vesper/chats.dart';
import 'package:vesper/link.dart';
import 'package:vesper/mesh.dart';
import 'package:vesper/store.dart';

// made-up keys: 32 bytes starting with [first]
Uint8List key(int first) => Uint8List.fromList([first, ...List.generate(31, (i) => (i * 7 + first) & 0xFF)]);

Uint8List contactRecord(Uint8List pub, String name,
    {int type = contactChat, int pathLen = 2, int lastAdvert = 1000, int lastmod = 5000, int code = respContact}) {
  final b = ByteData(148);
  b.setUint8(0, code);
  final f = b.buffer.asUint8List();
  f.setRange(1, 33, pub);
  f[33] = type;
  f[34] = 0x01;
  f[35] = pathLen;
  final n = utf8.encode(name);
  f.setRange(100, 100 + n.length, n);
  b.setUint32(132, lastAdvert, Endian.little);
  b.setInt32(136, 12345678, Endian.little);
  b.setInt32(140, -7654321, Endian.little);
  b.setUint32(144, lastmod, Endian.little);
  return f;
}

Uint8List channelInfo(int i, String name, {bool secret = true}) {
  final f = Uint8List(50);
  f[0] = respChannelInfo;
  f[1] = i;
  final n = utf8.encode(name);
  f.setRange(2, 2 + n.length, n);
  if (secret) f.setRange(34, 50, List.generate(16, (k) => k + 1));
  return f;
}

Uint8List u32(int v) => (ByteData(4)..setUint32(0, v, Endian.little)).buffer.asUint8List();

// 7 / 16: a direct message
Uint8List dmFrame(List<int> prefix, String text,
    {bool v3 = true, int pathLen = 1, int type = txtPlain, int time = 1700000000, List<int>? author, int snr4 = -22}) {
  return Uint8List.fromList([
    if (v3) ...[respContactMsgRecvV3, snr4 & 0xFF, 0, 0] else respContactMsgRecv,
    ...prefix.take(6),
    pathLen,
    type,
    ...u32(time),
    ...?author,
    ...utf8.encode(text),
  ]);
}

// 8 / 17: a channel message
Uint8List chFrame(int channel, String text, {bool v3 = true, int pathLen = 3, int time = 1700000000, int snr4 = 26}) {
  return Uint8List.fromList([
    if (v3) ...[respChannelMsgRecvV3, snr4 & 0xFF, 0, 0] else respChannelMsgRecv,
    channel,
    pathLen,
    txtPlain,
    ...u32(time),
    ...utf8.encode(text),
  ]);
}

Uint8List ackPush(int ack, int rtt) => Uint8List.fromList([pushSendConfirmed, ...u32(ack), ...u32(rtt)]);

// A board as the controller sees it (the link's commands answered here, pushes injected).
class FakeChatBoard extends VesperLink {
  FakeChatBoard() : super('fake') {
    openForTest = true;
  }

  final log = <String>[];
  final contacts = <Uint8List>[];
  final channels = <int, Uint8List>{};
  final waiting = <Uint8List>[];
  bool floodPath = false; // no path known: SEND_TXT_MSG floods
  Duration contactGap = Duration.zero; // between contact records (a slow board)
  void Function(int attempt, int ack)? onSent;
  int nextAck = 0x1000;

  int? clock; // the board's clock (null: no answer)

  @override
  Future<int> getDeviceTime() async {
    log.add('clock');
    if (clock == null) throw LinkException('no answer');
    return clock!;
  }

  @override
  Future<void> setDeviceTime(int unixSeconds) async => log.add('time');

  @override
  Future<ContactsReply> getContacts({int since = 0, void Function(int got, int total)? progress}) async {
    log.add('contacts $since');
    final sent = [for (final c in contacts) if (Contact.parse(c)!.lastmod > since) c];
    progress?.call(0, contacts.length);
    for (var i = 0; i < sent.length; i++) {
      if (contactGap > Duration.zero) await Future<void>.delayed(contactGap);
      progress?.call(i + 1, contacts.length);
    }
    return ContactsReply(contacts.length, sent, contacts.isEmpty ? 0 : 5000);
  }

  @override
  Future<Uint8List> getChannel(int index) async => channels[index] ?? channelInfo(index, '', secret: false);

  @override
  Future<Uint8List> syncNextMessage() async =>
      waiting.isEmpty ? Uint8List.fromList([respNoMoreMessages]) : waiting.removeAt(0);

  @override
  Future<Uint8List?> getContactByKey(List<int> publicKey) async {
    for (final c in contacts) {
      if (hexOf(c.sublist(1, 33)) == hexOf(publicKey)) return c;
    }
    return null;
  }

  @override
  Future<SentInfo> sendText(List<int> keyPrefix, String text,
      {required int attempt, required int unixSeconds, int txtType = 0}) async {
    final ack = nextAck++;
    log.add('send $attempt');
    final cb = onSent;
    if (cb != null) Timer(const Duration(milliseconds: 5), () => cb(attempt, ack));
    return SentInfo(floodPath, ack, 30);
  }

  @override
  Future<void> sendChannelText(int channel, String text, {required int unixSeconds}) async =>
      log.add('channel $channel $text');

  @override
  Future<void> resetPath(List<int> publicKey) async {
    log.add('reset');
    floodPath = true;
    for (var i = 0; i < contacts.length; i++) {
      if (hexOf(contacts[i].sublist(1, 33)) == hexOf(publicKey)) contacts[i][35] = 0xFF;
    }
  }

  // ADD_UPDATE_CONTACT: stored as a contact record (code 3), replacing the one with its key
  @override
  Future<void> addUpdateContact(Uint8List record) async {
    expect(record.length, 148);
    expect(record[0], cmdAddUpdateContact);
    final r = Uint8List.fromList(record)..[0] = respContact;
    log.add('add ${utf8.decode(r.sublist(100, 132)).replaceAll('\x00', '')} flags ${r[34]}');
    contacts.removeWhere((c) => hexOf(c.sublist(1, 33)) == hexOf(r.sublist(1, 33)));
    contacts.add(r);
  }

  @override
  Future<void> removeContact(List<int> publicKey) async {
    log.add('remove');
    contacts.removeWhere((c) => hexOf(c.sublist(1, 33)) == hexOf(publicKey));
  }

  @override
  Future<void> shareContact(List<int> publicKey) async => log.add('share');

  @override
  Future<Uint8List> exportContact(List<int> publicKey) async => Uint8List.fromList([0x11, 0x22, 0xAB]);
}

void main() {
  late Directory tmp;
  setUp(() async => tmp = await Directory.systemTemp.createTemp('vesper_chats'));
  tearDown(() async => tmp.delete(recursive: true));

  group('parsing', () {
    test('a contact record (148 bytes)', () {
      final pub = key(0xA1);
      final c = Contact.parse(contactRecord(pub, 'Base camp', type: contactRoom, pathLen: 0x42))!;
      expect(c.publicKey, pub);
      expect(c.name, 'Base camp');
      expect(c.type, contactRoom);
      expect(c.flags, 1);
      expect(c.outPathLen, 0x42);
      expect(c.lastAdvert, 1000);
      expect(c.lastmod, 5000);
      expect(c.canChat, true);
      expect(Contact.parse(Uint8List(100)), isNull);
      // the same through JSON (the cache)
      final back = Contact.fromJson(c.toJson());
      expect([back.keyHex, back.name, back.type, back.outPathLen, back.lastmod], [c.keyHex, c.name, c.type, c.outPathLen, c.lastmod]);
    });

    test('CHANNEL_INFO: used, unused, secret only', () {
      final ch = Channel.parse(channelInfo(0, 'Public'))!;
      expect([ch.index, ch.name], [0, 'Public']);
      expect(Channel.parse(channelInfo(5, '', secret: false)), isNull);
      expect(Channel.parse(channelInfo(7, '', secret: true))!.name, 'Channel 7');
      // strcpy'd name: read to the first 0, junk after it ignored
      final f = channelInfo(2, '#zixx');
      f[2 + 6] = 0x41;
      expect(Channel.parse(f)!.name, '#zixx');
    });

    test('frames 7 and 16: a direct message, SNR, path', () {
      final pre = key(0xB2).sublist(0, 6);
      final a = Received.parse(dmFrame(pre, 'hello there', v3: false, pathLen: 2))!;
      expect([a.isChannel, a.txtType, a.time, a.text, a.hops, a.direct], [false, 0, 1700000000, 'hello there', 2, false]);
      expect(a.keyPrefix, pre);
      expect(a.snr, isNull);
      final b = Received.parse(dmFrame(pre, 'ok', pathLen: 0xFF, snr4: -22))!;
      expect(b.direct, true);
      expect(b.snr, -5.5);
      expect(b.text, 'ok');
    });

    test('frames 7 / 16, txt_type 2: a room post with its author', () {
      final room = key(0xC3).sublist(0, 6);
      final author = key(0xD4).sublist(0, 4);
      for (final v3 in [false, true]) {
        final r = Received.parse(dmFrame(room, 'meeting at 6', v3: v3, type: txtSignedPlain, author: author))!;
        expect(r.txtType, txtSignedPlain);
        expect(r.author, author);
        expect(r.text, 'meeting at 6');
      }
    });

    test('frames 8 and 17: a channel message; 27 skipped', () {
      final a = Received.parse(chFrame(3, 'Ann: hi all', v3: false, pathLen: 0x43))!;
      expect([a.isChannel, a.channel, a.hops, a.text, a.snr], [true, 3, 3, 'Ann: hi all', null]);
      final b = Received.parse(chFrame(0, 'Bob: x', snr4: 26))!;
      expect([b.channel, b.snr, b.time], [0, 6.5, 1700000000]);
      expect(Received.parse(Uint8List.fromList([respChannelDataRecv, 0, 0, 0, 1, 0xFF, 1, 0, 2, 9, 9])), isNull);
      expect(Received.parse(Uint8List.fromList([respChannelMsgRecvV3, 0, 0])), isNull); // too short
    });

    test('"Sender: message" split at the first ": "', () {
      expect(splitSender('Ann: hi: there'), ('Ann', 'hi: there'));
      expect(splitSender('no sender here'), (null, 'no sender here'));
      expect(splitSender(': odd'), (null, ': odd'));
      expect(splitSender('Bob:no space'), (null, 'Bob:no space'));
    });
  });

  group('link', () {
    test('GET_CONTACTS collects 2, N x 3, 4 with pushes in between', () async {
      final link = _ScriptedLink();
      final pushes = <int>[];
      link.pushes.listen((f) => pushes.add(f[0]));
      link.script = (frame) => [
            Uint8List.fromList([respContactsStart, ...u32(2)]),
            Uint8List.fromList([0x88, 1, 2, 3]),
            contactRecord(key(1), 'One'),
            Uint8List.fromList([pushMsgWaiting]),
            contactRecord(key(2), 'Two', lastmod: 7000),
            Uint8List.fromList([respEndOfContacts, ...u32(7000)]),
          ];
      final r = await link.getContacts(since: 100);
      expect(link.written.single.sublist(0, 1), [cmdGetContacts]);
      expect(link.written.single.length, 5); // with since
      expect(r.total, 2);
      expect(r.records.map((f) => Contact.parse(f)!.name), ['One', 'Two']);
      expect(r.mostRecentLastmod, 7000);
      await Future<void>.delayed(Duration.zero);
      expect(pushes, [0x88, pushMsgWaiting]);
    });

    test('SYNC_NEXT_MESSAGE takes any message frame; SET_DEVICE_TIME takes ERR 6', () async {
      final link = _ScriptedLink();
      link.script = (frame) => [chFrame(1, 'A: b')];
      expect((await link.syncNextMessage())[0], respChannelMsgRecvV3);
      link.script = (frame) => [Uint8List.fromList([respNoMoreMessages])];
      expect((await link.syncNextMessage())[0], respNoMoreMessages);
      link.script = (frame) => [Uint8List.fromList([respErr, errIllegalArg])];
      await link.setDeviceTime(5); // (no throw)
      link.script = (frame) => [Uint8List.fromList([respErr, 3])];
      expect(link.setDeviceTime(5), throwsA(isA<LinkException>()));
    });
  });

  group('direct message retries', () {
    Future<(FakeChatBoard, ChatsController, Conversation)> setup() async {
      final board = FakeChatBoard()..contacts.add(contactRecord(key(0x11), 'Friend'));
      final c = ChatsController(board, storeRoot: tmp, ackMargin: const Duration(milliseconds: 20));
      await c.start(SelfInfo('Me', key(0x99)), null);
      board.log.clear();
      return (board, c, c.conversationForContact(c.store!.contacts.single));
    }

    test('no ack: three tries on the path, then reset path and once by flood', () async {
      final (board, c, conv) = await setup();
      await c.send(conv, 'are you there?');
      expect(board.log, ['send 0', 'send 1', 'send 2', 'reset', 'send 3']);
      expect(conv.messages.single.status, MsgStatus.failed);
      expect(conv.messages.single.attempt, 3);
      c.dispose();
    });

    test('an ack stops the tries: delivered', () async {
      final (board, c, conv) = await setup();
      board.onSent = (attempt, ack) {
        if (attempt == 1) board.injectFrame(ackPush(ack, 1234));
      };
      await c.send(conv, 'hi');
      expect(board.log, ['send 0', 'send 1']);
      expect(conv.messages.single.status, MsgStatus.delivered);
      expect(conv.messages.single.roundTripMs, 1234);
      c.dispose();
    });

    test('an earlier try\'s ack counts too, even after it failed', () async {
      final (board, c, conv) = await setup();
      final acks = <int>[];
      board.onSent = (attempt, ack) => acks.add(ack);
      await c.send(conv, 'late one');
      expect(conv.messages.single.status, MsgStatus.failed);
      board.injectFrame(ackPush(acks.first, 9000));
      await Future<void>.delayed(Duration.zero);
      expect(conv.messages.single.status, MsgStatus.delivered);
      c.dispose();
    });

    test('no path known: two tries, both flood (floods capped at two)', () async {
      final (board, c, conv) = await setup();
      board.floodPath = true;
      await c.send(conv, 'x');
      expect(board.log, ['send 0', 'send 1']);
      expect(conv.messages.single.status, MsgStatus.failed);
      c.dispose();
    });

    test('a failed one sent again: a new message with a new try', () async {
      final (board, c, conv) = await setup();
      board.floodPath = true;
      await c.send(conv, 'again');
      board.log.clear();
      board.onSent = (attempt, ack) => board.injectFrame(ackPush(ack, 10));
      await c.resend(conv, conv.messages.single);
      expect(board.log, ['send 0']);
      expect(conv.messages.single.status, MsgStatus.delivered);
      c.dispose();
    });

    test('a channel message: sent once the board says OK', () async {
      final (board, c, _) = await setup();
      final ch = c.conversationForChannel(Channel(2, '#zixx'));
      expect(c.maxBytesFor(ch), 160 - 4); // "Me: "
      await c.send(ch, 'radio check');
      expect(board.log, ['channel 2 radio check']);
      expect(ch.messages.single.status, MsgStatus.sent);
      c.dispose();
    });
  });

  group('receiving', () {
    test('sync on connect, a push drains again, unread counts, room authors, CLI replies left out', () async {
      final friend = key(0x21), room = key(0x22), author = key(0x23);
      final board = FakeChatBoard()
        ..contacts.addAll([
          contactRecord(friend, 'Friend'),
          contactRecord(room, 'The Room', type: contactRoom),
          contactRecord(author, 'Poster'),
        ])
        ..channels[0] = channelInfo(0, 'Public')
        ..channels[4] = channelInfo(4, '#zixx')
        ..waiting.addAll([
          chFrame(4, 'Ann: hello'),
          dmFrame(friend, 'hey', pathLen: 0xFF),
          dmFrame(friend, 'reply text', type: txtCliData),
          dmFrame(room, 'post', type: txtSignedPlain, author: author.sublist(0, 4)),
          Uint8List.fromList([respChannelDataRecv, 0, 0, 0, 4, 0xFF, 1, 0, 1, 7]),
        ]);
      final c = ChatsController(board, storeRoot: tmp);
      await c.start(SelfInfo('Me', key(0x99)), DeviceInfo(14, 'v1.19', 'x', maxChannels: 8));
      expect(c.store!.channels.map((x) => x.name), ['Public', '#zixx']);
      expect(c.channelRows.first.$1.name, '#zixx'); // (has a message: first)
      final ch = c.channelRows.first.$2!;
      expect([ch.messages.single.sender, ch.messages.single.text, ch.unread], ['Ann', 'hello', 1]);
      final dm = c.conversationForContact(c.store!.contacts.first);
      expect(dm.messages.map((m) => m.text), ['hey']); // (the CLI reply not in it)
      expect(dm.messages.single.pathLen, 0xFF);
      final roomConv = c.conversationForContact(c.store!.contacts[1]);
      expect([roomConv.messages.single.sender, roomConv.messages.single.text], ['Poster', 'post']);
      expect(c.totalUnread, 3);
      expect(c.unreadIn(channels: false), 2);

      // open: read; what comes in while open stays read
      c.open(dm);
      expect(dm.unread, 0);
      board.waiting.add(dmFrame(friend, 'more'));
      board.injectFrame(Uint8List.fromList([pushMsgWaiting]));
      await Future<void>.delayed(const Duration(milliseconds: 10));
      expect(dm.messages.last.text, 'more');
      expect(dm.unread, 0);
      c.close(dm);

      // someone not in the contacts: kept under the key prefix, moved once known
      final stranger = key(0x31);
      board.waiting.add(dmFrame(stranger, 'who am i'));
      board.injectFrame(Uint8List.fromList([pushMsgWaiting]));
      await Future<void>.delayed(const Duration(milliseconds: 10));
      final before = c.directRows.firstWhere((r) => r.$1 == null).$2!;
      expect([before.name.startsWith('Unknown '), before.messages.single.text], [true, 'who am i']);
      c.open(before); // (on screen while it moves)
      board.contacts.add(contactRecord(stranger, 'Stranger'));
      board.injectFrame(Uint8List.fromList([pushAdvert, ...stranger]));
      await Future<void>.delayed(const Duration(milliseconds: 10));
      final known = c.directRows.firstWhere((r) => r.$1?.name == 'Stranger').$2!;
      expect(identical(known, before), true); // (the open screen's object: the same one)
      expect([known.name, known.messages.single.text, c.openId], ['Stranger', 'who am i', known.id]);
      expect(c.directRows.where((r) => r.$1 == null), isEmpty);
      c.dispose();
    });
  });

  group('contacts read again', () {
    test('only the changed ones, unless the board\'s clock went back (switched off): then all', () async {
      final a = key(0x41), b = key(0x42);
      final board = FakeChatBoard()
        ..clock = 6000
        ..contacts.addAll([contactRecord(a, 'A', lastmod: 4000), contactRecord(b, 'B', lastmod: 5000)]);
      final c = ChatsController(board, storeRoot: tmp);
      final me = SelfInfo('Me', key(0x99)), dev = DeviceInfo(14, 'v1.19', 'x', maxChannels: 1);
      await c.start(me, dev);
      expect(board.log.where((l) => l.startsWith('contacts')), ['contacts 0']); // (the first time: all)
      expect(c.store!.contactsLastmod, 5000);

      // the clock still ahead of the last read: only what changed since
      board.log.clear();
      await c.start(me, dev);
      expect(board.log.take(3), ['clock', 'time', 'contacts 5000']);

      // switched off and on: its clock started again from a fixed date, behind the last read; a
      // repeater heard meanwhile has an older lastmod than the last read: all read again, so it comes
      final r = key(0x43);
      board
        ..clock = 3500 // (behind the last read, 5000)
        ..contacts.add(contactRecord(r, 'Hill Repeater', type: contactRepeater, lastmod: 3000));
      board.log.clear();
      await c.start(me, dev);
      expect(board.log.take(3), ['clock', 'time', 'contacts 0']);
      expect(c.store!.contacts.map((x) => x.name), containsAll(['A', 'B', 'Hill Repeater']));

      // no answer about the clock: as before
      board
        ..clock = null
        ..log.clear();
      await c.start(me, dev);
      expect(board.log.take(3), ['clock', 'time', 'contacts 5000']);
      c.dispose();
    });
  });

  group('sync progress', () {
    test('contacts n / total, channels i / max, messages counted, then idle; at most every 100 ms', () async {
      final board = FakeChatBoard()
        ..contactGap = const Duration(milliseconds: 1)
        ..channels[0] = channelInfo(0, 'Public')
        ..waiting.addAll([chFrame(0, 'Ann: one'), chFrame(0, 'Bob: two')]);
      for (var i = 0; i < 240; i++) {
        board.contacts.add(contactRecord(key(i), 'Node $i'));
      }
      final c = ChatsController(board, storeRoot: tmp);
      final seen = <(SyncPhase, int, int, String?, double?)>[];
      c.addListener(() => seen.add((c.phase, c.phaseDone, c.phaseTotal, c.syncLabel, c.syncFraction)));
      expect(c.syncLabel, isNull);
      await c.start(SelfInfo('Me', key(0x99)), DeviceInfo(14, 'v1.19', 'x', maxChannels: 40));

      // the phases in order, each once
      final phases = <SyncPhase>[];
      for (final s in seen) {
        if (phases.isEmpty || phases.last != s.$1) phases.add(s.$1);
      }
      expect(phases, [SyncPhase.idle, SyncPhase.contacts, SyncPhase.channels, SyncPhase.messages, SyncPhase.idle]);

      final contacts = seen.where((s) => s.$1 == SyncPhase.contacts).toList();
      // (the total known from CONTACTS_START on: a full read, the end shown)
      expect(contacts.first.$4, 'Contacts 0…');
      expect(contacts[1].$4, 'Contacts 0 / 240');
      expect(contacts.skip(1).every((s) => s.$3 == 240), true);
      expect(contacts.length, lessThan(40)); // (240 records, ~1 ms apart: throttled)
      final mid = contacts.lastWhere((s) => s.$2 > 0);
      expect(mid.$4, 'Contacts ${mid.$2} / 240');
      expect(mid.$5, closeTo(mid.$2 / 240, 1e-9));

      final channels = seen.firstWhere((s) => s.$1 == SyncPhase.channels);
      expect([channels.$3, channels.$4, channels.$5], [40, 'Channels 0 / 40', 0.0]);

      final messages = seen.where((s) => s.$1 == SyncPhase.messages).toList();
      expect(messages.every((s) => s.$3 == 0 && s.$5 == null), true); // (no total: no end shown)
      expect(messages.last.$4, 'Messages 2…');

      expect([c.phase, c.syncing, c.syncLabel, c.syncFraction], [SyncPhase.idle, false, null, null]);

      // again: only the changed contacts come, so the board's total isn't how many (no end)
      seen.clear();
      board.contacts.add(contactRecord(key(0xF0), 'New one', lastmod: 6000));
      await c.start(SelfInfo('Me', key(0x99)), DeviceInfo(14, 'v1.19', 'x', maxChannels: 8));
      final again = seen.where((s) => s.$1 == SyncPhase.contacts).toList();
      expect(again.every((s) => s.$3 == 0 && s.$5 == null), true);
      expect(again.first.$4, 'Contacts 0…');
      c.dispose();
    });
  });

  group('chat events (for the notifications)', () {
    test('the sync is bracketed, own room posts flagged, open conversation flagged, sends not told', () async {
      final friend = key(0x41), room = key(0x42);
      final me = key(0x99);
      final board = FakeChatBoard()
        ..contacts.addAll([contactRecord(friend, 'Friend'), contactRecord(room, 'The Room', type: contactRoom)])
        ..waiting.addAll([
          dmFrame(friend, 'queued'),
          dmFrame(room, 'my own post', type: txtSignedPlain, author: me.sublist(0, 4)),
        ]);
      final c = ChatsController(board, storeRoot: tmp);
      final ev = _Events();
      c.events = ev;
      await c.start(SelfInfo('Me', me), null);
      expect(ev.log, [
        'start',
        'got Friend queued self=false screen=false',
        'got The Room my own post self=true screen=false',
        'end',
      ]);

      ev.log.clear();
      final dm = c.conversationForContact(c.store!.contacts.first);
      c.open(dm);
      board.waiting.add(dmFrame(friend, 'while open'));
      board.injectFrame(Uint8List.fromList([pushMsgWaiting]));
      await Future<void>.delayed(const Duration(milliseconds: 10));
      board.onSent = (attempt, ack) => board.injectFrame(ackPush(ack, 5));
      await c.send(dm, 'mine');
      expect(ev.log, ['opened Friend', 'got Friend while open self=false screen=true']);
      c.dispose();
    });

    test('read from the list (a long press): unread gone, its notification too, not opened', () async {
      final board = FakeChatBoard();
      final c = ChatsController(board, storeRoot: tmp);
      final ev = _Events();
      c.events = ev;
      await c.start(SelfInfo('Me', key(0x99)), null);
      ev.log.clear();
      final ch = c.store!.conversation('c3:#zixx', '#zixx')..unread = 3;
      expect(c.unreadIn(channels: true), 3);
      c.readFromList(ch);
      expect([ch.unread, c.unreadIn(channels: true), c.openId], [0, 0, null]);
      expect(ev.log, ['opened #zixx']); // (its notification cleared)
      c.dispose();
    });
  });

  group('contacts', () {
    test('the record\'s route, position and bytes back out as ADD_UPDATE_CONTACT', () {
      final rec = contactRecord(key(0x31), 'Hilltop', type: contactRepeater, pathLen: 0x42); // 2 hops, 2-byte hashes
      rec.setRange(36, 40, [0xAA, 0xBB, 0xCC, 0xDD]);
      final c = Contact.parse(rec)!;
      expect(c.routeKnown, true);
      expect(c.hops, 2);
      expect(c.routeHops, ['aabb', 'ccdd']);
      expect(c.hasPosition, true);
      expect(c.favourite, true);
      final out = c.toRecord(cmdAddUpdateContact);
      expect(out[0], cmdAddUpdateContact);
      expect(out.sublist(1), rec.sublist(1)); // every field as read
      final back = Contact.fromJson(c.toJson());
      expect([back.routeHops, back.latE6, back.lonE6], [c.routeHops, c.latE6, c.lonE6]);
      expect(Contact.parse(contactRecord(key(0x32), 'X', pathLen: 0xFF))!.routeHops, isEmpty);
    });

    test('heard (0x8A) listed, newest first, added, then gone from the list; full (0x90)', () async {
      final board = FakeChatBoard()..contacts.add(contactRecord(key(0x41), 'Known'));
      final c = ChatsController(board, storeRoot: tmp);
      await c.start(SelfInfo('Me', key(0x99)), DeviceInfo(14, 'v1.19', 'x', maxChannels: 8));
      board.injectFrame(contactRecord(key(0x42), 'Stranger', code: pushNewAdvert));
      board.injectFrame(contactRecord(key(0x43), 'Repeater 2', type: contactRepeater, code: pushNewAdvert));
      board.injectFrame(contactRecord(key(0x41), 'Known', code: pushNewAdvert)); // already a contact: not listed
      await Future<void>.delayed(Duration.zero);
      expect(c.heardContacts.map((x) => x.name), ['Repeater 2', 'Stranger']);
      await c.addHeard(c.heardContacts.last);
      expect(board.log.where((l) => l.startsWith('add')), ['add Stranger flags 1']);
      expect(c.heardContacts.map((x) => x.name), ['Repeater 2']);
      expect(c.store!.contacts.map((x) => x.name), containsAll(['Known', 'Stranger']));
      expect(c.contactsFull, false);
      board.injectFrame(Uint8List.fromList([pushContactsFull]));
      await Future<void>.delayed(Duration.zero);
      expect(c.contactsFull, true);
      c.dispose();
    });

    test('favourite, reset route, remove, share, link', () async {
      final pal = key(0x51);
      final board = FakeChatBoard()..contacts.add(contactRecord(pal, 'Pal', pathLen: 1));
      final c = ChatsController(board, storeRoot: tmp);
      await c.start(SelfInfo('Me', key(0x99)), DeviceInfo(14, 'v1.19', 'x', maxChannels: 8));
      Contact pals() => c.store!.contacts.firstWhere((x) => x.keyHex == hexOf(pal));
      await c.setFavourite(pals(), false);
      expect(pals().favourite, false);
      expect(pals().outPathLen, 1); // (the path echoed, not lost)
      await c.setFavourite(pals(), true);
      expect(pals().favourite, true);
      await c.resetRoute(pals());
      expect(pals().routeKnown, false);
      await c.shareContact(pals());
      expect(await c.contactLink(pals()), 'meshcore://1122ab');
      await c.removeContact(pals());
      expect(c.store!.contacts, isEmpty);
      expect(board.log.where((l) => !l.startsWith('contacts') && l != 'time' && l != 'clock'),
          ['add Pal flags 0', 'add Pal flags 1', 'reset', 'share', 'remove']);
      c.dispose();
    });
  });

  group('the time shown', () {
    const day = 86400;
    ChatMessage m(int time, int arrivedS, {bool waited = false, bool out = false}) =>
        ChatMessage(outgoing: out, text: 'x', time: time, arrived: arrivedS * 1000, waited: waited);

    test('live: when it came in, whatever the sender\'s clock says', () {
      expect(m(5000, 9000).shownMs, 9000 * 1000);
      expect(m(99000, 9000).shownMs, 9000 * 1000);
    });
    test('waited on the board: the sender\'s, unless it can\'t be right', () {
      expect(m(5000, 9000, waited: true).shownMs, 5000 * 1000);
      expect(m(9001, 9000, waited: true).shownMs, 9000 * 1000);
      expect(m(day, 40 * day, waited: true).shownMs, 40 * day * 1000);
    });
    test('own: when it was sent; and kept through the store', () {
      expect(m(8000, 9000, out: true).shownMs, 8000 * 1000);
      expect(ChatMessage.fromJson(m(5000, 9000, waited: true).toJson()).shownMs, 5000 * 1000);
      expect(ChatMessage.fromJson(m(5000, 9000).toJson()).shownMs, 9000 * 1000);
    });
    test('the connect\'s batch is marked as waited, a later message isn\'t', () async {
      final board = FakeChatBoard()
        ..channels[0] = channelInfo(0, 'Public')
        ..waiting.add(chFrame(0, 'Ann: one'));
      final c = ChatsController(board, storeRoot: tmp);
      await c.start(SelfInfo('Me', key(9)), null);
      board.waiting.add(chFrame(0, 'Ann: two'));
      await c.drain();
      expect([for (final m in c.store!.conversations.values.single.messages) (m.text, m.waited)], [('one', true), ('two', false)]);
      c.dispose();
    });
  });

  group('store', () {
    test('round trip: messages, unread, contacts, channels; a send cut off comes back failed', () async {
      final boardKey = hexOf(key(0x77));
      final s = await ChatStore.forBoard(boardKey, root: tmp);
      s.contacts = [Contact.parse(contactRecord(key(1), 'One'))!];
      s.channels = [Channel(0, 'Public'), Channel(3, '#zixx')];
      s.contactsLastmod = 4242;
      final ch = s.conversation('c3:#zixx', '#zixx')..unread = 2;
      ch.messages.add(ChatMessage(outgoing: false, text: 'hi', sender: 'Ann', time: 10, arrived: 11, pathLen: 2, snr: 6.5));
      final dm = s.conversation(Conversation.dmId(hexOf(key(1))), 'One');
      dm.messages.addAll([
        ChatMessage(outgoing: true, text: 'sent', time: 20, arrived: 21, status: MsgStatus.delivered, roundTripMs: 800),
        ChatMessage(outgoing: true, text: 'cut off', time: 30, arrived: 31, status: MsgStatus.sending),
        ChatMessage(outgoing: true, text: 'mid retry', time: 40, arrived: 41, status: MsgStatus.sent)..awaiting = true,
      ]);
      s.changed(ch);
      s.changed(dm);
      await s.flush();

      final b = await ChatStore.forBoard(boardKey, root: tmp);
      expect(b.contactsLastmod, 4242);
      expect(b.contacts.single.name, 'One');
      expect(b.channels.map((c) => c.name), ['Public', '#zixx']);
      final ch2 = b.conversations['c3:#zixx']!;
      expect([ch2.unread, ch2.isChannel, ch2.channelIndex], [2, true, 3]);
      final m = ch2.messages.single;
      expect([m.text, m.sender, m.time, m.pathLen, m.snr, m.outgoing], ['hi', 'Ann', 10, 2, 6.5, false]);
      final dm2 = b.conversations[Conversation.dmId(hexOf(key(1)))]!;
      expect(dm2.messages.map((m) => m.status), [MsgStatus.delivered, MsgStatus.failed, MsgStatus.failed]);
      expect(dm2.messages.first.roundTripMs, 800);

      // another board: its own, empty
      final other = await ChatStore.forBoard(hexOf(key(0x78)), root: tmp);
      expect(other.conversations, isEmpty);
    });

    test('keeps the newest 2000 of a conversation', () async {
      final s = ChatStore(Directory('${tmp.path}/x'));
      await s.load();
      final c = s.conversation('c0:Public', 'Public');
      for (var i = 0; i < keepMessages + 50; i++) {
        c.messages.add(ChatMessage(outgoing: false, text: '$i', time: i, arrived: i));
      }
      s.changed(c);
      await s.flush();
      expect(c.messages.length, keepMessages);
      expect(c.messages.first.text, '50');
      final b = ChatStore(Directory('${tmp.path}/x'));
      await b.load();
      expect(b.conversations['c0:Public']!.messages.length, keepMessages);
    });
  });
}

// The real link, its frames answered by [script] (as the board would, one by one).
class _ScriptedLink extends VesperLink {
  _ScriptedLink() : super('scripted') {
    openForTest = true;
  }
  final written = <Uint8List>[];
  List<Uint8List> Function(Uint8List frame) script = (_) => [];

  @override
  Future<void> writeFrame(Uint8List frame) async {
    written.add(frame);
    final replies = script(frame);
    Future<void>(() async {
      for (final r in replies) {
        await Future<void>.delayed(const Duration(milliseconds: 1));
        injectFrame(r);
      }
    });
  }
}

class _Events implements ChatEvents {
  final log = <String>[];
  @override
  void syncStarted() => log.add('start');
  @override
  void syncEnded() => log.add('end');
  @override
  void received(Conversation c, ChatMessage m, {required bool fromSelf, required bool onScreen}) =>
      log.add('got ${c.name} ${m.text} self=$fromSelf screen=$onScreen');
  @override
  void opened(Conversation c) => log.add('opened ${c.name}');
}
