// Line of sight between two antennas over the ground between them (plain Dart: no fetching here,
// so heights can change and it's worked out again at once).
//
// - The earth curves away under a long path: the ground in the middle is raised by
//   d1*d2 / (2 * k * R), with k = 4/3 (radio waves bend a little with the air: the usual figure).
// - The signal needs room around the straight line, not just the line: the first Fresnel zone,
//   radius 17.32 * sqrt(d1*d2 / (f * D)) metres (d in km, f in GHz). 60 % of it clear is the
//   usual mark for a good path.
// - Verdict: clear (60 % of the zone clear the whole way), partly blocked (the line is clear but
//   the ground reaches into the zone: it may work, weaker) or blocked (ground above the line).

import 'dart:math';

enum LosVerdict { clear, partial, blocked }

const kFactor = 4 / 3;
const _earthR = 6371008.8;

// Where the ground gets in the way: [distance] from the start; [above] metres of ground above the
// line (blocked) or [clearPct] of the zone left clear (partly blocked)
class Obstruction {
  final int index;
  final double distance, above, clearPct;
  Obstruction(this.index, this.distance, this.above, this.clearPct);
}

class LosResult {
  final List<double> d; // distance from the start (m)
  final List<double> ground; // ground with the earth's curve added (m)
  final List<double> line; // the straight line between the antennas (m)
  final List<double> fresnel; // the zone's radius (m)
  final double startHeight, endHeight; // the antennas (ground + antenna height)
  final LosVerdict verdict;
  final double minClearPct; // the least of the zone left clear on the way (can be below 0)
  final Obstruction? worst;
  final List<Obstruction> blocks; // each stretch where the ground is above the line, its highest point
  LosResult(this.d, this.ground, this.line, this.fresnel, this.startHeight, this.endHeight, this.verdict,
      this.minClearPct, this.worst, this.blocks);
  double get length => d.last;
}

double fresnelRadius(double d1, double d2, double freqMHz) {
  final total = d1 + d2;
  if (total <= 0 || d1 <= 0 || d2 <= 0) return 0;
  return 17.32 * sqrt((d1 / 1000) * (d2 / 1000) / ((freqMHz / 1000) * (total / 1000)));
}

double earthBulge(double d1, double d2, {double k = kFactor}) => d1 * d2 / (2 * k * _earthR);

LosResult lineOfSight(List<double> d, List<double> ground,
    {required double startAntenna, required double endAntenna, required double freqMHz, double k = kFactor}) {
  final n = d.length;
  final total = d.last;
  final start = ground.first + startAntenna, end = ground.last + endAntenna;
  final g = <double>[], line = <double>[], fz = <double>[];
  var minPct = double.infinity;
  Obstruction? worst;
  final blocks = <Obstruction>[];
  Obstruction? run; // the stretch above the line being walked
  for (var i = 0; i < n; i++) {
    final d1 = d[i], d2 = total - d[i];
    final gi = ground[i] + earthBulge(d1, d2, k: k);
    final li = start + (end - start) * (total > 0 ? d1 / total : 0);
    final r = fresnelRadius(d1, d2, freqMHz);
    g.add(gi);
    line.add(li);
    fz.add(r);
    if (i == 0 || i == n - 1) continue; // (the antennas themselves)
    final clearance = li - gi;
    final pct = r > 0 ? clearance / r * 100 : (clearance >= 0 ? 100.0 : -100.0);
    if (pct < minPct) {
      minPct = pct;
      worst = Obstruction(i, d1, max(0, -clearance), pct);
    }
    if (clearance < 0) {
      if (run == null || -clearance > run.above) run = Obstruction(i, d1, -clearance, pct);
    } else if (run != null) {
      blocks.add(run);
      run = null;
    }
  }
  if (run != null) blocks.add(run);
  if (minPct == double.infinity) minPct = 100;
  final verdict = blocks.isNotEmpty
      ? LosVerdict.blocked
      : (minPct < 60 ? LosVerdict.partial : LosVerdict.clear);
  return LosResult(d, g, line, fz, start, end, verdict, minPct, worst, blocks);
}
