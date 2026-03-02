// mock_wifi.cpp — Smoke-build WifiManager implementation.
// Compiled instead of wifi_manager.cpp.
// Skips real Wi-Fi but initialises the event loop and netif so the MQTT
// client (which runs via POSIX sockets on the Linux target) can connect.

#include "wifi_manager.hpp"

extern "C" {
#include "esp_event.h"
#include "esp_netif.h"
#include "nvs_flash.h"
#include "esp_log.h"
}

static const char *TAG = "MockWifi";

esp_err_t WifiManager::connect(const char *, const char *, TickType_t)
{
    // Initialise subsystems that esp_mqtt_client depends on.
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    esp_netif_init();
    esp_event_loop_create_default();
    ESP_LOGI(TAG, "WifiManager::connect (mock) — event loop ready");
    return ESP_OK;
}

void WifiManager::set_tx_power_dbm(int) {}
void WifiManager::set_power_save(bool)  {}
