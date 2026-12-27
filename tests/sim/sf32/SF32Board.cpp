// The board is the real src/platform/SF32Board.cpp: its battery average, charger polling, event log,
// empty-battery power-off and sleep holds all run. Below, the chip's parts it talks to: the battery's
// ADC and the charger answer from SimDevices.h, the chip never sleeps, and leaving ends the program.
#include "sim.h"
#include "SimDevices.h"
#include <Arduino.h>
#include <rtdevice.h>
#include <rthw.h>
#include <bf0_hal.h>
#include <string.h>

SimDevices sim_dev;

// ---- the charger (the driver's sgm41562b_rt_device.h: its names and numbers) ----
#define SGM41562B_RT_DEVICE_NAME "sgm41562b"
struct sgm41562b_rt_status { rt_uint8_t system_status, fault_status, charge_status, power_good; };
enum { SGM41562B_RT_CTRL_ENABLE_CHARGING = 0x103, SGM41562B_RT_CTRL_SET_CHARGE_VOLTAGE = 0x107, SGM41562B_RT_CTRL_ENTER_SHIPPING = 0x10B };
static struct rt_device s_charger = {0, 0, [](rt_device_t, int, void*) -> rt_err_t { return RT_EOK; },
  [](rt_device_t, void* buf, rt_size_t) -> rt_size_t {
    sgm41562b_rt_status s = {0, 0, (rt_uint8_t)(sim_dev.usb ? sim_dev.charge & 3 : 0), sim_dev.usb};
    memcpy(buf, &s, sizeof(s));
    return 1;
  }, nullptr};

// ---- the battery's ADC, in 0.1 mV ----
typedef rt_device_t rt_adc_device_t;
static struct rt_device s_adc;
static void rt_adc_enable(rt_adc_device_t, int) {}
static void rt_adc_disable(rt_adc_device_t, int) {}
static rt_uint32_t rt_adc_read(rt_adc_device_t, int) {
  rt_thread_mdelay(25);  // (what a reading takes on the board)
  return (rt_uint32_t)sim_dev.batt * 10;
}

static rt_device_t part(const char* name) {  // (no watchdog, and nothing answers on the I2C buses)
  return !strcmp(name, SGM41562B_RT_DEVICE_NAME) ? &s_charger : !strcmp(name, "bat1") ? &s_adc : nullptr;
}
#define rt_device_find part

struct rt_i2c_bus_device { rt_uint32_t timeout; };
struct rt_i2c_msg { rt_uint16_t addr, flags, len; rt_uint8_t* buf; };
enum { RT_I2C_WR = 0, RT_I2C_RD = 1 };
static rt_size_t rt_i2c_transfer(struct rt_i2c_bus_device*, struct rt_i2c_msg*, rt_uint32_t) { return 0; }

// ---- the power manager: nothing sleeps here ----
struct pm_policy_t { int ms, mode; };
enum { PM_SLEEP_MODE_IDLE = 1, PM_SLEEP_MODE_LIGHT, RT_PM_ENTER_SLEEP = 0, RT_PM_EXIT_SLEEP };
static void rt_pm_request(uint8_t) {}
static void rt_pm_release(uint8_t) {}
static void rt_pm_notify_set(void (*)(uint8_t, uint8_t, void*), void*) {}
static uint32_t HAL_GTIMER_READ() { return rt_tick_get(); }
static uint32_t HAL_LPTIM_GetFreq() { return 1000; }
extern "C" uint32_t pm_get_wakeup_src(void) { return 0; }
extern "C" void rt_hw_watchdog_hook(int) {}
#define __WFE() do {} while (0)
#define INIT_ENV_EXPORT(fn) static const int fn##_ran = fn()

// ---- pins, start-up and leaving ----
enum { PIN_IRQ_DISABLE, PIN_IRQ_ENABLE, PIN_IRQ_MODE_RISING, PIN_IRQ_MODE_RISING_FALLING };
static void rt_pin_irq_enable(int, int) {}
static void rt_pin_detach_irq(int) {}
static rt_err_t rt_pin_attach_irq(int, int, void (*)(void*), void*) { return RT_EOK; }  // (the loop never waits for one: common/sim_main.cpp)
#define HAL_PIN_Set(pad, use, pull, chip) do {} while (0)
#define HAL_HPAON_EnableWakeupSrc(source, mode) do {} while (0)
#define HAL_HPAON_QueryWakeupPin(port, pin) (-1)
#define HAL_PMU_SelectWakeupPin(n, pin) do {} while (0)
#define HAL_PMU_EnablePinWakeup(n, mode) do {} while (0)
enum pm_power_on_mode_t { PM_COLD_BOOT, PM_REBOOT_BOOT = 4 };
static pm_power_on_mode_t SystemPowerOnModeGet() { return PM_COLD_BOOT; }
#define HAL_PMU_GET_WSR() 0
static void leave(const char* why) {
  char s[60];
  snprintf(s, sizeof(s), "power off (%s)", why);
  simExit(s);
}
#define HAL_PMU_EnterShutdown() leave(_poweroff_reason)
static void rt_hw_cpu_reset() { simExit("reboot"); }

// ---- the chip: 240 MHz, its temperature sensor, free memory ----
enum { CORE_ID_DEFAULT };
static uint32_t HAL_RCC_GetHCLKFreq(int) { return 240000000; }
static int HAL_RCC_HCPU_ConfigHCLK(int) { return HAL_OK; }
static void HAL_SYSTICK_Config(uint32_t) {}
static void HAL_Delay_us(uint32_t) {}
struct TSEN_HandleTypeDef { void* Instance; };
#define hwp_tsen nullptr
static int HAL_TSEN_Init(TSEN_HandleTypeDef*) { return HAL_OK; }
static int HAL_TSEN_Read(TSEN_HandleTypeDef*) { return sim_dev.temp; }
void rt_memory_info(rt_uint32_t* total, rt_uint32_t* used, rt_uint32_t* max_used) {
  *total = 420 * 1024;
  *used = *total - sim_dev.heap;
  *max_used = *total - sim_dev.heap_min;
}
#define ulog_tag_lvl_filter_set(tag, level) do {} while (0)

#include "../../../src/platform/SF32Board.cpp"
