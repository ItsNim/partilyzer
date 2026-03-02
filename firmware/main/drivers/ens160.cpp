#include "ens160.hpp"

extern "C" {
#include "esp_log.h"
#include "esp_check.h"
#include "driver/i2c.h"
}

static const char *TAG = "ENS160";

// ---- Register map ----
static constexpr uint8_t REG_PART_ID       = 0x00;
static constexpr uint8_t REG_OPMODE        = 0x10;
static constexpr uint8_t REG_TEMP_IN       = 0x13;
static constexpr uint8_t REG_RH_IN         = 0x15;
static constexpr uint8_t REG_DEVICE_STATUS = 0x20;
static constexpr uint8_t REG_DATA_AQI      = 0x21;
static constexpr uint8_t REG_DATA_TVOC     = 0x22;
static constexpr uint8_t REG_DATA_ECO2     = 0x24;

static constexpr uint8_t OPMODE_RESET    = 0xF0;
static constexpr uint8_t OPMODE_IDLE     = 0x01;
static constexpr uint8_t OPMODE_STANDARD = 0x02;

static constexpr uint8_t STATUS_NEWDAT        = (1 << 1);
static constexpr uint8_t STATUS_VALIDITY_MASK = (0x3 << 2);

// ---- Low-level I2C ----
esp_err_t Ens160::write_u8(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = {reg, val};
    return i2c_master_write_to_device(bus_.port(), addr_, buf, sizeof(buf), pdMS_TO_TICKS(100));
}

esp_err_t Ens160::read_reg(uint8_t reg, uint8_t *data, size_t len)
{
    return i2c_master_write_read_device(bus_.port(), addr_, &reg, 1, data, len, pdMS_TO_TICKS(100));
}

// ---- Init ----
esp_err_t Ens160::init()
{
    uint8_t id[2] = {};
    ESP_RETURN_ON_ERROR(read_reg(REG_PART_ID, id, 2), TAG, "read PART_ID");
    if (id[0] != 0x60 || id[1] != 0x01)
        ESP_LOGW(TAG, "Unexpected PART_ID: 0x%02X 0x%02X", id[0], id[1]);

    ESP_RETURN_ON_ERROR(write_u8(REG_OPMODE, OPMODE_RESET),    TAG, "reset");
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_RETURN_ON_ERROR(write_u8(REG_OPMODE, OPMODE_IDLE),     TAG, "idle");
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_RETURN_ON_ERROR(write_u8(REG_OPMODE, OPMODE_STANDARD), TAG, "standard");
    vTaskDelay(pdMS_TO_TICKS(10));
    return ESP_OK;
}

// ---- Compensation ----
esp_err_t Ens160::set_compensation(float temp_c, float rh_percent)
{
    uint16_t t  = static_cast<uint16_t>((temp_c + 273.15f) * 64.0f + 0.5f);
    uint16_t rh = static_cast<uint16_t>(rh_percent * 512.0f + 0.5f);
    uint8_t  tbuf[3] = { REG_TEMP_IN, static_cast<uint8_t>(t  & 0xFF), static_cast<uint8_t>(t  >> 8) };
    uint8_t  rbuf[3] = { REG_RH_IN,   static_cast<uint8_t>(rh & 0xFF), static_cast<uint8_t>(rh >> 8) };
    ESP_RETURN_ON_ERROR(i2c_master_write_to_device(bus_.port(), addr_, tbuf, 3, pdMS_TO_TICKS(100)), TAG, "comp temp");
    ESP_RETURN_ON_ERROR(i2c_master_write_to_device(bus_.port(), addr_, rbuf, 3, pdMS_TO_TICKS(100)), TAG, "comp rh");
    return ESP_OK;
}

// ---- Wait for new data ----
esp_err_t Ens160::wait_data_ready(uint32_t timeout_ms, uint8_t *status_out)
{
    TickType_t t0 = xTaskGetTickCount();
    do {
        uint8_t st = 0;
        if (read_reg(REG_DEVICE_STATUS, &st, 1) == ESP_OK && (st & STATUS_NEWDAT)) {
            if (status_out) *status_out = st;
            return ESP_OK;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    } while ((xTaskGetTickCount() - t0) < pdMS_TO_TICKS(timeout_ms));
    return ESP_ERR_TIMEOUT;
}

// ---- Read measurement ----
esp_err_t Ens160::read(Ens160Reading &out)
{
    uint8_t status = 0;
    ESP_RETURN_ON_ERROR(wait_data_ready(1000, &status), TAG, "wait NEWDAT");
    out.validity = (status & STATUS_VALIDITY_MASK) >> 2;

    uint8_t aqi = 0;
    ESP_RETURN_ON_ERROR(read_reg(REG_DATA_AQI, &aqi, 1), TAG, "read AQI");
    out.aqi = aqi & 0x07;

    uint8_t buf[2] = {};
    ESP_RETURN_ON_ERROR(read_reg(REG_DATA_TVOC, buf, 2), TAG, "read TVOC");
    out.tvoc_ppb = static_cast<uint16_t>((buf[1] << 8) | buf[0]);

    ESP_RETURN_ON_ERROR(read_reg(REG_DATA_ECO2, buf, 2), TAG, "read eCO2");
    out.eco2_ppm = static_cast<uint16_t>((buf[1] << 8) | buf[0]);

    ESP_LOGI(TAG, "AQI=%u  TVOC=%u ppb  eCO2=%u ppm  (%s)",
             out.aqi, out.tvoc_ppb, out.eco2_ppm, validity_str(out.validity));
    return ESP_OK;
}

const char *Ens160::validity_str(uint8_t v)
{
    static const char *s[] = {"normal", "warm-up", "initial", "invalid"};
    return s[v & 3];
}

