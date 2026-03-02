// mqtt_publisher.cpp — MQTT output with hello, runtime config, and heartbeat.
//
// On connect:
//   1. Publishes hello to esp32/devices/{uuid}/hello (retained)
//   2. Subscribes to esp32/devices/{uuid}/config for runtime reconfiguration
//   3. Starts a heartbeat esp_timer
//
// Sensor data is published to esp32/env_sensor/{location} each cycle.
// All mutable config fields are protected by a FreeRTOS mutex.

#include <cstdio>
#include <cstring>
#include <climits>

extern "C" {
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "cJSON.h"
#include "esp_timer.h"
}

#include "mqtt_publisher.hpp"
#include "aqi.hpp"
#include "device_version.hpp"
#include <app_config.h>

static const char *TAG = "MQTT_PUB";

// =================== Init ===================

void MqttPublisher::init(SensorBus           &bus,
                         const char          *uuid,
                         const char          *broker_url,
                         Capabilities         caps,
                         const char          *default_location,
                         SensorParamCallback  sensor_param_cb,
                         Ens160CompCallback   ens160_comp_cb)
{
    uuid_            = uuid;
    caps_            = caps;
    sensor_param_cb_ = sensor_param_cb;
    ens160_comp_cb_  = ens160_comp_cb;

    cfg_mutex_ = xSemaphoreCreateMutex();

    // Populate default runtime config
    strncpy(cfg_.location, default_location, sizeof(cfg_.location) - 1);
    cfg_.cadence_ms           = SENSOR_CADENCE_MS;
    cfg_.active_ens           = caps.ens160;
    cfg_.active_scd           = caps.scd40;
    cfg_.active_aht           = caps.aht;
    cfg_.active_pms           = caps.pms5003;
    cfg_.scd40_altitude_m     = SCD40_ALTITUDE_M_DEFAULT;
    cfg_.temp_offset_c        = TEMP_OFFSET_C_DEFAULT;
    cfg_.ens160_comp_enable   = ENS160_COMP_ENABLE_DEFAULT;
    cfg_.heartbeat_interval_s = HEARTBEAT_INTERVAL_S_DEFAULT;

    rebuild_data_topic();

    // Build management topics
    snprintf(hello_topic_,  sizeof(hello_topic_),  "esp32/devices/%s/hello",     uuid_);
    snprintf(config_topic_, sizeof(config_topic_), "esp32/devices/%s/config",    uuid_);
    snprintf(hb_topic_,     sizeof(hb_topic_),     "esp32/devices/%s/heartbeat", uuid_);

    // Subscribe to sensor events
    bus.subscribe(EventId::Ens160Ready,
        [this](const Event &e) { ens_ = e.ens; });
    bus.subscribe(EventId::Scd40Ready,
        [this](const Event &e) { scd_ = e.scd; });
    bus.subscribe(EventId::AhtReady,
        [this](const Event &e) { aht_ = e.aht; });
    bus.subscribe(EventId::Pms5003Ready,
        [this](const Event &e) { pms_ = e.pms; });
    bus.subscribe(EventId::SensorCycleComplete,
        [this](const Event &) { publish(); });

    // Start MQTT client
    vTaskDelay(pdMS_TO_TICKS(MQTT_STARTUP_DELAY_MS));
    esp_mqtt_client_config_t cfg{};
    cfg.broker.address.uri = broker_url;
    client_ = esp_mqtt_client_init(&cfg);
    esp_mqtt_client_register_event(client_,
        static_cast<esp_mqtt_event_id_t>(ESP_EVENT_ANY_ID),
        event_handler, this);
    esp_mqtt_client_start(client_);
    vTaskDelay(pdMS_TO_TICKS(MQTT_STARTUP_DELAY_MS));
}

// =================== Cadence accessor ===================

int MqttPublisher::cadence_ms() const {
    // Single-word read is effectively atomic on 32-bit ARM; no mutex needed.
    return cfg_.cadence_ms;
}

// =================== Topic helpers ===================

void MqttPublisher::rebuild_data_topic() {
    snprintf(data_topic_, sizeof(data_topic_),
             "esp32/env_sensor/%s", cfg_.location);
}

// =================== Heartbeat ===================

void MqttPublisher::heartbeat_cb(void *arg) {
    static_cast<MqttPublisher *>(arg)->publish_heartbeat();
}

void MqttPublisher::publish_heartbeat() {
    if (!connected_) return;
    char json[64];
    snprintf(json, sizeof(json), "{\"uptime_ms\":%llu}",
             (unsigned long long)esp_timer_get_time() / 1000ULL);
    esp_mqtt_client_publish(client_, hb_topic_, json, 0, 1, 0);
}

// =================== MQTT event handling ===================

void MqttPublisher::event_handler(void *arg, esp_event_base_t base,
                                  int32_t id, void *data)
{
    static_cast<MqttPublisher *>(arg)->handle_event(
        static_cast<esp_mqtt_event_handle_t>(data));
}

