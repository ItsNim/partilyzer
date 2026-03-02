// test_aqi.cpp — Host-based Unity tests for Aqi:: pure functions.
//
// Tests from_pm25(), from_pm10(), and category() — no hardware dependency.
// Run via:
//   mkdir build && cd build && cmake .. && make && ./test_aqi

#include "unity.h"
#include "aqi.hpp"

void setUp(void)    {}
void tearDown(void) {}

// ---- from_pm25: all six EPA breakpoint boundaries ----------------------------

// Boundary: Good (0 – 50 AQI, 0.0 – 12.0 µg/m³)
void test_pm25_zero(void)
{
    TEST_ASSERT_EQUAL_INT(0, Aqi::from_pm25(0.0f));
}

void test_pm25_good_midpoint(void)
{
    // 6.0 µg/m³ is exactly the midpoint of the Good range → AQI 25
    TEST_ASSERT_EQUAL_INT(25, Aqi::from_pm25(6.0f));
}

void test_pm25_good_ceiling(void)
{
    TEST_ASSERT_EQUAL_INT(50, Aqi::from_pm25(12.0f));
}

// Boundary: Moderate (51 – 100 AQI, 12.1 – 35.4 µg/m³)
void test_pm25_moderate_floor(void)
{
    TEST_ASSERT_EQUAL_INT(51, Aqi::from_pm25(12.1f));
}

void test_pm25_moderate_ceiling(void)
{
    TEST_ASSERT_EQUAL_INT(100, Aqi::from_pm25(35.4f));
}

// Boundary: Unhealthy for Sensitive Groups (101 – 150 AQI, 35.5 – 55.4 µg/m³)
void test_pm25_usg_floor(void)
{
    TEST_ASSERT_EQUAL_INT(101, Aqi::from_pm25(35.5f));
}

void test_pm25_usg_ceiling(void)
{
    TEST_ASSERT_EQUAL_INT(150, Aqi::from_pm25(55.4f));
}

// Boundary: Unhealthy (151 – 200 AQI, 55.5 – 150.4 µg/m³)
void test_pm25_unhealthy_floor(void)
{
    TEST_ASSERT_EQUAL_INT(151, Aqi::from_pm25(55.5f));
}

void test_pm25_unhealthy_ceiling(void)
{
    TEST_ASSERT_EQUAL_INT(200, Aqi::from_pm25(150.4f));
}

// Boundary: Very Unhealthy (201 – 300 AQI, 150.5 – 250.4 µg/m³)
void test_pm25_very_unhealthy_floor(void)
{
    TEST_ASSERT_EQUAL_INT(201, Aqi::from_pm25(150.5f));
}

void test_pm25_very_unhealthy_ceiling(void)
{
    TEST_ASSERT_EQUAL_INT(300, Aqi::from_pm25(250.4f));
}

// Boundary: Hazardous tier 1 (301 – 400 AQI, 250.5 – 350.4 µg/m³)
void test_pm25_hazardous1_floor(void)
{
    TEST_ASSERT_EQUAL_INT(301, Aqi::from_pm25(250.5f));
}

void test_pm25_hazardous1_ceiling(void)
{
    TEST_ASSERT_EQUAL_INT(400, Aqi::from_pm25(350.4f));
}

// Boundary: Hazardous tier 2 (401 – 500 AQI, 350.5 – 500.4 µg/m³)
void test_pm25_hazardous2_floor(void)
{
    TEST_ASSERT_EQUAL_INT(401, Aqi::from_pm25(350.5f));
}

void test_pm25_hazardous2_ceiling(void)
{
    TEST_ASSERT_EQUAL_INT(500, Aqi::from_pm25(500.4f));
}

// Clamp tests
void test_pm25_above_max_clamped(void)
{
    TEST_ASSERT_EQUAL_INT(500, Aqi::from_pm25(600.0f));
}

void test_pm25_negative_clamped(void)
{
    TEST_ASSERT_EQUAL_INT(0, Aqi::from_pm25(-5.0f));
}


// ---- from_pm10: representative breakpoints -----------------------------------

// Good (0 – 50 AQI, 0 – 54 µg/m³)
void test_pm10_zero(void)
{
    TEST_ASSERT_EQUAL_INT(0, Aqi::from_pm10(0.0f));
}

void test_pm10_good_midpoint(void)
{
    // 27 µg/m³ = 50 * 27/54 = exactly 25
    TEST_ASSERT_EQUAL_INT(25, Aqi::from_pm10(27.0f));
}

void test_pm10_good_ceiling(void)
{
    TEST_ASSERT_EQUAL_INT(50, Aqi::from_pm10(54.0f));
}

// Moderate (51 – 100 AQI, 55 – 154 µg/m³)
void test_pm10_moderate_floor(void)
{
    TEST_ASSERT_EQUAL_INT(51, Aqi::from_pm10(55.0f));
}

void test_pm10_moderate_ceiling(void)
{
    TEST_ASSERT_EQUAL_INT(100, Aqi::from_pm10(154.0f));
}

