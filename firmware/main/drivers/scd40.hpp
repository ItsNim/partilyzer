#pragma once

#include "i2c_bus.hpp"
#include "sensor_events.hpp"

extern "C" {
#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
}

struct Scd40Reading {
    int co2_ppm;
    int temp_c_x100;  // °C × 100
    int rh_x100;      // % × 100
};

class Scd40 : public ISensor {
public:
    explicit Scd40(I2cBus &bus, uint8_t addr = 0x62) : bus_(bus), addr_(addr) {}

    // Init sequence: wake → stop → reinit → set altitude → start
    esp_err_t init(uint16_t altitude_m = 15);

    // Block until data ready, then read CO2/T/RH.
    esp_err_t read(Scd40Reading &out);

    void update(SensorBus &bus) override {
        Event ev{};
        ev.id = EventId::Scd40Ready;
        Scd40Reading r{};
        ev.scd.ok = (read(r) == ESP_OK);
        if (ev.scd.ok) {
            ev.scd.co2_ppm     = r.co2_ppm;
            ev.scd.temp_c_x100 = r.temp_c_x100;
            ev.scd.rh_x100     = r.rh_x100;
        }
        bus.post(ev);
    }

    // Pure functions — no hardware dependency, directly unit-testable.
    static uint8_t   crc8(const uint8_t *data);
    static esp_err_t decode_measurement(const uint8_t raw[9], Scd40Reading &out);

    esp_err_t set_altitude(uint16_t m);

private:
    I2cBus &bus_;
    uint8_t addr_;

    esp_err_t start();
    esp_err_t stop();
    esp_err_t cmd(uint16_t c);
    esp_err_t cmd_read(uint16_t c, uint8_t *rx, size_t len, TickType_t to);
    esp_err_t reinit();
    esp_err_t wake();
    esp_err_t data_ready(bool *ready);
    esp_err_t wait_ready(uint32_t timeout_ms);
};
