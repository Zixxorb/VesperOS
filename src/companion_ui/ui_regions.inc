// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Regions (MeshCore's flood scopes), both boards: Settings > Radio > Region.
//
// A region scopes flooded packets: repeaters set up for regions pass on a flood only when its
// transport code matches a region they allow ("*" in a repeater's list: unscoped floods too). The
// code comes from the region's key, for a public region SHA-256 of "#name" (MeshCore's
// TransportKeyStore::getAutoKeyFor; repeaters work it out the same way: RegionMap). Private "$"
// regions have keys that aren't derived from the name: not offered here.
//
// What's sent where (checked against MeshCore 1.18, 2026-12-01; unchanged in 1.19, 2026-12-09):
// every message, ACK, request and reply goes through MyMesh::sendFloodScoped: the app's temporary
// scope if it set one this session (memory only: not shown here), else the node's default region
// (NodePrefs default_scope_name / _key: saved, the app's "default scope" and this page set the
// same thing), else unscoped. So
// this device's own sends (messages, SOS, the bot, node requests) follow it; adverts do too
// (ui_adverts.inc, as MeshCore's own).
// Repeaters on 1.19: one set to refuse unscoped floods (its "*" denied) now really drops them
// (1.18's passed them on anyway: RegionMap::findMatch), so with Region None such a repeater
// won't pass this device's floods on; with a region it allows, it will.
//
// Find nearby: one zero-hop discovery to repeaters (full keys), then each one that answered is
// asked for its regions (MeshCore's anonymous REGIONS request, direct: repeaters ignore it
// flooded), one every REGION_ASK_GAP_MS. A repeater that isn't a contact goes into one of
// MeshCore's temporary slots, as the app's own anonymous requests do. The names that come back
// are kept (/sf32_regions, up to REGION_MAX) to pick from. Nothing is sent until it's tapped.

#include <helpers/TransportKeyStore.h>

#define REGION_FILE        "/sf32_regions"
#define REGION_MAGIC       0x31474552  // "REG1"
#define REGION_MAX         12          // (ACT_REGION_USE + i: 242..253)
#define REGION_NAME_LEN    31          // NodePrefs default_scope_name
#define REGION_ASK_MAX     8           // repeaters asked in one search
#define REGION_DISC_MS     7000UL      // answers to the discovery (they wait a random while to reply)
#define REGION_ASK_GAP_MS  2500UL      // between the questions (repeaters rate-limit them)
#define REGION_ASK_WAIT_MS 8000UL      // after the last question
#define ANON_REQ_TYPE_REGIONS_V 0x01   // (simple_repeater's ANON_REQ_TYPE_REGIONS)

static struct RegionStore {
  uint32_t magic;
  uint8_t n;
  char names[REGION_MAX][REGION_NAME_LEN];
} s_regions = {};
static bool s_regions_loaded = false;

static void regionsLoad() {
  if (s_regions_loaded) return;
  s_regions_loaded = true;
  RegionStore r = {};
  if (File f = InternalFS.open(REGION_FILE, "r")) {
    if (f.read((uint8_t*)&r, sizeof(r)) == sizeof(r) && r.magic == REGION_MAGIC && r.n <= REGION_MAX) {
      for (int i = 0; i < r.n; i++) r.names[i][REGION_NAME_LEN - 1] = 0;
      s_regions = r;
    }
    f.close();
  }
}
static void regionsSave() {
  s_regions.magic = REGION_MAGIC;
  if (File f = InternalFS.open(REGION_FILE, "w", true)) {
    f.write((const uint8_t*)&s_regions, sizeof(s_regions));
    f.close();
  }
}

