// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Sunrise, sunset and the moon for the node's location (as set in the app), for the Sun clock face
// and the Info face: the sums are Vesper's logic (src/vesper/SunMoon, with its tests); here, the
// board's side: the node's location and the local date.

#include "../vesper/SunMoon.h"

// today's (local) times, worked out once per day / location
static SunTimes sunToday(UITask* task, NodePrefs* prefs, uint32_t now) {
#ifdef SF32_SUN_TEST  // test builds (SF32_SUN_TEST=1): New York, without touching the node's location
  static NodePrefs test_prefs;
  test_prefs.node_lat = 40.7128;
  test_prefs.node_lon = -74.006;
  prefs = &test_prefs;
#endif
  static SunToday today;
  return today.get((long)((now + task->localOffsetSecs(now)) / 86400), prefs->node_lat, prefs->node_lon);
}

static MoonNow moonNow(NodePrefs* prefs, uint32_t now) {
  static MoonTracker moon;
  double lat = prefs->node_lat, lon = prefs->node_lon;
#ifdef SF32_SUN_TEST
  lat = 40.7128; lon = -74.006;
#endif
  return moon.at(now, lat, lon);
}
