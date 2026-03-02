// main.c — ST7789 + Fontx, SPIFFS, ENS160, SCD40, PMS5003S, AHT + MQTT
// Now includes a location identifier and raw particle counts.
// Sensor loop is pinned to core 1; Wi-Fi stays happy on core 0.

#include <stdio.h>
#include <stdlib.h>
#include <inttypes.h>
#include <stdbool.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_err.h"
#include "esp_log.h"
#include "esp_spiffs.h"

#include "esp_wifi.h"
#include "mqtt_client.h"

#include "st7789.h"
#include "fontx.h"

#include "i2chelper.h"          // your ENS160 / SCD40 helpers
#include "pms5003_helper.h"     // PMS5003(S) + AQI helpers

#define TAG "APP"

// =================== Configuration ===================
#define SENSOR_READ_CADENCE_MS 5000

// --- ★★★ ACTION REQUIRED ★★★ ---
#define SENSOR_LOCATION "living_room"
// --- ★★★★★★★★★★★★★★★★★★★ ---

// MQTT Configuration
#define MQTT_BROKER_URL "mqtt://192.168.1.161"
#define MQTT_TOPIC_BASE "esp32/env_sensor" // The location will be appended to this

// ======== Forward decls (project-provided) ========
extern esp_err_t aht_init(void);
extern esp_err_t aht_read_trh_x100(int *t_c_x100, int *rh_x100);

extern esp_err_t pms5003_read_pm_hcho_with_counts(
    int *pm1, int *pm25, int *pm10,
    uint16_t *hcho_ugm3, bool *have_hcho,
    uint16_t counts[6],
    TickType_t wait_ticks
);

esp_err_t wifi_connect_start(const char *ssid_opt, const char *pass_opt, TickType_t wait_ticks);

// ================= Globals =================
static esp_mqtt_client_handle_t mqtt_client = NULL;

// Make display handles global so the loop task can use them
static TFT_t g_dev;
static FontxFile g_fx[2];

// ================= Helpers =================
static void set_wifi_tx_power_dbm(int dbm) {
    if (dbm < 8)  dbm = 8;
    if (dbm > 20) dbm = 20;
    int8_t quarter_dbm = (int8_t)(dbm * 4); // 0.25 dBm units
    esp_err_t err = esp_wifi_set_max_tx_power(quarter_dbm);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Wi-Fi TX power capped at %d dBm (%d quarter-dBm).", dbm, quarter_dbm);
    } else {
        ESP_LOGE(TAG, "Failed to set TX power: %s", esp_err_to_name(err));
    }
}

static void init_spiffs(void) {
    esp_vfs_spiffs_conf_t conf = {
        .base_path = "/spiffs",
        .partition_label = "storage1",
        .max_files = 8,
        .format_if_mount_failed = true
    };
    ESP_ERROR_CHECK(esp_vfs_spiffs_register(&conf));
}

static void draw_line(TFT_t *dev, FontxFile *fx, int x, int baseline_y,
                      const char *s, uint16_t fg, uint16_t bg)
{
    (void)bg; // we draw over existing; enable clear if you want clears
    lcdDrawString(dev, fx, x, baseline_y, (uint8_t*)s, fg);
}

// ================= MQTT =================
static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data) {
    ESP_LOGD(TAG, "Event from base=%s, id=%" PRIi32, base, event_id);
    esp_mqtt_event_handle_t event = event_data;
    switch ((esp_mqtt_event_id_t)event_id) {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "MQTT_EVENT_CONNECTED");
        break;
    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, "MQTT_EVENT_DISCONNECTED");
        break;
    case MQTT_EVENT_PUBLISHED:
        ESP_LOGI(TAG, "MQTT_EVENT_PUBLISHED, msg_id=%d", event->msg_id);
        break;
    case MQTT_EVENT_ERROR:
        ESP_LOGE(TAG, "MQTT_EVENT_ERROR");
        if (event->error_handle->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT) {
            ESP_LOGE(TAG, "esp-tls last err: 0x%x", event->error_handle->esp_tls_last_esp_err);
            ESP_LOGE(TAG, "transport sock errno: 0x%x", event->error_handle->esp_transport_sock_errno);
        } else if (event->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED) {
            ESP_LOGE(TAG, "Conn refused: 0x%x", event->error_handle->connect_return_code);
        } else {
            ESP_LOGW(TAG, "Unknown MQTT err type: 0x%x", event->error_handle->error_type);
        }
        break;
    default:
        ESP_LOGI(TAG, "Other MQTT event id:%d", event->event_id);
        break;
    }
}

