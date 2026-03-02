#pragma once

// Firmware version string: "YYYYMMDD-HHMM", built once in device_version.cpp.
// The macros __DATE__ / __TIME__ expand at compile time of that single TU,
// so the version is consistent across the whole binary.
extern const char *const FIRMWARE_VERSION;
