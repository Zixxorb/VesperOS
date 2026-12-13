// Line of sight from you to a node or a spot: the ground between seen from the side, the straight
// line between the antennas, the signal's zone around it (first Fresnel zone, at the radio's own
// frequency), what's in the way, and a verdict. Antenna heights change it at once (the ground is
// read once).

import 'dart:math';

import 'package:latlong2/latlong.dart' show LatLng;
import 'package:material_ui/material_ui.dart';

import '../map/elevation.dart';
import '../map/geo.dart';
import '../map/los.dart';
import '../map/map_nodes.dart';
import '../session.dart';
import 'map_screen.dart' show askAntennaHeight;

class LosScreen extends StatefulWidget {
  final BoardSession session;
  final Elevation elevation;
  final LatLng from, to;
  final String toName;
  final String toAntennaKey;
  final double toAntennaDefault;
  const LosScreen(
      {super.key,
      required this.session,
      required this.elevation,
      required this.from,
      required this.to,
      required this.toName,
      required this.toAntennaKey,
      required this.toAntennaDefault});

  @override
  State<LosScreen> createState() => _LosScreenState();
}

class _LosScreenState extends State<LosScreen> {
  GroundProfile? _ground;
  String? _error;
  int _done = 0, _total = 0;
  double _youH = AntennaHeights.youDefault, _themH = 0;
  bool _themSet = false;

  double get _freqMHz => radioFreqMHz(widget.session);

  @override
  void initState() {
    super.initState();
    _themH = widget.toAntennaDefault;
    _load();
  }

  Future<void> _load() async {
    _youH = await AntennaHeights.get(AntennaHeights.you, AntennaHeights.youDefault);
    _themH = await AntennaHeights.get(widget.toAntennaKey, widget.toAntennaDefault);
    _themSet = await AntennaHeights.isSet(widget.toAntennaKey);
    if (mounted) setState(() {});
    final dist = distanceM(widget.from, widget.to);
    if (dist > 300000) {
      setState(() => _error = 'Too far for a line of sight (over 300 km).');
      return;
    }
    try {
      final g = await widget.elevation.profile(widget.from, widget.to, progress: (d, t) {
        if (mounted) {
          setState(() {
            _done = d;
            _total = t;
          });
        }
      });
      if (!mounted) return;
      setState(() => g == null
          ? _error = 'Couldn\'t read the ground heights here: no connection, and this area isn\'t saved for offline use.'
          : _ground = g);
    } catch (e) {
      if (mounted) setState(() => _error = 'Couldn\'t read the ground heights: $e');
    }
  }

