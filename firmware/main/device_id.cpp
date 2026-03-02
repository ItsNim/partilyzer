// device_id.cpp — UUID v5 generation from eFuse MAC address.
//
// Uses a self-contained SHA-1 (public domain, no external library dependency)
// so this file compiles on both ESP-IDF targets and Linux host unit-test builds.

#include "device_id.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdio>

extern "C" {
#include "esp_mac.h"
}

// ---------------------------------------------------------------------------
// Project-specific namespace UUID (fixed, never changes).
// Derived from UUID v4: 7a94e880-4c71-4f01-8001-c04fd430c800
// Any future sensors using this codebase will use the same namespace, ensuring
// that MACs from different projects don't accidentally produce the same UUID.
// ---------------------------------------------------------------------------
static const uint8_t NAMESPACE_UUID[16] = {
    0x7a, 0x94, 0xe8, 0x80,  0x4c, 0x71,  0x4f, 0x01,
    0x80, 0x01,  0xc0, 0x4f, 0xd4, 0x30, 0xc8, 0x00
};

// ---------------------------------------------------------------------------
// Minimal self-contained SHA-1 (FIPS 180-1, public domain)
// ---------------------------------------------------------------------------

static inline uint32_t rot32(uint32_t x, int n) {
    return (x << n) | (x >> (32 - n));
}

static void sha1(const uint8_t *data, size_t len, uint8_t out[20]) {
    uint32_t H[5] = {
        0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u
    };

    // Pre-processing: padding
    // We'll process in 64-byte blocks.  Maximum input here is 22 bytes
    // (16 namespace + 6 MAC), so one block with padding suffices.
    uint8_t block[64];
    memset(block, 0, sizeof(block));
    memcpy(block, data, len);
    block[len] = 0x80;
    // Length in bits, big-endian, in the last 8 bytes
    uint64_t bits = (uint64_t)len * 8;
    for (int i = 0; i < 8; i++)
        block[63 - i] = (uint8_t)(bits >> (8 * i));

    // Process the single block
    uint32_t W[80];
    for (int i = 0; i < 16; i++)
        W[i] = ((uint32_t)block[4*i]   << 24) | ((uint32_t)block[4*i+1] << 16)
             | ((uint32_t)block[4*i+2] <<  8) |  (uint32_t)block[4*i+3];
    for (int i = 16; i < 80; i++) {
        uint32_t t = W[i-3] ^ W[i-8] ^ W[i-14] ^ W[i-16];
        W[i] = rot32(t, 1);
    }

    uint32_t a = H[0], b = H[1], c = H[2], d = H[3], e = H[4];
    for (int i = 0; i < 80; i++) {
        uint32_t f, k;
        if      (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999u; }
        else if (i < 40) { f = b ^ c ^ d;           k = 0x6ED9EBA1u; }
        else if (i < 60) { f = (b&c)|(b&d)|(c&d);  k = 0x8F1BBCDCu; }
        else             { f = b ^ c ^ d;           k = 0xCA62C1D6u; }
        uint32_t temp = rot32(a, 5) + f + e + k + W[i];
        e = d; d = c; c = rot32(b, 30); b = a; a = temp;
    }
    H[0] += a; H[1] += b; H[2] += c; H[3] += d; H[4] += e;

    // Write digest big-endian
    for (int i = 0; i < 5; i++) {
        out[4*i+0] = (uint8_t)(H[i] >> 24);
        out[4*i+1] = (uint8_t)(H[i] >> 16);
        out[4*i+2] = (uint8_t)(H[i] >>  8);
        out[4*i+3] = (uint8_t)(H[i]      );
    }
}

// ---------------------------------------------------------------------------
// UUID v5 assembly
// ---------------------------------------------------------------------------

static char g_uuid_str[37] = "";  // "xxxxxxxx-xxxx-5xxx-8xxx-xxxxxxxxxxxx\0"

void DeviceId::compute_from_mac(const uint8_t mac[6]) {
    // Build input: namespace UUID (16 bytes) + MAC (6 bytes)
    uint8_t input[22];
    memcpy(input,      NAMESPACE_UUID, 16);
    memcpy(input + 16, mac,             6);

    uint8_t digest[20];
    sha1(input, sizeof(input), digest);

    // Set version 5 (bits 4–7 of byte 6)
    digest[6] = (digest[6] & 0x0F) | 0x50;
    // Set variant RFC 4122 (bits 6–7 of byte 8)
    digest[8] = (digest[8] & 0x3F) | 0x80;

    snprintf(g_uuid_str, sizeof(g_uuid_str),
        "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        digest[0],  digest[1],  digest[2],  digest[3],
        digest[4],  digest[5],
        digest[6],  digest[7],
        digest[8],  digest[9],
        digest[10], digest[11], digest[12], digest[13], digest[14], digest[15]);
}

void DeviceId::compute() {
    uint8_t mac[6] = {};
    esp_efuse_mac_get_default(mac);
    compute_from_mac(mac);
}

const char *DeviceId::str() {
    return g_uuid_str;
}
