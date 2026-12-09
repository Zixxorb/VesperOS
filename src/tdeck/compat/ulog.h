// T-Deck: RT-Thread's ulog. Errors and warnings go to USB serial; the rest is dropped.
#pragma once
#include <Arduino.h>
#include "VesperConsole.h"
#define LOG_E(fmt, ...) VCON_PRINTF("E/" LOG_TAG " " fmt "\n", ##__VA_ARGS__)
#define LOG_W(fmt, ...) VCON_PRINTF("W/" LOG_TAG " " fmt "\n", ##__VA_ARGS__)
#define LOG_I(fmt, ...) do {} while (0)
#define LOG_D(fmt, ...) do {} while (0)
