#include "i2c_bus.hpp"

extern "C" {
#include "esp_log.h"
#include "esp_check.h"
}

static const char *TAG = "I2cBus";

esp_err_t I2cBus::init(i2c_port_t port, int sda_gpio, int scl_gpio, uint32_t freq_hz)
{
    if (inited_) return ESP_OK;
    port_ = port;

    i2c_config_t cfg{};
    cfg.mode             = I2C_MODE_MASTER;
    cfg.sda_io_num       = sda_gpio;
    cfg.scl_io_num       = scl_gpio;
    cfg.sda_pullup_en    = GPIO_PULLUP_ENABLE;
    cfg.scl_pullup_en    = GPIO_PULLUP_ENABLE;
    cfg.master.clk_speed = freq_hz;

    ESP_RETURN_ON_ERROR(i2c_param_config(port_, &cfg), TAG, "i2c_param_config");
    ESP_RETURN_ON_ERROR(i2c_driver_install(port_, I2C_MODE_MASTER, 0, 0, 0),
                        TAG, "i2c_driver_install");
    inited_ = true;
    ESP_LOGI(TAG, "I2C%d init: SDA=%d SCL=%d @ %lu Hz", port_, sda_gpio, scl_gpio,
             static_cast<unsigned long>(freq_hz));
    return ESP_OK;
}
