#pragma once

extern "C" {
#include "esp_err.h"
#include "driver/i2c.h"
}

class I2cBus {
public:
    esp_err_t init(i2c_port_t port  = I2C_NUM_0,
                   int sda_gpio     = 16,
                   int scl_gpio     = 17,
                   uint32_t freq_hz = 100000);

    i2c_port_t port() const { return port_; }

private:
    i2c_port_t port_   = I2C_NUM_0;
    bool       inited_ = false;
};
