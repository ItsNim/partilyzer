// main.cpp — Event-driven sensor cluster (C++ driver)

#include <cstdio>
#include <cstring>

extern "C" {
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_log.h"
} // extern "C"

#include "sensor_events.hpp"
#include "wifi_manager.hpp"
#include "sensor_manager.hpp"
#include "mqtt_publisher.hpp"
#include "device_id.hpp"

// Sensor drivers — App is the composition root
#include "i2c_bus.hpp"
#include "ens160.hpp"
#include "scd40.hpp"
#include "aht_sensor.hpp"
#include "pms5003.hpp"

static const char *TAG = "APP";

// =================== Config ===================
// Values live in app_config.h.  The smoke build provides its own version of
// that file (test/smoke/main/app_config.h) earlier on the include path.
#include <app_config.h>

// =================== App ===================
class App {
public:
    void init();
    void start();

private:
    SensorBus     bus_;
    WifiManager   wifi_;
    MqttPublisher publisher_;
    SensorManager sensors_;

    // Sensor hardware — I2cBus must be declared before I2C sensor members.
    I2cBus    i2c_;
    Ens160    ens_{i2c_};
    Scd40     scd_{i2c_};
    AhtSensor aht_{i2c_};
    Pms5003   pms_;

    // Which sensors successfully initialized
    bool ens_ok_ = false;
    bool scd_ok_ = false;
    bool aht_ok_ = false;
    bool pms_ok_ = false;

    void init_sensors();
    static void sensor_task_entry(void *arg);
    void        sensor_loop();
};

static App g_app;

// =================== Entry point ===================
extern "C" void app_main() {
    g_app.init();
    g_app.start();
}

// =================== Init ===================
void App::init() {
    init_sensors();

    DeviceId::compute();
    ESP_LOGI(TAG, "Device UUID: %s", DeviceId::str());

    Capabilities caps{ ens_ok_, scd_ok_, aht_ok_, pms_ok_ };

    auto sensor_param_cb = [this](const RuntimeConfig &cfg) {
        if (scd_ok_) scd_.set_altitude(static_cast<uint16_t>(cfg.scd40_altitude_m));
    };

    auto ens160_comp_cb = [this](float temp_c, float rh_pct) {
        if (ens_ok_) ens_.set_compensation(temp_c, rh_pct);
    };

    if (wifi_.connect() != ESP_OK)
        ESP_LOGW(TAG, "WiFi failed — MQTT will reconnect when network is available");

    publisher_.init(bus_, DeviceId::str(), MQTT_BROKER_URL,
                    caps, SENSOR_LOCATION,
                    sensor_param_cb, ens160_comp_cb);
}

void App::init_sensors() {
    ESP_ERROR_CHECK(i2c_.init());

    if (SENSOR_HAS_ENS160) {
        if (ens_.init() == ESP_OK) { sensors_.add(&ens_); ens_ok_ = true; }
        else ESP_LOGW(TAG, "ENS160 init failed");
    }
    if (SENSOR_HAS_SCD40) {
        if (scd_.init() == ESP_OK) { sensors_.add(&scd_); scd_ok_ = true; }
        else ESP_LOGW(TAG, "SCD40 init failed");
    }
    if (SENSOR_HAS_AHT) {
        if (aht_.init() == ESP_OK) { sensors_.add(&aht_); aht_ok_ = true; }
        else ESP_LOGW(TAG, "AHT init failed — will fall back to SCD T/RH");
    }
    if (SENSOR_HAS_PMS5003) {
        if (pms_.init() == ESP_OK) { sensors_.add(&pms_); pms_ok_ = true; }
        else ESP_LOGW(TAG, "PMS5003 init failed");
    }
}

void App::start() {
    xTaskCreatePinnedToCore(sensor_task_entry, "sensor_task", SENSOR_TASK_STACK_WORDS, this, SENSOR_TASK_PRIORITY, nullptr, tskNO_AFFINITY);
}

// =================== Sensor loop ===================
void App::sensor_task_entry(void *arg) {
    static_cast<App *>(arg)->sensor_loop();
}

void App::sensor_loop() {
    vTaskDelay(pdMS_TO_TICKS(SENSOR_WARMUP_MS));

    TickType_t last_wake = xTaskGetTickCount();

    while (true) {
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(publisher_.cadence_ms()));
        sensors_.poll(bus_);
    }
}
