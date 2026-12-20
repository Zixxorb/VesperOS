// UiPrefs: uiPrefsLoad + uiPrefsFinish over arbitrary bytes (any version's magic), then range checks
#include "common.h"
#include "UiPrefs.h"
#include "Battery.h"
#include "BatteryWatch.h"
#include "TimeRules.h"
#include "Bot.h"
using namespace vesper;
static const uint32_t MAGICS[] = {
#define M(x) SF32_UI_PREFS_MAGIC_V##x,
  M(1) M(2) M(3) M(4) M(5) M(6) M(7) M(8) M(9) M(10) M(11) M(12) M(13) M(14) M(15) M(16) M(17) M(18) M(19) M(20) M(21) M(22) M(23) M(24) M(25) M(26) M(27) M(28) M(29) M(30)
  SF32_UI_PREFS_MAGIC, 0x12345678 };
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
  FuzzedDataProvider f(d, n);
  UiPrefsLimits lim = {f.ConsumeIntegralInRange<int>(1, 20), 4, 4, 4, f.ConsumeIntegralInRange<int>(1, 40)};
  uint32_t magic = MAGICS[f.ConsumeIntegralInRange<size_t>(0, sizeof(MAGICS) / 4 - 1)];
  int nread = f.ConsumeIntegralInRange<int>(0, sizeof(SF32UIPrefs));
  SF32UIPrefs p;  // its defaults past what was read
  std::vector<uint8_t> b = f.ConsumeRemainingBytes<uint8_t>();
  if (b.size() && nread) memcpy(&p, b.data(), b.size() < (size_t)nread ? b.size() : nread);
  if (nread >= 4) p.magic = magic;
  SF32UIPrefs ui;
  uiPrefsLoad(ui, p, nread, lim);
  uiPrefsFinish(ui, p, nread, lim);
  ORACLE(ui.theme < lim.themes && ui.glass_theme < lim.themes, "theme");
  ORACLE(ui.glass_bg < 6 && ui.glass_bg != 3, "glass_bg");
  ORACLE(ui.low_power <= 2 && ui.lp_auto < NUM_LP_AUTO, "low power");
  if (!(ui.resend < lim.resend && ui.batt_graph < lim.batt_graph && ui.batt_warn < NUM_BATT_WARN && ui.chg_limit < NUM_CHG_LIMITS)) fprintf(stderr, "magic %08x n %d resend %d batt_graph %d (lim %d) batt_warn %d chg %d\n", magic, nread, ui.resend, ui.batt_graph, lim.batt_graph, ui.batt_warn, ui.chg_limit);
  ORACLE(ui.resend < lim.resend && ui.batt_graph < lim.batt_graph && ui.batt_warn < NUM_BATT_WARN && ui.chg_limit < NUM_CHG_LIMITS, "battery/resend");
  ORACLE(ui.sos_press <= 1, "sos_press");
  ORACLE(ui.brightness_idx < 4 || (ui.brightness_idx >= BRIGHTNESS_MIN_PCT && ui.brightness_idx <= 100), "brightness");
  ORACLE(ui.timeout_idx < 5 && ui.resume_idx < NUM_RESUME, "timeout/resume");
  ORACLE(ui.bot_chan <= 2 && ui.touch_snd <= 8 && ui.sig_interval < lim.sig_intervals, "bot/taps/sig");
  ORACLE(ui.sos_chan == 0xFF || ui.sos_chan < lim.channels, "sos_chan");
  ORACLE(ui.dst_rule < DST_RULES && ui.rotation <= 4, "dst/rotation");
  // the current file, read back exactly, comes back unchanged (round trip)
  if (nread == (int)sizeof(SF32UIPrefs) && magic == SF32_UI_PREFS_MAGIC) {
    SF32UIPrefs again; uiPrefsLoad(again, ui, sizeof ui, lim); uiPrefsFinish(again, ui, sizeof ui, lim);
    ORACLE(memcmp(&again, &ui, sizeof ui) == 0, "saved prefs read back differently");
  }
  return 0;
}
