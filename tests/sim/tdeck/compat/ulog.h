// PC simulator: RT-Thread's ulog, errors and warnings only (to stderr, through rt_kprintf).
#pragma once
#include "rtthread.h"
#define LOG_E(fmt, ...) rt_kprintf("E/" LOG_TAG " " fmt "\n", ##__VA_ARGS__)
#define LOG_W(fmt, ...) rt_kprintf("W/" LOG_TAG " " fmt "\n", ##__VA_ARGS__)
#define LOG_I(fmt, ...) do {} while (0)
#define LOG_D(fmt, ...) do {} while (0)
