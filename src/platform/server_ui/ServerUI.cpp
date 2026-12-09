// The repeater and room server's screen task (MeshCore 1.19's src/helpers/ui/server). MeshCore's own
// variants make it in their target.cpp; ours is shared with the companion (its UI is our own), so
// it's made here, built only into those two firmwares (lib/SConscript). target.h declares it.
#include "target.h"

UITask ui_task(&board, &display);
