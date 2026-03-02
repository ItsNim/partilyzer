#pragma once

#include "sensor_events.hpp"

// SensorManager — a generic sensor polling loop.
//
// Knows nothing about specific sensor types.  Callers register initialised
// sensors via add(), then call poll() each cycle.  Adding a new sensor type
// requires no changes here.
class SensorManager {
public:
    static constexpr int MAX_SENSORS = 8;

    // Register an already-initialised sensor.  Called from App::init_sensors().
    void add(ISensor *sensor);

    // Call update() on every registered sensor, then post SensorCycleComplete.
    void poll(SensorBus &bus);

private:
    ISensor *active_[MAX_SENSORS]{};
    int      count_ = 0;
};