// a public region's name as MeshCore takes it: no "#", MeshCore's name characters, not private
static bool regionNameOk(const char* s) {
  if (!s || !s[0] || s[0] == '$' || strlen(s) >= REGION_NAME_LEN) return false;
  for (const char* p = s; *p; p++) {
    char c = *p;
    if (!(c == '-' || (c >= '0' && c <= '9') || c >= 'A')) return false;  // (RegionMap's is_name_char, less '$' / '#')
  }
  return true;
}
static int regionsFind(const char* name) {
  for (int i = 0; i < s_regions.n; i++) if (strcmp(s_regions.names[i], name) == 0) return i;
  return -1;
}
static bool regionsAdd(const char* name) {  // true: new
  if (*name == '#') name++;
  if (!regionNameOk(name) || regionsFind(name) >= 0) return false;
  if (s_regions.n >= REGION_MAX) {  // (full: the oldest goes)
    memmove(s_regions.names[0], s_regions.names[1], sizeof(s_regions.names[0]) * (REGION_MAX - 1));
    s_regions.n--;
  }
  snprintf(s_regions.names[s_regions.n++], REGION_NAME_LEN, "%s", name);
  return true;
}

// the node's default region (MeshCore's default flood scope): "" = none (unscoped)
static const char* regionInUse() {
  NodePrefs* np = the_mesh.getNodePrefs();
  const char* n = np->default_scope_name;
  return *n == '#' ? n + 1 : n;
}
static void regionUse(const char* name) {
  NodePrefs* np = the_mesh.getNodePrefs();
  if (!name || !name[0]) {
    memset(np->default_scope_name, 0, sizeof(np->default_scope_name));
    memset(np->default_scope_key, 0, sizeof(np->default_scope_key));
  } else {
    if (*name == '#') name++;
    snprintf(np->default_scope_name, sizeof(np->default_scope_name), "%s", name);
    char tag[REGION_NAME_LEN + 2];
    snprintf(tag, sizeof(tag), "#%s", name);
    TransportKeyStore ks;  // (a fresh one: its cache is by id, and every auto key here is id 0)
    TransportKey k;
    ks.getAutoKeyFor(0, tag, k);
    memcpy(np->default_scope_key, k.key, sizeof(np->default_scope_key));
  }
  the_mesh.savePrefs();
}

// ---- Find nearby ----
static struct RegionScan {
  uint8_t state;                       // 0 idle, 1 discovering, 2 asking, 3 done
  uint32_t disc_tag;
  unsigned long at;                    // the step's start
  uint8_t keys[REGION_ASK_MAX][PUB_KEY_SIZE];
  uint32_t tags[REGION_ASK_MAX];       // each question's tag (its answer's)
  uint8_t n_keys, next, answered, found_new;
  uint8_t star;                        // answers with "*": the repeater passes unscoped floods too
} s_rscan = {};

static bool regionScanStart() {
  if (s_rscan.state == 1 || s_rscan.state == 2) return false;
  memset(&s_rscan, 0, sizeof(s_rscan));
  uint8_t cmd[6];
  cmd[0] = CTL_TYPE_NODE_DISCOVER_REQ;  // (not "prefix only": the full keys, for the questions)
  cmd[1] = 1 << ADV_TYPE_REPEATER;
  the_mesh.getRNG()->random((uint8_t*)&s_rscan.disc_tag, 4);
  memcpy(&cmd[2], &s_rscan.disc_tag, 4);
  mesh::Packet* req = the_mesh.createControlData(cmd, sizeof(cmd));
  if (!req) return false;
  the_mesh.sendZeroHop(req);
  s_rscan.state = 1;
  s_rscan.at = millis();
  return true;
}

// UITask::onControlDataRecv: a repeater answering the discovery (true: ours)
static bool regionScanDiscovered(const mesh::Packet* pkt) {
  if (s_rscan.state != 1 || pkt->payload_len < 6 + PUB_KEY_SIZE) return false;
  if ((pkt->payload[0] & 0x0F) != ADV_TYPE_REPEATER || memcmp(&pkt->payload[2], &s_rscan.disc_tag, 4) != 0) return false;
  const uint8_t* key = &pkt->payload[6];
  for (int i = 0; i < s_rscan.n_keys; i++) if (memcmp(s_rscan.keys[i], key, PUB_KEY_SIZE) == 0) return true;
  if (s_rscan.n_keys < REGION_ASK_MAX) memcpy(s_rscan.keys[s_rscan.n_keys++], key, PUB_KEY_SIZE);
  return true;
}

