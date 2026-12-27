// The Starlit in the app: the same look as the board's, and its drawing holds up

import 'dart:typed_data';
import 'dart:ui' as ui;

import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';
import 'package:vesper/look.dart';
import 'package:vesper/screens/evening.dart';
import 'package:vesper/starlit.dart';

// made-up keys (key n: byte i is bits 13-20 of (n * 32 + i + 1) * 2654435761), worked out by src/vesper/Pet.cpp
const _fromTheBoard = [
  (2578340094, 'ember 6 0 2 4 flame flame back 2'),
  (961747922, 'glimmer 2 1 1 0 stalks none petal 2'),
  (642112761, 'ember 1 2 0 0 flame flame none 1'),
  (1852202600, 'fluff 0 3 2 4 horns flame petal 0'),
  (3427574896, 'glimmer 0 2 0 1 stalks none petal 2'),
  (2175433112, 'ember 0 0 1 3 flame comet petal 0'),
  (976529821, 'ember 5 0 0 1 horns flame back 0'),
  (3399927658, 'fluff 2 3 0 2 horns flame back 1'),
  (3597392443, 'ember 3 1 4 3 flame comet back 0'),
  (2976554025, 'fluff 1 2 2 2 flame comet back 1'),
  (143675764, 'glimmer 4 0 2 4 stalks none petal 1'),
  (1851760932, 'drake 4 0 0 1 stalks spade petal 0'),
  (2112251857, 'glimmer 1 3 1 0 crystal none petal 2'),
  (1165409214, 'ember 6 1 3 0 flame spade back 2'),
  (160748006, 'drake 6 0 0 0 horns spade back 0'),
  (1618563198, 'ember 6 0 2 4 crystal flame none 1'),
  (2136973980, 'ember 4 1 2 0 flame spade none 2'),
  (2531136065, 'drake 1 1 3 4 horns spade back 1'),
  (3785538104, 'ember 0 1 3 0 flame flame none 0'),
  (887631838, 'ember 6 3 1 3 horns spade none 1'),
  (3758665850, 'ember 2 0 3 0 flame comet petal 1'),
  (1753348286, 'ember 6 0 3 2 horns flame petal 2'),
  (415606657, 'drake 1 3 1 3 horns comet back 0'),
  (3036655856, 'glimmer 0 0 1 1 stalks none petal 1'),
];

void main() {
  test('each key gives the board\'s own look', () {
    for (final (n, (seed, id)) in _fromTheBoard.indexed) {
      final key = Uint8List.fromList([for (var i = 0; i < 32; i++) ((n * 32 + i + 1) * 2654435761 >> 13) & 0xFF]);
      final l = StarlitLook.of(key);
      expect([l.seed, l.id], [seed, id]);
    }
    // (they cover every kind and part)
    final ids = _fromTheBoard.map((e) => e.$2).join(' ').split(' ').toSet();
    expect(ids, containsAll(['drake', 'fluff', 'glimmer', 'ember', 'horns', 'crystal', 'stalks', 'flame', 'spade', 'comet', 'back', 'petal']));
  });

  test('every look draws in every pose', () {
    for (final (seed, _) in _fromTheBoard) {
      for (final p in [
        for (var t = 0; t < 24000; t += 700) StarlitPose(t: t, hashSize: t % 4),
        for (final r in StarlitReaction.values)
          for (var t = 0; t < 1000; t += 130) StarlitPose(t: t, reaction: r, reactionLen: 900),
        const StarlitPose(still: true, asleep: true),
        const StarlitPose(t: 100, asleep: true),
        const StarlitPose(t: 100, mail: true),
      ]) {
        final rec = ui.PictureRecorder();
        drawStarlit(Canvas(rec), StarlitLook(seed), p, cx: 42, cy: 44, accent: Look.night.accent, alert: Look.night.alert);
        rec.endRecording().dispose();
      }
    }
  });

  testWidgets('touches: a card in front opens on a quick and on a slow press, the Starlit takes its own', (t) async {
    final key = GlobalKey<StarlitViewState>();
    var opened = 0;
    await t.pumpWidget(MaterialApp(
      home: StarlitTouch(
        starlit: key,
        child: Stack(children: [
          Positioned(left: 0, top: 200, child: StarlitView(key: key, starlit: StarlitLook(7), look: Look.night)),
          ListView(children: [
            // (reaches 40 down over the Starlit)
            SizedBox(height: 240, child: Card(child: InkWell(onTap: () => opened++, child: const Text('Chats')))),
          ]),
        ]),
      ),
    ));
    StarlitReaction doing() => key.currentState!.reaction;
    await t.tapAt(const Offset(60, 100));
    expect(opened, 1);
    await t.longPressAt(const Offset(60, 100));
    expect(opened, 2);
    await t.longPressAt(const Offset(600, 500)); // (nothing there)
    expect(doing(), StarlitReaction.none);
    await t.tapAt(const Offset(60, 220)); // (the card, over the Starlit)
    expect(opened, 3);
    expect(doing(), StarlitReaction.none);
    await t.tapAt(const Offset(60, 290));
    expect(doing(), StarlitReaction.booped);
    await t.tapAt(const Offset(60, 290));
    expect(doing(), StarlitReaction.petted);
    await t.longPressAt(const Offset(60, 290));
    expect(doing(), StarlitReaction.playing);
    await t.pumpWidget(const SizedBox());
  });

  testWidgets('it moves while seen, not under another screen, not with animations off', (t) async {
    final key = GlobalKey<StarlitViewState>();
    Widget app({bool shown = true, bool still = false}) => MaterialApp(
          home: MediaQuery(
            data: MediaQueryData(disableAnimations: still),
            child: TickerMode(
              enabled: shown,
              child: Center(child: StarlitView(key: key, starlit: StarlitLook(7), look: Look.night)),
            ),
          ),
        );
    await t.pumpWidget(app());
    expect(key.currentState!.covers(t.getCenter(find.byType(StarlitView))), true);
    expect(key.currentState!.covers(Offset.zero), false);
    expect(key.currentState!.moving, true);
    key.currentState!.tap();
    key.currentState!.play();
    await t.pump(const Duration(milliseconds: 40));
    await t.pumpWidget(app(shown: false));
    expect(key.currentState!.moving, false);
    await t.pumpWidget(app(still: true));
    expect(key.currentState!.moving, false);
    await t.pumpWidget(app());
    expect(key.currentState!.moving, true);
    t.binding.handleAppLifecycleStateChanged(AppLifecycleState.inactive);
    t.binding.handleAppLifecycleStateChanged(AppLifecycleState.hidden);
    expect(key.currentState!.moving, false);
    t.binding.handleAppLifecycleStateChanged(AppLifecycleState.inactive);
    t.binding.handleAppLifecycleStateChanged(AppLifecycleState.resumed);
    expect(key.currentState!.moving, true);
    await t.pumpWidget(const SizedBox());
  });
}
