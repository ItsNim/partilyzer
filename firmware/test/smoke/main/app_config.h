#pragma once

// Smoke-test overrides — this file shadows main/app_config.h via include-path ordering.

static constexpr int  SENSOR_CADENCE_MS = 1000;           // fast cadence for tests
static constexpr char SENSOR_LOCATION[] = "smoke_test";
static constexpr char MQTT_BROKER_URL[] = "mqtt://localhost";
static constexpr char MQTT_TOPIC_BASE[] = "esp32/env_sensor";

// All sensors present in the smoke build (mocked implementations).
static constexpr bool SENSOR_HAS_ENS160  = true;
static constexpr bool SENSOR_HAS_SCD40   = true;
static constexpr bool SENSOR_HAS_AHT     = true;
static constexpr bool SENSOR_HAS_PMS5003 = true;

// Sensor task tuning (same values as production)
static constexpr int SENSOR_TASK_STACK_WORDS = 8192;
static constexpr int SENSOR_TASK_PRIORITY    = 4;
static constexpr int SENSOR_WARMUP_MS        = 1000;

// Runtime config defaults — fast heartbeat so smoke tests don't have to wait 30 s.
static constexpr int   HEARTBEAT_INTERVAL_S_DEFAULT = 2;
static constexpr int   HEARTBEAT_MISS_LIMIT_DEFAULT  = 3;
static constexpr int   SCD40_ALTITUDE_M_DEFAULT      = 15;
static constexpr float TEMP_OFFSET_C_DEFAULT         = 0.0f;
static constexpr bool  ENS160_COMP_ENABLE_DEFAULT    = true;
