// mock_device_id.cpp — Smoke-build stub for DeviceId.
// Returns a fixed, well-formed UUID v5 string so tests can assert on it
// without requiring eFuse hardware.

#include "device_id.hpp"

static const char SMOKE_UUID[] = "00000000-0000-5000-8000-aabbccddeeff";

void DeviceId::compute() {}

void DeviceId::compute_from_mac(const uint8_t [6]) {}

const char *DeviceId::str() {
    return SMOKE_UUID;
}
