#include "pms5003.hpp"

extern "C" {
#include <string.h>
#include "esp_log.h"
#include "esp_check.h"
#include "driver/uart.h"
}

static const char *TAG = "PMS5003";

// =================== Init ===================
esp_err_t Pms5003::init()
{
    if (inited_) return ESP_OK;

    uart_config_t cfg{};
    cfg.baud_rate  = PMS5003_BAUD;
    cfg.data_bits  = UART_DATA_8_BITS;
    cfg.parity     = UART_PARITY_DISABLE;
    cfg.stop_bits  = UART_STOP_BITS_1;
    cfg.flow_ctrl  = UART_HW_FLOWCTRL_DISABLE;
    cfg.source_clk = UART_SCLK_DEFAULT;
    ESP_RETURN_ON_ERROR(uart_driver_install(PMS5003_UART_NUM, 256, 0, 0, nullptr, 0),
                        TAG, "driver_install");
    ESP_RETURN_ON_ERROR(uart_param_config(PMS5003_UART_NUM, &cfg),
                        TAG, "param_config");
    ESP_RETURN_ON_ERROR(uart_set_pin(PMS5003_UART_NUM,
                                     PMS5003_UART_TX_GPIO,
                                     PMS5003_UART_RX_GPIO,
                                     UART_PIN_NO_CHANGE,
                                     UART_PIN_NO_CHANGE),
                        TAG, "set_pin");
    uart_flush_input(PMS5003_UART_NUM);
    inited_ = true;
    ESP_LOGI(TAG, "UART%u @ %d baud, TX=GPIO%d RX=GPIO%d",
             static_cast<unsigned>(PMS5003_UART_NUM), PMS5003_BAUD,
             PMS5003_UART_TX_GPIO, PMS5003_UART_RX_GPIO);
    return ESP_OK;
}

// =================== Frame reader ===================
esp_err_t Pms5003::read_frame(uint8_t frame[32], TickType_t timeout_ticks)
{
    TickType_t t0   = xTaskGetTickCount();
    uint8_t    prev = 0, b = 0;

    for (;;) {
        // Hunt for header bytes 0x42 0x4D
        while (static_cast<int32_t>(xTaskGetTickCount() - t0) < static_cast<int32_t>(timeout_ticks)) {
            int n = uart_read_bytes(PMS5003_UART_NUM, &b, 1, pdMS_TO_TICKS(50));
            if (n == 1) {
                if (prev == 0x42 && b == 0x4D) { frame[0] = 0x42; frame[1] = 0x4D; break; }
                prev = b;
            }
        }
        if (static_cast<int32_t>(xTaskGetTickCount() - t0) >= static_cast<int32_t>(timeout_ticks))
            return ESP_ERR_TIMEOUT;

        // Read remaining 30 bytes
        size_t off = 2;
        while (off < 32 && static_cast<int32_t>(xTaskGetTickCount() - t0) < static_cast<int32_t>(timeout_ticks)) {
            int n = uart_read_bytes(PMS5003_UART_NUM, frame + off,
                                    static_cast<uint32_t>(32 - off), pdMS_TO_TICKS(50));
            if (n > 0) off += static_cast<size_t>(n);
        }
        if (off < 32) return ESP_ERR_TIMEOUT;

        // Validate length field and checksum; resync on failure
        uint16_t len = be16(&frame[2]);
        if (len != 28 && len != 36) continue;

        uint32_t sum = 0;
        for (int i = 0; i < 30; ++i) sum += frame[i];
        if (static_cast<uint16_t>(sum) == be16(&frame[30])) return ESP_OK;
        // checksum mismatch — keep scanning
    }
}

// =================== Public read ===================
esp_err_t Pms5003::read(PmsReading &out, TickType_t wait_ticks)
{
    if (!inited_) {
        esp_err_t e = init();
        if (e != ESP_OK) return e;
    }

    out = {};  // zero-init

    uint8_t buf[32];
    ESP_RETURN_ON_ERROR(read_frame(buf, wait_ticks), TAG, "read_frame");

    uint16_t payload_len = be16(&buf[2]);

    out.pm1  = static_cast<int>(be16(&buf[10]));
    out.pm25 = static_cast<int>(be16(&buf[12]));
    out.pm10 = static_cast<int>(be16(&buf[14]));

    out.counts[0] = be16(&buf[16]);  // ≥0.3 µm
    out.counts[1] = be16(&buf[18]);  // ≥0.5
    out.counts[2] = be16(&buf[20]);  // ≥1.0
    out.counts[3] = be16(&buf[22]);  // ≥2.5
    out.counts[4] = be16(&buf[24]);  // ≥5.0
    out.counts[5] = be16(&buf[26]);  // ≥10

    out.hcho      = be16(&buf[28]);
    out.have_hcho = (payload_len == 28 || payload_len == 36);

    ESP_LOGI(TAG, "PM (atm) 1.0=%d 2.5=%d 10=%d µg/m³", out.pm1, out.pm25, out.pm10);
    ESP_LOGI(TAG, "Counts/0.1L: >0.3=%u >0.5=%u >1=%u >2.5=%u >5=%u >10=%u",
             out.counts[0], out.counts[1], out.counts[2],
             out.counts[3], out.counts[4], out.counts[5]);
    if (out.have_hcho)
        ESP_LOGI(TAG, "HCHO=%u µg/m³", out.hcho);

    return ESP_OK;
}