static void regionAsk(int i) {  // the REGIONS question to repeater i, direct (it's within range)
  ContactInfo* c = the_mesh.lookupContactByPubKey(s_rscan.keys[i], PUB_KEY_SIZE);
  if (!c) {  // (not a contact: a temporary slot, as MeshCore's CMD_SEND_ANON_REQ does)
    ContactInfo anon;
    memset(&anon, 0, sizeof(anon));
    memcpy(anon.id.pub_key, s_rscan.keys[i], PUB_KEY_SIZE);
    anon.out_path_len = 0;
    anon.type = ADV_TYPE_NONE;
    anon.lastmod = rtc_clock.getCurrentTime();
    if (!the_mesh.addContact(anon)) return;
    c = the_mesh.lookupContactByPubKey(s_rscan.keys[i], PUB_KEY_SIZE);
    if (!c) return;
  }
  ContactInfo direct = *c;
  direct.out_path_len = 0;  // zero hops: it answered our zero-hop discovery
  const uint8_t data[2] = {ANON_REQ_TYPE_REGIONS_V, 0};  // the type, then the reply path: none (zero hops)
  uint32_t tag = 0, est = 0;
  if (the_mesh.sendAnonReq(direct, data, sizeof(data), tag, est) != MSG_SEND_FAILED) s_rscan.tags[i] = tag;
}

// UITask::onUnhandledResponse: a repeater's regions ("*,name,name,") (true: ours)
static bool regionScanAnswer(uint32_t tag, const uint8_t* data, uint8_t len) {
  if (s_rscan.state != 2 && s_rscan.state != 3) return false;
  int i = 0;
  while (i < s_rscan.n_keys && (s_rscan.tags[i] == 0 || s_rscan.tags[i] != tag)) i++;
  if (i >= s_rscan.n_keys) return false;
  s_rscan.tags[i] = 0;  // (one answer each)
  s_rscan.answered++;
  if (len <= 4) return true;  // (its clock only: no regions, and no "*")
  char list[160];
  int n = len - 4 < (int)sizeof(list) - 1 ? len - 4 : (int)sizeof(list) - 1;
  memcpy(list, data + 4, n);
  list[n] = 0;
  bool changed = false;
  for (char* name = strtok(list, ","); name; name = strtok(NULL, ",")) {
    if (strcmp(name, "*") == 0) { s_rscan.star++; continue; }
    if (regionsAdd(name)) { s_rscan.found_new++; changed = true; }
  }
  if (changed) regionsSave();
  return true;
}

// main loop: the search's steps; true when the page should be drawn again
static bool regionScanLoop() {
  unsigned long now = millis();
  if (s_rscan.state == 1 && now - s_rscan.at >= REGION_DISC_MS) {
    if (!s_rscan.n_keys) { s_rscan.state = 3; return true; }
    s_rscan.state = 2;
    s_rscan.next = 0;
    s_rscan.at = now - REGION_ASK_GAP_MS;  // (the first question at once)
    return true;
  }
  if (s_rscan.state == 2) {
    if (s_rscan.next < s_rscan.n_keys && now - s_rscan.at >= REGION_ASK_GAP_MS) {
      regionAsk(s_rscan.next++);
      s_rscan.at = now;
      return true;
    }
    if (s_rscan.next >= s_rscan.n_keys && (s_rscan.answered >= s_rscan.n_keys || now - s_rscan.at >= REGION_ASK_WAIT_MS)) {
      s_rscan.state = 3;
      return true;
    }
  }
  return false;
}

static void regionScanText(char* out, size_t n) {
  switch (s_rscan.state) {
    case 1: snprintf(out, n, "looking..."); break;
    case 2: snprintf(out, n, "asking %d/%d", s_rscan.next, s_rscan.n_keys); break;
    case 3:
      if (!s_rscan.n_keys) snprintf(out, n, "no repeaters");
      else if (!s_rscan.answered) snprintf(out, n, "no answers");
      else if (s_rscan.found_new) snprintf(out, n, "%d new", s_rscan.found_new);
      else snprintf(out, n, "nothing new");
      break;
    default: out[0] = 0;
  }
}

