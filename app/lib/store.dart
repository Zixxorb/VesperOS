// The chats kept on the phone, one folder per board (by its key, so two boards don't mix): the
// contacts and channels last read (shown at once on connect), and each conversation's messages
// (the newest 2000) with its unread count. JSON files, written a moment after a change (each to a
// .tmp first, then renamed over: a crash mid-write leaves the old file whole).

import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:path_provider/path_provider.dart';

import 'mesh.dart';

const keepMessages = 2000;

class ChatStore {
  final Directory dir;
  final Duration delay;

  final Map<String, Conversation> conversations = {};
  List<Contact> contacts = [];
  List<Channel> channels = [];
  int contactsLastmod = 0; // the board's clock: GET_CONTACTS(since)

  final Set<String> _dirty = {};
  bool _stateDirty = false;
  Timer? _timer;
  Future<void> _writing = Future.value();

  ChatStore(this.dir, {this.delay = const Duration(seconds: 1)});

  // The board's own folder under the app's documents (or [root], tests).
  static Future<ChatStore> forBoard(String boardKeyHex, {Directory? root}) async {
    final base = root ?? await getApplicationDocumentsDirectory();
    final id = boardKeyHex.length > 16 ? boardKeyHex.substring(0, 16) : boardKeyHex;
    final s = ChatStore(Directory('${base.path}/chats/$id'));
    await s.load();
    return s;
  }

  // The board used last (its folder written last); null: none yet. Only read: nothing is written
  // unless something is changed in it.
  static Future<ChatStore?> latest({Directory? root}) async {
    try {
      final base = root ?? await getApplicationDocumentsDirectory();
      Directory? newest;
      DateTime? at;
      await for (final d in Directory('${base.path}/chats').list()) {
        final f = File('${d.path}/state.json');
        if (d is! Directory || !await f.exists()) continue;
        final t = await f.lastModified();
        if (at == null || t.isAfter(at)) (newest, at) = (d, t);
      }
      if (newest == null) return null;
      final s = ChatStore(newest);
      await s.load();
      return s;
    } catch (_) {
      return null; // (no folder yet)
    }
  }

  File get _stateFile => File('${dir.path}/state.json');
  File _convFile(String id) => File('${dir.path}/m_${hexOf(utf8.encode(id))}.json');

  Future<void> load() async {
    await dir.create(recursive: true);
    try {
      final j = jsonDecode(await _stateFile.readAsString()) as Map<String, dynamic>;
      contactsLastmod = (j['since'] as int?) ?? 0;
      contacts = [for (final c in (j['contacts'] as List? ?? [])) Contact.fromJson(c as Map<String, dynamic>)];
      channels = [for (final c in (j['channels'] as List? ?? [])) Channel.fromJson(c as Map<String, dynamic>)];
      for (final e in (j['convs'] as Map<String, dynamic>? ?? {}).entries) {
        final m = e.value as Map<String, dynamic>;
        final c = Conversation(e.key, m['n'] as String)
          ..unread = (m['u'] as int?) ?? 0
          ..lastRead = (m['r'] as int?) ?? 0;
        conversations[c.id] = c;
      }
    } catch (_) {
      // (none yet, or unreadable: start empty; the board fills the contacts and channels again)
    }
    for (final c in conversations.values) {
      try {
        final list = jsonDecode(await _convFile(c.id).readAsString()) as List;
        c.messages.addAll([for (final m in list) ChatMessage.fromJson(m as Map<String, dynamic>)]);
      } catch (_) {}
    }
  }

  Conversation conversation(String id, String name) => conversations.putIfAbsent(id, () {
        _stateDirty = true;
        return Conversation(id, name);
      });

  // A conversation's messages (and the state) changed.
  void changed(Conversation c) {
    if (c.messages.length > keepMessages) c.messages.removeRange(0, c.messages.length - keepMessages);
    _dirty.add(c.id);
    _stateDirty = true;
    _later();
  }

  // Contacts, channels, unread counts changed.
  void stateChanged() {
    _stateDirty = true;
    _later();
  }

  // Moves a conversation to a new id (a contact first known by its prefix, now by its key): the
  // same object (a screen may have it open), or into the one already there.
  void rename(Conversation c, String id) {
    conversations.remove(c.id);
    _dirty.remove(c.id);
    final old = _convFile(c.id);
    _writing = _writing.then((_) async {
      try {
        await old.delete();
      } catch (_) {}
    });
    final into = conversations[id];
    if (into != null) {
      into.messages
        ..addAll(c.messages)
        ..sort((a, b) => a.arrived.compareTo(b.arrived));
      into.unread += c.unread;
      changed(into);
    } else {
      c.id = id;
      conversations[id] = c;
      changed(c);
    }
  }

  void _later() {
    _timer ??= Timer(delay, () {
      _timer = null;
      flush();
    });
  }

  // Writes what changed now (one write at a time, in order).
  Future<void> flush() {
    _timer?.cancel();
    _timer = null;
    final ids = _dirty.toList();
    _dirty.clear();
    final state = _stateDirty;
    _stateDirty = false;
    // (encoded now: later changes go in the next write)
    final files = <File, String>{
      for (final id in ids)
        if (conversations[id] != null) _convFile(id): jsonEncode([for (final m in conversations[id]!.messages) m.toJson()]),
      if (state) _stateFile: jsonEncode(_stateJson()),
    };
    if (files.isEmpty) return _writing;
    _writing = _writing.then((_) async {
      for (final e in files.entries) {
        try {
          final tmp = File('${e.key.path}.tmp');
          await tmp.writeAsString(e.value, flush: true);
          await tmp.rename(e.key.path);
        } catch (_) {
          // (the phone's storage is full or gone: the chats still work, only not kept)
        }
      }
    });
    return _writing;
  }

  Map<String, Object?> _stateJson() => {
        'v': 1,
        'since': contactsLastmod,
        'contacts': [for (final c in contacts) c.toJson()],
        'channels': [for (final c in channels) c.toJson()],
        'convs': {
          for (final c in conversations.values) c.id: {'n': c.name, 'u': c.unread, 'r': c.lastRead},
        },
      };
}
