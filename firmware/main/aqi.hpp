#pragma once

// US EPA AQI calculation from PM2.5 and PM10 particle concentrations.
// Pure functions — no hardware dependency, no sensor driver knowledge.
namespace Aqi {

int         from_pm25(float ugm3);
int         from_pm10(float ugm3);
const char *category(int aqi);

} // namespace Aqi
