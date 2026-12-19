// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Time from the mesh while the clock isn't known: the rules (3 contacts agreeing, behind rather
// than ahead) are Vesper's logic (src/vesper/MeshTime, with its tests). The board's side, in
// UITask::onDiscoveredContact: Settings > Clock > Mesh time, contacts only, and setting the clock.
// Settings > Clock > Reset clock is the way back from any wrong time (MeshCore only moves the
// clock forward otherwise).

#include "../vesper/MeshTime.h"

static MeshTimeCollector mesh_time;