  Future<void> _edit(bool you) async {
    final v = await askAntennaHeight(context, you ? 'you' : widget.toName, you ? _youH : _themH);
    if (v == null) return;
    await AntennaHeights.set(you ? AntennaHeights.you : widget.toAntennaKey, v);
    setState(() {
      if (you) {
        _youH = v;
      } else {
        _themH = v;
        _themSet = true;
      }
    });
  }

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final g = _ground;
    final r = g == null ? null : lineOfSight(g.d, g.h, startAntenna: _youH, endAntenna: _themH, freqMHz: _freqMHz);
    return Scaffold(
      appBar: AppBar(title: Text('Line of sight: ${widget.toName}', maxLines: 1, overflow: TextOverflow.ellipsis)),
      body: _error != null
          ? Center(
              child: Padding(
                padding: const EdgeInsets.all(32),
                child: Text(_error!, textAlign: TextAlign.center, style: theme.textTheme.bodyLarge),
              ),
            )
          : r == null
              ? Center(
                  child: Column(mainAxisSize: MainAxisSize.min, children: [
                    const CircularProgressIndicator(),
                    const SizedBox(height: 16),
                    Text(_total > 0 ? 'Reading the ground: $_done of $_total tiles' : 'Reading the ground…'),
                  ]),
                )
              : ListView(padding: const EdgeInsets.fromLTRB(16, 8, 16, 32), children: [
                  _verdict(context, r),
                  const SizedBox(height: 12),
                  SizedBox(
                    height: 240,
                    child: CustomPaint(
                      painter: _ProfilePainter(r, theme, youLabel: 'You', themLabel: widget.toName),
                      size: Size.infinite,
                    ),
                  ),
                  Padding(
                    padding: const EdgeInsets.only(top: 4),
                    child: Text('Heights are stretched to show the ground; the shaded band is the signal\'s zone.',
                        style: theme.textTheme.bodySmall?.copyWith(color: theme.colorScheme.onSurfaceVariant)),
                  ),
                  const SizedBox(height: 8),
                  ListTile(
                    contentPadding: EdgeInsets.zero,
                    leading: const Icon(Icons.straighten),
                    title: Text('${distanceText(r.length)} ${compassPoint(bearingDeg(widget.from, widget.to))}'),
                    subtitle: Text('Direction ${bearingDeg(widget.from, widget.to).round()}°'),
                  ),
                  ListTile(
                    contentPadding: EdgeInsets.zero,
                    leading: const Icon(Icons.person_pin_circle_outlined),
                    title: Text('You: antenna ${_m(_youH)} above the ground'),
                    subtitle: Text('Ground ${g!.h.first.round()} m, antenna top ${r.startHeight.round()} m · tap to change'),
                    onTap: () => _edit(true),
                  ),
                  ListTile(
                    contentPadding: EdgeInsets.zero,
                    leading: const Icon(Icons.cell_tower),
                    title: Text('${widget.toName}: antenna ${_m(_themH)} above the ground${_themSet ? '' : ' (a guess)'}'),
                    subtitle: Text('Ground ${g.h.last.round()} m, antenna top ${r.endHeight.round()} m · tap to change'),
                    onTap: () => _edit(false),
                  ),
                  ListTile(
                    contentPadding: EdgeInsets.zero,
                    leading: const Icon(Icons.radio_outlined),
                    title: Text('${_freqMHz.toStringAsFixed(3)} MHz'),
                    subtitle: Text(widget.session.self?.freqKhz != null && widget.session.self!.freqKhz > 0
                        ? 'Your radio\'s frequency (the zone\'s size depends on it)'
                        : 'Your radio\'s frequency isn\'t known: 915 MHz used'),
                  ),
                  ListTile(
                    contentPadding: EdgeInsets.zero,
                    leading: const Icon(Icons.grid_on),
                    title: Text('Ground read every ${metresPerPixel(widget.from.latitude, g.zoom).round()} m'),
                    subtitle: const Text('Elevation data is bare ground: trees and buildings are only partly in it, '
                        'so treat this as a good estimate, not a promise.'),
                  ),
                ]),
    );
  }

  Widget _verdict(BuildContext context, LosResult r) {
    final theme = Theme.of(context);
    final (icon, color, title, text) = losVerdict(r);
    return Card(
      color: color.withValues(alpha: 0.15),
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: Row(crossAxisAlignment: CrossAxisAlignment.start, children: [
          Icon(icon, color: color, size: 32),
          const SizedBox(width: 14),
          Expanded(
            child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
              Text(title, style: theme.textTheme.titleLarge?.copyWith(color: color)),
              const SizedBox(height: 4),
              Text(text, style: theme.textTheme.bodyLarge),
            ]),
          ),
        ]),
      ),
    );
  }

}

// The radio's frequency (the signal's zone depends on it); 915 MHz when the board hasn't said
double radioFreqMHz(BoardSession s) {
  final f = s.self?.freqKhz ?? 0;
  return f > 0 ? f / 1000 : 915;
}

// The verdict in words: icon, colour, title, a sentence (the profile page and the 3D map)
(IconData, Color, String, String) losVerdict(LosResult r) => switch (r.verdict) {
      LosVerdict.clear => (
          Icons.check_circle,
          const Color(0xFF4FC37A),
          'Clear',
          'Nothing in the way: at least 60 % of the signal\'s zone is clear the whole way.'
        ),
      LosVerdict.partial => (
          Icons.error_outline,
          const Color(0xFFE0A84F),
          'Partly blocked',
          'The straight line is clear, but the ground reaches into the signal\'s zone '
              '(${max(0, r.minClearPct).round()} % of it clear ${distanceText(r.worst!.distance)} from you). '
              'It may work, weaker.'
        ),
      LosVerdict.blocked => (Icons.block, const Color(0xFFE5675F), 'Blocked', _blockedText(r)),
    };

String _blockedText(LosResult r) {
  final top = r.blocks.reduce((a, b) => a.above >= b.above ? a : b);
  final where = '${distanceText(top.distance)} from you, ${top.above.round()} m too high';
  return r.blocks.length == 1
      ? 'The ground rises above the line once: $where.'
      : 'The ground rises above the line in ${r.blocks.length} places; the worst is $where.';
}

String _m(double m) => m == m.roundToDouble() ? '${m.round()} m' : '${m.toStringAsFixed(1)} m';

class _ProfilePainter extends CustomPainter {
  final LosResult r;
  final ThemeData theme;
  final String youLabel, themLabel;
  _ProfilePainter(this.r, this.theme, {required this.youLabel, required this.themLabel});

