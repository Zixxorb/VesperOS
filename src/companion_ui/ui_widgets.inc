// Part of UITask.cpp (#included there, in this order; not compiled on its own).
// On-screen buttons and daylight-saving rules.

// ---- mentions: the app writes "@[name]"; shown as "@name" (banners, previews, conversations) ----
static void plainMentions(char* out, size_t n, const char* in) {
  size_t o = 0;
  while (*in && o + 1 < n) {
    if (in[0] == '@' && in[1] == '[') {
      const char* e = strchr(in + 2, ']');
      if (e && e - in <= 34) {  // (a name: up to 32)
        out[o++] = '@';
        for (const char* p = in + 2; p < e && o + 1 < n; p++) out[o++] = *p;
        in = e + 1;
        continue;
      }
    }
    out[o++] = *in++;
  }
  out[o] = 0;
}

// ---- SF32: on-screen buttons (logical px, square layout) ----

struct Btn { int x, y, w, h; };
static bool inBtn(const Btn& b, int x, int y) {
  return x >= b.x - 2 && x < b.x + b.w + 2 && y >= b.y - 2 && y < b.y + b.h + 2;
}
static void drawBtn(DisplayDriver& d, const Btn& b, const char* label, int size, bool primary) {
  d.setColor(primary ? THEME_ACCENT : THEME_CARD);
  d.fillRect(b.x, b.y, b.w, b.h);
  themeInk(d, b.x, b.y, b.w, b.h, !primary);  // (Anime: outlined)
  d.setTextSize(size);
  d.setColor(primary ? themeOnAccent() : UIColor::primary_txt);
  d.drawTextCentered(b.x + b.w / 2, b.y + (b.h - 8 * size) / 2, label);
}
static void drawMinusPlus(DisplayDriver& d, const Btn& minus, const Btn& plus) {
  drawBtn(d, minus, "", 1, false);
  drawBtn(d, plus, "", 1, false);
  d.setColor(UIColor::primary_txt);  // drawn: the font's '-' is too small
  int cy = minus.y + minus.h / 2;
  d.fillRect(minus.x + minus.w / 2 - 6, cy - 1, 12, 3);
  d.fillRect(plus.x + plus.w / 2 - 6, cy - 1, 12, 3);
  d.fillRect(plus.x + plus.w / 2 - 1, cy - 6, 3, 13);
}
// selection marker for button-A navigation
static void drawSelBar(DisplayDriver& d, const Btn& b) {
  d.setColor(THEME_ACCENT);
  d.fillRect(b.x, b.y + 2, 2, b.h - 4);
}

// ---- SF32: daylight saving (the companion protocol has no time zone, so it can't come
// from the phone; with a rule set, tz_offset is the standard-time offset) ----

enum DstRule : uint8_t { DST_OFF, DST_US, DST_EU, DST_RULES };
static const char* const DST_NAMES[DST_RULES] = {"Off", "US", "EU"};

static int64_t daysFromCivil(int y, int m, int d) {  // days since 1970-01-01
  y -= m <= 2;
  int era = (y >= 0 ? y : y - 399) / 400;
  int yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (int64_t)era * 146097 + doe - 719468;
}
static int weekday(int y, int m, int d) { return (int)((daysFromCivil(y, m, d) + 4) % 7); }  // 0 = Sunday
static int nthSunday(int y, int m, int n) { return 1 + (7 - weekday(y, m, 1)) % 7 + 7 * (n - 1); }
static int lastSunday(int y, int m) {
  static const int mdays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int last = mdays[m - 1];
  return last - weekday(y, m, last);
}
static int64_t utcAt(int y, int m, int d, int h) { return daysFromCivil(y, m, d) * 86400 + h * 3600; }

static bool dstActive(uint8_t rule, int std_offset_m, uint32_t utc) {  // (the standard offset in minutes)
  if (rule == DST_OFF) return false;
  time_t lt = (time_t)utc + std_offset_m * 60;
  struct tm tm;
  gmtime_r(&lt, &tm);
  int y = tm.tm_year + 1900;
  int64_t start, end;
  if (rule == DST_US) {  // 2nd Sunday of March 02:00 local -> 1st Sunday of November 02:00 local (DST)
    start = utcAt(y, 3, nthSunday(y, 3, 2), 2) - std_offset_m * 60;
    end = utcAt(y, 11, nthSunday(y, 11, 1), 2) - (std_offset_m + 60) * 60;
  } else {               // EU: last Sunday of March -> last Sunday of October, 01:00 UTC
    start = utcAt(y, 3, lastSunday(y, 3), 1);
    end = utcAt(y, 10, lastSunday(y, 10), 1);
  }
  return (int64_t)utc >= start && (int64_t)utc < end;
}

// ---- Time zone offsets, in minutes. NodePrefs tz_offset is hours, a float since MeshCore 1.19 (a
// whole number before): half-hour and 45-minute zones. The picker steps through the offsets places
// use: every whole hour, and the :30 / :45 ones (Newfoundland, India, Nepal, Adelaide, Chatham...).
static const int16_t TZ_STEPS[] = {
  -720, -660, -600, -570, -540, -480, -420, -360, -300, -240, -210, -180, -120, -60, 0,
  60, 120, 180, 210, 240, 270, 300, 330, 345, 360, 390, 420, 480, 525, 540, 570, 600, 630,
  660, 720, 765, 780, 840};
static int tzMins(float hours) { return (int)lroundf(hours * 60); }
static int tzStep(int mins, int dir) {  // the next offset up (dir > 0) or down, wrapping round (+14 <-> -12)
  const int n = sizeof(TZ_STEPS) / sizeof(TZ_STEPS[0]);
  if (dir > 0) {
    for (int i = 0; i < n; i++) if (TZ_STEPS[i] > mins) return TZ_STEPS[i];
    return TZ_STEPS[0];
  }
  for (int i = n - 1; i >= 0; i--) if (TZ_STEPS[i] < mins) return TZ_STEPS[i];
  return TZ_STEPS[n - 1];
}
// "UTC", "UTC+10", "UTC-3:30"; utc false: without "UTC" ("+5:30": where the full one won't fit)
static void tzText(char* out, size_t n, int mins, bool utc = true) {
  if (mins == 0) { snprintf(out, n, "UTC"); return; }
  int a = mins < 0 ? -mins : mins;
  if (a % 60) snprintf(out, n, "%s%c%d:%02d", utc ? "UTC" : "", mins < 0 ? '-' : '+', a / 60, a % 60);
  else snprintf(out, n, "%s%c%d", utc ? "UTC" : "", mins < 0 ? '-' : '+', a / 60);
}
