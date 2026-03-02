#pragma once

#include <cstdint>

// DeviceId — computes a UUID v5 (SHA-1 name-based, RFC 4122) from the device's
// factory eFuse MAC address using a fixed project namespace UUID.
//
// The UUID is stable across power cycles and firmware reflashes.  It is safe to
// call compute() once on startup and then call str() freely from any context.
//
// Smoke / host builds can call compute_from_mac() directly with a synthetic MAC
// to avoid a hardware dependency.
namespace DeviceId {

    // Compute UUID from the hardware eFuse MAC (calls esp_efuse_mac_get_default).
    // Must be called once before str().
    void compute();

    // Compute UUID from an explicit 6-byte MAC.  Used by host unit tests and the
    // smoke-test mock so no eFuse hardware is required.
    void compute_from_mac(const uint8_t mac[6]);

    // Return the UUID as a null-terminated RFC 4122 string:
    //   "xxxxxxxx-xxxx-5xxx-8xxx-xxxxxxxxxxxx"
    // Returns "" until compute() or compute_from_mac() has been called.
    const char *str();

} // namespace DeviceId
