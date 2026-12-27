// PC simulator: the motion sensor's driver, as SF32Motion.cpp uses it: how the board is held is
// SimDevices.h's (sim_devices_sf32.cpp).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#define BHY2_SENSOR_ID_ACC 4
struct bhy2_data_xyz_float { float x, y, z; };  // g
int rt_bhi260ap_init(void);
static inline void bhi260ap_thread_resume(void) {}
static inline bool bhi260ap_configure(uint8_t id, float hz, uint32_t latency_ms) { return true; }
struct bhy2_data_xyz_float bhi260ap_get_acc_sensor_data(void);
