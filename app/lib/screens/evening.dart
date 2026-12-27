// The home screen's evening: a sky, the evening star (Vesper), two hills, and on them the board's own
// Starlit (lib/starlit.dart), alive: it breathes, blinks, looks about and hops, holds an envelope while
// something's unread, sleeps while the board is out of reach. A tap boops it, another right after
// pets it, a hold plays. In the look's colours. Only it moves, and only while it can be seen.

import 'dart:async';
import 'dart:math';

import 'package:flutter/gestures.dart';
import 'package:material_ui/material_ui.dart';

import '../look.dart';
import '../starlit.dart';

class EveningScene extends StatelessWidget {
  final Look look;
  final Widget? starlit;
  const EveningScene({super.key, required this.look, this.starlit});

  @override
  Widget build(BuildContext context) => ExcludeSemantics(
        child: LayoutBuilder(
          builder: (context, box) => Stack(children: [
            Positioned.fill(child: RepaintBoundary(child: CustomPaint(painter: _EveningPainter(look)))),
            if (starlit != null)
              Positioned(
                left: box.maxWidth * 0.16 + 46 - StarlitView.size.width / 2,
                bottom: box.maxHeight * 0.13 - StarlitView.belowFeet,
                child: starlit!,
              ),
          ]),
        ),
      );
}

class StarlitView extends StatefulWidget {
  final StarlitLook starlit;
  final Look look;
  final bool mail, asleep;
  final int hashSize;
  const StarlitView(
      {super.key, required this.starlit, required this.look, this.mail = false, this.asleep = false, this.hashSize = 0});

  static const _unit = 1.75; // logical pixels to one of the board's
  static const size = Size(84 * _unit, 74 * _unit), belowFeet = 6 * _unit;

  @override
  State<StarlitView> createState() => StarlitViewState();
}

class StarlitViewState extends State<StarlitView> {
  static const _frame = Duration(milliseconds: 33);
  final _clock = Stopwatch()..start();
  final _pose = ValueNotifier(const StarlitPose());
  late final AppLifecycleListener _life;
  Timer? _timer;
  bool _shown = true, _still = false;
  StarlitReaction _reaction = StarlitReaction.none;
  int _at = 0, _len = 1, _happyUntil = 0;

  int get _now => _clock.elapsedMilliseconds;

  @override
  void initState() {
    super.initState();
    _life = AppLifecycleListener(onHide: _run, onShow: _run);
  }

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    _shown = TickerMode.valuesOf(context).enabled; // (off under another screen)
    _still = MediaQuery.disableAnimationsOf(context); // (the phone's "remove animations")
    _run();
  }

  @override
  void didUpdateWidget(StarlitView oldWidget) {
    super.didUpdateWidget(oldWidget);
    _step();
  }

  void _run() {
    final life = WidgetsBinding.instance.lifecycleState;
    final hidden = life == AppLifecycleState.hidden || life == AppLifecycleState.paused || life == AppLifecycleState.detached;
    _timer?.cancel();
    _timer = _shown && !_still && !hidden ? Timer.periodic(_frame, (_) => _step()) : null;
    _step();
  }

  void _step() => _pose.value = StarlitPose(
      t: _now,
      reaction: _reaction,
      reactionAt: _at,
      reactionLen: _len,
      still: _still,
      asleep: widget.asleep,
      mail: widget.mail,
      happy: _now < _happyUntil,
      hashSize: widget.hashSize);

  void _react(StarlitReaction r, int ms) {
    _reaction = r;
    _at = _now;
    _len = ms;
    _happyUntil = _now + ms + 8000;
  }

  bool get moving => _timer != null;
  StarlitReaction get reaction => _reaction;

  // Is this place on the screen on it?
  bool covers(Offset global) {
    final box = context.findRenderObject();
    return box is RenderBox && box.attached && (Offset.zero & box.size).contains(box.globalToLocal(global));
  }

  void tap() => _reaction == StarlitReaction.booped && _now - _at < 2500
      ? _react(StarlitReaction.petted, 1600)
      : _react(StarlitReaction.booped, 900);

  void play() => _react(StarlitReaction.playing, 2600);

  @override
  void dispose() {
    _timer?.cancel();
    _life.dispose();
    _pose.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) => RepaintBoundary(
        child: CustomPaint(size: StarlitView.size, painter: _StarlitPainter(widget.starlit, widget.look, _pose)),
      );
}

