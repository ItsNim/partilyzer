#include "sensor_manager.hpp"

extern "C" {
#include "esp_log.h"
}

static const char *TAG = "SensorManager";

void SensorManager::add(ISensor *sensor)
{
    if (count_ < MAX_SENSORS) {
        active_[count_++] = sensor;
    } else {
        ESP_LOGE(TAG, "MAX_SENSORS (%d) reached — sensor not registered", MAX_SENSORS);
    }
}

void SensorManager::poll(SensorBus &bus)
{
    for (int i = 0; i < count_; ++i) active_[i]->update(bus);
    bus.post({EventId::SensorCycleComplete, {}});
}
