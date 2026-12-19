// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Mesh activity (the Activity page): packets heard per hour for the last 24 hours, and how busy
// the channel is. The counting is Vesper's logic (src/vesper/Activity, with its tests); here, the
// board's side: the radio's totals it counts from, and the graph.

#include "../vesper/Activity.h"

static MeshActivity::Totals activityTotals() {
  return {radio_driver.getPacketsRecv(), the_mesh.getReceiveAirTime(), the_mesh.getTotalAirTime()};
}

static MeshActivity mesh_activity;

static void drawActivityGraph(DisplayDriver& d, int x, int y, int w, int h) {
  uint16_t top = 1;
  for (int i = 0; i < ACT_HOURS; i++) if (mesh_activity.packets(i) > top) top = mesh_activity.packets(i);
  // scale: a round number at or above the busiest hour
  static const uint16_t steps[] = {10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 65535};
  uint16_t scale = 10;
  for (uint16_t s : steps) { scale = s; if (s >= top) break; }
  d.setColor(THEME_DIM);
  d.fillRect(x, y + h, w, 1);
  d.fillRect(x, y, w, 1);
  int bw = w / ACT_HOURS;  // bar + gap
  int first = ACT_HOURS - mesh_activity.hours();
  for (int i = first; i < ACT_HOURS; i++) {
    uint16_t v = mesh_activity.packets(i);
    if (!v) continue;
    int bh = (int)((uint32_t)v * h / scale);
    if (bh < 1) bh = 1;
    d.setColor(i == ACT_HOURS - 1 ? THEME_GOOD : THEME_ACCENT);  // the current hour: still filling
    d.fillRect(x + i * bw, y + h - bh, bw - 1, bh);
  }
  char tmp[12];
  d.setTextSize(1);
  d.setColor(UIColor::secondary_txt);
  sprintf(tmp, "%u", scale);
  d.drawTextRightAlign(x + w, y - 9, tmp);
  d.setCursor(x, y + h + 4);
  d.print("24h");
  d.drawTextCentered(x + w / 2, y + h + 4, "12h");
  d.drawTextRightAlign(x + w, y + h + 4, "now");
}
