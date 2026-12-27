// Three calls common/sim_devices.cpp answers for any board, as the SF32's hardware does
// (compat/rtdevice.h: how these take over): the buttons, and a panel that can be turned.
//
// The picture is always the way up the person holding the board sees it: a turn (Settings > Display
// > Rotation) turns the pixels already there against it, and touches, which a script gives on the
// picture, are given to the firmware where the touch chip would feel them.
#define SIM_SF32_HARDWARE
#include "sim.h"
#include <rtdevice.h>
#include <bf0_hal.h>
#include <drv_touch.h>
#include <string.h>
#include <algorithm>
#include <deque>
#include <vector>

// ---- the buttons: A (pin 34, high when pressed), B (35) and C (33, both low when pressed) ----
struct Press { int pin; uint64_t from, to; };
static std::deque<Press> s_presses;

int rt_pin_read(int pin) {
  while (!s_presses.empty() && simNowUs() >= s_presses.front().to) s_presses.pop_front();
  const bool down = !s_presses.empty() && s_presses.front().pin == pin && simNowUs() >= s_presses.front().from;
  return down == (pin == 34) ? PIN_HIGH : PIN_LOW;
}
void simPress(int pin, int times, int ms) {  // after any still to come
  uint64_t t = std::max(simNowUs(), s_presses.empty() ? 0 : s_presses.back().to + 100000);
  for (; times-- > 0; t += (ms + 100) * 1000) s_presses.push_back({pin, t, t + ms * 1000});
}

// ---- the panel's turn: quarters clockwise, from the command SF32Display::setRotation sends it ----
static int s_turn = 0;
static const int LAST = LCD_HOR_RES_MAX - 1;  // (it's square)

void HAL_LCDC_WriteU32Reg(LCDC_HandleTypeDef*, uint32_t cmd, uint8_t* data, int) {
  if (cmd != (0x02u << 24 | 0x36 << 8)) return;  // MADCTL: which way the panel's rows and columns run
  const uint8_t m = *data;
  const int turn = m == 0x00 ? 0 : m == 0x60 ? 1 : m == 0xC0 ? 2 : m == 0xA0 ? 3 : -1;
  if (turn < 0) { rt_kprintf("sim: not a way to turn the panel: %02x\n", m); abort(); }
  for (; s_turn != turn; s_turn = (s_turn + 1) & 3) {  // the old picture, a quarter back for each
    std::vector<uint16_t> was(sim_panel.px, sim_panel.px + sim_panel.w * sim_panel.h);
    for (int y = 0; y <= LAST; y++)
      for (int x = 0; x <= LAST; x++) sim_panel.px[(LAST - x) * sim_panel.w + y] = was[y * sim_panel.w + x];
  }
}

rt_size_t rt_device_read(rt_device_t d, int, void* buf, rt_size_t n) {
  const rt_size_t got = d->read ? d->read(d, buf, n) : 0;
  static rt_device_t touch = rt_device_find("touch");
  if (d == touch && got) {  // from the picture to the panel (SF32TouchInput::update turns it back)
    touch_message& m = *(touch_message*)buf;
    const int x = m.x, y = m.y;
    if (s_turn == 1) { m.x = LAST - y; m.y = x; }
    else if (s_turn == 2) { m.x = LAST - x; m.y = LAST - y; }
    else if (s_turn == 3) { m.x = y; m.y = LAST - x; }
  }
  return got;
}
