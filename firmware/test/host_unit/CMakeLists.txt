cmake_minimum_required(VERSION 3.16)
project(host_unit_tests CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_C_STANDARD   11)

# ---- Locate Unity (prefer IDF copy, no network required) ----
set(_UNITY_SEARCH_PATHS
    "$ENV{IDF_PATH}/components/unity/unity/src"
    "$ENV{IDF_PATH}/components/unity/src"
)
find_file(UNITY_C_FILE unity.c PATHS ${_UNITY_SEARCH_PATHS} NO_DEFAULT_PATH)
find_path(UNITY_INCLUDE_DIR unity.h PATHS ${_UNITY_SEARCH_PATHS} NO_DEFAULT_PATH)

if(NOT UNITY_C_FILE OR NOT UNITY_INCLUDE_DIR)
    message(FATAL_ERROR
        "Unity not found. Set IDF_PATH or run: source ~/esp/esp-idf/export.sh")
endif()
message(STATUS "Unity: ${UNITY_C_FILE}")

# ---- Paths ----
set(STUB_DIR ${CMAKE_CURRENT_SOURCE_DIR}/stubs)
set(MAIN_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../main)
set(DRV_DIR  ${MAIN_DIR}/drivers)

# ---- Test executables ----

# test_scd40: SCD40 CRC and measurement decoding
add_executable(test_scd40
    test_scd40.cpp
    ${DRV_DIR}/scd40.cpp
    ${DRV_DIR}/i2c_bus.cpp
    ${UNITY_C_FILE}
)

# Stubs must come before DRV_DIR so our esp_err.h etc. shadow IDF headers.
# Stubs also come before UNITY_INCLUDE_DIR so unity_config.h is our no-op stub.
target_include_directories(test_scd40 PRIVATE
    ${STUB_DIR}
    ${UNITY_INCLUDE_DIR}
    ${MAIN_DIR}   # event_bus.hpp and sensor_events.hpp live here
    ${DRV_DIR}
)

target_compile_options(test_scd40 PRIVATE
    -Wall
    -Wno-unused-variable      # TAG is silenced by no-op log macros
    -Wno-unused-parameter
)

# test_aqi: EPA AQI pure functions (no hardware dependency, no stubs needed)
add_executable(test_aqi
    test_aqi.cpp
    ${MAIN_DIR}/aqi.cpp
    ${UNITY_C_FILE}
)

target_include_directories(test_aqi PRIVATE
    ${STUB_DIR}           # unity_config.h (no-op host override)
    ${UNITY_INCLUDE_DIR}
    ${MAIN_DIR}           # aqi.hpp
)

target_compile_options(test_aqi PRIVATE
    -Wall
    -Wno-unused-parameter
)

# test_device_id: UUID v5 generation from MAC (no hardware dependency)
add_executable(test_device_id
    test_device_id.cpp
    ${MAIN_DIR}/device_id.cpp
    ${UNITY_C_FILE}
)

target_include_directories(test_device_id PRIVATE
    ${STUB_DIR}           # esp_efuse.h, esp_efuse_table.h stubs
    ${UNITY_INCLUDE_DIR}
    ${MAIN_DIR}           # device_id.hpp
)

target_compile_options(test_device_id PRIVATE
    -Wall
    -Wno-unused-parameter
)

# ---- CTest ----
enable_testing()
add_test(NAME scd40     COMMAND test_scd40)
add_test(NAME aqi       COMMAND test_aqi)
add_test(NAME device_id COMMAND test_device_id)

# ---- Code coverage (opt-in: cmake -DCOVERAGE=ON ..) ----
option(COVERAGE "Build with gcov/lcov code coverage instrumentation" OFF)
if(COVERAGE)
    target_compile_options(test_scd40 PRIVATE --coverage)
    target_link_options(test_scd40 PRIVATE --coverage)
    target_compile_options(test_aqi PRIVATE --coverage)
    target_link_options(test_aqi PRIVATE --coverage)
    target_compile_options(test_device_id PRIVATE --coverage)
    target_link_options(test_device_id PRIVATE --coverage)

    find_program(LCOV_EXE  lcov  REQUIRED)
    find_program(GENHTML_EXE genhtml REQUIRED)

    add_custom_target(coverage
        COMMENT "Generating coverage report"
        # Run all test executables to populate .gcda files
        COMMAND test_scd40
        COMMAND test_aqi
        COMMAND test_device_id
        # Capture counters from this build tree (covers both executables)
        COMMAND ${LCOV_EXE} --capture
                            --directory ${CMAKE_CURRENT_BINARY_DIR}
                            --output-file coverage_raw.info
                            --rc branch_coverage=1
        # Strip Unity framework and stubs — only report on our driver code
        COMMAND ${LCOV_EXE} --remove coverage_raw.info
                            "*/unity/*" "*/stubs/*"
                            --output-file coverage.info
                            --rc branch_coverage=1
        # HTML report
        COMMAND ${GENHTML_EXE} coverage.info
                               --output-directory coverage_html
                               --branch-coverage
                               --title "Stage-1 host unit tests"
        COMMAND ${CMAKE_COMMAND} -E echo
                "Coverage report: ${CMAKE_CURRENT_BINARY_DIR}/coverage_html/index.html"
        DEPENDS test_scd40 test_aqi test_device_id
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    )
endif()
