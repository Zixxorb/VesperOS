// flutter_map's tiles through the app's TileStore (downloaded areas, the cache, then the server).

import 'dart:async';
import 'dart:ui' as ui;

import 'package:flutter/foundation.dart';
import 'package:flutter/painting.dart';
import 'package:flutter_map/flutter_map.dart';

import 'tiles.dart';

class StoreTileProvider extends TileProvider {
  final TileStore store;
  final TileSource source;
  StoreTileProvider(this.store, this.source);

  @override
  ImageProvider getImage(TileCoordinates coordinates, TileLayer options) =>
      _StoreTile(store, source, coordinates.z, coordinates.x, coordinates.y);
}

class _StoreTile extends ImageProvider<_StoreTile> {
  final TileStore store;
  final TileSource source;
  final int z, x, y;
  const _StoreTile(this.store, this.source, this.z, this.x, this.y);

  @override
  Future<_StoreTile> obtainKey(ImageConfiguration configuration) => SynchronousFuture(this);

  @override
  ImageStreamCompleter loadImage(_StoreTile key, ImageDecoderCallback decode) =>
      MultiFrameImageStreamCompleter(codec: _load(decode), scale: 1);

  Future<ui.Codec> _load(ImageDecoderCallback decode) async {
    try {
      final bytes = await store.get(source, z, x, y);
      if (bytes == null) throw StateError('No tile'); // (flutter_map leaves the square empty)
      return await decode(await ui.ImmutableBuffer.fromUint8List(bytes));
    } catch (_) {
      // Forgotten, so it's asked for again the next time it's wanted (kept, a tile missed once with no
      // signal stayed missing until the app was restarted)
      scheduleMicrotask(() => PaintingBinding.instance.imageCache.evict(this));
      rethrow;
    }
  }

  @override
  bool operator ==(Object other) =>
      other is _StoreTile && other.source.id == source.id && other.z == z && other.x == x && other.y == y;

  @override
  int get hashCode => Object.hash(source.id, z, x, y);
}
