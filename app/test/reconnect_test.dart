// Reconnecting (session.dart): the link drops, the same board is tried again until it's back or
// the time is up; Try again starts a new round; leaving stops it.

import 'dart:async';
import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:vesper/link.dart';
import 'package:vesper/session.dart';

class FlakyBoard extends VesperLink {
  FlakyBoard() : super('fake') {
    openForTest = true;
  }
  int failures = 0; // reopen() fails this many times, then works
  int tries = 0;

  @override
  Future<void> reopen() async {
    tries++;
    if (failures > 0) {
      failures--;
      throw LinkException('not in range');
    }
    openForTest = true;
  }

  // (the reads after a reconnect: no board behind this one)
  @override
  Future<void> writeFrame(Uint8List frame) async => throw LinkException('fake');
}

const gaps = [Duration(milliseconds: 10), Duration(milliseconds: 20)];

Future<void> until(bool Function() f) async {
  for (var i = 0; i < 200 && !f(); i++) {
    await Future<void>.delayed(const Duration(milliseconds: 10));
  }
}

void main() {
  test('dropped: tried again until it\'s back', () async {
    final board = FlakyBoard()..failures = 2;
    final s = BoardSession(board, 'Board', reconnectFor: const Duration(seconds: 5), retryGaps: gaps);
    board.loseForTest();
    await Future<void>.delayed(Duration.zero); // (the stream delivers it next)
    expect([s.lost, s.reconnecting], [true, true]);
    expect(board.isOpen, false);
    await until(() => !s.lost);
    expect([s.lost, s.reconnecting, board.tries], [false, false, 3]);
    // dropped again later: another round
    board.loseForTest();
    await Future<void>.delayed(Duration.zero); // (the stream delivers it next)
    await until(() => !s.lost);
    expect(board.tries, 4);
    s.dispose();
  });

  test('gives up when the time is up; Try again starts over', () async {
    final board = FlakyBoard()..failures = 1000;
    final s = BoardSession(board, 'Board', reconnectFor: const Duration(milliseconds: 120), retryGaps: gaps);
    board.loseForTest();
    await Future<void>.delayed(Duration.zero); // (the stream delivers it next)
    await until(() => !s.reconnecting);
    expect([s.lost, s.reconnecting], [true, false]);
    final tried = board.tries;
    expect(tried, greaterThan(2));
    await Future<void>.delayed(const Duration(milliseconds: 80));
    expect(board.tries, tried); // (stopped)
    board.failures = 0;
    unawaited(s.reconnect()); // Try again
    expect(s.reconnecting, true);
    await until(() => !s.lost);
    expect(s.lost, false);
    s.dispose();
  });

  test('leaving stops it', () async {
    final board = FlakyBoard()..failures = 1000;
    final s = BoardSession(board, 'Board', reconnectFor: const Duration(seconds: 5), retryGaps: gaps);
    board.loseForTest();
    await Future<void>.delayed(Duration.zero); // (the stream delivers it next)
    await until(() => board.tries >= 2);
    s.dispose();
    final tried = board.tries;
    await Future<void>.delayed(const Duration(milliseconds: 100));
    expect(board.tries, lessThanOrEqualTo(tried + 1));
  });
}
