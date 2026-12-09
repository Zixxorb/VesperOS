// Board definition for MeshCore: the globals and functions every MeshCore
// variant provides (cf. MeshCore-main/variants/*/target.h).
#pragma once

#include <Mesh.h>
#include <helpers/SensorManager.h>
#include "SF32Board.h"
#include "SF32SX1262Radio.h"
#include "SF32RTCClock.h"

extern SF32Board board;
extern SF32SX1262Radio radio_driver;
extern SF32RTCClock rtc_clock;
extern SensorManager sensors;  // no onboard environment sensors yet

#ifdef DISPLAY_CLASS
  #include "SF32Display.h"
  #include <helpers/ui/MomentaryButton.h>
  extern DISPLAY_CLASS display;
  extern MomentaryButton user_btn;
  #ifdef PIN_USER_BTN_B
    extern MomentaryButton user_btn_b, user_btn_c;  // B and C: the same as A
  #endif
  #ifdef PIN_USER_BTN_ANA
    #include "SF32TouchInput.h"
    extern MomentaryButton analog_btn;      // touchscreen taps
    #define rotary_input touch_input        // touchscreen swipes
  #endif
#endif

#if defined(DISPLAY_CLASS) && defined(SF32_SERVER_UI)
  // the repeater and room server (MeshCore 1.19: its screen task, src/helpers/ui/server; made in
  // server_ui/ServerUI.cpp). The companion's UI is our own (src/companion_ui), made in main.cpp.
  #include <UITask.h>
  extern UITask ui_task;
#endif

bool radio_init();
mesh::LocalIdentity radio_new_identity();
