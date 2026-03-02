#pragma once

#include <functional>

extern "C" {
#include "esp_event.h"
#include "mqtt_client.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
}

#include "sensor_events.hpp"

// Capabilities reported in the hello message.
struct Capabilities {
    bool ens160;
    bool scd40;
    bool aht;
    bool pms5003;
};

// Runtime configuration (all fields settable via MQTT config message).
// The publisher applies all fields it owns directly; driver-level changes
// (SCD40 altitude) are delegated to App via the sensor_param_cb callback.
struct RuntimeConfig {
    char  location[64];          // data topic suffix, e.g. "living_room"
    int   cadence_ms;
    bool  active_ens;
    bool  active_scd;
    bool  active_aht;
    bool  active_pms;
    int   scd40_altitude_m;
    float temp_offset_c;
    bool  ens160_comp_enable;
    int   heartbeat_interval_s;
};

// Called by publisher when a config change requires App-level driver action.
// App's lambda calls e.g. scd_.set_altitude(altitude_m).
using SensorParamCallback = std::function<void(const RuntimeConfig &)>;

// Called by publisher each sensor cycle when ens160_comp_enable is true,
// passing current ambient temperature and RH for ENS160 compensation.
using Ens160CompCallback = std::function<void(float temp_c, float rh_pct)>;

// MqttPublisher — owns the MQTT client lifecycle and publishes sensor data.
//
// On MQTT connect: publishes a hello message with UUID + capabilities,
// subscribes to the per-device config topic, and starts a heartbeat timer.
//
// On config message: applies all runtime-configurable fields immediately
// without requiring a device restart.
//
// Usage:
//   MqttPublisher pub;
//   pub.init(bus, "uuid-string", "mqtt://broker", caps, "living_room",
//            sensor_param_cb, ens160_comp_cb);
class MqttPublisher {
public:
    void init(SensorBus           &bus,
              const char          *uuid,
              const char          *broker_url,
              Capabilities         caps,
              const char          *default_location,
              SensorParamCallback  sensor_param_cb = nullptr,
              Ens160CompCallback   ens160_comp_cb  = nullptr);

    // Return current cadence in milliseconds (read by App::sensor_loop).
    int cadence_ms() const;

private:
    // --- identity & capabilities ---
    const char  *uuid_      = nullptr;
    Capabilities caps_      = {};

    // --- topics ---
    char hello_topic_[80]{};    // esp32/devices/{uuid}/hello
    char config_topic_[80]{};   // esp32/devices/{uuid}/config
    char hb_topic_[80]{};       // esp32/devices/{uuid}/heartbeat

    // --- MQTT client ---
    esp_mqtt_client_handle_t client_    = nullptr;
    bool                     connected_ = false;

    // --- runtime config (mutex-protected) ---
    SemaphoreHandle_t cfg_mutex_  = nullptr;
    RuntimeConfig     cfg_        = {};

    // --- buffered sensor readings (written from sensor-event callbacks) ---
    Ens160Evt  ens_{};
    Scd40Evt   scd_{};
    AhtEvt     aht_{};
    Pms5003Evt pms_{};

    // --- data & heartbeat topics (rebuilt from cfg_.location) ---
    char data_topic_[128]{};    // esp32/env_sensor/{location}

    // --- heartbeat timer ---
    esp_timer_handle_t hb_timer_ = nullptr;
    static void heartbeat_cb(void *arg);
    void        publish_heartbeat();

    // --- callbacks ---
    SensorParamCallback sensor_param_cb_;
    Ens160CompCallback  ens160_comp_cb_;

    // --- MQTT event handling ---
    static void event_handler(void *arg, esp_event_base_t base, int32_t id, void *data);
    void        handle_event(esp_mqtt_event_handle_t ev);
    void        on_connected();
    void        on_data(esp_mqtt_event_handle_t ev);

    // --- publish helpers ---
    void publish();
    void apply_config(const char *json, size_t len);
    void rebuild_data_topic();
    void ambient_trh(float &temp_f, float &rh_f, const char *&src) const;
    int  pms_aqi() const;

    static constexpr int JSON_BUF_SIZE         = 1024;
    static constexpr int MQTT_STARTUP_DELAY_MS = 1000;
};
