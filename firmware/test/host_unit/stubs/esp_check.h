#pragma once
#include "esp_err.h"

#define ESP_RETURN_ON_ERROR(x, tag, msg)        \
    do {                                         \
        esp_err_t _rc_ = (x);                   \
        if (_rc_ != ESP_OK) return _rc_;        \
    } while (0)
