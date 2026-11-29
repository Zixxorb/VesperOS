// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// T-Deck only (VESPER_TDECK): tidying the data partition.
//
// MeshCore keeps each contact's last advert in its own file, /bl/<first 8 key bytes in hex>,
// and removes it when the contact is removed through the app. The contacts trimmed when moving
// to Vesper (1,076 to 350, 2026-11-21, done to the contacts file directly) left ~726 of them
// behind. With ~1,100 files on SPIFFS every file open took 0.1-1.6 s (measured 2026-11-29),
// which stalled anything that opens a file. So, once per start-up: the /bl names are listed
// (straight from the directory, no file opened), and the ones no current contact has are
// removed, one per pass, only while the screen is off (each removal can take a second).
// The full contact list stays in /contacts3.full; a removed contact's advert comes back the
// next time it's heard as a contact.
#ifdef VESPER_TDECK
#include <dirent.h>

#define TIDY_AFTER_MS   (2UL * 60 * 1000)  // not in the first minutes (start-up, first sync)
#define TIDY_SCREEN_OFF 3000               // the screen off this long first
#define TIDY_MAX        2048               // names looked at

static char (*s_tidy_names)[17] = NULL;    // the /bl names to remove (PSRAM)
static int s_tidy_n = 0, s_tidy_i = 0;
static uint8_t s_tidy_state = 0;           // 0 not yet, 1 removing, 2 done

static int tidyHex(char c) {
  return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

// the /bl names without a contact; false: nothing to do (or it can't tell)
static bool tidyFind() {
  // the current contacts' first 8 key bytes
  int nc = 0;
  uint8_t (*keys)[8] = (uint8_t(*)[8])malloc(MAX_CONTACTS * 8);
  if (!keys) return false;
  ContactInfo c;
  ContactsIterator it = the_mesh.startContactsIterator();
  while (it.hasNext(&the_mesh, c) && nc < MAX_CONTACTS) memcpy(keys[nc++], c.id.pub_key, 8);
  if (nc == 0) { free(keys); return false; }  // (no contacts loaded: never treat every file as spare)
  s_tidy_names = (char(*)[17])malloc(TIDY_MAX * 17);
  if (!s_tidy_names) { free(keys); return false; }
  s_tidy_n = 0;
  int seen = 0;
  DIR* d = opendir("/littlefs/bl");
  if (d) {
    struct dirent* e;
    while ((e = readdir(d)) != NULL && s_tidy_n < TIDY_MAX) {
      const char* name = strrchr(e->d_name, '/');
      name = name ? name + 1 : e->d_name;
      if (strlen(name) != 16) continue;  // only MeshCore's own names: 16 hex digits
      uint8_t k[8];
      bool hex = true;
      for (int i = 0; i < 8 && hex; i++) {
        int hi = tidyHex(name[2 * i]), lo = tidyHex(name[2 * i + 1]);
        if (hi < 0 || lo < 0) hex = false;
        else k[i] = (uint8_t)(hi << 4 | lo);
      }
      if (!hex) continue;
      seen++;
      bool used = false;
      for (int i = 0; i < nc && !used; i++) used = memcmp(keys[i], k, 8) == 0;
      if (!used) strcpy(s_tidy_names[s_tidy_n++], name);
    }
    closedir(d);
  }
  free(keys);
  if (s_tidy_n == 0) { free(s_tidy_names); s_tidy_names = NULL; return false; }
  char extra[40];
  snprintf(extra, sizeof(extra), "%d of %d, %d contacts", s_tidy_n, seen, nc);
  board.logEvent("Tidying: old contact files", extra);
  return true;
}

#ifdef TDECK_SHOT
void sf32_tidy_restart() { s_tidy_state = 0; }  // (remote.py tidygo)
#endif
void UITask::tidyLoop() {
  static unsigned long screen_off_at = 0;
  if (s_tidy_state == 2) return;
  unsigned long now = millis();
  if (_display && _display->isOn()) { screen_off_at = 0; return; }
  if (!screen_off_at) { screen_off_at = now | 1; return; }
  if (now < TIDY_AFTER_MS || now - screen_off_at < TIDY_SCREEN_OFF) return;
  if (s_tidy_state == 0) {
    s_tidy_state = tidyFind() ? 1 : 2;
#ifdef TDECK_SHOT
    extern volatile bool sf32_tidy_dry;  // debug: count only, until remote.py tidygo
    if (sf32_tidy_dry && s_tidy_state == 1) {
      Serial.printf("TIDY would remove %d, e.g. %s\n", s_tidy_n, s_tidy_names[0]);
      free(s_tidy_names); s_tidy_names = NULL; s_tidy_n = 0; s_tidy_state = 2;
    }
#endif
    return;  // (the listing took a while: the removals from the next pass)
  }
  if (s_tidy_i < s_tidy_n) {
    char path[24];
    snprintf(path, sizeof(path), "/bl/%s", s_tidy_names[s_tidy_i++]);
    InternalFS.remove(path);
    return;
  }
  char extra[24];
  snprintf(extra, sizeof(extra), "%d removed", s_tidy_n);
  board.logEvent("Tidying: done", extra);
  free(s_tidy_names);
  s_tidy_names = NULL;
  s_tidy_state = 2;
}
#endif  // VESPER_TDECK