  @override
  void paint(Canvas canvas, Size size) {
    const left = 44.0, right = 8.0, top = 18.0, bottom = 22.0;
    final w = size.width - left - right, h = size.height - top - bottom;
    var lo = double.infinity, hi = -double.infinity;
    for (var i = 0; i < r.d.length; i++) {
      lo = min(lo, min(r.ground[i], r.line[i] - r.fresnel[i]));
      hi = max(hi, max(r.ground[i], r.line[i] + r.fresnel[i] * 0.3));
    }
    hi = max(hi, max(r.startHeight, r.endHeight));
    final pad = max(5.0, (hi - lo) * 0.08);
    lo -= pad;
    hi += pad;
    double x(double d) => left + w * d / r.length;
    double y(double v) => top + h * (1 - (v - lo) / (hi - lo));

    final grid = Paint()
      ..color = theme.colorScheme.outlineVariant.withValues(alpha: 0.4)
      ..strokeWidth = 1;
    canvas.drawLine(Offset(left, top + h), Offset(left + w, top + h), grid);
    canvas.drawLine(Offset(left, top), Offset(left, top + h), grid);

    // the zone (lower half matters; drawn whole, faint)
    final zone = Path()..moveTo(x(r.d.first), y(r.line.first));
    for (var i = 0; i < r.d.length; i++) {
      zone.lineTo(x(r.d[i]), y(r.line[i] + r.fresnel[i]));
    }
    for (var i = r.d.length - 1; i >= 0; i--) {
      zone.lineTo(x(r.d[i]), y(r.line[i] - r.fresnel[i]));
    }
    zone.close();
    canvas.drawPath(zone, Paint()..color = theme.colorScheme.primary.withValues(alpha: 0.13));

    // the ground
    final ground = Path()..moveTo(x(0), top + h);
    for (var i = 0; i < r.d.length; i++) {
      ground.lineTo(x(r.d[i]), y(r.ground[i]));
    }
    ground
      ..lineTo(x(r.length), top + h)
      ..close();
    canvas.drawPath(ground, Paint()..color = const Color(0xFF6B5B3E));
    final edge = Path()..moveTo(x(0), y(r.ground.first));
    for (var i = 1; i < r.d.length; i++) {
      edge.lineTo(x(r.d[i]), y(r.ground[i]));
    }
    canvas.drawPath(
        edge,
        Paint()
          ..color = const Color(0xFFB09A6A)
          ..style = PaintingStyle.stroke
          ..strokeWidth = 1.5);

    // antennas and the line between
    final mast = Paint()
      ..color = theme.colorScheme.onSurface
      ..strokeWidth = 2;
    canvas.drawLine(Offset(x(0), y(r.ground.first)), Offset(x(0), y(r.startHeight)), mast);
    canvas.drawLine(Offset(x(r.length), y(r.ground.last)), Offset(x(r.length), y(r.endHeight)), mast);
    canvas.drawLine(
        Offset(x(0), y(r.startHeight)),
        Offset(x(r.length), y(r.endHeight)),
        Paint()
          ..color = theme.colorScheme.primary
          ..strokeWidth = 2);

    // what's in the way
    final red = Paint()..color = const Color(0xFFE5675F);
    for (final b in r.blocks) {
      canvas.drawCircle(Offset(x(b.distance), y(r.ground[b.index])), 4.5, red);
    }
    if (r.verdict == LosVerdict.partial && r.worst != null) {
      canvas.drawCircle(Offset(x(r.worst!.distance), y(r.ground[r.worst!.index])), 4.5,
          Paint()..color = const Color(0xFFE0A84F));
    }

    // labels
    final style = TextStyle(color: theme.colorScheme.onSurfaceVariant, fontSize: 11);
    void text(String s, Offset at, {bool right = false, bool centre = false}) {
      final tp = TextPainter(text: TextSpan(text: s, style: style), textDirection: TextDirection.ltr)
        ..layout(maxWidth: 140);
      final dx = right ? at.dx - tp.width : (centre ? at.dx - tp.width / 2 : at.dx);
      tp.paint(canvas, Offset(dx, at.dy));
    }

    text('${hi.round()} m', Offset(left - 4, top - 6), right: true);
    text('${lo.round()} m', Offset(left - 4, top + h - 12), right: true);
    text('0', Offset(left, top + h + 4));
    text(distanceText(r.length / 2), Offset(left + w / 2, top + h + 4), centre: true);
    text(distanceText(r.length), Offset(left + w, top + h + 4), right: true);
    text(youLabel, Offset(x(0) + 4, y(r.startHeight) - 16));
    text(themLabel, Offset(x(r.length) - 4, y(r.endHeight) - 16), right: true);
  }

  @override
  bool shouldRepaint(_ProfilePainter old) => old.r != r;
}
