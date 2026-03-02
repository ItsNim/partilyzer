#include "pms5003_helper.h"
#include "esp_log.h"
#include <string.h>
#include <math.h>

#include "esp_check.h"

static const char *TAG_PMS = "PMS5003";
static bool s_uart_inited = false;

// ---------- AQI helpers ----------
static inline int aqi_linear(float C, float Clow, float Chigh, int Ilow, int Ihigh) {
    if (C < Clow) C = Clow;
    if (C > Chigh) C = Chigh;
    float I = ((float)(Ihigh - Ilow) / (Chigh - Clow)) * (C - Clow) + Ilow;
    int Ir = (int)lroundf(I);
    if (Ir < 0) Ir = 0;
    else if (Ir > 500) Ir = 500;
    return Ir;
}

// US EPA 24h breakpoints (µg/m³) — instantaneous reading used here (no NowCast)
int aqi_us_from_pm25(float c) {
    if (c <= 12.0f)   return aqi_linear(c,  0.0f, 12.0f,   0,  50);
    if (c <= 35.4f)   return aqi_linear(c, 12.1f, 35.4f,  51, 100);
    if (c <= 55.4f)   return aqi_linear(c, 35.5f, 55.4f, 101, 150);
    if (c <= 150.4f)  return aqi_linear(c, 55.5f,150.4f, 151, 200);
    if (c <= 250.4f)  return aqi_linear(c,150.5f,250.4f, 201, 300);
    if (c <= 350.4f)  return aqi_linear(c,250.5f,350.4f, 301, 400);
    if (c <= 500.4f)  return aqi_linear(c,350.5f,500.4f, 401, 500);
    return 500;
}

int aqi_us_from_pm10(float c) {
    if (c <=  54.0f)  return aqi_linear(c,   0.0f,  54.0f,  0,  50);
    if (c <= 154.0f)  return aqi_linear(c,  55.0f, 154.0f, 51, 100);
    if (c <= 254.0f)  return aqi_linear(c, 155.0f, 254.0f,101, 150);
    if (c <= 354.0f)  return aqi_linear(c, 255.0f, 354.0f,151, 200);
    if (c <= 424.0f)  return aqi_linear(c, 355.0f, 424.0f,201, 300);
    if (c <= 504.0f)  return aqi_linear(c, 425.0f, 504.0f,301, 400);
    if (c <= 604.0f)  return aqi_linear(c, 505.0f, 604.0f,401, 500);
    return 500;
}

const char* aqi_us_category(int aqi) {
    if      (aqi <=  50) return "Good";
    else if (aqi <= 100) return "Moderate";
    else if (aqi <= 150) return "Unhealthy for SG";
    else if (aqi <= 200) return "Unhealthy";
    else if (aqi <= 300) return "Very Unhealthy";
    else                 return "Hazardous";
}

// ---------- UART init ----------
esp_err_t pms5003_init(void)
{
    if (s_uart_inited) return ESP_OK;

    const uart_config_t cfg = {
        .baud_rate  = PMS5003_BAUD,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT
    };
    ESP_RETURN_ON_ERROR(uart_driver_install(PMS5003_UART_NUM, 256, 0, 0, NULL, 0),
                        TAG_PMS, "driver_install");
    ESP_RETURN_ON_ERROR(uart_param_config(PMS5003_UART_NUM, &cfg),
                        TAG_PMS, "param_config");
    ESP_RETURN_ON_ERROR(uart_set_pin(PMS5003_UART_NUM,
                                     PMS5003_UART_TX_GPIO,
                                     PMS5003_UART_RX_GPIO,
                                     UART_PIN_NO_CHANGE,
                                     UART_PIN_NO_CHANGE),
                        TAG_PMS, "set_pin");
    uart_flush_input(PMS5003_UART_NUM);
    s_uart_inited = true;
    ESP_LOGI(TAG_PMS, "UART%u @ %d, TX=GPIO%d RX=GPIO%d",
             (unsigned)PMS5003_UART_NUM, PMS5003_BAUD,
             PMS5003_UART_TX_GPIO, PMS5003_UART_RX_GPIO);
    return ESP_OK;
}

