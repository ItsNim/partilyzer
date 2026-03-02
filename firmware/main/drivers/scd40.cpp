#include "scd40.hpp"

extern "C" {
#include "esp_log.h"
#include "esp_check.h"
#include "driver/i2c.h"
}

static const char *TAG = "SCD40";

// ---- SCD4x commands ----
static constexpr uint16_t CMD_START_PERIODIC  = 0x21B1;
static constexpr uint16_t CMD_STOP_PERIODIC   = 0x3F86;
static constexpr uint16_t CMD_READ_MEAS       = 0xEC05;
static constexpr uint16_t CMD_GET_DATA_READY  = 0xE4B8;
static constexpr uint16_t CMD_REINIT          = 0x3646;
static constexpr uint16_t CMD_WAKE_UP         = 0x36F6;
static constexpr uint16_t CMD_SET_ALTITUDE    = 0x2427;

// ---- Sensirion CRC-8 (poly 0x31, init 0xFF) ----
uint8_t Scd40::crc8(const uint8_t *data)
{
    uint8_t crc = 0xFF;
    for (int i = 0; i < 2; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b)
            crc = (crc & 0x80) ? static_cast<uint8_t>((crc << 1) ^ 0x31)
                               : static_cast<uint8_t>(crc << 1);
    }
    return crc;
}

// ---- Low-level I2C ----
esp_err_t Scd40::cmd(uint16_t c)
{
    uint8_t buf[2] = { static_cast<uint8_t>(c >> 8), static_cast<uint8_t>(c & 0xFF) };
    return i2c_master_write_to_device(bus_.port(), addr_, buf, sizeof(buf), pdMS_TO_TICKS(50));
}

esp_err_t Scd40::cmd_read(uint16_t c, uint8_t *rx, size_t len, TickType_t to)
{
    uint8_t tx[2] = { static_cast<uint8_t>(c >> 8), static_cast<uint8_t>(c & 0xFF) };
    return i2c_master_write_read_device(bus_.port(), addr_, tx, sizeof(tx), rx, len, to);
}

// ---- Internal helpers ----
esp_err_t Scd40::wake()
{
    // Best-effort; device NACKs during sleep, so ignore errors.
    cmd(CMD_WAKE_UP);
    vTaskDelay(pdMS_TO_TICKS(2));
    return ESP_OK;
}

esp_err_t Scd40::stop()  { return cmd(CMD_STOP_PERIODIC); }
esp_err_t Scd40::start() { return cmd(CMD_START_PERIODIC); }

esp_err_t Scd40::reinit()
{
    ESP_RETURN_ON_ERROR(cmd(CMD_REINIT), TAG, "reinit");
    vTaskDelay(pdMS_TO_TICKS(20));
    return ESP_OK;
}

esp_err_t Scd40::set_altitude(uint16_t m)
{
    uint8_t buf[5];
    buf[0] = static_cast<uint8_t>(CMD_SET_ALTITUDE >> 8);
    buf[1] = static_cast<uint8_t>(CMD_SET_ALTITUDE & 0xFF);
    buf[2] = static_cast<uint8_t>(m >> 8);
    buf[3] = static_cast<uint8_t>(m & 0xFF);
    buf[4] = crc8(&buf[2]);
    return i2c_master_write_to_device(bus_.port(), addr_, buf, sizeof(buf), pdMS_TO_TICKS(50));
}

esp_err_t Scd40::data_ready(bool *ready)
{
    if (ready) *ready = false;
    uint8_t rx[3] = {};
    ESP_RETURN_ON_ERROR(cmd_read(CMD_GET_DATA_READY, rx, sizeof(rx), pdMS_TO_TICKS(50)),
                        TAG, "data_ready");
    if (crc8(rx) != rx[2]) {
        ESP_LOGE(TAG, "data_ready CRC error");
        return ESP_ERR_INVALID_RESPONSE;
    }
    uint16_t flags = static_cast<uint16_t>((rx[0] << 8) | rx[1]);
    if (ready) *ready = (flags != 0);
    return ESP_OK;
}

esp_err_t Scd40::wait_ready(uint32_t timeout_ms)
{
    TickType_t t0 = xTaskGetTickCount();
    for (;;) {
        bool rdy = false;
        if (data_ready(&rdy) == ESP_OK && rdy) return ESP_OK;
        if ((xTaskGetTickCount() - t0) > pdMS_TO_TICKS(timeout_ms)) return ESP_ERR_TIMEOUT;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

// ---- Public API ----
esp_err_t Scd40::init(uint16_t altitude_m)
{
    vTaskDelay(pdMS_TO_TICKS(50));
    wake();
    (void)stop();
    vTaskDelay(pdMS_TO_TICKS(500));
    ESP_RETURN_ON_ERROR(reinit(), TAG, "reinit");
    vTaskDelay(pdMS_TO_TICKS(20));

    ESP_LOGI(TAG, "Setting altitude %u m", altitude_m);
    ESP_RETURN_ON_ERROR(set_altitude(altitude_m), TAG, "set_altitude");
    vTaskDelay(pdMS_TO_TICKS(5));

    ESP_RETURN_ON_ERROR(start(), TAG, "start");
    return ESP_OK;
}

esp_err_t Scd40::decode_measurement(const uint8_t raw[9], Scd40Reading &out)
{
    if (crc8(&raw[0]) != raw[2] || crc8(&raw[3]) != raw[5] || crc8(&raw[6]) != raw[8])
        return ESP_ERR_INVALID_RESPONSE;

    uint16_t co2_raw = static_cast<uint16_t>((raw[0] << 8) | raw[1]);
    uint16_t t_raw   = static_cast<uint16_t>((raw[3] << 8) | raw[4]);
    uint16_t rh_raw  = static_cast<uint16_t>((raw[6] << 8) | raw[7]);

    out.co2_ppm     = static_cast<int>(co2_raw);
    out.temp_c_x100 = static_cast<int>((17500LL * t_raw)  / 65535) - 4500;
    out.rh_x100     = static_cast<int>((10000LL * rh_raw) / 65535);
    return ESP_OK;
}

esp_err_t Scd40::read(Scd40Reading &out)
{
    ESP_RETURN_ON_ERROR(wait_ready(6000), TAG, "wait_ready");

    uint8_t rx[9] = {};
    ESP_RETURN_ON_ERROR(cmd_read(CMD_READ_MEAS, rx, sizeof(rx), pdMS_TO_TICKS(50)),
                        TAG, "read_meas");

    if (decode_measurement(rx, out) != ESP_OK) {
        ESP_LOGE(TAG, "CRC error in measurement frame");
        return ESP_ERR_INVALID_RESPONSE;
    }

    ESP_LOGI(TAG, "CO2=%d ppm  T=%.2f °C  RH=%.2f %%",
             out.co2_ppm, out.temp_c_x100 / 100.0f, out.rh_x100 / 100.0f);
    return ESP_OK;
}

