set(MAIN_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../../main)
set(DRV_SRC  ${MAIN_SRC}/drivers)

idf_component_register(
    SRCS
        "${MAIN_SRC}/main.cpp"
        "${MAIN_SRC}/aqi.cpp"
        "${MAIN_SRC}/mqtt_publisher.cpp"
        "${DRV_SRC}/sensor_manager.cpp"
        "mock_sensors.cpp"
        "mock_device_id.cpp"
        "mock_i2c.cpp"
        "mock_wifi.cpp"
        "mock_esp_timer.cpp"
        "mock_gcov_exit.cpp"
    INCLUDE_DIRS
        "${CMAKE_CURRENT_SOURCE_DIR}/stubs"    # driver/i2c.h + driver/uart.h stubs FIRST
        "${CMAKE_CURRENT_SOURCE_DIR}"          # smoke app_config.h (shadows main/app_config.h)
        "${MAIN_SRC}"                          # main.cpp and app_config.h
        "${DRV_SRC}"                           # all driver headers
    WHOLE_ARCHIVE                              # ensures mock stubs (e.g. esp_timer_get_time)
                                               # are visible even after late MQTT extraction
)
