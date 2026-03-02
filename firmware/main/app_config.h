#pragma once

// Production defaults.  The smoke build overrides this file by putting
// test/smoke/main/ earlier on the include path — no changes to this file needed.

static constexpr int  SENSOR_CADENCE_MS = 5000;
static constexpr char SENSOR_LOCATION[] = "living_room";
static constexpr char MQTT_BROKER_URL[] = "mqtt://192.168.1.183";
static constexpr char MQTT_TOPIC_BASE[] = "esp32/env_sensor";

// Which sensors are physically installed on this board (set to false to skip).
static constexpr bool SENSOR_HAS_ENS160  = true;
static constexpr bool SENSOR_HAS_SCD40   = true;
static constexpr bool SENSOR_HAS_AHT     = true;
static constexpr bool SENSOR_HAS_PMS5003 = true;

// Sensor task tuning
static constexpr int SENSOR_TASK_STACK_WORDS = 8192;
static constexpr int SENSOR_TASK_PRIORITY    = 4;
static constexpr int SENSOR_WARMUP_MS        = 1000;

// Runtime config defaults (overridden by management service via MQTT)
static constexpr int   HEARTBEAT_INTERVAL_S_DEFAULT  = 30;
static constexpr int   HEARTBEAT_MISS_LIMIT_DEFAULT   = 3;
static constexpr int   SCD40_ALTITUDE_M_DEFAULT       = 15;
static constexpr float TEMP_OFFSET_C_DEFAULT          = 0.0f;
static constexpr bool  ENS160_COMP_ENABLE_DEFAULT     = true;
