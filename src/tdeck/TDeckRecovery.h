#pragma once
// The recovery screen (2026-12-26): after three crashes in a row the T-Deck stops here instead of
// crashing again. Text only: Start normally, or go back to the firmware in the other program slot.
// Before the data partition, the radio, Bluetooth and Wi-Fi are touched, so a fault in any of those
// can't stop it. Left alone for 2 minutes it starts normally (a node on a shelf keeps trying).
void tdeckRecoveryAtStart();  // TDeckBoard::begin, before the storage; opens the screen if it's due
bool tdeckRecoveryShown();    // it was, this start (the event log)
void tdeckRecoveryLoop();     // TDeckBoard::loop: up 10 minutes, the count starts again
bool tdeckRecoveryAsk();      // open it at the next start (Remote access: recovery)
