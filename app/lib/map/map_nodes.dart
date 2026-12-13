// What the map shows: the contacts (and nodes heard but not saved) that share a position, and the
// antenna height used for each one's line of sight (adverts carry no height: the ground's height
// from the elevation data plus this, a guess the user can change; kept on the phone).

import 'dart:convert';
import 'dart:io';

import 'package:flutter/foundation.dart';
import 'package:latlong2/latlong.dart';
import 'package:path_provider/path_provider.dart';

import '../chats.dart';
import '../mesh.dart';

enum NodeKind { repeater, room, person, sensor }

class MapNode {
  final Contact contact;
  final bool saved; // false: heard, not in the board's contacts
  MapNode(this.contact, this.saved);

  LatLng get position => LatLng(contact.latE6 / 1e6, contact.lonE6 / 1e6);
  String get name => contact.name;
  String get keyHex => contact.keyHex;
  NodeKind get kind => switch (contact.type) {
        contactRepeater => NodeKind.repeater,
        contactRoom => NodeKind.room,
        contactSensor => NodeKind.sensor,
        _ => NodeKind.person,
      };
}

List<MapNode> mapNodes(ChatsController chats) {
  final out = <MapNode>[];
  final seen = <String>{};
  for (final c in chats.store?.contacts ?? const <Contact>[]) {
    if (c.hasPosition && seen.add(c.keyHex)) out.add(MapNode(c, true));
  }
  for (final c in chats.heardContacts) {
    if (c.hasPosition && seen.add(c.keyHex)) out.add(MapNode(c, false));
  }
  return out;
}

// Antenna heights above the ground (m), per node and for "you"
class AntennaHeights {
  static const you = 'you';
  static const youDefault = 1.5; // held in the hand
  static const repeaterDefault = 6.0; // a pole or a roof: a guess
  static const personDefault = 1.5;

  static Map<String, double>? _cache;
  static final changed = ValueNotifier<int>(0); // (a height was set: the map's labels update)

  static double defaultFor(NodeKind k) => switch (k) {
        NodeKind.repeater || NodeKind.room => repeaterDefault,
        _ => personDefault,
      };

  static Future<File> _file() async => File('${(await getApplicationSupportDirectory()).path}/antenna_heights.json');

  static Future<Map<String, double>> _all() async {
    if (_cache != null) return _cache!;
    try {
      final f = await _file();
      _cache = f.existsSync()
          ? {for (final e in (jsonDecode(await f.readAsString()) as Map).entries) e.key as String: (e.value as num).toDouble()}
          : {};
    } catch (_) {
      _cache = {};
    }
    return _cache!;
  }

  static Future<double> get(String key, double fallback) async => (await _all())[key] ?? fallback;

  // Every height set so far (a copy)
  static Future<Map<String, double>> all() async => Map.of(await _all());

  static Future<bool> isSet(String key) async => (await _all()).containsKey(key);

  static Future<void> set(String key, double? metres) async {
    final m = await _all();
    if (metres == null) {
      m.remove(key);
    } else {
      m[key] = metres;
    }
    final f = await _file();
    final tmp = File('${f.path}.tmp');
    await tmp.writeAsString(jsonEncode(m), flush: true);
    await tmp.rename(f.path);
    changed.value++;
  }
}
