// Offline areas: a box of the map saved on the phone (the chosen map styles and the elevation for
// the line of sight), for places without signal. Kept in the app's files (left out of backups:
// they're big and can be downloaded again).

import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:latlong2/latlong.dart';

import 'geo.dart';
import 'tiles.dart';

class OfflineArea {
  final String name;
  final LatLngBox box;
  final List<String> styles; // source ids
  final int maxZoom;
  final int tiles, bytes, failed;
  final DateTime saved;
  OfflineArea(this.name, this.box, this.styles, this.maxZoom, this.tiles, this.bytes, this.failed, this.saved);

  AreaPlan plan() => AreaPlan(box, [for (final id in styles) ...mapStyles.where((s) => s.id == id)], maxZoom);

  Map<String, Object> toJson() => {
        'name': name,
        's': box.sw.latitude,
        'w': box.sw.longitude,
        'n': box.ne.latitude,
        'e': box.ne.longitude,
        'styles': styles,
        'z': maxZoom,
        'tiles': tiles,
        'bytes': bytes,
        'failed': failed,
        'at': saved.millisecondsSinceEpoch,
      };

  static OfflineArea fromJson(Map<String, dynamic> j) => OfflineArea(
        j['name'] as String,
        LatLngBox(LatLng((j['s'] as num).toDouble(), (j['w'] as num).toDouble()),
            LatLng((j['n'] as num).toDouble(), (j['e'] as num).toDouble())),
        [for (final s in j['styles'] as List) s as String],
        j['z'] as int,
        j['tiles'] as int,
        j['bytes'] as int,
        (j['failed'] as int?) ?? 0,
        DateTime.fromMillisecondsSinceEpoch(j['at'] as int),
      );
}

// Downloads stop being offered past this many tiles (be kind to the free servers)
const maxAreaTiles = 20000;

class OfflineAreas {
  final TileStore store;
  OfflineAreas(this.store);

  File get _file => File('${store.offlineDir.path}/areas.json');

  Future<List<OfflineArea>> list() async {
    try {
      if (!await _file.exists()) return [];
      final j = jsonDecode(await _file.readAsString()) as List;
      return [for (final a in j) OfflineArea.fromJson(a as Map<String, dynamic>)];
    } catch (_) {
      return [];
    }
  }

  Future<void> _write(List<OfflineArea> all) async {
    await store.offlineDir.create(recursive: true);
    final tmp = File('${_file.path}.tmp');
    await tmp.writeAsString(jsonEncode([for (final a in all) a.toJson()]), flush: true);
    await tmp.rename(_file.path);
  }

  // Every tile of the plan into the kept folder, 4 at a time. [cancelled]: stop early (what's
  // fetched stays, the area is saved only when finished).
  Future<OfflineArea?> download(String name, AreaPlan plan,
      {void Function(int done, int total, int failed)? progress, bool Function()? cancelled}) async {
    final total = plan.count;
    final it = plan.tiles().iterator;
    var done = 0, failed = 0;
    Future<void> worker() async {
      while (!(cancelled?.call() ?? false)) {
        if (!it.moveNext()) return;
        final (s, t) = it.current;
        final ok = await store.keep(s, t.z, t.x, t.y);
        done++;
        if (!ok) failed++;
        progress?.call(done, total, failed);
      }
    }

    await Future.wait([for (var i = 0; i < store.maxParallel; i++) worker()]);
    if (cancelled?.call() ?? false) {
      await _removeUnused(plan, await list()); // (stopped: what came in so far goes again)
      return null;
    }
    var bytes = 0;
    for (final (s, t) in plan.tiles()) {
      final f = store.offlineFile(s, t.z, t.x, t.y);
      if (await f.exists()) bytes += await f.length();
    }
    final area = OfflineArea(name, plan.box, [for (final s in plan.styles) s.id], plan.maxZoom, total, bytes, failed,
        DateTime.now());
    final all = await list();
    all.add(area);
    await _write(all);
    return area;
  }

  // The area's tiles that no other saved area uses are deleted
  Future<void> delete(OfflineArea area) async {
    final all = await list();
    // (by name and time to the millisecond, as the file keeps it)
    bool same(OfflineArea a) =>
        a.name == area.name && a.saved.millisecondsSinceEpoch == area.saved.millisecondsSinceEpoch;
    final others = [for (final a in all) if (!same(a)) a];
    await _removeUnused(area.plan(), others);
    await _write(others);
  }

  // The plan's kept tiles that none of [others] uses
  Future<void> _removeUnused(AreaPlan plan, List<OfflineArea> others) async {
    final keep = <String>{
      for (final a in others)
        for (final (s, t) in a.plan().tiles()) '${s.id}/$t',
    };
    for (final (s, t) in plan.tiles()) {
      if (keep.contains('${s.id}/$t')) continue;
      try {
        await store.offlineFile(s, t.z, t.x, t.y).delete();
      } catch (_) {}
    }
  }
}
