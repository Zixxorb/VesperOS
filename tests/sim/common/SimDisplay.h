// The board's display (SF32Display, the real one), noting the text drawn, so a script can find
// text that's cut off or runs off the screen without anyone looking at every picture.
#pragma once
#include "SF32Display.h"

class SimDisplay : public SF32Display {
public:
  void startFrame(ColorVal bkg = UIColor::window_bkg) override;
  void setTextSize(int sz) override { _sz = sz; SF32Display::setTextSize(sz); }
  void setCursor(int x, int y) override { _x = x; _y = y; SF32Display::setCursor(x, y); }
  void movedTo(int x, int y) { _x = x; _y = y; }  // (setCursorFine: sim_text.cpp)
  void print(const char* s) override;
  void drawTextEllipsized(int x, int y, int max_width, const char* s) override;

private:
  int _x = 0, _y = 0, _sz = 1;
};
