#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#ifdef __cplusplus
extern "C" {
#endif

// -------- Pins / UART (defaults for ESP32-S3-WROOM) --------
#ifndef PMS5003_UART_NUM
#define PMS5003_UART_NUM      UART_NUM_1
#endif
#ifndef PMS5003_UART_TX_GPIO
#define PMS5003_UART_TX_GPIO  9   // your TX
#endif
#ifndef PMS5003_UART_RX_GPIO
#define PMS5003_UART_RX_GPIO   10   // your RX
#endif
#ifndef PMS5003_BAUD
#define PMS5003_BAUD          9600
#endif

// -------- Output index layout (matches datasheet order) --------
// CF=1 (factory) concentrations, µg/m³
#define PMS5003_PM1_CF1          0
#define PMS5003_PM25_CF1         1
#define PMS5003_PM10_CF1         2
// Atmospheric concentrations, µg/m³  (what you usually want to show)
#define PMS5003_PM1_ATM          3
#define PMS5003_PM25_ATM         4
#define PMS5003_PM10_ATM         5
// Particle counts per 0.1 L (≥ size)
#define PMS5003_PCNT_0_3UM       6
#define PMS5003_PCNT_0_5UM       7
#define PMS5003_PCNT_1_0UM       8
#define PMS5003_PCNT_2_5UM       9
#define PMS5003_PCNT_5_0UM      10
#define PMS5003_PCNT_10_UM      11

#define PMS5003_VALS_COUNT      12


// one canonical big-endian 16-bit helper
static inline uint16_t be16(const uint8_t *p) {
    return (uint16_t)((((uint16_t)p[0]) << 8) | (uint16_t)p[1]);
}

// Initializes UART if not already initialized (idempotent)
esp_err_t pms5003_init(void);

// Fills out[] per indexes above (µg/m³ for PMx, counts for PCNT_*).
// Blocks up to 'timeout_ticks' waiting for a valid frame.
esp_err_t pms5003_read_values(int out[PMS5003_VALS_COUNT], TickType_t timeout_ticks);

// Convenience: just the ambient PM1/PM2.5/PM10 (µg/m³).
esp_err_t pms5003_read_pm(int *pm1, int *pm25, int *pm10, TickType_t timeout_ticks);

// --- US AQI helpers (PM2.5 / PM10) ---
int aqi_us_from_pm25(float ugm3);
int aqi_us_from_pm10(float ugm3);
const char* aqi_us_category(int aqi);

// PM + (optionally) HCHO for PMS5003S/ST.
// Returns ESP_OK on success. If the sensor is not an S/ST variant,
// *have_hcho will be false and *hcho_ugm3 (if non-NULL) will be 0.
esp_err_t pms5003_read_pm_hcho(int *pm1, int *pm25, int *pm10,
                               uint16_t *hcho_ugm3, bool *have_hcho,
                               TickType_t timeout);

#ifdef __cplusplus
}
#endif
