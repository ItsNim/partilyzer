#pragma once

#include "sensor_events.hpp"

extern "C" {
#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
}

// -------- Pin / UART defaults (override in sdkconfig or before include) --------
#ifndef PMS5003_UART_NUM
#define PMS5003_UART_NUM     UART_NUM_1
#endif
#ifndef PMS5003_UART_TX_GPIO
#define PMS5003_UART_TX_GPIO 9
#endif
#ifndef PMS5003_UART_RX_GPIO
#define PMS5003_UART_RX_GPIO 10
#endif
#ifndef PMS5003_BAUD
#define PMS5003_BAUD         9600
#endif

// -------- Reading returned by Pms5003::read() --------
struct PmsReading {
    int      pm1, pm25, pm10;   // atmospheric µg/m³
    uint16_t hcho;               // µg/m³ (PMS5003S only)
    uint16_t counts[6];          // particle counts per 0.1 L (≥0.3/0.5/1/2.5/5/10 µm)
    bool     have_hcho;
};

class Pms5003 : public ISensor {
public:
    // Initialise UART (idempotent).
    esp_err_t init();

    // Block up to wait_ticks for a valid frame; fill reading on success.
    esp_err_t read(PmsReading &out, TickType_t wait_ticks = pdMS_TO_TICKS(3000));

    void update(SensorBus &bus) override {
        Event ev{};
        ev.id = EventId::Pms5003Ready;
        PmsReading r{};
        ev.pms.ok = (read(r) == ESP_OK);
        if (ev.pms.ok) {
            ev.pms.pm1       = r.pm1;
            ev.pms.pm25      = r.pm25;
            ev.pms.pm10      = r.pm10;
            ev.pms.hcho      = r.hcho;
            ev.pms.have_hcho = r.have_hcho;
            for (int i = 0; i < 6; ++i) ev.pms.counts[i] = r.counts[i];
        }
        bus.post(ev);
    }

private:
    bool inited_ = false;

    esp_err_t read_frame(uint8_t frame[32], TickType_t timeout_ticks);

    static uint16_t be16(const uint8_t *p) {
        return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
    }
};