static void mqtt_app_start(void) {
    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = MQTT_BROKER_URL,
    };
    mqtt_client = esp_mqtt_client_init(&mqtt_cfg);
    esp_mqtt_client_register_event(mqtt_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    esp_mqtt_client_start(mqtt_client);
}

// ============== Sensor loop task (CORE 1) ==============
static void sensor_task(void *arg)
{
    (void)arg;

    // --- Loop Variables ---
    static const char *validity_strs[4] = {"normal","warm-up","initial","invalid"};
    int ambient_T_x100  = INT32_MIN;
    int ambient_RH_x100 = INT32_MIN;
    char ambient_src[8] = "---";

    // Prepare the full MQTT topic string
    char mqtt_publish_topic[128];
    snprintf(mqtt_publish_topic, sizeof(mqtt_publish_topic), "%s/%s", MQTT_TOPIC_BASE, SENSOR_LOCATION);
    ESP_LOGI(TAG, "This sensor is '%s'. Publishing to: %s", SENSOR_LOCATION, mqtt_publish_topic);

    vTaskDelay(pdMS_TO_TICKS(1000));

    // Main cadence
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xFrequency = pdMS_TO_TICKS(SENSOR_READ_CADENCE_MS);

    while (1) {
        vTaskDelayUntil(&xLastWakeTime, xFrequency);

        // ==========================================================
        //  STEP 1: Read data from all sensors
        // ==========================================================
        int t_aht_x100 = 0, rh_aht_x100 = 0;
        esp_err_t aht_status = aht_read_trh_x100(&t_aht_x100, &rh_aht_x100);

        int ens_vals[ENS160_VALS_COUNT] = {0};
        esp_err_t ens_status = ens160_read_values(ens_vals);

        int scd_vals[SCD40_VALS_COUNT] = {0};
        esp_err_t scd_status = scd40_read_values(scd_vals);

        int pm1 = 0, pm25 = 0, pm10 = 0;
        uint16_t hcho_ugm3 = 0;
        bool have_hcho = false;

        uint16_t pms_counts[6] = {0};
        esp_err_t pms_status = pms5003_read_pm_hcho_with_counts(
            &pm1, &pm25, &pm10, &hcho_ugm3, &have_hcho, pms_counts, pdMS_TO_TICKS(3000));

        // ==========================================================
        //  STEP 2: Process data
        // ==========================================================
        if (aht_status == ESP_OK) {
            ambient_T_x100  = t_aht_x100;
            ambient_RH_x100 = rh_aht_x100;
            snprintf(ambient_src, sizeof(ambient_src), "AHT");
        } else if (scd_status == ESP_OK) {
            ambient_T_x100  = scd_vals[SCD40_VAL_TEMP_C_X100];
            ambient_RH_x100 = scd_vals[SCD40_VAL_RH_X100];
            snprintf(ambient_src, sizeof(ambient_src), "SCD");
        } else {
            ambient_T_x100 = INT32_MIN;
            ambient_RH_x100 = INT32_MIN;
            snprintf(ambient_src, sizeof(ambient_src), "---");
        }

        if (ambient_T_x100 != INT32_MIN) {
            if (ambient_RH_x100 < 0)     ambient_RH_x100 = 0;
            if (ambient_RH_x100 > 10000) ambient_RH_x100 = 10000;
        }

        // ==========================================================
        //  STEP 3: Publish via MQTT
        // ==========================================================
        if (mqtt_client) {
            char json_payload[700]; // buffer for new data
            int aqi_pms = -1;
            if (pms_status == ESP_OK) {
                int aqi25 = aqi_us_from_pm25((float)pm25);
                int aqi10 = aqi_us_from_pm10((float)pm10);
                aqi_pms = (aqi25 > aqi10) ? aqi25 : aqi10;
            }

            snprintf(json_payload, sizeof(json_payload),
                "{\"aqi_ens\":%d,\"tvoc\":%d,\"eco2\":%d,\"co2_scd\":%d,"
                "\"temp\":%.2f,\"rh\":%.2f,\"temp_src\":\"%s\","
                "\"pm1\":%d,\"pm25\":%d,\"pm10\":%d,\"aqi_pms\":%d,\"hcho\":%d,"
                "\"cnt_03um\":%u,\"cnt_05um\":%u,\"cnt_10um\":%u,"
                "\"cnt_25um\":%u,\"cnt_50um\":%u,\"cnt_100um\":%u}",
                ens_status == ESP_OK ? ens_vals[ENS160_VAL_AQI] : -1,
                ens_status == ESP_OK ? ens_vals[ENS160_VAL_TVOC_PPB] : -1,
                ens_status == ESP_OK ? ens_vals[ENS160_VAL_ECO2_PPM] : -1,
                scd_status == ESP_OK ? scd_vals[SCD40_VAL_CO2_PPM] : -1,
                ambient_T_x100 / 100.0,
                ambient_RH_x100 / 100.0,
                ambient_src,
                pms_status == ESP_OK ? pm1 : -1,
                pms_status == ESP_OK ? pm25 : -1,
                pms_status == ESP_OK ? pm10 : -1,
                aqi_pms,
                (pms_status == ESP_OK && have_hcho) ? hcho_ugm3 : -1,
                pms_status == ESP_OK ? pms_counts[0] : 0,
                pms_status == ESP_OK ? pms_counts[1] : 0,
                pms_status == ESP_OK ? pms_counts[2] : 0,
                pms_status == ESP_OK ? pms_counts[3] : 0,
                pms_status == ESP_OK ? pms_counts[4] : 0,
                pms_status == ESP_OK ? pms_counts[5] : 0
            );
            esp_mqtt_client_publish(mqtt_client, mqtt_publish_topic, json_payload, 0, 1, 0);
        }

        // ==========================================================
        //  STEP 4: Update the display (optional; still commented init)
        // ==========================================================
        char buf[64];

        if (ens_status == ESP_OK) {
            snprintf(buf, sizeof(buf), "AQI: %d        ", ens_vals[ENS160_VAL_AQI]);
            draw_line(&g_dev, g_fx, 0, 16, buf, WHITE, BLACK);
            snprintf(buf, sizeof(buf), "TVOC: %d ppb     ", ens_vals[ENS160_VAL_TVOC_PPB]);
            draw_line(&g_dev, g_fx, 0, 32, buf, WHITE, BLACK);
            snprintf(buf, sizeof(buf), "eCO2: %d ppm     ", ens_vals[ENS160_VAL_ECO2_PPM]);
            draw_line(&g_dev, g_fx, 0, 48, buf, WHITE, BLACK);
            snprintf(buf, sizeof(buf), "Status: %s     ", validity_strs[ens_vals[ENS160_VAL_VALIDITY] & 3]);
            draw_line(&g_dev, g_fx, 0, 64, buf, WHITE, BLACK);
        } else {
            draw_line(&g_dev, g_fx, 0, 16, "ENS160 read err     ", WHITE, BLACK);
        }

        if (scd_status == ESP_OK) {
            snprintf(buf, sizeof(buf), "CO2: %d ppm      ", scd_vals[SCD40_VAL_CO2_PPM]);
            draw_line(&g_dev, g_fx, 0, 96, buf, WHITE, BLACK);
        } else {
            draw_line(&g_dev, g_fx, 0, 96, "SCD40 read err      ", WHITE, BLACK);
        }

        if (ambient_T_x100 != INT32_MIN) {
            snprintf(buf, sizeof(buf), "T: %d.%02d C (%s)  ", ambient_T_x100/100, abs(ambient_T_x100)%100, ambient_src);
            draw_line(&g_dev, g_fx, 0, 112, buf, WHITE, BLACK);
            snprintf(buf, sizeof(buf), "RH: %d.%02d %%       ", ambient_RH_x100/100, ambient_RH_x100%100);
            draw_line(&g_dev, g_fx, 0, 128, buf, WHITE, BLACK);
        } else {
            draw_line(&g_dev, g_fx, 0, 112, "T/RH: Read Error  ", WHITE, BLACK);
        }

        if (pms_status == ESP_OK) {
            snprintf(buf, sizeof(buf), "PM1: %d ug/m3      ",  pm1);
            draw_line(&g_dev, g_fx, 0, 160, buf, WHITE, BLACK);
            snprintf(buf, sizeof(buf), "PM2.5: %d ug/m3     ", pm25);
            draw_line(&g_dev, g_fx, 0, 176, buf, WHITE, BLACK);
            snprintf(buf, sizeof(buf), "PM10: %d ug/m3      ", pm10);
            draw_line(&g_dev, g_fx, 0, 192, buf, WHITE, BLACK);

            int aqi25 = aqi_us_from_pm25((float)pm25);
            int aqi10 = aqi_us_from_pm10((float)pm10);
            int aqi   = (aqi25 > aqi10) ? aqi25 : aqi10;
            const char *cat = aqi_us_category(aqi);
            const char *dom = (aqi25 >= aqi10) ? "PM2.5" : "PM10";
            snprintf(buf, sizeof(buf), "AQI(US): %d [%s] (%s)  ", aqi, cat, dom);
            draw_line(&g_dev, g_fx, 0, 208, buf, WHITE, BLACK);

            if (have_hcho) {
                snprintf(buf, sizeof(buf), "HCHO: %u ug/m3 (%.3f mg/m3) ", hcho_ugm3, hcho_ugm3 / 1000.0f);
            } else {
                snprintf(buf, sizeof(buf), "HCHO: N/A                     ");
            }
            draw_line(&g_dev, g_fx, 0, 224, buf, WHITE, BLACK);
        } else {
            draw_line(&g_dev, g_fx, 0, 160, "PMS read err        ", WHITE, BLACK);
        }
    }
}