// The Starlit stands behind the home screen's list, so its touches are taken out here. What's in front of
// it goes first.
class StarlitTouch extends StatelessWidget {
  final GlobalKey<StarlitViewState> starlit;
  final Widget child;
  const StarlitTouch({super.key, required this.starlit, required this.child});

  @override
  Widget build(BuildContext context) {
    bool on(Offset at) => starlit.currentState?.covers(at) ?? false;
    return RawGestureDetector(
      behavior: HitTestBehavior.translucent,
      excludeFromSemantics: true,
      gestures: {
        _TapOn: GestureRecognizerFactoryWithHandlers<_TapOn>(
            () => _TapOn(on), (r) => r.onTap = () => starlit.currentState?.tap()),
        _HoldOn: GestureRecognizerFactoryWithHandlers<_HoldOn>(
            () => _HoldOn(on), (r) => r.onLongPress = () => starlit.currentState?.play()),
      },
      child: child,
    );
  }
}

// Only touches that start on the Starlit: a hold anywhere else would take a slow press from a card.
class _TapOn extends TapGestureRecognizer {
  final bool Function(Offset) on;
  _TapOn(this.on);

  @override
  bool isPointerAllowed(PointerDownEvent event) => on(event.position) && super.isPointerAllowed(event);
}

class _HoldOn extends LongPressGestureRecognizer {
  final bool Function(Offset) on;
  _HoldOn(this.on);

  @override
  bool isPointerAllowed(PointerDownEvent event) => on(event.position) && super.isPointerAllowed(event);
}

class _StarlitPainter extends CustomPainter {
  final StarlitLook starlit;
  final Look look;
  final ValueNotifier<StarlitPose> pose;
  _StarlitPainter(this.starlit, this.look, this.pose) : super(repaint: Listenable.merge([pose, starlitReady]));

  @override
  void paint(Canvas canvas, Size size) {
    canvas.scale(StarlitView._unit);
    const w = 84.0, feet = 68.0;
    drawStarlit(canvas, starlit, pose.value, cx: w / 2, cy: feet - 22 * 1.08, accent: look.accent, alert: look.alert);
  }

  @override
  bool? hitTest(Offset position) => false;

  @override
  bool shouldRepaint(_StarlitPainter old) => old.starlit.seed != starlit.seed || old.look != look || old.pose != pose;
}

class _EveningPainter extends CustomPainter {
  final Look look;
  _EveningPainter(this.look);

  @override
  void paint(Canvas canvas, Size size) {
    final e = look.evening!;
    final all = Offset.zero & size;
    canvas.drawRect(
        all,
        Paint()
          ..shader = LinearGradient(
            begin: Alignment.topCenter,
            end: Alignment.bottomCenter,
            stops: const [0, 0.5, 0.95],
            colors: [look.background, Color.lerp(look.background, e.low, 0.35)!, e.low],
          ).createShader(all));
    // the same stars every time, below the line of text over the scene's top
    final r = Random(7);
    for (var i = 0; i < 40; i++) {
      canvas.drawCircle(Offset(r.nextDouble() * size.width, size.height * (0.36 + r.nextDouble() * 0.36)),
          0.5 + r.nextDouble() * 0.8, Paint()..color = Colors.white.withValues(alpha: 0.25 + r.nextDouble() * 0.5));
    }
    final star = Offset(size.width * 0.78, size.height * 0.45);
    canvas.drawCircle(
        star,
        17,
        Paint()
          ..shader = RadialGradient(colors: [look.alert.withValues(alpha: 0.55), look.alert.withValues(alpha: 0)])
              .createShader(Rect.fromCircle(center: star, radius: 17)));
    canvas.drawCircle(star, 2.6, Paint()..color = const Color(0xFFFFF6E0));
    canvas.drawPath(_hills(size, 0.78, 13, 1.2), Paint()..color = e.hill);
    canvas.drawPath(_hills(size, 0.90, 9, 3.9), Paint()..color = e.hillNear);
  }

  static Path _hills(Size size, double base, double height, double phase) {
    final p = Path()..moveTo(0, size.height);
    for (var x = 0.0; x <= size.width + 3; x += 3) {
      final t = x / size.width;
      p.lineTo(x, size.height * base - height * (sin(t * 5 + phase) + 0.5 * sin(t * 11 + phase * 2)));
    }
    return p
      ..lineTo(size.width, size.height)
      ..close();
  }

  @override
  bool shouldRepaint(_EveningPainter old) => old.look != look;
}
