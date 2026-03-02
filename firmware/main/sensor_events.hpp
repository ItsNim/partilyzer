#pragma once

#include <cstdint>
#include "event_bus.hpp"

// ---- Event IDs ----
enum class EventId {
    // Per-sensor readings (posted by each driver's update())
    Ens160Ready,
    Scd40Ready,
    AhtReady,
    Pms5003Ready,
    // Posted after all sensors have been read in a cycle
    SensorCycleComplete,
};

// ---- Per-sensor event payloads ----
// Plain POD structs — no dependency on driver headers.

struct Ens160Evt {
    bool    ok;
    int     aqi;        // 1–5
    int     tvoc_ppb;
    int     eco2_ppm;
    uint8_t validity;   // 0=normal 1=warm-up 2=initial 3=invalid
};

struct Scd40Evt {
    bool ok;
    int  co2_ppm;
    int  temp_c_x100;   // °C × 100
    int  rh_x100;       // % × 100
};

struct AhtEvt {
    bool ok;
    int  temp_c_x100;   // °C × 100
    int  rh_x100;       // % × 100
};

struct Pms5003Evt {
    bool     ok;
    int      pm1, pm25, pm10;  // atmospheric µg/m³
    uint16_t hcho;              // µg/m³ (PMS5003S only)
    uint16_t counts[6];         // particle counts per 0.1 L
    bool     have_hcho;
};

// ---- Event ----
struct Event {
    EventId id;
    union {
        Ens160Evt  ens;  // valid when id == Ens160Ready
        Scd40Evt   scd;  // valid when id == Scd40Ready
        AhtEvt     aht;  // valid when id == AhtReady
        Pms5003Evt pms;  // valid when id == Pms5003Ready
        // SensorCycleComplete: no payload
    };
};

// ---- Type alias for the sensor-domain bus ----
using SensorBus = EventBus<EventId, Event>;

// ---- Sensor driver interface ----
// All sensor drivers implement this so the rest of the app never has to know
// the field layout of individual reading structs — just call update().
class ISensor {
public:
    virtual ~ISensor() = default;
    // Read hardware, fill the appropriate event payload, and post it to *bus*.
    virtual void update(SensorBus &bus) = 0;
};
