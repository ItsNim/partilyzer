// test_scd40.cpp — Host-based Unity tests for Scd40 pure functions.
//
// Tests crc8() and decode_measurement(), both static methods with no
// hardware dependencies.  Run via:
//   mkdir build && cd build && cmake .. && make && ./test_scd40

#include "unity.h"
#include "scd40.hpp"

// ---- Helpers ----------------------------------------------------------------

// Build a valid 9-byte SCD40 READ_MEASUREMENT response frame.
// Uses Scd40::crc8() so CRC correctness is validated independently first.
static void build_frame(uint8_t frame[9],
                         uint16_t co2_raw,
                         uint16_t t_raw,
                         uint16_t rh_raw)
{
    frame[0] = static_cast<uint8_t>(co2_raw >> 8);
    frame[1] = static_cast<uint8_t>(co2_raw & 0xFF);
    frame[2] = Scd40::crc8(&frame[0]);

    frame[3] = static_cast<uint8_t>(t_raw >> 8);
    frame[4] = static_cast<uint8_t>(t_raw & 0xFF);
    frame[5] = Scd40::crc8(&frame[3]);

    frame[6] = static_cast<uint8_t>(rh_raw >> 8);
    frame[7] = static_cast<uint8_t>(rh_raw & 0xFF);
    frame[8] = Scd40::crc8(&frame[6]);
}

void setUp(void)    {}
void tearDown(void) {}

// ---- crc8 -------------------------------------------------------------------

// Official Sensirion test vector (Application Note: CRC Calculation).
void test_crc8_sensirion_vector(void)
{
    const uint8_t data[2] = {0xBE, 0xEF};
    TEST_ASSERT_EQUAL_UINT8(0x92, Scd40::crc8(data));
}

// Pre-computed: crc8({0x00, 0x00}) = 0x81
void test_crc8_all_zeros(void)
{
    const uint8_t data[2] = {0x00, 0x00};
    TEST_ASSERT_EQUAL_UINT8(0x81, Scd40::crc8(data));
}

// Verify same input always gives same output (determinism).
void test_crc8_deterministic(void)
{
    const uint8_t data[2] = {0xBE, 0xEF};
    TEST_ASSERT_EQUAL_UINT8(Scd40::crc8(data), Scd40::crc8(data));
}

// ---- decode_measurement — happy path ----------------------------------------

// CO2 = 800 ppm  (raw 0x0320)
// T   = 25.00 °C (raw 0x6667 → (17500×26215)/65535 − 4500 = 2500)
// RH  = 50.00 %  (raw 0x8000 → (10000×32768)/65535        = 5000)
void test_decode_typical_values(void)
{
    uint8_t frame[9];
    build_frame(frame, 0x0320, 0x6667, 0x8000);

    Scd40Reading out{};
    TEST_ASSERT_EQUAL_INT(ESP_OK, Scd40::decode_measurement(frame, out));
    TEST_ASSERT_EQUAL_INT(800,  out.co2_ppm);
    TEST_ASSERT_EQUAL_INT(2500, out.temp_c_x100);   // 25.00 °C
    TEST_ASSERT_EQUAL_INT(5000, out.rh_x100);        // 50.00 %
}

// All raw values zero: CO2=0, T=−45.00°C, RH=0%
void test_decode_all_zeros(void)
{
    uint8_t frame[9];
    build_frame(frame, 0x0000, 0x0000, 0x0000);

    Scd40Reading out{};
    TEST_ASSERT_EQUAL_INT(ESP_OK, Scd40::decode_measurement(frame, out));
    TEST_ASSERT_EQUAL_INT(0,     out.co2_ppm);
    TEST_ASSERT_EQUAL_INT(-4500, out.temp_c_x100);   // −45.00 °C (min physical)
    TEST_ASSERT_EQUAL_INT(0,     out.rh_x100);
}

// Maximum raw values: CO2=65535, T=130.00°C, RH=100.00%
void test_decode_max_raw(void)
{
    uint8_t frame[9];
    build_frame(frame, 0xFFFF, 0xFFFF, 0xFFFF);

    Scd40Reading out{};
    TEST_ASSERT_EQUAL_INT(ESP_OK, Scd40::decode_measurement(frame, out));
    TEST_ASSERT_EQUAL_INT(65535, out.co2_ppm);
    TEST_ASSERT_EQUAL_INT(13000, out.temp_c_x100);   // 130.00 °C
    TEST_ASSERT_EQUAL_INT(10000, out.rh_x100);        // 100.00 %
}

// ---- decode_measurement — CRC failures --------------------------------------

void test_decode_bad_crc_co2_word(void)
{
    uint8_t frame[9];
    build_frame(frame, 0x0320, 0x6667, 0x8000);
    frame[2] ^= 0xFF;  // corrupt CO2 CRC byte

    Scd40Reading out{};
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_RESPONSE,
                          Scd40::decode_measurement(frame, out));
}

void test_decode_bad_crc_temp_word(void)
{
    uint8_t frame[9];
    build_frame(frame, 0x0320, 0x6667, 0x8000);
    frame[5] ^= 0xFF;  // corrupt temperature CRC byte

    Scd40Reading out{};
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_RESPONSE,
                          Scd40::decode_measurement(frame, out));
}

void test_decode_bad_crc_rh_word(void)
{
    uint8_t frame[9];
    build_frame(frame, 0x0320, 0x6667, 0x8000);
    frame[8] ^= 0xFF;  // corrupt RH CRC byte

    Scd40Reading out{};
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_RESPONSE,
                          Scd40::decode_measurement(frame, out));
}

// ---- Runner -----------------------------------------------------------------

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_crc8_sensirion_vector);
    RUN_TEST(test_crc8_all_zeros);
    RUN_TEST(test_crc8_deterministic);

    RUN_TEST(test_decode_typical_values);
    RUN_TEST(test_decode_all_zeros);
    RUN_TEST(test_decode_max_raw);

    RUN_TEST(test_decode_bad_crc_co2_word);
    RUN_TEST(test_decode_bad_crc_temp_word);
    RUN_TEST(test_decode_bad_crc_rh_word);

    return UNITY_END();
}
