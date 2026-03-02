#include "aht_sensor.hpp"

extern "C" {
#include <stdlib.h>
#include "esp_log.h"
#include "driver/i2c.h"
}

static const char *TAG = "AHTx0";

static constexpr uint8_t CMD_SOFT_RESET = 0xBA;
static constexpr uint8_t CMD_INIT_CAL   = 0xBE;
static constexpr uint8_t CMD_TRIGGER    = 0xAC;
static constexpr uint8_t STATUS_BUSY    = 0x80;
static constexpr uint8_t STATUS_CAL     = 0x08;

// ---- Low-level helpers ----
esp_err_t AhtSensor::write_cmd3(uint8_t cmd, uint8_t p1, uint8_t p2)
{
    uint8_t buf[3] = {cmd, p1, p2};
    return i2c_master_write_to_device(bus_.port(), addr_, buf, sizeof(buf), pdMS_TO_TICKS(50));
}

esp_err_t AhtSensor::read_bytes(uint8_t *buf, size_t len)
{
    return i2c_master_read_from_device(bus_.port(), addr_, buf, len, pdMS_TO_TICKS(50));
}

// ---- Init ----
esp_err_t AhtSensor::init()
{
    ESP_LOGI(TAG, "Soft reset @ I2C%u addr 0x%02X", static_cast<unsigned>(bus_.port()), addr_);

    // Soft reset (single byte command)
    uint8_t reset_cmd = CMD_SOFT_RESET;
    // Soft reset is best-effort: device may NACK on first power-up, so log but continue.
    if (i2c_master_write_to_device(bus_.port(), addr_, &reset_cmd, 1, pdMS_TO_TICKS(50)) != ESP_OK)
        ESP_LOGW(TAG, "Soft reset NACK (expected on first power-up)");
    vTaskDelay(pdMS_TO_TICKS(20));

    esp_err_t err = write_cmd3(CMD_INIT_CAL, 0x08, 0x00);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Calibrate write failed: %s", esp_err_to_name(err));
        return err;
    }
    vTaskDelay(pdMS_TO_TICKS(10));

    uint8_t st = 0;
    if (read_bytes(&st, 1) == ESP_OK) {
        ESP_LOGI(TAG, "Status=0x%02X (%s)", st,
                 (st & STATUS_CAL) ? "calibrated" : "not-calibrated-yet");
    }
    return ESP_OK;
}

// ---- Read T/RH ----
esp_err_t AhtSensor::read(AhtReading &out)
{
    esp_err_t err = write_cmd3(CMD_TRIGGER, 0x33, 0x00);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Trigger failed: %s", esp_err_to_name(err));
        return err;
    }

    // Poll up to 200 ms until not busy
    uint8_t buf[6] = {};
    bool    ready  = false;
    for (int i = 0; i < 10; ++i) {
        vTaskDelay(pdMS_TO_TICKS(20));
        err = read_bytes(buf, sizeof(buf));
        if (err == ESP_OK && !(buf[0] & STATUS_BUSY)) { ready = true; break; }
    }
    if (!ready) {
        ESP_LOGW(TAG, "Still busy or read failed (%s)", esp_err_to_name(err));
        return (err != ESP_OK) ? err : ESP_ERR_TIMEOUT;
    }

    uint32_t raw_rh = (static_cast<uint32_t>(buf[1]) << 12)
                    | (static_cast<uint32_t>(buf[2]) << 4)
                    | (buf[3] >> 4);
    uint32_t raw_t  = (static_cast<uint32_t>(buf[3] & 0x0F) << 16)
                    | (static_cast<uint32_t>(buf[4]) << 8)
                    | buf[5];

    int rh = static_cast<int>((raw_rh * 10000ULL) / 1048576ULL);
    int tC = static_cast<int>(((static_cast<int64_t>(raw_t) * 20000ULL) / 1048576ULL) - 5000);

    if (rh < 0)     { ESP_LOGW(TAG, "RH underflow clamped"); rh = 0; }
    if (rh > 10000) { ESP_LOGW(TAG, "RH overflow clamped");  rh = 10000; }

    out.temp_c_x100 = tC;
    out.rh_x100     = rh;

    ESP_LOGI(TAG, "T=%d.%02d °C  RH=%d.%02d %%",
             tC / 100, abs(tC) % 100, rh / 100, rh % 100);
    return ESP_OK;
}

