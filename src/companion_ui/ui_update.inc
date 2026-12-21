// A firmware update from the Vesper app over Bluetooth, the main loop's part (T-Deck: the
// Bluetooth side is src/tdeck/TDeckUpdate.cpp). While one comes in the board stays awake (no light
// sleep), and a microSD backup starts (a card in: Settings > SD card's own backup, stepping while
// the screen is off). Once it's checked and set to start, the backup is finished (the screen on or
// not; 3 minutes at most) and the board restarts into it.
#if defined(VESPER_TDECK)
#include "TDeckUpdate.h"

#define UPD_BACKUP_MAX_MS 180000UL

void UITask::updateLoop() {
  static TDeckUpdateState seen = TDU_IDLE;
  static unsigned long installed_at = 0;
  TDeckUpdateState st = tdeckUpdateState();
  if (st != seen) {
    if (st == TDU_RECEIVING) {
      board.holdAwake(TDeckBoard::AWAKE_UPDATE, true);
      board.logEvent("Firmware update coming in", tdeckUpdateVersion());
      showAlert("Firmware update coming in", 3000);
      sdStartBackup();  // (no card: nothing)
    } else if (st == TDU_INSTALLED) {
      board.holdAwake(TDeckBoard::AWAKE_UPDATE, true);
      board.logEvent("Firmware update checked", tdeckUpdateVersion());
      showAlert("Update checked: restarting", 30000);
      installed_at = millis() | 1;
    } else {
      board.holdAwake(TDeckBoard::AWAKE_UPDATE, false);
      if (seen == TDU_RECEIVING) board.logEvent("Firmware update stopped");
    }
    seen = st;
  }
  if (st == TDU_INSTALLED && (!s_sd_backup.on || millis() - installed_at > UPD_BACKUP_MAX_MS)) {
    if (s_sd_backup.on) board.logEvent("Update: backup not finished");
    board.logEvent("Firmware updated over Bluetooth", tdeckUpdateVersion());
    tdeckUpdateRestarting();  // (tells the app)
    delay(300);
    the_mesh.vesperFlushContacts();  // (contact refreshes not saved yet)
    tdeckBootNote("update");
    ESP.restart();
  }
}
#else
void UITask::updateLoop() {}
#endif
