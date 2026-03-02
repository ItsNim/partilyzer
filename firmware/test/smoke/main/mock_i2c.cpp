// mock_i2c.cpp — Smoke-build I2cBus implementation.
// Compiled instead of i2c_bus.cpp; no hardware calls.

#include "i2c_bus.hpp"

extern "C" {
#include "esp_log.h"
}

static const char *TAG = "MockI2cBus";

esp_err_t I2cBus::init(i2c_port_t port, int sda, int scl, uint32_t freq)
{
    (void)sda; (void)scl; (void)freq;
    port_   = port;
    inited_ = true;
    ESP_LOGI(TAG, "I2cBus::init (mock)");
    return ESP_OK;
}