// ================= Application =================
void app_main(void)
{
    vTaskDelay(pdMS_TO_TICKS(500));
    init_spiffs();

    // --- Display init (kept commented like your original) ---
    /**
    ESP_LOGI(TAG, "ST7789 Hello World with Fontx");
    spi_clock_speed(80000000);
    spi_master_init(&g_dev,
                    CONFIG_MOSI_GPIO,
                    CONFIG_SCLK_GPIO,
                    CONFIG_CS_GPIO,
                    CONFIG_DC_GPIO,
                    CONFIG_RESET_GPIO,
                    CONFIG_BL_GPIO);
    ESP_LOGI(TAG, "Screen Init: %d x %d", CONFIG_WIDTH, CONFIG_HEIGHT);
    lcdInit(&g_dev, CONFIG_WIDTH, CONFIG_HEIGHT, 0, 0);
    lcdInversionOff(&g_dev);
    lcdSetFontDirection(&g_dev, 0);
    lcdSetFontFill(&g_dev, true);
    lcdFillScreen(&g_dev, BLACK);
    lcdDrawFillRect(&g_dev, -1000, -1000, 1000, 1000, BLACK);
    InitFontx(g_fx, "/spiffs/ILGH16XB.FNT", "");
    **/

    // --- Wi-Fi ---
    (void)wifi_connect_start(NULL, NULL, pdMS_TO_TICKS(20000));
    set_wifi_tx_power_dbm(1);                       // reduce burst current a bit
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);              // smooth current draw (optional)

    vTaskDelay(pdMS_TO_TICKS(1000));

    // --- Sensors ---
    ESP_ERROR_CHECK(i2c_helper_init());
    ESP_ERROR_CHECK(ens160_init_sensor());
    ESP_ERROR_CHECK(scd40_init());
    esp_err_t aht_ok = aht_init();
    if (aht_ok == ESP_OK) {
        ESP_LOGI(TAG, "AHT init: OK");
    } else {
        ESP_LOGW(TAG, "AHT init: FAILED (fallback to SCD T/RH)");
    }
    ESP_ERROR_CHECK(pms5003_init());

    // --- MQTT ---
    vTaskDelay(pdMS_TO_TICKS(1000));
    mqtt_app_start();

    // --- Run the main loop on CORE 1 (APP CPU) ---
    xTaskCreatePinnedToCore(sensor_task, "sensor_task", 8192, NULL, 4, NULL, 1);

    // app_main returns; FreeRTOS keeps running the created task(s).
}
