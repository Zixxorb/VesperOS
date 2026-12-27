// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// Opening/closing menus, menu actions, touch routing (taps, swipes, drags).

// ---- SF32: menus ----

// What the board has: a row for something it lacks isn't shown
#ifdef VESPER_TDECK  // (an LCD that turns one way only, no motion sensor, a charger that always charges to 4.2 V)
static constexpr bool HAS_AOD = false, HAS_ROTATION = false, HAS_MOTION = false, HAS_CHG_LIMIT = false;
#else
static constexpr bool HAS_AOD = true, HAS_ROTATION = true, HAS_MOTION = true, HAS_CHG_LIMIT = true;
#endif

// Settings > Battery, also in the Battery page's own menu (swipe up)
void UITask::addBatteryRows(MenuScreen& m) {
  char v[8];
  m.add("Show", ACT_BATT_ICON, _ui_prefs.batt_icon ? "Icon+%" : "% only");  // (short: wider rows make every value small)
  sprintf(v, "%d h", BATT_GRAPH_HOURS[_ui_prefs.batt_graph % NUM_BATT_GRAPH]);
  m.add("Graph", ACT_BATT_GRAPH, v);
  int w = BATT_WARN_LEVELS[_ui_prefs.batt_warn % NUM_BATT_WARN];
  if (w) sprintf(v, "%d%%", w); else strcpy(v, "Off");
  m.add("Low alert", ACT_BATT_WARN, v);
  if (HAS_CHG_LIMIT) {
    sprintf(v, "%d%%", CHG_LIMITS[_ui_prefs.chg_limit % NUM_CHG_LIMITS]);
    m.add("Charge", ACT_CHG_LIMIT, v);  // charge to
  }
  m.add("Usage", ACT_BATT_USE);  // what used the battery since unplugged (ui_usage.inc: each board's estimates)
}

// ---- the menus' rows ----

