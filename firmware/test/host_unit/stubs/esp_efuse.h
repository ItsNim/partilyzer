#pragma once
#include "esp_err.h"
#include <stdint.h>

// Stub: host unit tests call compute_from_mac() directly, so this function
// should never be called during testing.
static inline esp_err_t esp_efuse_mac_get_default(uint8_t mac[6]) {
    (void)mac;
    return ESP_FAIL;
}
