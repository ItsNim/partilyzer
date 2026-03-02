// test_device_id.cpp — Unit tests for DeviceId UUID v5 generation.
//
// Tests call compute_from_mac() directly to avoid the eFuse hardware dependency.
// All tests verify RFC 4122 structural properties of the generated UUID.

#include <cstring>
#include <cctype>
#include "unity.h"
#include "device_id.hpp"

// ---- helpers ----------------------------------------------------------------

void setUp(void)    {}
void tearDown(void) {}

static const uint8_t MAC_A[6] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
static const uint8_t MAC_B[6] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66};

static bool is_hex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
}

static void compute_a() { DeviceId::compute_from_mac(MAC_A); }
static void compute_b() { DeviceId::compute_from_mac(MAC_B); }

// ---- format tests -----------------------------------------------------------

void test_uuid_is_correct_length(void) {
    compute_a();
    TEST_ASSERT_EQUAL_INT(36, (int)strlen(DeviceId::str()));
}

void test_uuid_has_hyphens_at_correct_positions(void) {
    compute_a();
    const char *s = DeviceId::str();
    TEST_ASSERT_EQUAL_CHAR('-', s[8]);
    TEST_ASSERT_EQUAL_CHAR('-', s[13]);
    TEST_ASSERT_EQUAL_CHAR('-', s[18]);
    TEST_ASSERT_EQUAL_CHAR('-', s[23]);
}

void test_uuid_all_non_hyphen_chars_are_hex(void) {
    compute_a();
    const char *s = DeviceId::str();
    for (int i = 0; i < 36; i++) {
        if (i == 8 || i == 13 || i == 18 || i == 23) continue;
        TEST_ASSERT_TRUE_MESSAGE(is_hex(s[i]), "non-hex char in UUID");
    }
}

void test_uuid_version_is_5(void) {
    compute_a();
    // Version nibble is the first character of the third group (position 14)
    TEST_ASSERT_EQUAL_CHAR('5', DeviceId::str()[14]);
}

void test_uuid_variant_is_rfc4122(void) {
    compute_a();
    // Variant bits: first char of fourth group (position 19) must be 8, 9, a, or b
    char v = DeviceId::str()[19];
    TEST_ASSERT_TRUE_MESSAGE(v == '8' || v == '9' || v == 'a' || v == 'b',
                             "UUID variant nibble not RFC 4122");
}

void test_uuid_is_deterministic(void) {
    compute_a();
    char first[37];
    strncpy(first, DeviceId::str(), sizeof(first));

    compute_a();
    TEST_ASSERT_EQUAL_STRING(first, DeviceId::str());
}

void test_uuid_differs_for_different_mac(void) {
    compute_a();
    char uuid_a[37];
    strncpy(uuid_a, DeviceId::str(), sizeof(uuid_a));

    compute_b();
    const char *uuid_b = DeviceId::str();

    TEST_ASSERT_NOT_EQUAL(0, strcmp(uuid_a, uuid_b));
}

void test_uuid_str_not_empty_after_compute(void) {
    compute_a();
    TEST_ASSERT_TRUE(DeviceId::str()[0] != '\0');
}

// ---- test runner ------------------------------------------------------------

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_uuid_is_correct_length);
    RUN_TEST(test_uuid_has_hyphens_at_correct_positions);
    RUN_TEST(test_uuid_all_non_hyphen_chars_are_hex);
    RUN_TEST(test_uuid_version_is_5);
    RUN_TEST(test_uuid_variant_is_rfc4122);
    RUN_TEST(test_uuid_is_deterministic);
    RUN_TEST(test_uuid_differs_for_different_mac);
    RUN_TEST(test_uuid_str_not_empty_after_compute);
    return UNITY_END();
}
