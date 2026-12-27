// MeshCore's contacts, channels and messages as the board sends them (docs/companion-protocol.md
// sections 7-9), and the chats' own records (kept on the phone by store.dart).

import 'dart:convert';
import 'dart:typed_data';

import 'link.dart';

const contactChat = 1, contactRepeater = 2, contactRoom = 3, contactSensor = 4;
const txtPlain = 0, txtCliData = 1, txtSignedPlain = 2, txtCliCommand = 3;
const maxTextBytes = 160;

String hexOf(List<int> b) => b.map((x) => x.toRadixString(16).padLeft(2, '0')).join();

Uint8List bytesOfHex(String h) {
  final out = Uint8List(h.length ~/ 2);
  for (var i = 0; i < out.length; i++) {
    out[i] = int.parse(h.substring(i * 2, i * 2 + 2), radix: 16);
  }
  return out;
}

String _cString(Uint8List b, int start, int maxLen) {
  var end = start;
  while (end < b.length && end < start + maxLen && b[end] != 0) {
    end++;
  }
  return utf8.decode(b.sublist(start, end), allowMalformed: true);
}

// text to the end of the frame (a stray NUL at the end left out)
String _restText(Uint8List b, int start) {
  var end = b.length;
  while (end > start && b[end - 1] == 0) {
    end--;
  }
  return start >= end ? '' : utf8.decode(b.sublist(start, end), allowMalformed: true);
}

class Contact {
  final Uint8List publicKey;
  final int type, flags;
  final int outPathLen; // 0xFF: no path known (a message floods)
  final Uint8List outPath; // the path's bytes (outPathBytes of them count)
  final String name;
  final int lastAdvert; // the contact's clock
  final int latE6, lonE6; // its advertised position (0, 0: none); never shown as numbers
  final int lastmod; // the board's clock

  Contact(this.publicKey, this.name,
      {this.type = contactChat,
      this.flags = 0,
      this.outPathLen = 0xFF,
      Uint8List? outPath,
      this.lastAdvert = 0,
      this.latE6 = 0,
      this.lonE6 = 0,
      this.lastmod = 0})
      : outPath = outPath ?? Uint8List(0);

  String get keyHex => hexOf(publicKey);
  bool get canChat => type == contactChat || type == contactRoom;
  bool get favourite => flags & 0x01 != 0;
  bool get hasPosition => latE6 != 0 || lonE6 != 0;

  // The route (path_len, docs/companion-protocol.md): null while none is known (messages flood),
  // else the hop count (0: heard directly) and each hop's hash, 1-3 bytes a hop.
  bool get routeKnown => outPathLen != 0xFF;
  int get hops => outPathLen & 63;
  int get hashSize => (outPathLen >> 6) + 1;
  List<String> get routeHops {
    if (!routeKnown) return const [];
    final n = hops, size = hashSize, out = <String>[];
    for (var i = 0; i < n && (i + 1) * size <= outPath.length; i++) {
      out.add(hexOf(outPath.sublist(i * size, (i + 1) * size)));
    }
    return out;
  }

  Contact copyWith({int? flags}) => Contact(publicKey, name,
      type: type,
      flags: flags ?? this.flags,
      outPathLen: outPathLen,
      outPath: outPath,
      lastAdvert: lastAdvert,
      latE6: latE6,
      lonE6: lonE6,
      lastmod: lastmod);

  // The 148-byte record (RESP_CONTACT 3, PUSH_NEW_ADVERT 0x8A); null if too short.
  static Contact? parse(Uint8List f) {
    if (f.length < 132) return null;
    final d = ByteData.sublistView(f);
    final pathLen = f[35];
    final pathBytes = pathLen == 0xFF ? 0 : ((pathLen & 63) * ((pathLen >> 6) + 1)).clamp(0, 64);
    return Contact(Uint8List.fromList(f.sublist(1, 33)), _cString(f, 100, 32),
        type: f[33],
        flags: f[34],
        outPathLen: pathLen,
        outPath: Uint8List.fromList(f.sublist(36, 36 + pathBytes)),
        lastAdvert: f.length >= 136 ? d.getUint32(132, Endian.little) : 0,
        latE6: f.length >= 144 ? d.getInt32(136, Endian.little) : 0,
        lonE6: f.length >= 144 ? d.getInt32(140, Endian.little) : 0,
        lastmod: f.length >= 148 ? d.getUint32(144, Endian.little) : 0);
  }

