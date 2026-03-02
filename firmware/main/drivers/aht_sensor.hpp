#pragma once

#include "i2c_bus.hpp"
#include "sensor_events.hpp"

extern "C" {
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
}

struct AhtReading {
    int temp_c_x100;  // °C × 100
    int rh_x100;      // % × 100
};

class AhtSensor : public ISensor {
public:
    explicit AhtSensor(I2cBus &bus, uint8_t addr = 0x38) : bus_(bus), addr_(addr) {}

    esp_err_t init();
    esp_err_t read(AhtReading &out);

    void update(SensorBus &bus) override {
        Event ev{};
        ev.id = EventId::AhtReady;
        AhtReading r{};
        ev.aht.ok = (read(r) == ESP_OK);
        if (ev.aht.ok) {
            ev.aht.temp_c_x100 = r.temp_c_x100;
            ev.aht.rh_x100     = r.rh_x100;
        }
        bus.post(ev);
    }

private:
    I2cBus &bus_;
    uint8_t addr_;

    esp_err_t write_cmd3(uint8_t cmd, uint8_t p1, uint8_t p2);
    esp_err_t read_bytes(uint8_t *buf, size_t len);
};