// Unhealthy for Sensitive Groups (101 – 150 AQI, 155 – 254 µg/m³)
void test_pm10_usg_floor(void)
{
    TEST_ASSERT_EQUAL_INT(101, Aqi::from_pm10(155.0f));
}

void test_pm10_usg_ceiling(void)
{
    TEST_ASSERT_EQUAL_INT(150, Aqi::from_pm10(254.0f));
}

// Unhealthy (151 – 200 AQI, 255 – 354 µg/m³)
void test_pm10_unhealthy_floor(void)
{
    TEST_ASSERT_EQUAL_INT(151, Aqi::from_pm10(255.0f));
}

void test_pm10_unhealthy_ceiling(void)
{
    TEST_ASSERT_EQUAL_INT(200, Aqi::from_pm10(354.0f));
}

// Beyond the last breakpoint → 500
void test_pm10_above_max_clamped(void)
{
    TEST_ASSERT_EQUAL_INT(500, Aqi::from_pm10(700.0f));
}


// ---- category: every named band ----------------------------------------------

void test_category_good_lo(void)
{
    TEST_ASSERT_EQUAL_STRING("Good", Aqi::category(0));
}

void test_category_good_hi(void)
{
    TEST_ASSERT_EQUAL_STRING("Good", Aqi::category(50));
}

void test_category_moderate_lo(void)
{
    TEST_ASSERT_EQUAL_STRING("Moderate", Aqi::category(51));
}

void test_category_moderate_hi(void)
{
    TEST_ASSERT_EQUAL_STRING("Moderate", Aqi::category(100));
}

void test_category_usg_lo(void)
{
    TEST_ASSERT_EQUAL_STRING("Unhealthy for SG", Aqi::category(101));
}

void test_category_usg_hi(void)
{
    TEST_ASSERT_EQUAL_STRING("Unhealthy for SG", Aqi::category(150));
}

void test_category_unhealthy_lo(void)
{
    TEST_ASSERT_EQUAL_STRING("Unhealthy", Aqi::category(151));
}

void test_category_unhealthy_hi(void)
{
    TEST_ASSERT_EQUAL_STRING("Unhealthy", Aqi::category(200));
}

void test_category_very_unhealthy_lo(void)
{
    TEST_ASSERT_EQUAL_STRING("Very Unhealthy", Aqi::category(201));
}

void test_category_very_unhealthy_hi(void)
{
    TEST_ASSERT_EQUAL_STRING("Very Unhealthy", Aqi::category(300));
}

void test_category_hazardous_lo(void)
{
    TEST_ASSERT_EQUAL_STRING("Hazardous", Aqi::category(301));
}

void test_category_hazardous_hi(void)
{
    TEST_ASSERT_EQUAL_STRING("Hazardous", Aqi::category(500));
}


// ---- Runner -----------------------------------------------------------------

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_pm25_zero);
    RUN_TEST(test_pm25_good_midpoint);
    RUN_TEST(test_pm25_good_ceiling);
    RUN_TEST(test_pm25_moderate_floor);
    RUN_TEST(test_pm25_moderate_ceiling);
    RUN_TEST(test_pm25_usg_floor);
    RUN_TEST(test_pm25_usg_ceiling);
    RUN_TEST(test_pm25_unhealthy_floor);
    RUN_TEST(test_pm25_unhealthy_ceiling);
    RUN_TEST(test_pm25_very_unhealthy_floor);
    RUN_TEST(test_pm25_very_unhealthy_ceiling);
    RUN_TEST(test_pm25_hazardous1_floor);
    RUN_TEST(test_pm25_hazardous1_ceiling);
    RUN_TEST(test_pm25_hazardous2_floor);
    RUN_TEST(test_pm25_hazardous2_ceiling);
    RUN_TEST(test_pm25_above_max_clamped);
    RUN_TEST(test_pm25_negative_clamped);

    RUN_TEST(test_pm10_zero);
    RUN_TEST(test_pm10_good_midpoint);
    RUN_TEST(test_pm10_good_ceiling);
    RUN_TEST(test_pm10_moderate_floor);
    RUN_TEST(test_pm10_moderate_ceiling);
    RUN_TEST(test_pm10_usg_floor);
    RUN_TEST(test_pm10_usg_ceiling);
    RUN_TEST(test_pm10_unhealthy_floor);
    RUN_TEST(test_pm10_unhealthy_ceiling);
    RUN_TEST(test_pm10_above_max_clamped);

    RUN_TEST(test_category_good_lo);
    RUN_TEST(test_category_good_hi);
    RUN_TEST(test_category_moderate_lo);
    RUN_TEST(test_category_moderate_hi);
    RUN_TEST(test_category_usg_lo);
    RUN_TEST(test_category_usg_hi);
    RUN_TEST(test_category_unhealthy_lo);
    RUN_TEST(test_category_unhealthy_hi);
    RUN_TEST(test_category_very_unhealthy_lo);
    RUN_TEST(test_category_very_unhealthy_hi);
    RUN_TEST(test_category_hazardous_lo);
    RUN_TEST(test_category_hazardous_hi);

    return UNITY_END();
}
