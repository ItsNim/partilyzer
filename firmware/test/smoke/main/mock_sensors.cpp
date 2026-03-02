// mock_sensors.cpp — Smoke-build sensor implementations.
// Compiled instead of the real driver files.  All sensor methods return
// deterministic canned data; no hardware interaction.
//
// Error-injection env vars (for error-path smoke tests):
//   MOCK_ENS160_FAIL=1  — Ens160::read() returns ESP_FAIL
//   MOCK_AHT_FAIL=1     — AhtSensor::read() returns ESP_FAIL

#include "ens160.hpp"
#include "scd40.hpp"
#include "aht_sensor.hpp"
#include "pms5003.hpp"

#include <cstdlib>

extern "C" {
#include "esp_log.h"
}

static const char *TAG = "MockSensors";

// ---- ENS160 -----------------------------------------------------------------

esp_err_t Ens160::init()
{
    ESP_LOGI(TAG, "Ens160::init (mock)");
    return ESP_OK;
}

esp_err_t Ens160::set_compensation(float, float) { return ESP_OK; }

esp_err_t Ens160::read(Ens160Reading &out)
{
    if (getenv("MOCK_ENS160_FAIL")) return ESP_FAIL;
    out.aqi      = 1;    // Good
    out.tvoc_ppb = 45;
    out.eco2_ppm = 450;
    out.validity = 0;    // normal operation
    return ESP_OK;
}


// ---- SCD40 ------------------------------------------------------------------

esp_err_t Scd40::init(uint16_t)
{
    ESP_LOGI(TAG, "Scd40::init (mock)");
    return ESP_OK;
}

esp_err_t Scd40::start()           { return ESP_OK; }
esp_err_t Scd40::stop()            { return ESP_OK; }
esp_err_t Scd40::set_altitude(uint16_t) { return ESP_OK; }

esp_err_t Scd40::read(Scd40Reading &out)
{
    out.co2_ppm     = 850;
    out.temp_c_x100 = 2234;   // 22.34 °C
    out.rh_x100     = 4512;   // 45.12 %
    return ESP_OK;
}


// ---- AhtSensor --------------------------------------------------------------

esp_err_t AhtSensor::init()
{
    ESP_LOGI(TAG, "AhtSensor::init (mock)");
    return ESP_OK;
}

esp_err_t AhtSensor::read(AhtReading &out)
{
    if (getenv("MOCK_AHT_FAIL")) return ESP_FAIL;
    out.temp_c_x100 = 2250;   // 22.50 °C  (AHT wins priority over SCD)
    out.rh_x100     = 4480;   // 44.80 %
    return ESP_OK;
}


// ---- Pms5003 ----------------------------------------------------------------

esp_err_t Pms5003::init()
{
    ESP_LOGI(TAG, "Pms5003::init (mock)");
    return ESP_OK;
}

esp_err_t Pms5003::read(PmsReading &out, TickType_t)
{
    out.pm1       = 5;
    out.pm25      = 8;
    out.pm10      = 12;
    out.hcho      = 3;
    out.have_hcho = true;
    out.counts[0] = 1000;
    out.counts[1] = 500;
    out.counts[2] = 200;
    out.counts[3] = 50;
    out.counts[4] = 10;
    out.counts[5] = 2;
    return ESP_OK;
}
