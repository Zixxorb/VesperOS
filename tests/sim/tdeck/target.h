// PC simulator: what MeshCore's companion_radio needs from the board, as src/tdeck/target.h.
#pragma once
#include <Arduino.h>
#include <LittleFS.h>
#include <Mesh.h>
#include <helpers/SensorManager.h>
#include <helpers/ui/MomentaryButton.h>
#include "TDeckRadio.h"
#include "SF32RTCClock.h"
#include "TDeckGPS.h"
#include "TDeckBoard.h"
#include "SimDisplay.h"
#include "SF32TouchInput.h"

extern TDeckBoard board;
extern TDeckRadio radio_driver;
extern SF32RTCClock rtc_clock;
extern TDeckGPS sensors;
extern DISPLAY_CLASS display;
extern MomentaryButton user_btn;     // the trackball's click
extern MomentaryButton analog_btn;   // touchscreen taps
#define rotary_input touch_input     // touchscreen swipes

bool radio_init();
mesh::LocalIdentity radio_new_identity();