// ---------- frame reader (blocking, resyncs on checksum) ----------
static esp_err_t read_frame(uint8_t frame[32], TickType_t timeout_ticks)
{
    TickType_t t0 = xTaskGetTickCount();
    uint8_t prev = 0, b = 0;

    for (;;) {
        // 1) Hunt header 0x42 0x4D
        while ((int32_t)(xTaskGetTickCount()-t0) < (int32_t)timeout_ticks) {
            int n = uart_read_bytes(PMS5003_UART_NUM, &b, 1, pdMS_TO_TICKS(50));
            if (n == 1) {
                if (prev == 0x42 && b == 0x4D) { frame[0]=0x42; frame[1]=0x4D; break; }
                prev = b;
            }
        }
        if ((int32_t)(xTaskGetTickCount()-t0) >= (int32_t)timeout_ticks) return ESP_ERR_TIMEOUT;

        // 2) Read remaining 30 bytes
        size_t off = 2;
        while (off < 32 && (int32_t)(xTaskGetTickCount()-t0) < (int32_t)timeout_ticks) {
            int n = uart_read_bytes(PMS5003_UART_NUM, frame+off, 32-off, pdMS_TO_TICKS(50));
            if (n > 0) off += (size_t)n;
        }
        if (off < 32) return ESP_ERR_TIMEOUT;

        // 3) Validate length and checksum; if bad, resync (continue)
        uint16_t len = be16(&frame[2]); // expect 28 for PMS5003/5003S, 36 for 5003ST
        if (len != 28 && len != 36) continue;

        uint32_t sum = 0; for (int i=0;i<30;i++) sum += frame[i];
        uint16_t expect = be16(&frame[30]);
        if ((uint16_t)sum == expect) return ESP_OK;

        // checksum miss → keep scanning
    }
}

// ---------- public readers ----------

// =========================================================================
//  Reads PM, HCHO, and raw particle counts
// =========================================================================
esp_err_t pms5003_read_pm_hcho_with_counts(
    int *pm1, int *pm25, int *pm10,
    uint16_t *hcho_ugm3, bool *have_hcho,
    uint16_t counts[6], // Array to be filled with particle counts
    TickType_t wait_ticks)
{
    if (!s_uart_inited) {
        esp_err_t e = pms5003_init();
        if (e != ESP_OK) return e;
    }
    // Initialize output parameters to safe values
    if (pm1) *pm1 = 0;
    if (pm25) *pm25 = 0;
    if (pm10) *pm10 = 0;
    if (hcho_ugm3) *hcho_ugm3 = 0;
    if (have_hcho) *have_hcho = false;
    if (counts) {
        for(int i=0; i<6; i++) counts[i] = 0;
    }

    // Read the raw data frame from the sensor
    uint8_t buf[32];
    ESP_RETURN_ON_ERROR(read_frame(buf, wait_ticks), TAG_PMS, "read_frame failed");

    uint16_t payload_len = be16(&buf[2]); // 28 (5003/5003S) or 36 (5003ST)

    // --- Parse PM values (atmospheric) ---
    uint16_t pm1_atm  = be16(&buf[10]);
    uint16_t pm25_atm = be16(&buf[12]);
    uint16_t pm10_atm = be16(&buf[14]);

    if (pm1)  *pm1  = (int)pm1_atm;
    if (pm25) *pm25 = (int)pm25_atm;
    if (pm10) *pm10 = (int)pm10_atm;

    // --- Parse raw particle counts ---
    uint16_t n0p3  = be16(&buf[16]);  // ≥0.3 µm / 0.1 L
    uint16_t n0p5  = be16(&buf[18]);  // ≥0.5
    uint16_t n1p0  = be16(&buf[20]);  // ≥1.0
    uint16_t n2p5  = be16(&buf[22]);  // ≥2.5
    uint16_t n5p0  = be16(&buf[24]);  // ≥5.0
    uint16_t n10p0 = be16(&buf[26]);  // ≥10

    // Populate the output array if it's not NULL
    if (counts) {
        counts[0] = n0p3;
        counts[1] = n0p5;
        counts[2] = n1p0;
        counts[3] = n2p5;
        counts[4] = n5p0;
        counts[5] = n10p0;
    }

    // --- Parse HCHO value ---
    uint16_t hcho = be16(&buf[28]);
    if (hcho_ugm3) *hcho_ugm3 = hcho;
    
    // FIX: A reading of 0 is valid. The presence of the sensor is determined by payload length.
    if (have_hcho && (payload_len == 28 || payload_len == 36)) {
        *have_hcho = true;
    }

    // --- Log all parsed data for debugging ---
    ESP_LOGI(TAG_PMS, "PM (atm) 1.0=%u 2.5=%u 10=%u ug/m3", pm1_atm, pm25_atm, pm10_atm);
    ESP_LOGI(TAG_PMS, "Cnts/0.1L: >0.3=%u, >0.5=%u, >1.0=%u, >2.5=%u, >5.0=%u, >10=%u",
             n0p3, n0p5, n1p0, n2p5, n5p0, n10p0);
    if (have_hcho && *have_hcho) {
        ESP_LOGI(TAG_PMS, "HCHO=%u ug/m3", hcho);
    } else {
        ESP_LOGI(TAG_PMS, "HCHO sensor not detected on this model.");
    }

    return ESP_OK;
}