void MqttPublisher::handle_event(esp_mqtt_event_handle_t ev)
{
    switch (static_cast<esp_mqtt_event_id_t>(ev->event_id)) {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "MQTT connected");
        connected_ = true;
        on_connected();
        break;
    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, "MQTT disconnected");
        connected_ = false;
        if (hb_timer_) esp_timer_stop(hb_timer_);
        break;
    case MQTT_EVENT_DATA:
        on_data(ev);
        break;
    case MQTT_EVENT_PUBLISHED:
        ESP_LOGD(TAG, "MQTT published msg_id=%d", ev->msg_id);
        break;
    case MQTT_EVENT_ERROR:
        ESP_LOGE(TAG, "MQTT error type=0x%x", ev->error_handle->error_type);
        break;
    default:
        break;
    }
}

void MqttPublisher::on_connected()
{
    // Publish hello (retained, QoS 1)
    char json[256];
    snprintf(json, sizeof(json),
        "{\"uuid\":\"%s\",\"firmware_version\":\"%s\","
        "\"capabilities\":{"
        "\"ens160\":%s,\"scd40\":%s,\"aht\":%s,\"pms5003\":%s}}",
        uuid_,
        FIRMWARE_VERSION,
        caps_.ens160  ? "true" : "false",
        caps_.scd40   ? "true" : "false",
        caps_.aht     ? "true" : "false",
        caps_.pms5003 ? "true" : "false");
    esp_mqtt_client_publish(client_, hello_topic_, json, 0, 1, 1);
    ESP_LOGI(TAG, "hello → %s", hello_topic_);

    // Subscribe to config topic
    esp_mqtt_client_subscribe(client_, config_topic_, 1);
    ESP_LOGI(TAG, "subscribed → %s", config_topic_);

    // Start (or restart) heartbeat timer
    int64_t hb_us = (int64_t)cfg_.heartbeat_interval_s * 1000000LL;
    if (!hb_timer_) {
        esp_timer_create_args_t args{};
        args.callback = heartbeat_cb;
        args.arg      = this;
        args.name     = "hb";
        esp_timer_create(&args, &hb_timer_);
    }
    esp_timer_start_periodic(hb_timer_, hb_us);
}

void MqttPublisher::on_data(esp_mqtt_event_handle_t ev)
{
    if (ev->topic_len == 0 || ev->data_len == 0) return;
    // Check it's our config topic
    if ((size_t)ev->topic_len != strlen(config_topic_)) return;
    if (strncmp(ev->topic, config_topic_, ev->topic_len) != 0) return;

    ESP_LOGI(TAG, "config received (%d bytes)", ev->data_len);
    apply_config(ev->data, ev->data_len);
}

// =================== Runtime config application ===================

void MqttPublisher::apply_config(const char *json_str, size_t len)
{
    char *buf = new char[len + 1];
    memcpy(buf, json_str, len);
    buf[len] = '\0';

    cJSON *root = cJSON_Parse(buf);
    delete[] buf;
    if (!root) {
        ESP_LOGW(TAG, "config JSON parse failed");
        return;
    }

    xSemaphoreTake(cfg_mutex_, portMAX_DELAY);

    cJSON *item;

    if ((item = cJSON_GetObjectItemCaseSensitive(root, "location")) && cJSON_IsString(item)) {
        strncpy(cfg_.location, item->valuestring, sizeof(cfg_.location) - 1);
        rebuild_data_topic();
        ESP_LOGI(TAG, "location → %s", cfg_.location);
    }

    if ((item = cJSON_GetObjectItemCaseSensitive(root, "cadence_s")) && cJSON_IsNumber(item)) {
        cfg_.cadence_ms = (int)(item->valuedouble * 1000.0);
        ESP_LOGI(TAG, "cadence → %d ms", cfg_.cadence_ms);
    }

    cJSON *as = cJSON_GetObjectItemCaseSensitive(root, "active_sensors");
    if (as) {
        if ((item = cJSON_GetObjectItemCaseSensitive(as, "ens160")))
            cfg_.active_ens = cJSON_IsTrue(item);
        if ((item = cJSON_GetObjectItemCaseSensitive(as, "scd40")))
            cfg_.active_scd = cJSON_IsTrue(item);
        if ((item = cJSON_GetObjectItemCaseSensitive(as, "aht")))
            cfg_.active_aht = cJSON_IsTrue(item);
        if ((item = cJSON_GetObjectItemCaseSensitive(as, "pms5003")))
            cfg_.active_pms = cJSON_IsTrue(item);
    }

    cJSON *sp = cJSON_GetObjectItemCaseSensitive(root, "sensor_params");
    if (sp) {
        if ((item = cJSON_GetObjectItemCaseSensitive(sp, "scd40_altitude_m")) && cJSON_IsNumber(item))
            cfg_.scd40_altitude_m = (int)item->valuedouble;
        if ((item = cJSON_GetObjectItemCaseSensitive(sp, "temp_offset_c")) && cJSON_IsNumber(item))
            cfg_.temp_offset_c = (float)item->valuedouble;
        if ((item = cJSON_GetObjectItemCaseSensitive(sp, "ens160_comp_enable")))
            cfg_.ens160_comp_enable = cJSON_IsTrue(item);
    }

    if ((item = cJSON_GetObjectItemCaseSensitive(root, "heartbeat_interval_s")) && cJSON_IsNumber(item)) {
        cfg_.heartbeat_interval_s = (int)item->valuedouble;
        if (hb_timer_ && connected_) {
            esp_timer_stop(hb_timer_);
            esp_timer_start_periodic(hb_timer_,
                (int64_t)cfg_.heartbeat_interval_s * 1000000LL);
        }
    }

    RuntimeConfig snap = cfg_;
    xSemaphoreGive(cfg_mutex_);

    if (sensor_param_cb_) sensor_param_cb_(snap);

    cJSON_Delete(root);
}

