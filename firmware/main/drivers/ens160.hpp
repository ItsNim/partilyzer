#pragma once

#include "i2c_bus.hpp"
#include "sensor_events.hpp"

extern "C" {
#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
}

struct Ens160Reading {
    uint8_t  aqi;       // 1–5
    uint16_t tvoc_ppb;
    uint16_t eco2_ppm;
    uint8_t  validity;  // 0=normal 1=warm-up 2=initial 3=invalid
};

class Ens160 : public ISensor {
public:
    explicit Ens160(I2cBus &bus, uint8_t addr = 0x53) : bus_(bus), addr_(addr) {}

    esp_err_t init();
    esp_err_t set_compensation(float temp_c, float rh_percent);
    esp_err_t read(Ens160Reading &out);

    void update(SensorBus &bus) override {
        Event ev{};
        ev.id = EventId::Ens160Ready;
        Ens160Reading r{};
        ev.ens.ok = (read(r) == ESP_OK);
        if (ev.ens.ok) {
            ev.ens.aqi      = r.aqi;
            ev.ens.tvoc_ppb = r.tvoc_ppb;
            ev.ens.eco2_ppm = r.eco2_ppm;
            ev.ens.validity = r.validity;
        }
        bus.post(ev);
    }

    static const char *validity_str(uint8_t v);

private:
    I2cBus &bus_;
    uint8_t addr_;

    esp_err_t write_u8(uint8_t reg, uint8_t val);
    esp_err_t read_reg(uint8_t reg, uint8_t *data, size_t len);
    esp_err_t wait_data_ready(uint32_t timeout_ms, uint8_t *status_out);
};