// ---- Settings > Radio > Region ----
void UITask::buildRegionMenu(MenuScreen& m) {
  regionsLoad();
  char v[40];
  m.begin("Region");
  const char* use = regionInUse();
  m.add("In use", ACT_REGION_NONE_INFO, use[0] ? use : "None");
  m.add("None", ACT_REGION_NONE, use[0] ? "" : "in use");  // unscoped: every repeater that passes floods
  for (int i = 0; i < s_regions.n; i++) m.add(s_regions.names[i], ACT_REGION_USE + i, strcmp(s_regions.names[i], use) == 0 ? "in use" : "");
  regionScanText(v, sizeof(v));
  m.add("Find nearby", ACT_REGION_FIND, v);  // asks the repeaters within range
  if (s_rscan.state == 3 && s_rscan.answered) {  // what the search found out about them
    snprintf(v, sizeof(v), "%d of %d", s_rscan.answered, s_rscan.n_keys);
    m.add("Found", ACT_REGION_NONE_INFO, v);  // repeaters that answered, of those asked
    // "*" in a repeater's list: it passes unscoped floods (what None sends) as well. In plain words:
    // with None, would messages get through these repeaters?
    m.add("If None", ACT_REGION_NONE_INFO, s_rscan.star == s_rscan.answered ? "works" : s_rscan.star ? "partly" : "blocked");
  }
#ifdef VESPER_TDECK
  m.add("Add by name", ACT_REGION_ADD);
#endif
  if (s_regions.n) m.add("Forget the list", ACT_REGION_FORGET);  // (a second tap within 3 s)
}

void UITask::regionLoop() {
  if (regionScanLoop() && curr == menu && _menu_kind == MENU_REGION) openMenu(MENU_REGION);
}

bool UITask::regionAction(uint8_t act) {
  regionsLoad();
  if (act >= ACT_REGION_USE && act < ACT_REGION_USE + REGION_MAX) {
    int i = act - ACT_REGION_USE;
    if (i >= s_regions.n) return true;
    regionUse(s_regions.names[i]);
    board.logEvent("Region set", s_regions.names[i]);
    showAlert("Sends scoped to this region", 1500);
    openMenu(MENU_REGION);
    return true;
  }
  switch (act) {
    case ACT_REGION_MENU: case ACT_REGION_NONE_INFO:
      openMenu(MENU_REGION);
      return true;
    case ACT_REGION_NONE:
      if (regionInUse()[0]) { regionUse(NULL); board.logEvent("Region set", "none"); showAlert("No region: sends unscoped", 1500); }
      openMenu(MENU_REGION);
      return true;
    case ACT_REGION_FIND:
      if (!regionScanStart()) showAlert(s_rscan.state == 1 || s_rscan.state == 2 ? "Still asking" : "Couldn't send", 1200);
      openMenu(MENU_REGION);
      return true;
#ifdef VESPER_TDECK
    case ACT_REGION_ADD:
      openText(TEXT_REGION, "Region", "its name, as the repeaters have it", REGION_NAME_LEN - 1);
      return true;
#endif
    case ACT_REGION_FORGET:
      if (_confirm_act == ACT_REGION_FORGET && millis() - _confirm_at < 3000) {
        _confirm_act = 0;
        s_regions.n = 0;
        regionsSave();
        showAlert("List cleared", 1200);
        openMenu(MENU_REGION);
      } else {
        _confirm_act = ACT_REGION_FORGET;
        _confirm_at = millis();
        showAlert("Tap again to clear the list", 2500);
      }
      return true;
  }
  return false;
}

#ifdef VESPER_TDECK
void UITask::regionTyped(const char* s) {  // Add by name (textDone)
  regionsLoad();
  if (*s == '#') s++;
  if (!regionNameOk(s)) { showAlert(*s == '$' ? "Private regions can't be added here" : "Not a region name", 1500); return; }
  if (regionsAdd(s)) regionsSave();
  regionUse(s);
  board.logEvent("Region set", s);
  showAlert("Sends scoped to this region", 1500);
}
#endif