  // ADD_UPDATE_CONTACT (9): the whole record. Every field is written on the board, the path too,
  // so this carries everything it was read with.
  Uint8List toRecord(int code) {
    final b = ByteData(148);
    b.setUint8(0, code);
    final r = b.buffer.asUint8List();
    r.setRange(1, 33, publicKey);
    b.setUint8(33, type);
    b.setUint8(34, flags);
    b.setUint8(35, outPathLen);
    r.setRange(36, 36 + outPath.length.clamp(0, 64), outPath);
    final n = utf8.encode(name);
    r.setRange(100, 100 + n.length.clamp(0, 31), n);
    b.setUint32(132, lastAdvert, Endian.little);
    b.setInt32(136, latE6, Endian.little);
    b.setInt32(140, lonE6, Endian.little);
    b.setUint32(144, lastmod, Endian.little);
    return r;
  }

  Map<String, Object?> toJson() => {
        'k': keyHex,
        'n': name,
        't': type,
        'f': flags,
        'p': outPathLen,
        if (outPath.isNotEmpty) 'o': hexOf(outPath),
        'a': lastAdvert,
        if (hasPosition) 'la': latE6,
        if (hasPosition) 'lo': lonE6,
        'm': lastmod
      };

  static Contact fromJson(Map<String, dynamic> j) => Contact(bytesOfHex(j['k'] as String), j['n'] as String,
      type: j['t'] as int,
      flags: j['f'] as int,
      outPathLen: j['p'] as int,
      outPath: j['o'] == null ? null : bytesOfHex(j['o'] as String),
      lastAdvert: j['a'] as int,
      latE6: (j['la'] as int?) ?? 0,
      lonE6: (j['lo'] as int?) ?? 0,
      lastmod: j['m'] as int);
}

class Channel {
  final int index;
  final String name;
  Channel(this.index, this.name);

  // CHANNEL_INFO (18) `[18][i][name 32][secret 16]`; null for an unused slot (no name, zero secret).
  static Channel? parse(Uint8List f) {
    if (f.length < 2 || f[0] != respChannelInfo) return null;
    final name = f.length > 2 ? _cString(f, 2, 32) : '';
    final secretUsed = f.length > 34 && f.sublist(34).any((b) => b != 0);
    if (name.isEmpty && !secretUsed) return null;
    return Channel(f[1], name.isEmpty ? 'Channel ${f[1]}' : name);
  }

  Map<String, Object?> toJson() => {'i': index, 'n': name};
  static Channel fromJson(Map<String, dynamic> j) => Channel(j['i'] as int, j['n'] as String);
}

// One message frame from SYNC_NEXT_MESSAGE.
class Received {
  final bool isChannel;
  final Uint8List? keyPrefix; // a DM's sender (6 bytes)
  final int channel;
  final int pathLen; // 0xFF: it came direct
  final int txtType;
  final int time; // the sender's clock
  final Uint8List? author; // a room post's author (4-byte key prefix)
  final double? snr; // V3 frames only
  final String text;
  Received(
      {required this.isChannel,
      this.keyPrefix,
      this.channel = 0,
      required this.pathLen,
      required this.txtType,
      required this.time,
      this.author,
      this.snr,
      required this.text});

  bool get direct => pathLen == 0xFF;
  int get hops => pathLen & 63;

  // Frames 7, 8, 16, 17; null for anything else (27, channel data, is skipped) or a short frame.
  static Received? parse(Uint8List f) {
    if (f.isEmpty) return null;
    final d = ByteData.sublistView(f);
    switch (f[0]) {
      case respContactMsgRecv:
      case respContactMsgRecvV3:
        final v3 = f[0] == respContactMsgRecvV3;
        final at = v3 ? 4 : 1; // (V3: snr and 2 reserved bytes first)
        if (f.length < at + 12) return null;
        final type = f[at + 7];
        var textAt = at + 12;
        Uint8List? author;
        if (type == txtSignedPlain) {
          if (f.length < textAt + 4) return null;
          author = Uint8List.fromList(f.sublist(textAt, textAt + 4));
          textAt += 4;
        }
        return Received(
            isChannel: false,
            keyPrefix: Uint8List.fromList(f.sublist(at, at + 6)),
            pathLen: f[at + 6],
            txtType: type,
            time: d.getUint32(at + 8, Endian.little),
            author: author,
            snr: v3 ? d.getInt8(1) / 4 : null,
            text: _restText(f, textAt));
      case respChannelMsgRecv:
      case respChannelMsgRecvV3:
        final v3 = f[0] == respChannelMsgRecvV3;
        final at = v3 ? 4 : 1;
        if (f.length < at + 7) return null;
        return Received(
            isChannel: true,
            channel: f[at],
            pathLen: f[at + 1],
            txtType: f[at + 2],
            time: d.getUint32(at + 3, Endian.little),
            snr: v3 ? d.getInt8(1) / 4 : null,
            text: _restText(f, at + 7));
    }
    return null;
  }
}

