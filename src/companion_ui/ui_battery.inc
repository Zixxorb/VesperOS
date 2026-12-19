// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Battery history for the Battery page: one sample every 15 min, the last 48 h. The history is
// Vesper's logic (src/vesper/Battery, with its tests); here, the board's side: the file it's
// kept in (/sf32_batt, saved every hour and before powering off), the clock, the voltage and
// chip temperature it samples, and the graph.

#define BATT_LOG_FILE "/sf32_batt"

static int battRead(void* into, size_t len) {
  File f = InternalFS.open(BATT_LOG_FILE, "r");
  return f ? f.read((uint8_t*)into, len) : 0;
}
static void battWrite(const void* from, size_t len) {
  File f = InternalFS.open(BATT_LOG_FILE, "w", true);
  if (f) f.write((const uint8_t*)from, len);
}
static uint32_t battClockNow() {  // the RTC time, 0 if not known
  uint32_t t = rtc_clock.getCurrentTime();
  return rtc_clock.timeKnown() && t >= 1735689600UL ? t : 0;
}

class BatteryLog {
  BatteryHistory _h;

public:
  void begin() { _h.begin(battRead, battWrite, battClockNow()); }
  bool due() const { return _h.due(millis()); }
  void loop(uint16_t mv, bool usb) {  // when due()
    _h.wait(millis());
    if (mv == 0) return;
#ifdef VESPER_TDECK
    // (on USB the T-Deck reads its supply rail, not the cell: no voltage kept then)
    int pct = sf32ShownPercent(mv);
    if (pct < 0) return;  // (not known yet: nothing to keep)
    _h.add((uint8_t)pct | (usb ? BATT_ON_USB : 0), usb ? 0 : mv, board.chipTempC(), usb, battClockNow());
#else
    _h.add((uint8_t)sf32ShownPercent(mv) | (usb ? BATT_ON_USB : 0), mv, board.chipTempC(), usb, battClockNow());
#endif
  }
  void save() { _h.save(); }
  int count() const { return _h.count(); }
  uint8_t at(int i) const { return _h.at(i); }
  uint16_t mvAt(int i) const { return _h.mvAt(i); }
  int tempAt(int i) const { return _h.tempAt(i); }
  float drainPerHour() const { return _h.drainPerHour(BOARD_PERCENT_F); }
  int lastPercent() const { return _h.lastPercent(); }
};

static BatteryLog batt_history;
static int sf32HistoryLastPercent() { return batt_history.lastPercent(); }  // (ui_theme.inc: where the charge estimate starts on USB)

// The graph: 48 h across, newest at the right; plugged-in stretches in the "good" colour.
// Settings > Battery > Graph: how far back the Battery page's graph goes
static const uint8_t BATT_GRAPH_HOURS[] = {6, 12, 24, 48};
#define NUM_BATT_GRAPH 4

static void drawBatteryGraph(DisplayDriver& d, int x, int y, int w, int h, int hours) {
  const int S = hours * 3600 / BATT_LOG_PERIOD_S;  // slots shown (the newest)
  d.setColor(THEME_DIM);
  d.fillRect(x, y, w, 1);              // 100 %
  d.fillRect(x, y + h / 2, w, 1);      // 50 %
  d.fillRect(x, y + h, w, 1);          // 0 %
  for (int k = 1; k < 4; k++) d.fillRect(x + w * k / 4, y + h + 1, 1, 2);  // quarter ticks
  int n = batt_history.count();
  for (int c = 0; c < w; c++) {
    // the slot this column shows (slots fill from the right)
    int slot = (c * S + S / 2) / w;
    int i = n - S + slot;
    if (i < 0) continue;
    uint8_t v = batt_history.at(i);
    if (v == BATT_NO_DATA) continue;
    int pct = v & 0x7F;
    int bh = (pct * h + 50) / 100;
    if (bh < 1) bh = 1;
    d.setColor((v & BATT_ON_USB) ? THEME_GOOD : (pct <= 15 ? UIColor::warning_txt : THEME_ACCENT));
    d.fillRect(x + c, y + h - bh, 1, bh);
  }
  d.setTextSize(1);
  d.setColor(UIColor::secondary_txt);
  d.setCursor(x, y + h + 4);
  char lbl[8];
  sprintf(lbl, "%dh", hours);
  d.print(lbl);
  sprintf(lbl, "%dh", hours / 2);
  d.drawTextCentered(x + w / 2, y + h + 4, lbl);
  d.drawTextRightAlign(x + w, y + h + 4, "now");
}