// =================== Publish helpers ===================

void MqttPublisher::ambient_trh(float &temp_f, float &rh_f, const char *&src) const
{
    int raw_temp = INT32_MIN;
    int raw_rh   = INT32_MIN;
    src = nullptr;

    bool use_aht = cfg_.active_aht && aht_.ok;
    bool use_scd = cfg_.active_scd && scd_.ok;

    if (use_aht) {
        raw_temp = aht_.temp_c_x100;
        raw_rh   = aht_.rh_x100;
        src      = "AHT";
    } else if (use_scd) {
        raw_temp = scd_.temp_c_x100;
        raw_rh   = scd_.rh_x100;
        src      = "SCD";
    }

    if (raw_rh != INT32_MIN) {
        if (raw_rh < 0)     raw_rh = 0;
        if (raw_rh > 10000) raw_rh = 10000;
    }

    // Apply temperature offset from config
    temp_f = (raw_temp != INT32_MIN) ? raw_temp / 100.0f + cfg_.temp_offset_c : -999.0f;
    rh_f   = (raw_rh   != INT32_MIN) ? raw_rh   / 100.0f                      : -999.0f;
}

int MqttPublisher::pms_aqi() const
{
    if (!pms_.ok || !cfg_.active_pms) return -1;
    int a25 = Aqi::from_pm25(static_cast<float>(pms_.pm25));
    int a10 = Aqi::from_pm10(static_cast<float>(pms_.pm10));
    return (a25 > a10) ? a25 : a10;
}

// =================== Publish ===================

void MqttPublisher::publish()
{
    if (!connected_) return;

    // Snapshot config under mutex to minimise contention
    xSemaphoreTake(cfg_mutex_, portMAX_DELAY);
    RuntimeConfig snap = cfg_;
    xSemaphoreGive(cfg_mutex_);

    // Feed ENS160 temperature/RH compensation each cycle
    if (snap.ens160_comp_enable && ens160_comp_cb_) {
        float t, rh; const char *src;
        ambient_trh(t, rh, src);
        if (src) ens160_comp_cb_(t, rh);
    }

    float       temp_f = 0.0f;
    float       rh_f   = 0.0f;
    const char *src    = nullptr;
    ambient_trh(temp_f, rh_f, src);

    bool ens_ok = snap.active_ens && ens_.ok;
    bool scd_ok = snap.active_scd && scd_.ok;
    bool pms_ok = snap.active_pms && pms_.ok;

    char json[JSON_BUF_SIZE];
    snprintf(json, sizeof(json),
        "{\"aqi_ens\":%d,\"tvoc\":%d,\"eco2\":%d,\"co2_scd\":%d,"
        "\"temp\":%.2f,\"rh\":%.2f,\"temp_src\":\"%s\","
        "\"pm1\":%d,\"pm25\":%d,\"pm10\":%d,\"aqi_pms\":%d,\"hcho\":%d,"
        "\"cnt_03um\":%u,\"cnt_05um\":%u,\"cnt_10um\":%u,"
        "\"cnt_25um\":%u,\"cnt_50um\":%u,\"cnt_100um\":%u}",
        ens_ok ? ens_.aqi      : -1,
        ens_ok ? ens_.tvoc_ppb : -1,
        ens_ok ? ens_.eco2_ppm : -1,
        scd_ok ? scd_.co2_ppm  : -1,
        temp_f, rh_f, src ? src : "---",
        pms_ok ? pms_.pm1  : -1,
        pms_ok ? pms_.pm25 : -1,
        pms_ok ? pms_.pm10 : -1,
        pms_aqi(),
        (pms_ok && pms_.have_hcho) ? static_cast<int>(pms_.hcho) : -1,
        pms_ok ? static_cast<unsigned>(pms_.counts[0]) : 0u,
        pms_ok ? static_cast<unsigned>(pms_.counts[1]) : 0u,
        pms_ok ? static_cast<unsigned>(pms_.counts[2]) : 0u,
        pms_ok ? static_cast<unsigned>(pms_.counts[3]) : 0u,
        pms_ok ? static_cast<unsigned>(pms_.counts[4]) : 0u,
        pms_ok ? static_cast<unsigned>(pms_.counts[5]) : 0u
    );

    ESP_LOGD(TAG, "publish → %s", snap.location);
    if (esp_mqtt_client_publish(client_, data_topic_, json, 0, 1, 0) < 0) {
        ESP_LOGW(TAG, "MQTT publish failed (disconnected or queue full)");
    }
}
