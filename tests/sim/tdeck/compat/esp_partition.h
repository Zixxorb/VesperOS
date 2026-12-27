// PC simulator: the flash's data partition, only for its size (About > Storage).
#pragma once
#include <stdint.h>
typedef struct { uint32_t address, size; } esp_partition_t;
#define ESP_PARTITION_TYPE_DATA           1
#define ESP_PARTITION_SUBTYPE_DATA_SPIFFS 0x82
static inline const esp_partition_t* esp_partition_find_first(int, int, const char*) {
  static const esp_partition_t p = {0xC90000, 0x360000};  // (tdeck-pm/default_16MB.csv)
  return &p;
}
