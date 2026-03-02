#include "wifi_manager.hpp"

extern "C" {
#include <string.h>
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_check.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
}

static const char *TAG = "WifiManager";

// ---- Static bridge → member handler ----
void WifiManager::event_handler(void *arg, esp_event_base_t base,
                                int32_t id, void *data)
{
    static_cast<WifiManager *>(arg)->handle_event(base, id, data);
}

void WifiManager::handle_event(esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();

    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (retry_count_ < MAX_RETRY) {
            ++retry_count_;
            ESP_LOGW(TAG, "Disconnected, retry %d/%d", retry_count_, MAX_RETRY);
            esp_wifi_connect();
        } else {
            xEventGroupSetBits(event_group_, FAIL_BIT);
        }

    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        auto *ev = static_cast<ip_event_got_ip_t *>(data);
        char ip[16];
        esp_ip4addr_ntoa(&ev->ip_info.ip, ip, sizeof(ip));
        ESP_LOGI(TAG, "Got IP: %s", ip);
        retry_count_ = 0;
        xEventGroupSetBits(event_group_, CONNECTED_BIT);
    }
}

// ---- Private helpers ----
esp_err_t WifiManager::platform_init()
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }
    ESP_RETURN_ON_ERROR(esp_netif_init(),                  TAG, "netif_init");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(),   TAG, "event_loop");
    esp_netif_create_default_wifi_sta();
    return ESP_OK;
}

esp_err_t WifiManager::radio_start(const char *ssid, const char *pass)
{
    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_wifi_init(&init_cfg), TAG, "wifi_init");

    event_group_ = xEventGroupCreate();

    ESP_RETURN_ON_ERROR(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, event_handler, this, nullptr), TAG, "wifi_event");
    ESP_RETURN_ON_ERROR(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, event_handler, this, nullptr), TAG, "ip_event");

    wifi_config_t wifi_cfg{};
    strncpy(reinterpret_cast<char *>(wifi_cfg.sta.ssid),     ssid, sizeof(wifi_cfg.sta.ssid)     - 1);
    strncpy(reinterpret_cast<char *>(wifi_cfg.sta.password), pass, sizeof(wifi_cfg.sta.password) - 1);
    wifi_cfg.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA),              TAG, "set_mode");
    ESP_RETURN_ON_ERROR(esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg),   TAG, "set_config");
    ESP_RETURN_ON_ERROR(esp_wifi_start(),                               TAG, "wifi_start");

    ESP_LOGI(TAG, "Connecting to \"%s\"\u2026", reinterpret_cast<const char *>(wifi_cfg.sta.ssid));
    return ESP_OK;
}

// ---- Public API ----
esp_err_t WifiManager::connect(const char *ssid_opt, const char *pass_opt,
                                TickType_t wait_ticks)
{
    // Brief settling delay — lets other subsystems finish init before the
    // Wi-Fi stack starts hammering the event loop.
    vTaskDelay(pdMS_TO_TICKS(WIFI_SETTLE_MS));

    const char *ssid = (ssid_opt && ssid_opt[0]) ? ssid_opt : CONFIG_WIFI_SSID;
    const char *pass = (pass_opt && pass_opt[0]) ? pass_opt : CONFIG_WIFI_PASSWORD;

    ESP_RETURN_ON_ERROR(platform_init(),          TAG, "platform_init");
    ESP_RETURN_ON_ERROR(radio_start(ssid, pass),  TAG, "radio_start");

    EventBits_t bits = xEventGroupWaitBits(event_group_,
                                           CONNECTED_BIT | FAIL_BIT,
                                           pdTRUE, pdFALSE, wait_ticks);
    if (bits & CONNECTED_BIT) {
        ESP_LOGI(TAG, "Connected.");
        set_tx_power_dbm(TX_POWER_MIN_DBM);
        set_power_save(true);
        return ESP_OK;
    } else if (bits & FAIL_BIT) {
        ESP_LOGE(TAG, "Failed after %d retries.", MAX_RETRY);
        return ESP_FAIL;
    }
    ESP_LOGW(TAG, "Timed out.");
    return ESP_ERR_TIMEOUT;
}

void WifiManager::set_tx_power_dbm(int dbm)
{
    if (dbm < TX_POWER_MIN_DBM) dbm = TX_POWER_MIN_DBM;
    if (dbm > TX_POWER_MAX_DBM) dbm = TX_POWER_MAX_DBM;
    esp_wifi_set_max_tx_power(static_cast<int8_t>(dbm * 4));
    ESP_LOGI(TAG, "TX power set to %d dBm", dbm);
}

void WifiManager::set_power_save(bool enable)
{
    esp_wifi_set_ps(enable ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE);
}