void UITask::buildStarlitMenu(MenuScreen& m) {
  m.begin("Starlit");
  static const char* const EV_FREQ[4] = {"Off", "Rare", "Normal", "Often"};
  m.add("Events", ACT_EV_FREQ, EV_FREQ[starlit_events.freq() % 4]);  // random events: a roll every 20 / 10 / 5 min of screen time
  {
    char fr[16];
    starlit_events.freeText(fr, sizeof(fr));
    m.add("Free roll", ACT_EV_FREE, fr);  // every 12 h: a die by its feet on its page (tap it)
  }
  m.addSwitch("Seasons", ACT_EV_SEASONS, starlit_events.seasons());  // snow, petals, motes, leaves
  m.add("Journal", ACT_EV_JOURNAL);  // what has turned up (ui_events.inc)
  m.addSwitch("Sounds", ACT_PET_SOUND, _ui_prefs.pet_sound);  // the pet's chirps
  m.add("Tutorial", ACT_PET_TUTORIAL);  // (by itself the first time on its page: ui_tutorial.inc)
  m.add("Reset Starlit", ACT_PET_RESET);  // fresh needs, the same look (asks for a second tap)
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildJournalMenu(MenuScreen& m) {  // Starlit > Journal: what its random events brought, and how often
  char tmp[16];
  const EventSave& es = starlit_events.stats();
  m.begin("Journal");
  for (int e = 0; e < EV_COUNT; e++) {
    if (es.seen[e]) { sprintf(tmp, "%u", (unsigned)es.seen[e]); m.add(EV_NAME[e], ACT_EV_JOURNAL, tmp); }
    else m.add("???", ACT_EV_JOURNAL, "not yet");  // (not seen yet: a surprise)
  }
  sprintf(tmp, "%u", (unsigned)es.shiny); m.add("Shiny", ACT_EV_JOURNAL, tmp);
  sprintf(tmp, "%u", (unsigned)es.caught); m.add("Caught", ACT_EV_JOURNAL, tmp);
  sprintf(tmp, "%u", (unsigned)es.rolls); m.add("Rolls", ACT_EV_JOURNAL, tmp);
  sprintf(tmp, "%u", (unsigned)es.free_rolls); m.add("Free rolls", ACT_EV_JOURNAL, tmp);
  sprintf(tmp, "%u", (unsigned)es.flops); m.add("Bonks", ACT_EV_JOURNAL, tmp);
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildPowerOffMenu(MenuScreen& m) {
  m.begin("Reboot / off");  // (as the row that opens it; "Power" was Settings > Power's title too)
  m.add("Reboot", ACT_REBOOT);
  m.add("Power off", ACT_POWER_OFF);
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildBotMenu(MenuScreen& m) {
  static const char* const CHAN_NAMES[] = {"Off", "DM", "Post"};
  m.begin("Bot");
  m.addSwitch("Auto-reply", ACT_BOT_TOGGLE, _ui_prefs.bot_on);
  m.addSwitch("To DMs", ACT_BOT_DM, _ui_prefs.bot_dm);
  m.add("Channels", ACT_BOT_CHAN, CHAN_NAMES[_ui_prefs.bot_chan % 3]);
  m.add("Limits", ACT_BOT_LIMITS);  // how often it may reply (rarely changed: a level down)
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildBotLimitsMenu(MenuScreen& m) {
  char tmp[16];
  m.begin("Limits");
  sprintf(tmp, "%d", BOT_MAX_DAY[_ui_prefs.bot_max % 4]);
  m.add("Daily max", ACT_BOT_MAX, tmp);  // replies a day in all
  int rh = BOT_REPEAT_H[_ui_prefs.bot_repeat % 3];
  if (rh < 48) sprintf(tmp, "%d h", rh); else sprintf(tmp, "%d d", rh / 24);
  m.add("Repeat", ACT_BOT_REPEAT, tmp);  // how soon one sender can get another
  sprintf(tmp, "%d min", BOT_GAP_MIN[_ui_prefs.bot_gap % 3]);
  m.add("Gap", ACT_BOT_GAP, tmp);  // the least time between replies
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildSettingsMenu(MenuScreen& m) {
  // Galaxy-style groups, one tap each (the user's choice, 2026-12-10, after comparing Wear OS,
  // Galaxy, Meshtastic and other MeshCore firmwares): the radio first, as those do; then what
  // reaches you, how it looks and sounds, the clock, modes, battery; System (and About) last
  m.begin("Settings");
  static const struct { const char* label; uint8_t kind; } GROUPS[] = {
    {"Radio", MENU_G_RADIO},         // edit radio, RX gain, region, adverts, resend
    {"Connections", MENU_G_CONN},   // Bluetooth, Wi-Fi, GPS, PC link
    {"Messages", MENU_G_MSGS},      // alerts, muted channels, spam filter
    {"Sound", MENU_SOUND},          // volume, sound theme, chimes, events, taps
    {"Display", MENU_DISPLAY},      // brightness, timeout, ..., theme, pages, motion
    {"Clock", MENU_TIME},           // face, zone, DST, format, mesh time
    {"Modes", MENU_G_MODES},        // night (dim, do not disturb), low power
    {"Battery", MENU_BATTERY},      // icon, colors, graph, alert, charge, usage, sleep
    {"Safety", MENU_G_SAFETY},      // SOS
    {"Extras", MENU_G_EXTRAS},      // bot, Starlit
    {"System", MENU_G_SYSTEM},      // SD card, storage, logs, reboot / off, about
  };
  _settings_n = 0;
  for (const auto& g : GROUPS) {
    _settings_rows[_settings_n++] = g.kind;
    m.add(g.label, ACT_SETTINGS_ROW);
  }
  m.add("Close", ACT_CLOSE);
}

void UITask::buildRadioMenu(MenuScreen& m) {  // Settings > Radio (was "Mesh")
  m.begin("Radio");
  m.add("Edit radio", ACT_RADIO_EDIT);  // frequency, bandwidth, SF, CR, power (also the Radio page's menu)
  m.add("RX gain", ACT_RX_GAIN, rxBoost() ? "Boost" : "Normal");
  { const char* rg = regionInUse(); m.add("Region", ACT_REGION_MENU, rg[0] ? rg : "None"); }  // flood scope (ui_regions.inc)
  m.add("Adverts", ACT_ADVERTS_MENU);  // scheduled adverts, what the Advert page's hold sends
  {
    static const char* const RESEND_NAMES[NUM_RESEND] = {"Off", "1x", "2x", "3x"};
    m.add("Resend", ACT_SET_RESEND, RESEND_NAMES[_ui_prefs.resend % NUM_RESEND]);  // channel messages no repeater passed on (ui_echo.inc)
  }
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildConnectionsMenu(MenuScreen& m) {
  m.begin("Connections");
  m.add("Bluetooth", ACT_BT_MENU, isBluetoothEnabled() ? "On" : "Off");  // on / off, pair a phone, forget phones, name
#ifdef VESPER_TDECK
  m.add("Wi-Fi", ACT_WIFI_MENU);   // the clock from the internet, remote access (ui_wifi.inc)
  if (sensors.isGPSDetected()) m.add("GPS", ACT_GPS_MENU);  // the T-Deck Plus's (ui_gps.inc)
#endif
#if !defined(VESPER_TDECK) || !defined(TDECK_SHOT)  // (T-Deck debug builds: the port is the debug tools')
  m.addSwitch("PC link", ACT_USB_APP, _ui_prefs.usb_app);  // the app protocol over the USB cable
#endif
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildAlertsMenu(MenuScreen& m) {  // Settings > Messages
  char tmp[16];
  static const char* const ALERT_NAMES[] = {"All", "Direct", "Off"};
  m.begin("Messages");
  m.add("Alerts", ACT_SET_ALERTS, ALERT_NAMES[_ui_prefs.alerts % 3]);  // which messages chime and wake it
  int muted = channel_mutes.count();
  if (muted) snprintf(tmp, sizeof(tmp), "%d", muted); else strcpy(tmp, "None");
  m.add("Muted", ACT_MUTE_MENU, tmp);  // muted channels: no sound, wake or unread
  m.add("Spam filter", ACT_SPAM_MENU, spam_filter.on() ? "On" : "Off");  // blocked senders, words, repeats (ui_spam_menu.inc)
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildModesMenu(MenuScreen& m) {
  char tmp[16];
  m.begin("Modes");
  m.add("Night", ACT_NIGHT_MENU, (_ui_prefs.night_on || _ui_prefs.night_dnd) ? "On" : "Off");  // hours: dim, do not disturb
  m.addSwitch("Low power", ACT_LOW_POWER, lowPower());
  { int at = LP_AUTO_LEVELS[_ui_prefs.lp_auto % NUM_LP_AUTO];
    if (at) sprintf(tmp, "%d%%", at); else strcpy(tmp, "Off");
    m.add("Turns on at", ACT_LP_AUTO, tmp); }  // on by itself at this battery level (off again on USB)
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildSafetyMenu(MenuScreen& m) {
  m.begin("Safety");
  ChannelDetails ch;
  m.add("SOS to", ACT_SOS_CHAN, sosChannelName(_ui_prefs.sos_chan, ch));
  m.addSwitch("3 presses: SOS", ACT_SOS_PRESS, _ui_prefs.sos_press);  // (off: only the menus start one)
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildExtrasMenu(MenuScreen& m) {
  m.begin("Extras");
  m.add("Bot", ACT_BOT_MENU, _ui_prefs.bot_on ? "On" : "Off");
  m.add("Starlit", ACT_GAMES_MENU);
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildSystemMenu(MenuScreen& m) {
  m.begin("System");
  m.add("SD card", ACT_SD_MENU);   // logs and daily backups on a microSD card (ui_sdcard.inc)
  m.add("Logs", ACT_LOGS);
  m.add("Reboot / off", ACT_POWER_OFF_MENU);
  m.add("About", ACT_ABOUT);       // name, device, storage (was System > Storage on the T-Deck), credits
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildWallpaperMenu(MenuScreen& m) {
  // the user's layout (2026-12-10): a switch, the picture, and Match theme
  m.begin("Wallpaper");
  m.addSwitch("Wallpaper", ACT_WALL_ON, _ui_prefs.wall_on);  // Glass frosts it; Normal shows it dimmed
  m.add("Picture", ACT_THEME_BG, WALL_NAMES[_ui_prefs.glass_bg % 6]);
  m.addSwitch("Match theme", ACT_WALL_MATCH, _ui_prefs.wall_match);  // Sakura: Petals, Magic: Arcane
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildThemeMenu(MenuScreen& m) {
  m.begin("Theme");
  m.add("Style", ACT_THEME_STYLE, _ui_prefs.glass ? "Glass" : "Normal");
  m.add("Color", ACT_THEME, THEMES[themeIndex()].name);  // each style keeps its own
  if (HAS_MOTION && _ui_prefs.glass) m.addSwitch("Tilt light", ACT_GLASS_LIGHT, _ui_prefs.glass_light);  // a glint that follows the tilt
  // (the picture behind it moved to Display > Wallpaper, 2026-12-10)
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildBatteryMenu(MenuScreen& m) {
  m.begin("Battery");
  addBatteryRows(m);  // how it shows, graph, low alert, charge, usage
  m.add("Colors", ACT_BATT_COLORS, _ui_prefs.batt_colors ? "Color" : "Plain");  // (was Theme > Battery)
  if (board.sleepSupported()) m.addSwitch("Sleep", ACT_POWER_SAVE, _ui_prefs.power_save);  // the chip, screen off
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildDisplayMenu(MenuScreen& m) {
  char tmp[16];
  m.begin("Display");
  // how it looks, then how the screen behaves
  sprintf(tmp, "%d%%", brightnessPct(_ui_prefs.brightness_idx));
  m.add("Brightness", ACT_SET_BRIGHTNESS, tmp);
  timeoutLabel(tmp, _ui_prefs.timeout_idx);
  m.add("Timeout", ACT_SET_TIMEOUT, tmp);
  resumeLabel(tmp, _ui_prefs.resume_idx);
  m.add("Resume", ACT_SET_RESUME, tmp);  // woken this soon: where it was; later: the clock
  if (HAS_AOD) m.addSwitch("Always-on", ACT_SET_AOD, _ui_prefs.aod);
  m.addSwitch("Tap to wake", ACT_TAP_WAKE, _ui_prefs.tap_wake);  // off: button A wakes it (saves battery)
  static const char* const ROT_NAMES[] = {"Normal", "Flipped", "Auto", "Right", "Left"};  // by stored value
  if (HAS_ROTATION) m.add("Rotation", ACT_ROTATION, ROT_NAMES[_ui_prefs.rotation % 5]);
  m.add("Theme", ACT_THEME_MENU);  // style, color
  m.add("Wallpaper", ACT_WALL_MENU, _ui_prefs.wall_on ? WALL_NAMES[_ui_prefs.glass_bg % 6] : "Off");
  m.add("Pages", ACT_PAGES_MENU);  // which pages to show, their order
  if (HAS_MOTION) m.add("Motion", ACT_MOTION_MENU);  // lift to wake, flip to quiet
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildPagesMenu(MenuScreen& m) {
  m.begin("Pages");  // swipe through only the shown ones (the clock always is), in their order
  m.add("Order", ACT_PAGE_ORDER_MENU);
  page_order.ensure(HomeScreen::pageCount());
  for (int k = 1; k < page_order.n; k++) {
    int p = page_order.o[k];
    m.addSwitch(HomeScreen::pageName(p), ROWS_PAGES.row(p), !pageHidden(_ui_prefs, p));  // on: shown
  }
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildAdvertsMenu(MenuScreen& m) {
  m.begin("Adverts");  // like repeaters: nearby (zero hop) and to the whole mesh (flood)
  addAdvertRows(m);
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildMotionMenu(MenuScreen& m) {
  m.begin("Motion");
  m.addSwitch("Lift to wake", ACT_SET_LIFT, _ui_prefs.lift_wake);
  m.addSwitch("Flip to quiet", ACT_SET_FLIP, _ui_prefs.flip_quiet);
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildNightMenu(MenuScreen& m) {
  char tmp[16];
  m.begin("Night");  // the hours, then what happens in them: dim (and how much), do not disturb
  fmtHour(tmp, _ui_prefs.night_from, _ui_prefs.clock24);
  m.add("From", ACT_NIGHT_FROM, tmp);
  fmtHour(tmp, _ui_prefs.night_until, _ui_prefs.clock24);
  m.add("Until", ACT_NIGHT_UNTIL, tmp);
  m.addSwitch("Dim", ACT_NIGHT_TOGGLE, _ui_prefs.night_on);
  if (_ui_prefs.night_on) {  // (only while it applies)
    sprintf(tmp, "%d%%", NIGHT_LEVELS[_ui_prefs.night_level % NUM_NIGHT_LEVELS]);
    m.add("Dim to", ACT_NIGHT_LEVEL, tmp);
  }
  m.addSwitch("DND", ACT_NIGHT_DND, _ui_prefs.night_dnd);  // do not disturb
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildSoundMenu(MenuScreen& m) {
  static const char* const SOUND_NAMES[] = {"Off", "Low", "High", "Mid"};  // by stored value
  static const char* const TAP_NAMES[] = {"Off", "Click", "Pop", "Tick", "Thump", "Bubble", "Chirp", "Type", "Theme"};
  m.begin("Sound");  // (which messages chime, muted channels: Settings > Messages)
  m.add("Volume", ACT_SET_SOUND, SOUND_NAMES[_ui_prefs.sound % 4]);
  m.add("Theme", ACT_SND_THEME, SF32Sound::themeName(_snd_theme));  // all the sounds together (ui_sounds.inc)
  m.add("Direct", ACT_SND_DIRECT, SF32Sound::chimeName(_snd_direct));  // its chime ("Theme": the theme's)
  m.add("Channel", ACT_SND_CHANNEL, SF32Sound::chimeName(_snd_channel));
  m.addSwitch("Events", ACT_SND_EVENTS, _snd_events);  // advert sent, phone, charger, low battery, bot, visits
  m.add("Taps", ACT_SET_TOUCH_SND, TAP_NAMES[_ui_prefs.touch_snd % 9]);
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildPageOrderMenu(MenuScreen& m, bool same) {
  // tap a page to pick it up, then tap where it goes (the clock stays first)
  if (!same) _order_pick = -1;
  m.begin(_order_pick < 0 ? "Order" : "Put where?");
  page_order.ensure(HomeScreen::pageCount());
  for (int k = 1; k < page_order.n; k++) {
    int p = page_order.o[k];
    const char* v = k == _order_pick ? "moving" : (pageHidden(_ui_prefs, p) ? "hidden" : "");
    m.add(HomeScreen::pageName(p), ROWS_ORDER.row(k - 1), v);
  }
  m.add("Reset order", ACT_ORDER_RESET);
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildAboutMenu(MenuScreen& m) {  // Settings > System > About (and a page menu's About)
  m.begin("About");
  {
    // the node's name, as others see it (T-Deck: typed here; SF32: the phone app sets it).
    // A value holds 15: a longer name is cut, ".." at its end
    char nm[sizeof(_node_prefs->node_name)];
    _display->translateUTF8ToBlocks(nm, _node_prefs->node_name, sizeof(nm));
    if (strlen(nm) > 15) strcpy(nm + 13, "..");
    m.add("Name", ACT_NODE_NAME, nm);
  }
  m.add("Device", ACT_DEVICE_MENU);    // board, chip, screen, radio, versions, RAM, up time
  m.add("Storage", ACT_STORAGE_MENU);  // used / left (ui_storage.inc)
  m.add("Tutorial", ACT_TOUR);  // (by itself on a new board: ui_tour.inc)
  m.add("Credits", ACT_CREDITS);
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildMuteMenu(MenuScreen& m) {
  m.begin("Channels");  // each channel: On (alerts as set) or Muted
  _mute_n = 0;
  ChannelDetails cd;
  for (int i = 0; i < MAX_GROUP_CHANNELS && _mute_n < (int)sizeof(_mute_rows) - 1; i++) {  // (room for Back)
    if (!the_mesh.getChannel(i, cd) || !cd.name[0]) continue;
    _mute_rows[_mute_n++] = i;
    char name[28];
    _display->translateUTF8ToBlocks(name, cd.name, sizeof(name));  // emoji etc. as the font has them
    m.addSwitch(name, ROWS_MUTED.row(_mute_n - 1), !channel_mutes.muted(cd.channel));  // on: alerts as set; off: muted
  }
  if (_mute_n == 0) m.add("No channels", ACT_MENU_BACK);
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildFacesMenu(MenuScreen& m) {  // the face picker (hold the clock; Clock > Face), as Wear OS's
  m.begin("Clock face");
  int cur = _ui_prefs.clock_face % NUM_CLOCK_FACES;
  for (int i = 0; i < NUM_CLOCK_FACES; i++) m.add(CLOCK_FACE_NAMES[i], ACT_FACE_PICK, i == cur ? "On" : "");
}

void UITask::buildClockMenu(MenuScreen& m) {
  char tmp[16];
  m.begin("Clock");
  m.add("Face", ACT_CLOCK_FACE, CLOCK_FACE_NAMES[_ui_prefs.clock_face % NUM_CLOCK_FACES]);
  if (_ui_prefs.clock_face % NUM_CLOCK_FACES >= 7) m.add("Motion", ACT_FACE_MOTION, g_face_motion ? "Full" : "Gentle");  // the circle faces' (ui_faces.inc)
  int tz = tzMins(_node_prefs->tz_offset);
  tzText(tmp, sizeof(tmp), tz);
  _display->setTextSize(2);  // (a half-hour zone on the SF32: "+5:30", or every value here would shrink)
  if (10 + _display->getTextWidth("Zone") + 6 + _display->getTextWidth(tmp) > UI_RX(119)) tzText(tmp, sizeof(tmp), tz, false);
  m.add("Zone", ACT_SET_TZ, tmp);  // time zone (short: "Time zone" + "UTC+10" scrolls)
  m.add("DST", ACT_SET_DST, DST_NAMES[_ui_prefs.dst_rule]);  // daylight saving
  m.add("Format", ACT_SET_CLOCK, _ui_prefs.clock24 ? "24 h" : "12 h");  // (short: "24 hour" makes every value small)
  m.addSwitch("Mesh time", ACT_SET_MESH_TIME, _ui_prefs.mesh_time);  // ui_meshtime.inc
  m.add("Reset clock", ACT_CLOCK_RESET);  // a wrong time ahead can't be set back otherwise
  m.add("Back", ACT_MENU_BACK);
}

void UITask::buildPageMenu(MenuScreen& m) {  // MENU_PAGE
  if (_menu_return == msg_preview) {
    m.begin("Message");
    m.add("Mark all read", ACT_MSG_CLEAR);
    m.add("Mute channels", ACT_MUTE_MENU);  // = Settings > Messages > Muted (the SF32 has no Messages page)
    if (((MsgPreviewScreen*)msg_preview)->unreadCount()) m.add("Hide sender", ACT_SPAM_HIDE);  // this message's: Settings > Spam filter
  } else {
    ((HomeScreen*)home)->buildContextMenu(m);
  }
#ifdef VESPER_TDECK
  if (pageHidden(_ui_prefs, HomeScreen::messagesPage())) m.add("Messages", ACT_MSGS);  // (the page hidden: still a way in)
#endif
  m.add("Settings", ACT_SETTINGS);
  m.add("About", ACT_ABOUT);
  m.add("Close", ACT_CLOSE);
}

// a menu's rows ("Back" added here: for a builder without its own, some being a page's menu too)
void UITask::buildMenu(MenuScreen& m, MenuKind kind, bool same) {
  switch (kind) {
    case MENU_GAMES: buildStarlitMenu(m); break;
    case MENU_JOURNAL: buildJournalMenu(m); break;
    case MENU_POWER_OFF: buildPowerOffMenu(m); break;
    case MENU_BOT: buildBotMenu(m); break;
    case MENU_BOT_LIMITS: buildBotLimitsMenu(m); break;
    case MENU_SETTINGS: buildSettingsMenu(m); break;
    case MENU_G_RADIO: buildRadioMenu(m); break;
    case MENU_G_CONN: buildConnectionsMenu(m); break;
    case MENU_G_MSGS: buildAlertsMenu(m); break;
    case MENU_G_MODES: buildModesMenu(m); break;
    case MENU_G_SAFETY: buildSafetyMenu(m); break;
    case MENU_G_EXTRAS: buildExtrasMenu(m); break;
    case MENU_G_SYSTEM: buildSystemMenu(m); break;
    case MENU_WALLPAPER: buildWallpaperMenu(m); break;
    case MENU_THEME: buildThemeMenu(m); break;
    case MENU_BATTERY: buildBatteryMenu(m); break;
    case MENU_DISPLAY: buildDisplayMenu(m); break;
    case MENU_PAGES: buildPagesMenu(m); break;
    case MENU_BLUETOOTH: buildBtMenu(m); m.add("Back", ACT_MENU_BACK); break;
    case MENU_ADVERTS: buildAdvertsMenu(m); break;
    case MENU_MOTION: buildMotionMenu(m); break;
    case MENU_NIGHT: buildNightMenu(m); break;
    case MENU_SOUND: buildSoundMenu(m); break;
    case MENU_PAGE_ORDER: buildPageOrderMenu(m, same); break;
    case MENU_MESSAGES: case MENU_MSG_NEW: buildMsgMenu(m, kind); break;  // (the SF32: the history only)
    case MENU_SPAM: case MENU_SPAM_BLOCKS: case MENU_SPAM_WORDS: buildSpamMenu(m, kind); break;
    case MENU_REGION: buildRegionMenu(m); m.add("Back", ACT_MENU_BACK); break;
#ifdef VESPER_TDECK
    case MENU_WIFI: case MENU_WIFI_NETS: case MENU_WIFI_SCAN: buildWifiMenu(m, kind); break;
    case MENU_GPS: buildGpsMenu(m); m.add("Back", ACT_MENU_BACK); break;
#endif
    case MENU_ABOUT: buildAboutMenu(m); break;
    case MENU_DEVICE: buildDeviceMenu(m); m.add("Back", ACT_MENU_BACK); break;
    case MENU_STORAGE: buildStorageMenu(m); m.add("Back", ACT_MENU_BACK); break;
    case MENU_SDCARD: buildSdMenu(m); break;
    case MENU_BATT_USE: buildUsageMenu(m); break;
    case MENU_MUTE: buildMuteMenu(m); break;
    case MENU_FACES: buildFacesMenu(m); break;
    case MENU_TIME: buildClockMenu(m); break;
    default: buildPageMenu(m); break;  // MENU_PAGE
  }
}

// ---- opening a menu ----

// a screen the menus open over themselves: a conversation, typing (T-Deck)
bool UITask::menuChild(const UIScreen* s) const {
  if (!s) return false;
#ifdef VESPER_TDECK
  if (s == text_screen) return true;
#endif
  return s == conv_screen;
}

void UITask::openMenu(MenuKind kind) {
  if (kind == MENU_POWER) { openQuick(); return; }  // the swipe-down panel is quick settings now (ui_quick.inc)
  MenuScreen* m = (MenuScreen*)menu;
  ((SF32Display*)_display)->cancelListFrame();  // the next frame is a whole new one
  bool same = curr == menu && kind == _menu_kind;
  int keep_sel = same ? m->selected() : 0;
  if (curr == menu && !same) {
    if (_menu_depth > 0 && _menu_stack[_menu_depth - 1] == kind) {  // back up: on the row that went down
      _menu_depth--;
      keep_sel = _menu_sel[_menu_depth];
    } else if (_menu_depth < (int)(sizeof(_menu_stack) / sizeof(_menu_stack[0]))) {  // down: remember where from
      _menu_stack[_menu_depth] = _menu_kind;
      _menu_sel[_menu_depth] = m->selected();
      _menu_depth++;
    }
  } else if (curr != menu) {
    // back from a screen opened from this menu (Logs, Color, a picker): on its row again, the
    // menus above it as they were; anything else opens fresh from a page: a new stack
    if (kind == _left_kind && kind != MENU_PAGE && kind != MENU_POWER) keep_sel = _left_sel;
    else _menu_depth = 0;
  }
  if (!same) m->resetScroll();
  else m->keepScrollOnce();
  SF32Display* d = (SF32Display*)_display;
  if (curr != menu) {
    // back into the menus from a screen they opened (typing a setting; a conversation from
    // Messages): their way out stays where the menus came from, not that screen (it looped)
    if (!menuChild(curr)) _menu_return = curr;
    else if (menuChild(_menu_return)) _menu_return = NULL;
    // swipe down: the power menu comes down from the top; swipe up: page menu from below
    _menu_open_dir = kind == MENU_POWER ? SF32Display::TRANSITION_DOWN : SF32Display::TRANSITION_UP;
    // the power menu slides down from the top; the others' rows glide in, one after another
    if (kind == MENU_POWER) d->setTransition((SF32Display::Transition)_menu_open_dir);
    else m->startEnter();
  } else if (kind != _menu_kind) {
    m->startEnter();
  }
  _menu_kind = kind;
  m->setHandle(_menu_depth == 0 && _menu_open_dir == SF32Display::TRANSITION_DOWN);  // came down from the top: swipe up to close
  // (MENU_POWER, the old swipe-down Power menu, is quick settings now: openMenu returns into
  // openQuick before here. Its row builder went 2026-12-09: it couldn't be reached.)
  buildMenu(*m, kind, same);
  if (kind == MENU_FACES && !same) keep_sel = _ui_prefs.clock_face % NUM_CLOCK_FACES;  // (opened: on the face in use)
  m->setSelected(keep_sel);
  setCurrScreen(menu);
}

// Bluetooth: Settings > Bluetooth and the Bluetooth page's swipe-up menu (the same rows)
// Settings > Adverts, also in the Advert page's own menu (swipe up). Labels that still read
// right beside the page menu's "Send nearby" / "Send to mesh" (measured: "Auto nearby" runs 4 px
// over on the SF32 only when it says "12 h")
void UITask::addAdvertRows(MenuScreen& m) {
  char tmp[8];
  advHoursLabel(tmp, ADV_NEARBY_HOURS[_ui_prefs.adv_nearby % NUM_ADV_NEARBY]);
  m.add("Auto nearby", ACT_ADV_NEARBY, tmp);  // sent by itself this often (Off: never)
  advHoursLabel(tmp, ADV_MESH_HOURS[_ui_prefs.adv_mesh % NUM_ADV_MESH]);
  m.add("Auto mesh", ACT_ADV_MESH, tmp);
  m.add("Icon hold", ACT_ADV_PAGE_MODE, _ui_prefs.adv_page_mesh ? "Mesh" : "Nearby");  // what holding the Advert page's icon sends
}

void UITask::buildBtMenu(MenuScreen& m) {
  m.begin("Bluetooth");
  m.addSwitch("Bluetooth", ACT_SET_BT, isBluetoothEnabled());
  m.add("Pair phone", ACT_BT_PAIR);  // opens pairing for 2 min: the Status page shows the PIN
  m.add("Forget phones", ACT_BT_FORGET);
  // the name phones see (MeshCore 1.19's ble_name; empty: "MeshCore-" + the node's name), used
  // from the next start. Shown if it fits beside "Name" (else every value here would shrink).
  const char* bn = _node_prefs->ble_name;
  _display->setTextSize(2);
  bool fits = strlen(bn) < 16 && 10 + _display->getTextWidth("Name") + 6 + _display->getTextWidth(bn) <= UI_RX(119);  // (a value holds 15)
  m.add("Name", ACT_BT_NAME, !bn[0] ? "Default" : fits ? bn : "Custom");
}

void UITask::closeMenu() {
  // leave the way it came in
  bool from_top = _menu_open_dir == SF32Display::TRANSITION_DOWN;
  ((SF32Display*)_display)->setTransition(from_top ? SF32Display::TRANSITION_UP : SF32Display::TRANSITION_DOWN);
  UIScreen* back = _menu_return ? _menu_return : home;
  if (back == msg_preview && getUnreadCount() == 0) back = home;
  _menu_return = NULL;
  setCurrScreen(back);
  _left_kind = MENU_PAGE;  // closed: next time menus start at the top
  _menu_depth = 0;
}

void UITask::screenOff() {
  if (_display) _display->turnOff();
  ((HomeScreen*)home)->showClock();  // wake up to the clock
  _menu_return = NULL;
  setCurrScreen(home);
}

// ---- what the rows do ----

// a row of a list (ActRows): the channels muted, the pages, the regions, the Wi-Fi networks. (The
// spam filter's lists: spamAction)
bool UITask::listAction(MenuAct action) {
  if (ROWS_MUTED.has(action)) {  // Settings > Messages > Muted
    static_assert(sizeof(_mute_rows) <= ROWS_MUTED.room, "more muted rows than menu codes");
    int row = ROWS_MUTED.index(action);
    if (row >= _mute_n) return true;
    ChannelDetails cd;
    if (the_mesh.getChannel(_mute_rows[row], cd) && cd.name[0]) channel_mutes.toggle(cd.channel);
    openMenu(MENU_MUTE);  // the new value
    return true;
  }
  if (ROWS_ORDER.has(action)) {  // Settings > Pages > Order
    int k = ROWS_ORDER.index(action) + 1;  // its position (the clock is 0)
    if (k >= HomeScreen::pageCount()) return true;
    if (_order_pick < 0) _order_pick = k;                       // picked up
    else { page_order.move(_order_pick, k); _order_pick = -1; }  // put down there (or back where it was)
    openMenu(MENU_PAGE_ORDER);
    return true;
  }
  if (ROWS_PAGES.has(action)) {  // Settings > Pages
    int p = ROWS_PAGES.index(action);
    if (p >= HomeScreen::pageCount()) return true;
    togglePageHidden(_ui_prefs, p);
    saveUIPrefs();
    openMenu(MENU_PAGES);
    return true;
  }
  if (ROWS_REGIONS.has(action)) { regionAction(action); return true; }  // Settings > Radio > Region
#ifdef VESPER_TDECK
  if (ROWS_WIFI_SAVED.has(action) || ROWS_WIFI_FOUND.has(action)) { wifiAction(action); return true; }  // Wi-Fi lists
#endif
  return false;
}

bool UITask::openAction(MenuAct action) {  // rows that only open a menu or a screen
  switch (action) {
    case ACT_SPAM_MENU: openMenu(MENU_SPAM); break;
    case ACT_SETTINGS: openMenu(MENU_SETTINGS); break;
    case ACT_GOTO_TZ: openTimezone(); break;
    case ACT_ADVERTS_MENU: openMenu(MENU_ADVERTS); break;
    case ACT_BT_MENU: openMenu(MENU_BLUETOOTH); break;
    case ACT_SETTINGS_ROW: {  // Settings: the group on this row
      int r = ((MenuScreen*)menu)->selected();
      if (r >= 0 && r < _settings_n) openMenu((MenuKind)_settings_rows[r]);
      break;
    }
    case ACT_MUTE_MENU: openMenu(MENU_MUTE); break;
    case ACT_BATT_USE: openMenu(MENU_BATT_USE); break;
    case ACT_PAGE_ORDER_MENU: openMenu(MENU_PAGE_ORDER); break;
    case ACT_BOT_MENU: openMenu(MENU_BOT); break;
    case ACT_BOT_LIMITS: openMenu(MENU_BOT_LIMITS); break;
    case ACT_POWER_OFF_MENU: openMenu(MENU_POWER_OFF); break;
    case ACT_SD_MENU: openMenu(MENU_SDCARD); break;
    case ACT_EV_JOURNAL: openMenu(MENU_JOURNAL); break;
    case ACT_SET_TZ: openTimezone(); break;
    case ACT_RADIO_EDIT:  // from Settings > Radio: done or discarded, back there (from the Radio page: the page)
      _radio_from_settings = curr == menu && _menu_kind == MENU_G_RADIO;
      if (_radio_from_settings) _menu_return_theme = _menu_return;
      openRadioEditor();
      break;
    case ACT_THEME: openTheme(); break;
    case ACT_THEME_MENU: openMenu(MENU_THEME); break;
    case ACT_WALL_MENU: openMenu(MENU_WALLPAPER); break;
    case ACT_BATT_MENU: openMenu(MENU_BATTERY); break;
    case ACT_ABOUT: openMenu(MENU_ABOUT); break;  // name, device, storage, credits
    case ACT_DEVICE_MENU: openMenu(MENU_DEVICE); break;
    case ACT_CREDITS:  // About > Credits: Back comes to About again
      _menu_return_theme = _menu_return;
      openAbout();
      break;
    case ACT_TIME_MENU: openMenu(MENU_TIME); break;
    case ACT_NIGHT_MENU: openMenu(MENU_NIGHT); break;
    case ACT_NIGHT_FROM: openHour(false); break;
    case ACT_NIGHT_UNTIL: openHour(true); break;
    case ACT_POWER_MENU: openMenu(MENU_POWER); break;
    case ACT_SOS: openSos(); break;
    case ACT_SHARE_QR: openQr(); break;
    case ACT_FLASHLIGHT: openFlashlight(); break;
    case ACT_BAND_SCAN: openScan(); break;
    case ACT_LORA_NETS: openLora(); break;
    case ACT_SOUND_MENU: openMenu(MENU_SOUND); break;
    case ACT_PAGES_MENU: openMenu(MENU_PAGES); break;
    case ACT_CLOCK_FACE: openMenu(MENU_FACES); break;  // the picker (Clock > Face; the button's hold on the clock)
    case ACT_DISPLAY_MENU: openMenu(MENU_DISPLAY); break;
    case ACT_MOTION_MENU: openMenu(MENU_MOTION); break;
    case ACT_LOGS: openLogs(); break;
    case ACT_LP_MENU: openMenu(MENU_G_MODES); break;  // (low power's rows: Settings > Modes)
    case ACT_GAMES_MENU: openMenu(MENU_GAMES); break;
    case ACT_PET_FRIENDS: openFriends(); break;
    case ACT_PET_TUTORIAL: openTutorial(true); break;
    case ACT_TOUR: openTour(true); break;
    default: return false;
  }
  return true;
}

bool UITask::leaveAction(MenuAct action) {  // Close, Back, Screen off, Reboot, Power off
  switch (action) {
    case ACT_CLOSE: closeMenu(); break;
    case ACT_MENU_BACK: goBack(); break;
    case ACT_SCREEN_OFF: screenOff(); break;
#ifdef SF32_UI_TEST  // scripted test builds (SF32_UI_DEMO): never power off / reboot by a stray tap
    case ACT_REBOOT: case ACT_POWER_OFF: showAlert("(test build: skipped)", 1500); break;
#else
    case ACT_REBOOT: shutdown(true); break;
    case ACT_POWER_OFF: board.setPowerOffReason("menu"); shutdown(false); break;
#endif
    default: return false;
  }
  return true;
}

bool UITask::pageAction(MenuAct action) {  // the pages' and the message view's own rows (swipe up)
  HomeScreen* h = (HomeScreen*)home;
  switch (action) {
    case ACT_SPAM_HIDE: closeMenu(); spamHideSender(); break;  // the message view's menu
    case ACT_READ_MSGS: _menu_return = NULL; showMessages(); break;
    case ACT_PAGE_PRIMARY: closeMenu(); h->pagePrimary(); break;
    case ACT_ADVERT:
      closeMenu();
      notify(UIEventType::ack);
      if (!sendAdvert(false)) showAlert("Advert failed", 1000); else { showAlert("Advert sent nearby", 1200); eventSound(SF32Sound::CHIME_ADVERT); }
      break;
    case ACT_ADVERT_MESH:
      closeMenu();
      notify(UIEventType::ack);
      if (!sendAdvert(true)) showAlert("Advert failed", 1000); else { showAlert("Advert sent to mesh", 1200); eventSound(SF32Sound::CHIME_ADVERT); }
      break;
    case ACT_DISC_NAMES: h->toggleDiscoveryNames(); openMenu(_menu_kind); break;  // toggles keep the menu open
    case ACT_MSG_CLEAR:
      ((MsgPreviewScreen*)msg_preview)->clearUnread();
      msgsMarkAllRead();  // (the conversations' counts too)
      _menu_return = NULL;
      gotoHomeScreen();
      break;
    case ACT_SIG_TOGGLE:
      if (signal_tester.running) signal_tester.stop(); else signal_tester.start();
      if (curr == menu) closeMenu();
      _next_refresh = 0;
      break;
    case ACT_SIG_FINDER:
      signal_tester.startFinder();
      if (curr == menu) closeMenu();
      _next_refresh = 0;
      break;
    case ACT_SIG_INTERVAL:
      _ui_prefs.sig_interval = (_ui_prefs.sig_interval + 1) % NUM_SIG_INTERVALS;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_SIG_LOCK:
      if (!signal_tester.toggleLock()) showAlert("No repeater heard yet", 1200);
      openMenu(_menu_kind);
      break;
    case ACT_SIG_CLEAR:
      signal_tester.clear();
      closeMenu();
      break;
    case ACT_NODES_CHECK: {  // the Nodes page: each row's battery, asked in turn
      int n = my_nodes.checkAll();
      closeMenu();
      if (!n) showAlert("No starred nodes", 1500);
      else showAlert(n == 1 ? "Asking 1 node" : n == 2 ? "Asking 2 nodes" : n == 3 ? "Asking 3 nodes" : "Asking 4 nodes", 1500);
      _next_refresh = 0;
      break;
    }
    case ACT_PET_PLAY:
      closeMenu();
      pet.play();
      petSound(2);
      break;
    default: return false;
  }
  return true;
}

bool UITask::radioAction(MenuAct action) {  // Settings > Radio, and its Adverts
  switch (action) {
    case ACT_RX_GAIN:  // boosted receive gain: hears weaker signals, ~0.7 mA more (low power mode keeps it off)
      if (_node_prefs) {
        _node_prefs->rx_boosted_gain = !_node_prefs->rx_boosted_gain;
        radio_driver.setRxBoostedGainMode(_node_prefs->rx_boosted_gain);
        the_mesh.savePrefs();
      }
      openMenu(_menu_kind);
      break;
    case ACT_SET_RESEND:
      _ui_prefs.resend = (_ui_prefs.resend + 1) % NUM_RESEND;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_ADV_PAGE_MODE:  // the Advert page's long press: nearby / whole mesh
      _ui_prefs.adv_page_mesh = !_ui_prefs.adv_page_mesh;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_ADV_NEARBY:
      _ui_prefs.adv_nearby = (_ui_prefs.adv_nearby + 1) % NUM_ADV_NEARBY;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_ADV_MESH:
      _ui_prefs.adv_mesh = (_ui_prefs.adv_mesh + 1) % NUM_ADV_MESH;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    default: return false;
  }
  return true;
}

bool UITask::connectionAction(MenuAct action) {  // Settings > Connections, and its Bluetooth
  switch (action) {
    case ACT_USB_APP:
      _ui_prefs.usb_app = !_ui_prefs.usb_app;
      saveUIPrefs();
      if (_ui_prefs.usb_app) usb_app_interface.enable(); else usb_app_interface.disable();
      openMenu(_menu_kind);
      break;
    case ACT_BT_NAME: {  // Bluetooth > Name: T-Deck: typed (ui_wifi.inc's typing); SF32: shown (no keyboard)
#ifdef VESPER_TDECK
      // (20 at most: a name too long for the advert makes an ESP32 show as "ESP32", MeshCore issue
      // 1769. Without "MeshCore-" the third-party MeshCore-Open app didn't list it: it matched names.)
      {
        char hint[48];  // what an empty name gives
        snprintf(hint, sizeof(hint), "empty: %s%s", BLE_NAME_PREFIX, _node_prefs->node_name);
        openText(TEXT_BT_NAME, "Bluetooth name", hint, BLE_NAME_MAX, _node_prefs->ble_name);
      }
#else
      char nm[48];
      if (_node_prefs->ble_name[0]) snprintf(nm, sizeof(nm), "%s", _node_prefs->ble_name);
      else snprintf(nm, sizeof(nm), "%s%s", BLE_NAME_PREFIX, _node_prefs->node_name);
      showAlert(nm, 2500);
#endif
      break;
    }
    case ACT_BT_FORGET:  // a second tap within 3 s: every paired phone must pair again
      if (_confirm_act == ACT_BT_FORGET && millis() - _confirm_at < 3000) {
        _confirm_act = ACT_NONE;
        closeMenu();
        showAlert(bluetooth_interface.forgetBonds() ? "Phones forgotten: pair again" : "Turn Bluetooth on first", 1500);
      } else {
        _confirm_act = ACT_BT_FORGET;
        _confirm_at = millis();
        showAlert("Tap again to forget", 2500);
      }
      break;
    case ACT_BT_PAIR:
      if (!isBluetoothEnabled()) enableBluetooth();
      bluetooth_interface.openPairing(2UL * 60 * 1000);
      closeMenu();
      ((HomeScreen*)home)->showStatus();  // where the PIN and the time left show (hidden: the clock shows the PIN)
      break;
    case ACT_SET_BT:
      if (isBluetoothEnabled()) disableBluetooth(); else enableBluetooth();
      openMenu(_menu_kind);  // (its new value)
      break;
    default: return false;
  }
  return true;
}

bool UITask::soundAction(MenuAct action) {  // Settings > Messages > Alerts; Settings > Sound
  switch (action) {
    case ACT_SET_ALERTS:
      _ui_prefs.alerts = (_ui_prefs.alerts + 1) % 3;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_SET_SOUND:
      // Off -> Low -> Medium -> High (stored 0, 1, 3, 2: Medium came later)
      _ui_prefs.sound = _ui_prefs.sound == 0 ? 1 : _ui_prefs.sound == 1 ? 3 : _ui_prefs.sound == 3 ? 2 : 0;
      _audio_grace_until = millis() + 60000;
      saveUIPrefs();
      sound.chime(SF32Sound::CHIME_TEST, (SF32Sound::Volume)_ui_prefs.sound);
      openMenu(_menu_kind);
      break;
    case ACT_SND_THEME:  // Classic -> Soft -> Retro -> Nature: its startup sound to hear it
      _snd_theme = (_snd_theme + 1) % SF32Sound::THEMES;
      saveSoundPrefs();
      _audio_grace_until = millis() + 60000;
      sound.chime(SF32Sound::CHIME_STARTUP, tapVolume());
      openMenu(_menu_kind);
      break;
    case ACT_SND_DIRECT:
    case ACT_SND_CHANNEL: {  // Theme -> each chime in turn, played once to compare
      uint8_t& c = action == ACT_SND_DIRECT ? _snd_direct : _snd_channel;
      c = (c + 1) % (SF32Sound::CHIMES + 1);
      saveSoundPrefs();
      _audio_grace_until = millis() + 60000;
      sound.chime(action == ACT_SND_DIRECT ? SF32Sound::CHIME_DIRECT : SF32Sound::CHIME_CHANNEL, tapVolume());
      openMenu(_menu_kind);
      break;
    }
    case ACT_SND_EVENTS:
      _snd_events = !_snd_events;
      saveSoundPrefs();
      if (_snd_events) sound.chime(SF32Sound::CHIME_ADVERT, tapVolume());  // a sample
      openMenu(_menu_kind);
      break;
    case ACT_SET_TOUCH_SND:  // Off -> Click -> Pop -> Tick -> Thump -> Bubble -> Chirp -> Type -> Theme, each played once
      _ui_prefs.touch_snd = (_ui_prefs.touch_snd + 1) % 9;
      _audio_grace_until = millis() + 60000;
      saveUIPrefs();
      // play it once the audio is up (from Off it starts now: its pop and fade-in would
      // swallow a sound played at once)
      if (_ui_prefs.touch_snd) {
        sound.keepOpen(true, tapVolume());
        _tap_preview_at = millis() + 1500;  // at the latest; as soon as the audio is ready (loop)
      }
      openMenu(_menu_kind);
      break;
    default: return false;
  }
  return true;
}

bool UITask::displayAction(MenuAct action) {  // Settings > Display: its Theme, Wallpaper, Pages > Order, Motion
  switch (action) {
    case ACT_SET_BRIGHTNESS:
      {  // the next step up from where it is (a slider's percentage too), then round to the lowest
        int pct = brightnessPct(_ui_prefs.brightness_idx), k = 0;
        while (k < (int)sizeof(BRIGHTNESS_STEPS) && BRIGHTNESS_STEPS[k] <= pct) k++;
        _ui_prefs.brightness_idx = (uint8_t)(k % sizeof(BRIGHTNESS_STEPS));
      }
      applyBrightness();
      saveUIPrefs();
      openMenu(_menu_kind);
      if (nightNow() && NIGHT_LEVELS[_ui_prefs.night_level % NUM_NIGHT_LEVELS] < brightnessPct(_ui_prefs.brightness_idx)) {
        // the setting changed, but Night mode > Dim holds the screen lower until morning: say so
        char t[8], msg[40];
        fmtHour(t, _ui_prefs.night_until, _ui_prefs.clock24);
        snprintf(msg, sizeof(msg), "Night dim: %d%% until %s", NIGHT_LEVELS[_ui_prefs.night_level % NUM_NIGHT_LEVELS], t);
        showAlert(msg, 2500);
      }
      break;
    case ACT_SET_TIMEOUT:
      _ui_prefs.timeout_idx = (_ui_prefs.timeout_idx + 1) % (sizeof(TIMEOUT_SECS) / sizeof(TIMEOUT_SECS[0]));
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_SET_RESUME:
      _ui_prefs.resume_idx = (_ui_prefs.resume_idx + 1) % NUM_RESUME;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_SET_AOD:
      _ui_prefs.aod = !_ui_prefs.aod;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_TAP_WAKE:
      _ui_prefs.tap_wake = !_ui_prefs.tap_wake;
      touch_input.setTapWake(_ui_prefs.tap_wake);
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_ROTATION: {  // Normal -> Auto -> Right -> Upside down -> Left -> Normal
      static const uint8_t NEXT[5] = {2, 4, 3, 1, 0};  // by stored value
      _ui_prefs.rotation = NEXT[_ui_prefs.rotation % 5];
      saveUIPrefs();
      applyMotion();
      applyRotation();
      openMenu(_menu_kind);
      break;
    }
    case ACT_THEME_STYLE:
      _ui_prefs.glass = !_ui_prefs.glass;
      matchWallpaper();  // (each style keeps its own theme)
      applyStyle();
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_GLASS_LIGHT:
      _ui_prefs.glass_light = !_ui_prefs.glass_light;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_THEME_BG:
      {  // Aurora, Dunes, Blend, Petals, Arcane (by stored value: 3 was "None", now the switch)
        static const uint8_t NEXT[6] = {1, 2, 4, 0, 5, 0};
        _ui_prefs.glass_bg = NEXT[_ui_prefs.glass_bg % 6];
      }
      applyStyle();
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_WALL_ON:
    case ACT_WALL_MATCH:
      if (action == ACT_WALL_ON) _ui_prefs.wall_on = !_ui_prefs.wall_on;
      else { _ui_prefs.wall_match = !_ui_prefs.wall_match; matchWallpaper(); }
      applyStyle();
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_ORDER_RESET: page_order.reset(HomeScreen::pageCount()); _order_pick = -1; openMenu(MENU_PAGE_ORDER); break;
    case ACT_SET_LIFT:
      _ui_prefs.lift_wake = !_ui_prefs.lift_wake;
      applyMotion();
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_SET_FLIP:
      _ui_prefs.flip_quiet = !_ui_prefs.flip_quiet;
      applyMotion();
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    default: return false;
  }
  return true;
}

bool UITask::clockAction(MenuAct action) {  // Settings > Clock, the face picker
  switch (action) {
    case ACT_FACE_PICK: {  // a face chosen: back where the picker came from (the clock, or Clock)
      int i = ((MenuScreen*)menu)->selected();
      if (i >= 0 && i < NUM_CLOCK_FACES && i != _ui_prefs.clock_face) { _ui_prefs.clock_face = i; saveUIPrefs(); }
      if (tapSnd()) sound.chime(SF32Sound::CHIME_POP, tapVolume());
      goBack();
      if (curr == home) ((HomeScreen*)home)->showClock();
      break;
    }
    case ACT_FACE_MOTION: g_face_motion = !g_face_motion; faceMotionSave(); openMenu(_menu_kind); break;
    case ACT_SET_DST:
      _ui_prefs.dst_rule = (_ui_prefs.dst_rule + 1) % DST_RULES;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_SET_CLOCK:
      _ui_prefs.clock24 = !_ui_prefs.clock24;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_SET_MESH_TIME:
      _ui_prefs.mesh_time = !_ui_prefs.mesh_time;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_CLOCK_RESET:
      if (_clock_reset_tap && millis() - _clock_reset_tap < 3000) {
        _clock_reset_tap = 0;
        rtc_clock.reset();
        board.logEvent("Clock reset");
        showAlert("Clock reset: open the app", 2000);
      } else {
        _clock_reset_tap = millis();
        showAlert("Tap again to reset", 2500);
      }
      break;
    default: return false;
  }
  return true;
}

bool UITask::modesAction(MenuAct action) {  // Settings > Modes, and its Night
  switch (action) {
    case ACT_NIGHT_TOGGLE:
      _ui_prefs.night_on = !_ui_prefs.night_on;
      nightChanged();
      openMenu(MENU_NIGHT);
      break;
    case ACT_NIGHT_LEVEL:
      _ui_prefs.night_level = (_ui_prefs.night_level + 1) % NUM_NIGHT_LEVELS;
      nightChanged();
      openMenu(MENU_NIGHT);
      break;
    case ACT_NIGHT_DND:
      _ui_prefs.night_dnd = !_ui_prefs.night_dnd;
      saveUIPrefs();
      openMenu(MENU_NIGHT);
      break;
    case ACT_LOW_POWER:  // on / off by hand (turning off an automatic one: not again this discharge)
      if (lowPower()) {
        if (_ui_prefs.low_power == 2) _batt_watch.lowPowerOffByHand();
        setLowPower(0);
      } else {
        setLowPower(1);
      }
      openMenu(_menu_kind);
      break;
    case ACT_LP_AUTO:
      _ui_prefs.lp_auto = (_ui_prefs.lp_auto + 1) % NUM_LP_AUTO;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    default: return false;
  }
  return true;
}

bool UITask::batteryAction(MenuAct action) {  // Settings > Battery
  switch (action) {
    case ACT_BATT_ICON:
    case ACT_BATT_GRAPH:
    case ACT_BATT_WARN:
    case ACT_CHG_LIMIT:
      if (action == ACT_BATT_ICON) _ui_prefs.batt_icon = !_ui_prefs.batt_icon;
      else if (action == ACT_BATT_GRAPH) _ui_prefs.batt_graph = (_ui_prefs.batt_graph + 1) % NUM_BATT_GRAPH;
      else if (action == ACT_BATT_WARN) { _ui_prefs.batt_warn = (_ui_prefs.batt_warn + 1) % NUM_BATT_WARN; _batt_watch.rearm(); }
      else _ui_prefs.chg_limit = (_ui_prefs.chg_limit + 1) % NUM_CHG_LIMITS;
      applyBattery();
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_BATT_COLORS:
      _ui_prefs.batt_colors = !_ui_prefs.batt_colors;
      applyStyle();
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_POWER_SAVE:  // the chip sleeping with the screen off: Off is the way back if it misbehaves
      _ui_prefs.power_save = !_ui_prefs.power_save;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    default: return false;
  }
  return true;
}

bool UITask::extrasAction(MenuAct action) {  // Settings > Extras: the bot, Starlit; Settings > Safety; About > Name
  switch (action) {
    case ACT_BOT_TOGGLE:
      _ui_prefs.bot_on = !_ui_prefs.bot_on;
      saveUIPrefs();
      if (curr == menu) openMenu(_menu_kind);
      else _next_refresh = 0;  // the page itself shows On or Off
      break;
    case ACT_BOT_DM:
      _ui_prefs.bot_dm = !_ui_prefs.bot_dm;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_BOT_CHAN:
      _ui_prefs.bot_chan = (_ui_prefs.bot_chan + 1) % 3;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_BOT_MAX:
    case ACT_BOT_REPEAT:
    case ACT_BOT_GAP:
      if (action == ACT_BOT_MAX) _ui_prefs.bot_max = (_ui_prefs.bot_max + 1) % 4;
      else if (action == ACT_BOT_REPEAT) _ui_prefs.bot_repeat = (_ui_prefs.bot_repeat + 1) % 3;
      else _ui_prefs.bot_gap = (_ui_prefs.bot_gap + 1) % 3;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_EV_FREQ: starlit_events.setFreq((starlit_events.freq() + 1) % 4); openMenu(_menu_kind); break;
    case ACT_EV_SEASONS: starlit_events.setSeasons(!starlit_events.seasons()); openMenu(_menu_kind); break;
    case ACT_EV_FREE: showAlert(starlit_events.freeReady() ? "Tap the die on its page" : "Not yet: every 12 hours", 1500); break;
    case ACT_PET_SOUND:
      _ui_prefs.pet_sound = !_ui_prefs.pet_sound;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_PET_RESET:  // a second tap within 3 s
      if (_confirm_act == ACT_PET_RESET && millis() - _confirm_at < 3000) {
        _confirm_act = ACT_NONE;
        pet.reset();
        showAlert("Starlit reset", 1500);
        openMenu(_menu_kind);
      } else {
        _confirm_act = ACT_PET_RESET;
        _confirm_at = millis();
        showAlert("Tap again to reset", 2500);
      }
      break;
    case ACT_SOS_CHAN: {
      ChannelDetails ch;
      int cur = sosChannel(_ui_prefs.sos_chan, ch);
      bool on_emergency = cur < 0 || strcasecmp(ch.name, SOS_EMERGENCY_NAME) == 0;
      _ui_prefs.sos_chan = nextSosChannel(on_emergency ? SOS_CHAN_EMERGENCY : cur);
      saveUIPrefs();
      openMenu(_menu_kind);  // (Settings > Safety)
      break;
    }
    case ACT_SOS_PRESS:
      _ui_prefs.sos_press = !_ui_prefs.sos_press;
      saveUIPrefs();
      openMenu(_menu_kind);
      break;
    case ACT_NODE_NAME:  // About > Name: what others see on the mesh
#ifdef VESPER_TDECK
      openText(TEXT_NODE_NAME, "Name", "what others see on the mesh", sizeof(_node_prefs->node_name) - 1, _node_prefs->node_name);
#else
      showAlert("Set it in the Vesper app", 2000);  // (the SF32 has no keyboard: the app types it, ui_vesper_cli.inc)
#endif
      break;
    default: return false;
  }
  return true;
}

// What a chosen row does. Each code is handled in one of these, whichever is asked first; the rest
// have their own files.
void UITask::menuAction(MenuAct action) {
  if (listAction(action) || spamAction(action) || openAction(action) || leaveAction(action) ||
      pageAction(action) || radioAction(action) || connectionAction(action) || soundAction(action) ||
      displayAction(action) || clockAction(action) || modesAction(action) || batteryAction(action) ||
      extrasAction(action)) return;
  switch (action) {
    case ACT_INFO: break;  // a row that only shows something
    case ACT_REGION_MENU: case ACT_REGION_NONE_INFO: case ACT_REGION_NONE: case ACT_REGION_FIND: case ACT_REGION_ADD: case ACT_REGION_FORGET:
      regionAction(action);
      break;
    case ACT_MSGS: case ACT_MSG_NEW: case ACT_CONV_OPEN: case ACT_MSG_TO:  // (the SF32: the history only)
      msgAction(action);
      break;
#ifdef VESPER_TDECK
    case ACT_GPS_MENU: case ACT_GPS_TOGGLE: case ACT_GPS_ADV: case ACT_GPS_COVER:
      gpsAction(action);
      break;
    case ACT_WIFI_MENU: case ACT_WIFI_AUTO: case ACT_WIFI_SYNC: case ACT_WIFI_NETS: case ACT_WIFI_ADD: case ACT_WIFI_OTHER: case ACT_WIFI_ZONE: case ACT_WIFI_REMOTE:
      wifiAction(action);
      break;
#endif
    case ACT_SD_RETRY: case ACT_SD_LOGS: case ACT_SD_BACKUPS: case ACT_SD_BACKUP_NOW:
      if (sdAction(action)) openMenu(_menu_kind);
      break;
    case ACT_STORAGE_MENU: case ACT_STORAGE_CLEAN:
      storageAction(action);
      break;
    default: break;
  }
}

bool MenuScreen::handleInput(char c) {
  if (c == KEY_NEXT || c == KEY_RIGHT || c == KEY_DOWN) {
    setSelected((_sel + 1) % _n);
    return true;
  }
  if (c == KEY_PREV || c == KEY_LEFT || c == KEY_UP) {
    setSelected((_sel + _n - 1) % _n);
    return true;
  }
  if (c == KEY_ENTER || c == KEY_SELECT) {
    _task->menuAction(_items[_sel].action);
    return true;
  }
  return false;
}

// Sideways, a page sticks to the finger, with the next one coming in beside it. Let go past a
// third of the way, or with a flick, and it goes on to that page; otherwise it springs back.
#define PAGE_DRAG_SLOP   26     // panel px before it counts: past what still counts as a tap (TAP_MAX_PX)
#define PAGE_DRAG_FLICK  0.35f  // panel px per ms
#define PAGE_SWIPE_MIN   60     // panel px: a quick touch this far is a swipe, whatever was shown
#define PAGE_SWIPE_MS    350
#ifdef VESPER_TDECK
#define PAGE_PANEL_W     320    // the panel's width: a page is dragged at most this far
#else
#define PAGE_PANEL_W     480
#endif
#define MENU_SWIPE_MIN   60     // panel px up or down on a page: the menu opens, finger still down
// The Games page: a finger moving over the pet strokes it (a pet every ~70 px of movement).
// Taken over at once, so the stroke doesn't also open a menu or count as a tap.
void UITask::petStroke() {
  HomeScreen* h = (HomeScreen*)home;
  TutorialScreen* tut = tutorial_screen && curr == tutorial_screen ? (TutorialScreen*)tutorial_screen : NULL;  // (there too)
  static int lx = -1, ly = -1, moved = 0;
  static unsigned long t0 = 0;
  if (!(tut || h->gamesPage()) || !touch_input.fingerDown()) {
    // lifted: a quick, clearly vertical flick that began on the pet was a swipe, not a stroke
    // (the stroke took the touch, so the usual menu swipes never saw it): up = page menu, down = power
    if (lx >= 0 && h->gamesPage() && curr == home && millis() - t0 < 350) {
      int dx = lx - touch_input.fingerX0(), dy = ly - touch_input.fingerY0();
      if (abs(dy) >= 80 && abs(dy) > 2 * abs(dx)) {
        touch_input.click(2);
        openMenu(dy > 0 ? MENU_POWER : MENU_PAGE);
        _auto_off = millis() + autoOffMillis();
        _next_refresh = 0;
      }
    }
    lx = -1;
    return;
  }
  int x0, y0;
  SF32Display::panelToLogical(touch_input.fingerX0(), touch_input.fingerY0(), x0, y0);
  if (!(tut ? tut->petHit(x0, y0) : h->iconHit(x0, y0))) return;  // not started on the pet
  int px = touch_input.fingerX(), py = touch_input.fingerY();
  if (lx < 0) { lx = px; ly = py; moved = 0; t0 = millis(); return; }
  int step = abs(px - lx) + abs(py - ly);
  lx = px; ly = py;
  if (step == 0) return;
  if (!touch_input.touchConsumed() && abs(px - touch_input.fingerX0()) + abs(py - touch_input.fingerY0()) < 14) return;  // (still: a tap or a hold)
  touch_input.consumeTouch();
  moved += step;
  int fx, fy;
  SF32Display::panelToLogical(px, py, fx, fy);
  pet.look(fx, fy);
  if (moved >= 70) {
    moved = 0;
    if (pet.pet()) petSound(1);
    if (tut) tut->did(1);
    _next_refresh = 0;
  }
}

void UITask::pageDrag() {
  HomeScreen* h = (HomeScreen*)home;
  SF32Display* d = (SF32Display*)_display;
  if (!_drag_on) {
    // the Starlit page: only from near an edge (its middle is for stroking it); elsewhere anywhere
    if (touch_input.fingerDown() && h->edgeSwipesOnly() && !touch_input.edgeStart()) { if (_hold_frac == 0 && !_hold_done) petStroke(); return; }
    petStroke();  // (resets it)
    if (!touch_input.fingerDown() || touch_input.touchConsumed() || _hold_frac > 0 || _hold_done) return;
    int dx = touch_input.fingerX() - touch_input.fingerX0(), dy = touch_input.fingerY() - touch_input.fingerY0();
    if (abs(dx) < PAGE_DRAG_SLOP || 2 * abs(dx) < 3 * abs(dy)) return;  // within ~34 degrees of level (menus want 2x steeper)
    touch_input.consumeTouch();  // it's ours now: no tap or swipe when it lifts
    _drag_on = true;
    _drag_dir = 0;
    _drag_off = 0;
  }
  _auto_off = millis() + autoOffMillis();
  if (touch_input.fingerDown()) {
    int dx = touch_input.fingerX() - touch_input.fingerX0();
    int off = abs(dx) - PAGE_DRAG_SLOP;  // from where it took hold: no jump
    if (off < 0) off = 0;
    if (off > PAGE_PANEL_W - 2) off = PAGE_PANEL_W - 2;
    int dir = dx < 0 ? 1 : -1;  // finger going left: the next page
    if (dir != _drag_dir && off > 0 && !h->canStep(dir)) {
      // no page that way (no wrapping, as a Galaxy watch's tiles): the page stays put. (From the
      // clock, to the right: the messages, when it's let go.)
      if (_drag_dir) {
        if (!d->sendBusy()) d->dragShow(0, _drag_dir > 0);
        h->dragStep(-_drag_dir);
        _drag_dir = 0;
        _drag_off = 0;
      }
      return;
    }
    if (dir != _drag_dir && off > 0) {  // the page on this side, drawn once
      if (_drag_dir) h->dragStep(-_drag_dir);
      h->dragStep(dir);
      _drag_dir = dir;
      d->cancelListFrame();
      d->waitFlush();
      _display->startFrame();
      d->setSquareLayout(true);
      curr->render(*_display);
      d->dragFrameDone();
    }
    off &= ~1;
    if (_drag_dir && off != _drag_off && !d->sendBusy()) {
      d->dragShow(off, _drag_dir > 0);
      _drag_off = off;
    }
    return;
  }
  // let go. Moves can arrive all at once (the UI was busy drawing the page coming in), with no
  // speed to read and maybe nothing shown yet, so judge by the whole touch as well: a quick swipe
  // always counts, as it did before pages followed the finger.
  _drag_on = false;
  _next_refresh = 0;
  int dx = touch_input.fingerX() - touch_input.fingerX0();
  int dir = dx < 0 ? 1 : -1;
  unsigned long ms = touch_input.lastTouchMs();
  bool quick = abs(dx) >= PAGE_SWIPE_MIN && ms < PAGE_SWIPE_MS;
  if (!_drag_dir) {  // it never got as far as showing anything (too quick, or no page that way)
    bool far = abs(dx) - PAGE_DRAG_SLOP > PAGE_PANEL_W / 3;
    if (h->canStep(dir)) {
      if (quick) {
        h->dragStep(dir);
        d->setTransition(dir > 0 ? SF32Display::TRANSITION_LEFT : SF32Display::TRANSITION_RIGHT);
        touch_input.click(2);
      }
    } else if (dir < 0 && (quick || far)) {
      messagesFromClock();  // to the right on the clock (the first page): the messages
    }
    return;
  }
  float v = touch_input.releaseVelocityX();  // < 0: going left
  if (v == 0 && ms > 0) v = (float)dx / ms;
  bool flick = _drag_dir > 0 ? v < -PAGE_DRAG_FLICK : v > PAGE_DRAG_FLICK;
  bool back_flick = _drag_dir > 0 ? v > PAGE_DRAG_FLICK : v < -PAGE_DRAG_FLICK;
  bool past = dir == _drag_dir && abs(dx) - PAGE_DRAG_SLOP > PAGE_PANEL_W / 3;
  bool commit = !back_flick && (flick || past || (quick && dir == _drag_dir));
  d->dragSettle(_drag_off, _drag_dir > 0, commit);
  if (commit) touch_input.click(2);
  else h->dragStep(-_drag_dir);
}

// Back, as on Wear OS: a swipe to the right that starts at the left edge (the first fifth). The
// screen follows the finger, the plain background coming in behind it; let go past halfway, or
// with a flick to the right (or a quick swipe), and it goes back, otherwise it springs back.
// (What's underneath isn't drawn until it's there: going back can change things, a typed text
// cancelled, so it isn't done just to show it.)
#define BACK_PAST (PAGE_PANEL_W / 2)
bool UITask::backScreen() {
  bool b = curr == menu || curr == theme_screen || curr == about_screen || curr == logs_screen ||
           curr == tz_screen || curr == hour_screen || curr == sos_screen || curr == qr_screen || curr == scan_screen ||
           curr == lora_screen || curr == friends_screen || curr == msg_preview || isRadioScreen() ||
           onTour() || (tutorial_screen && curr == tutorial_screen) || (quick_screen && curr == quick_screen) || (conv_screen && curr == conv_screen);  // (a conversation: swipe right, back)
#ifdef VESPER_TDECK
  b = b || (text_screen && curr == text_screen);  // (swipe right: cancel typing)
#endif
  return b && curr != NULL;
}

void UITask::backDrag() {
  SF32Display* d = (SF32Display*)_display;
  if (!_back_on) {
    if (!touch_input.fingerDown() || touch_input.touchConsumed() || !touch_input.backEdgeStart()) return;
    int dx = touch_input.fingerX() - touch_input.fingerX0(), dy = touch_input.fingerY() - touch_input.fingerY0();
    if (dx < PAGE_DRAG_SLOP || 2 * dx < 3 * abs(dy)) return;  // to the right, within ~34 degrees of level
    touch_input.consumeTouch();  // ours now: no tap, swipe or list drag when it lifts
    _back_on = true;
    _back_off = 0;
    _back_screen = curr;
    d->cancelListFrame();
    d->waitFlush();
    _display->startFrame();  // what comes in behind: the plain background
    d->dragFrameDone();
  }
  _auto_off = millis() + autoOffMillis();
  int dx = touch_input.fingerX() - touch_input.fingerX0();
  if (touch_input.fingerDown()) {
    int off = dx - PAGE_DRAG_SLOP;  // from where it took hold: no jump
    if (off < 0) off = 0;
    if (off > PAGE_PANEL_W - 2) off = PAGE_PANEL_W - 2;
    off &= ~1;
    if (off != _back_off && !d->sendBusy()) {
      d->dragShow(off, false);  // (false: what comes in, comes from the left)
      _back_off = off;
    }
    return;
  }
  // let go
  _back_on = false;
  _next_refresh = 0;
  unsigned long ms = touch_input.lastTouchMs();
  float v = touch_input.releaseVelocityX();  // > 0: going right
  if (v == 0 && ms > 0) v = (float)dx / ms;
  bool flick = v > PAGE_DRAG_FLICK, flick_back = v < -PAGE_DRAG_FLICK;
  bool quick = dx >= PAGE_SWIPE_MIN && ms < PAGE_SWIPE_MS;
  bool past = dx - PAGE_DRAG_SLOP > BACK_PAST;
  bool commit = !flick_back && (flick || past || quick);
  d->dragSettle(_back_off, false, commit);
  if (!commit) return;  // sprung back: the screen as it was (redrawn)
  touch_input.click(2);
  _back_snd = true;
  goBack();
  d->setTransition(SF32Display::TRANSITION_NONE);  // (already slid: the screen underneath just appears)
  d->cancelListFrame();
}

// Touch: vertical swipes open/close menus; in a menu, taps choose a row directly.
void UITask::handleTouchMenus() {
  HomeScreen* h = (HomeScreen*)home;
  bool fd = touch_input.fingerDown();
  if (fd && !_was_down) _down_screen = curr;  // where this touch began (the menu blips: opened or closed)
  _was_down = fd;
  bool page_taps = curr == home;  // every home page: taps never change the page (only swipes do)
  bool editor = isRadioScreen() || curr == theme_screen || curr == about_screen || curr == logs_screen ||
                curr == tz_screen || curr == hour_screen || curr == sos_screen ||
                curr == qr_screen || curr == scan_screen || curr == lora_screen || curr == friends_screen || curr == msg_preview ||
                (quick_screen && curr == quick_screen);
  editor = editor || onTour() || (tutorial_screen && curr == tutorial_screen);
  editor = editor || (conv_screen && curr == conv_screen);  // (a conversation: a tap is a tap (a sender's card), never a click)
  touch_input.setDirectTaps(curr == menu || editor || page_taps);
  if (_drag_on && (curr != home || _display == NULL || !_display->isOn())) {
    _drag_on = false;  // something else took over mid-drag: the next frame draws what's current
    if (_drag_dir) { h->dragStep(-_drag_dir); _drag_dir = 0; }  // and back on the page it started from
    _next_refresh = 0;
  }
  if (_back_on && (curr != _back_screen || _display == NULL || !_display->isOn())) {
    _back_on = false;  // something else took over mid-swipe (an SOS, a message): drawn as it is now
    ((SF32Display*)_display)->cancelListFrame();
    _next_refresh = 0;
  }
  if (_display == NULL || !_display->isOn()) return;

  // Hold on the clock to choose its face: after a moment a ring fills around the finger,
  // and when it's full (0.6 s) the next face comes up, while still holding. Let go before
  // that: nothing at all (not a tap).
  if (curr == home && h->onClockPage() && !_aod && _down_screen == home) {  // (a hold begun elsewhere, e.g. the
    unsigned long held = touch_input.stillHeldMs();                       //  message view's, ends there: not a face change)
    if (held >= 250) {
      touch_input.consumeTouch();  // from here on its lift does nothing
      float f = (held - 250) / 350.0f;
      _hold_frac = f > 1 ? 1 : f;
      if (f >= 1 && !_hold_done) {
        _hold_done = true;
        _hold_frac = 0;
        // the face picker, as Wear OS's long press on the watch face (the finger still down:
        // the touch is used up, so its lift chooses nothing)
        if (tapSnd()) sound.chime(SF32Sound::CHIME_POP, tapVolume());  // a fuller "done" than a tap
        openMenu(MENU_FACES);
        _hold_done = false;  // (the picker took it: the clock's next touch starts afresh; this one's lift is used up)
        _hold_frac = 0;
        _next_refresh = 0;
      }
      if (!_hold_done) _next_refresh = millis() + 30;
      _auto_off = millis() + autoOffMillis();
    } else if (_hold_frac > 0 || _hold_done) {
      if (_hold_frac > 0) _next_refresh = 0;  // the ring goes
      // moved before the ring was full: a swipe after all, let it count
      if (_hold_frac > 0 && !_hold_done && touch_input.fingerDown()) touch_input.unconsumeTouch();
      _hold_frac = 0;
      if (!touch_input.fingerDown()) _hold_done = false;
    }
  }

  // Pages with an action: hold the icon. It acts while still held, so you know it took.
  if (curr == home && !_aod && h->iconHoldPage() && !touch_input.touchConsumed() && touch_input.stillHeldMs() >= 500) {
    int ix, iy;
    SF32Display::panelToLogical(touch_input.fingerX0(), touch_input.fingerY0(), ix, iy);
    if (h->iconHit(ix, iy)) {
      touch_input.consumeTouch();
      h->iconAction();
      if (tapSnd()) sound.chime(SF32Sound::CHIME_POP, tapVolume());
      _auto_off = millis() + autoOffMillis();
      _next_refresh = 0;
    }
  }
  if (tutorial_screen && curr == tutorial_screen && !_aod) tutorialTouch();
  if (onTour() && !_aod) tourTouch();
  if (curr == home && !_aod) pageDrag();
  else if (!_aod && !onTour() && (backScreen() || _back_on)) backDrag();  // (the tutorial: its swipes are to try, tourSwipe)
  // Up or down on a page: the menu opens as soon as it's clearly that, not when the finger lifts.
  if (curr == home && !_aod && !_drag_on && _hold_frac == 0 && !_hold_done && touch_input.fingerDown() && !touch_input.touchConsumed()) {
    int mdx = touch_input.fingerX() - touch_input.fingerX0(), mdy = touch_input.fingerY() - touch_input.fingerY0();
    if (abs(mdy) >= MENU_SWIPE_MIN && abs(mdy) > 2 * abs(mdx)) {
      touch_input.consumeTouch();
      touch_input.click(2);
      openMenu(mdy > 0 ? MENU_POWER : MENU_PAGE);
      _auto_off = millis() + autoOffMillis();
      _next_refresh = 0;
    }
  }

  // Long lists (Settings, About): the finger drags them, a flick glides on.
  DragScroll* ds = NULL;
  if (curr == menu && ((MenuScreen*)menu)->scrolls()) ds = &((MenuScreen*)menu)->drag();
  else if (curr == about_screen && ((AboutScreen*)about_screen)->scrolls()) ds = &((AboutScreen*)about_screen)->drag();
  else if (curr == logs_screen && !((LogScreen*)logs_screen)->inDetail()) ds = &((LogScreen*)logs_screen)->drag();
  else if (curr == friends_screen && ((FriendsScreen*)friends_screen)->scrolls()) ds = &((FriendsScreen*)friends_screen)->drag();
  else if (curr == theme_screen && ((ThemeScreen*)theme_screen)->scrolls()) ds = &((ThemeScreen*)theme_screen)->drag();  // (more than 12 themes)
  if (ds) {
    if (touch_input.fingerDown() && touch_input.touchConsumed()) {
      // the touch that opened this menu: it doesn't drag the list as well
    } else if (touch_input.fingerDown()) {
      if (!ds->active) ds->begin();
      // follow the finger after a small dead zone (taken off: no jump), so a tap doesn't move the list
      int dy = touch_input.fingerY() - touch_input.fingerY0();
      if (abs(dy) > 12) {
        ds->move(dy > 0 ? dy - 12 : dy + 12);
        _next_refresh = 0;
        _auto_off = millis() + autoOffMillis();
      }
    } else if (ds->active) {
      ds->end(touch_input.releaseVelocity());
      // that was a tap: it lands on what was under the finger when it came down, with no glide
      if (abs(touch_input.fingerY() - touch_input.fingerY0()) <= 25 && abs(touch_input.fingerX() - touch_input.fingerX0()) <= 25) {
        ds->vel = 0;
        ds->set(ds->start);
      }
      _next_refresh = 0;
    }
  }

  if (_aod) {  // any swipe or tap wakes the full UI (taps arrive as button presses)
    int tx2, ty2;
    if (touch_input.takeGesture() != SF32TouchInput::Gesture::None || touch_input.takeTap(tx2, ty2)) exitAOD();
    return;
  }

  auto g = touch_input.takeGesture();
  if (g != SF32TouchInput::Gesture::None && curr != splash) {
    if (ds) {
      // a list: swipes scroll it (above); pulling down from the top closes it
      bool came_down = curr == menu && _menu_open_dir == SF32Display::TRANSITION_DOWN;
      if (g == SF32TouchInput::Gesture::SwipeDown && ds->from_top && !came_down) {
        ds->vel = 0;
        if (curr == menu) closeMenu(); else if (curr == logs_screen) closeLogs(); else if (curr == theme_screen) closeTheme();
        else if (curr == friends_screen) { if (!((FriendsScreen*)friends_screen)->back()) closeFriends(); }  // (it went to closeAbout)
        else closeAbout();
      }
      // the power menu came down from the top: pushing it up from its end closes it
      if (g == SF32TouchInput::Gesture::SwipeUp && ds->from_bottom && came_down) {
        ds->vel = 0;
        closeMenu();
      }
    }
    // Full-screen views (opened from a menu that came up from below) close with a swipe DOWN only,
    // back the way they came; a swipe up does nothing there. (The user's rule, 2026-12-09: lists
    // and conversations scroll, views close down, menus close back the way they came, swipe right
    // is back everywhere.) (Before: any up or down swipe closed them.)
    else if (onTour()) tourVertical(g == SF32TouchInput::Gesture::SwipeUp);
    else if (curr == sos_screen) leaveSos();  // sending: away from it (it carries on); counting down: stays (unchanged)
    else if (g != SF32TouchInput::Gesture::SwipeDown && (curr == logs_screen || curr == qr_screen || curr == scan_screen ||
             curr == lora_screen || curr == friends_screen || curr == theme_screen || curr == about_screen || curr == tz_screen ||
             curr == hour_screen || (tutorial_screen && curr == tutorial_screen) || isRadioScreen())) {}
    else if (curr == logs_screen) ((LogScreen*)logs_screen)->closeDetail();  // an entry's details: back to the list
    else if (curr == qr_screen) closeQr();
    else if (curr == scan_screen) closeScan();
    else if (curr == lora_screen) closeLora();
    else if (curr == friends_screen) { if (!((FriendsScreen*)friends_screen)->back()) closeFriends(); }
    else if (tutorial_screen && curr == tutorial_screen) closeTutorial();
    else if (curr == menu) {
      // a panel goes back the way it came. The power menu came down from
      // the top: swipe up; menus that came up from the bottom: swipe down.
      bool from_top = _menu_open_dir == SF32Display::TRANSITION_DOWN;  // (how it opened, whichever menu it is now)
      if (g == (from_top ? SF32TouchInput::Gesture::SwipeUp : SF32TouchInput::Gesture::SwipeDown)) closeMenu();
    }
    else if (curr == theme_screen) closeTheme();
    else if (quick_screen && curr == quick_screen) { if (g == SF32TouchInput::Gesture::SwipeUp) closeQuick(); }  // (back the way it came)
    else if (curr == about_screen) closeAbout();
    else if (curr == tz_screen) ((TimezoneScreen*)tz_screen)->done();
  else if (curr == hour_screen) closeHour();
    else if (curr == radio_field) closeRadioField();      // keeps the new value
    else if (curr == radio_review) closeRadioReview();    // back to editing
    else if (curr == radio_edit) leaveRadioEditor();      // asks if there are changes
    else if (conv_screen && curr == conv_screen) {  // a conversation: the finger drags the history (down: older)
      char k = g == SF32TouchInput::Gesture::SwipeDown ? KEY_UP : KEY_DOWN;
      for (int i = 0; i < 4; i++) conv_screen->handleInput(k);  // (8 lines a swipe)
    }
#ifdef VESPER_TDECK
    else if (text_screen && curr == text_screen) {}  // typing: a stray swipe doesn't cancel it (Back / swipe right do)
#endif
    // only the pages and the message view open the menus (up: its menu, Mark all read; down:
    // quick settings): a screen not named above ignores up / down swipes, rather than opening
    // quick settings over itself
    else if (curr == home || curr == msg_preview) openMenu(g == SF32TouchInput::Gesture::SwipeDown ? MENU_POWER : MENU_PAGE);
    _auto_off = millis() + autoOffMillis();
    _next_refresh = 0;
  }

  // the SOS screen while sending: hold Stop for 1 s to end it (a tap can't: pockets, stray presses)
  if (quick_screen && curr == quick_screen && touch_input.fingerDown()) {  // quick settings: the slider, dragged
    int sx, sy;
    SF32Display::panelToLogical(touch_input.fingerX0(), touch_input.fingerY0(), sx, sy);
    if (QuickScreen::onSlider(sx, sy)) {
      touch_input.consumeTouch();  // (a drag here sets the brightness: never a swipe back, or a tap)
      int cx, cy;
      SF32Display::panelToLogical(touch_input.fingerX(), touch_input.fingerY(), cx, cy);
      quickSetBrightness(QuickScreen::sliderPct(cx), false);
      _quick_slide = true;
      return;
    }
  }
  if (_quick_slide && !touch_input.fingerDown()) { _quick_slide = false; saveUIPrefs(); }  // let go: saved once
  if (quick_screen && curr == quick_screen && touch_input.fingerDown() && !touch_input.touchConsumed() &&
      touch_input.stillHeldMs() >= QUICK_HOLD_MS) {  // quick settings: a hold on a tile (its page) or SOS
    touch_input.consumeTouch();
    int hx, hy;
    SF32Display::panelToLogical(touch_input.fingerX0(), touch_input.fingerY0(), hx, hy);
    ((QuickScreen*)quick_screen)->handleHold(hx, hy);
    _next_refresh = 0;
    return;
  }
  if (curr == sos_screen && _sos_state == SOS_ACTIVE && !touch_input.touchConsumed() && touch_input.stillHeldMs() >= 1000) {
    int sx, sy;
    SF32Display::panelToLogical(touch_input.fingerX0(), touch_input.fingerY0(), sx, sy);
    if (sy >= 90) {
      touch_input.consumeTouch();
      stopSos();
      return;
    }
  }
  // Band scan / LoRa networks: hold anywhere 1 s = clear (the scan's max hold, the list)
  if ((curr == scan_screen || curr == lora_screen) && !touch_input.touchConsumed() && touch_input.stillHeldMs() >= 1000) {
    touch_input.consumeTouch();
    if (curr == scan_screen) ((ScanScreen*)scan_screen)->reset(); else ((LoraScreen*)lora_screen)->reset();
    if (tapSnd()) sound.chime(SF32Sound::CHIME_POP, tapVolume());
    showAlert("Cleared", 1000);
    _auto_off = millis() + autoOffMillis();
    _next_refresh = 0;
  }
  // the message view: hold anywhere = all read on the SF32, 1.2 s so a slow tap (next message)
  // can't do it; the T-Deck: its conversation, to reply (harmless: 0.7 s). (While still held,
  // with a pop: it took.)
#ifdef VESPER_TDECK
#define MSG_HOLD_MS 700
#else
#define MSG_HOLD_MS 1200
#endif
  if (curr == msg_preview && !touch_input.touchConsumed() && touch_input.stillHeldMs() >= MSG_HOLD_MS) {
    touch_input.consumeTouch();
    msg_preview->handleInput(KEY_ENTER);
    if (tapSnd()) sound.chime(SF32Sound::CHIME_POP, tapVolume());
    _auto_off = millis() + autoOffMillis();
    _next_refresh = 0;
  }

  int tx, ty;
  if (!touch_input.takeTap(tx, ty)) return;
  int x, y;
  SF32Display::panelToLogical(tx, ty, x, y);
  _auto_off = millis() + autoOffMillis();
  _next_refresh = 0;
  // an SOS going on: the header's red chip (top right) brings its screen back
  if (_sos_state == SOS_ACTIVE && curr != sos_screen && y < 22 && x >= UI_RX(76)) {
    openSos();
    return;
  }
  // the new-message banner (top, a few seconds): tapping it opens the messages
  // (not from the SOS screen, which only its button leaves, nor the radio editor: unsaved edits)
  if (popupUp(_banner_expiry) && y < 38 && curr != msg_preview && curr != sos_screen && !isRadioScreen() && getUnreadCount() > 0) {
    _banner_expiry = 0;
    _menu_return = NULL;
    showMessages();
    return;
  }
  if (curr == msg_preview) {  // a tap: the next message (directly: no wait for a double tap)
    if (((MsgPreviewScreen*)msg_preview)->allReadHit(x, y)) {  // its All read button
      if (tapSnd()) sound.chime(SF32Sound::CHIME_POP, tapVolume());
      menuAction(ACT_MSG_CLEAR);
      return;
    }
    msg_preview->handleInput(KEY_NEXT);
    return;
  }
  if (curr == radio_edit) {
    ((RadioEditScreen*)radio_edit)->handleTap(x, y);
  } else if (curr == radio_field) {
    ((RadioFieldScreen*)radio_field)->handleTap(x, y);
  } else if (curr == radio_review) {
    ((RadioReviewScreen*)radio_review)->handleTap(x, y);
  } else if (quick_screen && curr == quick_screen) {
    ((QuickScreen*)quick_screen)->handleTap(x, y);
    _next_refresh = 0;
  } else if (curr == theme_screen) {
    ((ThemeScreen*)theme_screen)->handleTap(x, y);
  } else if (curr == about_screen) {
    closeAbout();  // tap anywhere: back
  } else if (curr == logs_screen) {
    ((LogScreen*)logs_screen)->handleTap(x, y);  // an entry: its details; the header: back
  } else if (curr == tz_screen) {
    ((TimezoneScreen*)tz_screen)->handleTap(x, y);
  } else if (curr == hour_screen) {
    ((HourScreen*)hour_screen)->handleTap(x, y);
  } else if (conv_screen && curr == conv_screen) {
    msgConvTap(x, y);  // a sender: their card
    _next_refresh = 0;
  } else if (curr == friends_screen) {
    if (!((FriendsScreen*)friends_screen)->handleTap(x, y)) closeFriends();  // a friend: its card; a card: Battery, or back
    _next_refresh = 0;
  } else if (onTour()) {
    ((TourScreen*)tour_screen)->handleTap(x, y);
    _next_refresh = 0;
  } else if (tutorial_screen && curr == tutorial_screen) {
    ((TutorialScreen*)tutorial_screen)->handleTap(x, y);
    _next_refresh = 0;
  } else if (curr == lora_screen || curr == scan_screen) {
    showAlert("Hold to clear", 1200);  // (a tap cleared them: lost a scan to a "tap to leave")
  } else if (curr == qr_screen) {
    if (flashlightOn()) { ((QrScreen*)qr_screen)->toggleRed(); _auto_off = millis() + 5UL * 60 * 1000; }
    else closeQr();  // tap anywhere: back
  } else if (curr == sos_screen) {  // the Cancel / Stop / Close button (bottom)
    if (y >= 90) {
      if (_sos_state == SOS_ACTIVE) showAlert("Hold Stop to end", 1500);  // (the hold: above)
      else stopSos();
    }
  } else if (page_taps) {
    // on a button: its action. A short tap on an icon that works by holding: how to use it.
    // Anywhere else: nothing (pages change only with a swipe from the edge)
    if (!h->handleTap(x, y) && h->iconHoldPage() && h->iconHit(x, y)) {
      const char* hint = h->holdHint();
      if (hint) showAlert(hint, 1200);
    }
  } else if (curr == menu) {
    MenuScreen* m = (MenuScreen*)menu;
    int i = m->hitTest(x, y);
    if (i >= 0) {
      m->setSelected(i);
      menuAction(m->items_action(i));
    }  // (a tap beside or below the rows does nothing: it closed the whole stack by accident)
  }
}
