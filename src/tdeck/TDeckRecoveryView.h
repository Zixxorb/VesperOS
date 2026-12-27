#pragma once
// The recovery screen's drawing, apart from the board (so it can be drawn on a PC too): plain text
// in the font the UI has anyway, no pictures or cards.
#include <stdio.h>
#include "SF32Display.h"

struct RecoveryView {
  bool asked;         // opened on purpose, not after crashes
  bool confirm;       // "Go back?"
  int sel;            // the row chosen: 0 or 1
  const char* other;  // what the other slot has ("Vesper 1.6.0-beta.2"), or NULL
  const char* why;    // ... NULL: why there's nothing to go back to
  int secs;           // till it starts by itself
};

static inline void recoveryRow(SF32Display& d, int y, bool on, const char* text) {
  d.setColor(on ? UIColor::corp_blue : UIColor::primary_txt);
  if (on) { d.setCursor(0, y); d.print(">"); }
  d.setCursor(8, y);
  d.print(text);
}

static inline void recoveryDraw(SF32Display& d, const RecoveryView& v) {
  char t[160];
  const int w = d.width();
  d.startFrame();
  d.setSquareLayout(true);
  d.setTextSize(1);
  d.setColor(UIColor::warning_txt);
  d.setCursor(0, 2);
  d.print("Vesper recovery");
  d.setColor(UIColor::primary_txt);
  d.setCursor(0, 15);
  if (v.confirm) {
    snprintf(t, sizeof(t), "Go back to %s? Your node, contacts and messages stay. Some newer settings may reset.", v.other);
    d.printWordWrap(t, w);
    recoveryRow(d, 50, v.sel == 0, "No");
    recoveryRow(d, 61, v.sel == 1, "Yes, go back");
  } else {
    d.printWordWrap(v.asked ? "Opened from Remote access." : "Vesper crashed 3 times in a row.", w);
    recoveryRow(d, 32, v.sel == 0, "Start normally");
    if (v.other) {
      snprintf(t, sizeof(t), "Go back to %s", v.other);
      recoveryRow(d, 43, v.sel == 1, t);
    } else {
      d.setColor(UIColor::primary_txt);
      d.setCursor(8, 43);
      d.printWordWrap(v.why, w - 8);
    }
  }
  d.setColor(UIColor::primary_txt);
  d.setCursor(0, 82);
  d.print("Roll to choose, press to pick.");
  d.setCursor(0, 91);
  snprintf(t, sizeof(t), "Starts normally by itself in %d s.", v.secs);
  d.print(t);
  d.setCursor(0, 104);
  d.printWordWrap("To reinstall over USB: hold the trackball, press reset, then let go.", w);
  d.endFrame();
}
