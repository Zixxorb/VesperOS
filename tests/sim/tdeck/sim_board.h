// PC simulator, T-Deck: force-included into every C++ file (build.py), as the T-Deck's build flags
// (tdeck-pm/platformio.ini) and its Arduino core would be: the numbers the firmware is built with,
// and what an ESP32 gives every file for free.
#pragma once
#include "sf32_platform.h"

// ---- the build flags (build.py passes VESPER_TDECK and VESPER_PM) ----
#define DISPLAY_CLASS         SimDisplay  // (the real SF32Display, noting its text: common/SimDisplay.h)
#define PIN_USER_BTN          0           // the trackball's click
#define PIN_USER_BTN_ANA      0x7F        // touchscreen taps
#define UI_HAS_ROTARY_INPUT   1
#define BLE_PIN_CODE          123456
#define MAX_CONTACTS          350
#define MAX_GROUP_CHANNELS    40
#define OFFLINE_QUEUE_SIZE    128
#define LORA_FREQ             910.525
#define LORA_BW               62.5
#define LORA_SF               7
#define LORA_CR               5
#define LORA_TX_POWER         22
#define ENV_INCLUDE_GPS       0           // (MeshCore's own GPS code: the T-Deck's is TDeckGPS)

// ---- the ESP32's Arduino core ----
#define IRAM_ATTR
unsigned long micros();                    // (common/sim_clock.cpp)
void delayMicroseconds(unsigned int us);
static inline void* ps_malloc(size_t n) { return malloc(n); }

struct SimEsp {
  uint32_t getFlashChipSize() { return 16u << 20; }
  uint32_t getPsramSize() { return (8u << 20) - 2048; }
  uint32_t getFreeHeap();
  uint32_t getMinFreeHeap();
  [[noreturn]] void restart();
};
extern SimEsp ESP;

// ---- FreeRTOS: a task runs to its end where it's started (the UI's are one job each) ----
typedef void* TaskHandle_t;
typedef int BaseType_t;
typedef unsigned int UBaseType_t;
#define pdPASS 1
static inline BaseType_t xTaskCreatePinnedToCore(void (*fn)(void*), const char*, uint32_t, void* arg, UBaseType_t, TaskHandle_t* h, int) {
  if (h) *h = nullptr;
  fn(arg);
  return pdPASS;
}
static inline void vTaskDelete(TaskHandle_t) {}
typedef int portMUX_TYPE;  // (a lock between the two cores: one thread here)
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(m) ((void)(m))
#define portEXIT_CRITICAL(m)  ((void)(m))