// "Sender: message" (a channel message): the sender (null if none) and the message.
(String?, String) splitSender(String text) {
  final p = text.indexOf(': ');
  if (p <= 0) return (null, text);
  return (text.substring(0, p), text.substring(p + 2));
}

enum MsgStatus { received, sending, sent, delivered, failed }

class ChatMessage {
  final bool outgoing;
  final String text;
  final String? sender; // a channel's sender, a room post's author
  int time; // the sender's clock (unix s); a resend gets a new one
  final int arrived; // the phone's clock (ms): the order shown
  final bool waited; // received: it was waiting on the board when the app connected
  final int? pathLen; // received: 0xFF direct, else hops in bits 0-5
  final double? snr;
  MsgStatus status;
  int attempt; // own DM: the last try (0..3)
  int? roundTripMs; // own DM, delivered
  bool awaiting = false; // own DM: still being tried (an app stopped then: failed)
  final Set<int> acks = {}; // own DM: every expected ack of its tries (not kept)

  ChatMessage(
      {required this.outgoing,
      required this.text,
      this.sender,
      required this.time,
      required this.arrived,
      this.waited = false,
      this.pathLen,
      this.snr,
      this.status = MsgStatus.received,
      this.attempt = 0,
      this.roundTripMs});

  // The time shown for it (ms), the same in the Chats list and in the chat: when it came in, as
  // senders' clocks are often wrong. One that waited on the board came in at some time not known:
  // the sender's, unless that can't be right (after it was read, or over 30 days before).
  int get shownMs {
    final sent = time * 1000;
    if (outgoing) return sent;
    return waited && sent <= arrived && arrived - sent < const Duration(days: 30).inMilliseconds ? sent : arrived;
  }

  Map<String, Object?> toJson() => {
        'o': outgoing ? 1 : 0,
        'x': text,
        if (sender != null) 's': sender,
        't': time,
        'a': arrived,
        if (waited) 'k': 1,
        if (pathLen != null) 'p': pathLen,
        if (snr != null) 'q': snr,
        'st': status.index,
        if (attempt != 0) 'n': attempt,
        if (roundTripMs != null) 'r': roundTripMs,
        if (awaiting) 'w': 1,
      };

  static ChatMessage fromJson(Map<String, dynamic> j) {
    var st = MsgStatus.values[(j['st'] as int).clamp(0, MsgStatus.values.length - 1)];
    // (the app stopped while sending: no ack can be matched now)
    if (st == MsgStatus.sending || (j['w'] == 1 && st != MsgStatus.delivered)) st = MsgStatus.failed;
    return ChatMessage(
        outgoing: j['o'] == 1,
        text: j['x'] as String,
        sender: j['s'] as String?,
        time: j['t'] as int,
        arrived: j['a'] as int,
        waited: j['k'] == 1,
        pathLen: j['p'] as int?,
        snr: (j['q'] as num?)?.toDouble(),
        status: st,
        attempt: (j['n'] as int?) ?? 0,
        roundTripMs: j['r'] as int?);
  }
}

// One chat: a channel (by its slot and name) or a contact (by its key; by its 6-byte prefix while
// the contact isn't known).
class Conversation {
  String id; // 'c<index>:<name>' or 'd<key hex>' (a prefix until the contact is known)
  String name;
  final List<ChatMessage> messages = [];
  int unread = 0;
  int lastRead = 0; // phone clock, ms

  Conversation(this.id, this.name);

  bool get isChannel => id.startsWith('c');
  int get channelIndex => int.parse(id.substring(1, id.indexOf(':')));
  String get keyHex => id.substring(1); // a DM's (full key or prefix)
  ChatMessage? get last => messages.isEmpty ? null : messages.last;
  int get lastActivity => last?.arrived ?? 0;

  static String channelId(Channel c) => 'c${c.index}:${c.name}';
  static String dmId(String keyHex) => 'd$keyHex';
}
