#pragma once

extern "C" {
#include "esp_err.h"
#include "esp_event.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
}

class WifiManager {
public:
    // Connect using sdkconfig credentials. Blocks until IP obtained, retry
    // exhausted, or wait_ticks elapses.
    esp_err_t connect(const char *ssid = nullptr, const char *pass = nullptr,
                      TickType_t wait_ticks = pdMS_TO_TICKS(20000));

private:
    static constexpr int MAX_RETRY        = 5;
    static constexpr int CONNECTED_BIT    = (1 << 0);
    static constexpr int FAIL_BIT         = (1 << 1);
    static constexpr int WIFI_SETTLE_MS   = 1000;
    static constexpr int TX_POWER_MIN_DBM = 8;
    static constexpr int TX_POWER_MAX_DBM = 20;

    EventGroupHandle_t event_group_ = nullptr;
    int                retry_count_ = 0;

    // Initialise NVS, lwIP netif, and the default event loop.
    esp_err_t platform_init();

    // Initialise the Wi-Fi driver, register event handlers, configure and start STA.
    esp_err_t radio_start(const char *ssid, const char *pass);

    void set_tx_power_dbm(int dbm);
    void set_power_save(bool enable);

    static void event_handler(void *arg, esp_event_base_t base,
                              int32_t id, void *data);
    void handle_event(esp_event_base_t base, int32_t id, void *data);
};
