#pragma once
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include <stddef.h>
#include <stdint.h>

typedef int i2c_port_t;
#define I2C_NUM_0 ((i2c_port_t)0)

typedef enum { I2C_MODE_MASTER = 1 } i2c_mode_t;
typedef enum { GPIO_PULLUP_ENABLE = 1 } gpio_pullup_t;

typedef struct {
    i2c_mode_t     mode;
    int            sda_io_num;
    int            scl_io_num;
    gpio_pullup_t  sda_pullup_en;
    gpio_pullup_t  scl_pullup_en;
    struct { uint32_t clk_speed; } master;
} i2c_config_t;

static inline esp_err_t i2c_param_config(i2c_port_t p, const i2c_config_t *c)
    { (void)p; (void)c; return ESP_OK; }

static inline esp_err_t i2c_driver_install(i2c_port_t p, i2c_mode_t m,
    size_t rx, size_t tx, int f)
    { (void)p; (void)m; (void)rx; (void)tx; (void)f; return ESP_OK; }

static inline esp_err_t i2c_master_write_to_device(i2c_port_t p, uint8_t a,
    const uint8_t *d, size_t l, TickType_t t)
    { (void)p; (void)a; (void)d; (void)l; (void)t; return ESP_OK; }

static inline esp_err_t i2c_master_write_read_device(i2c_port_t p, uint8_t a,
    const uint8_t *wr, size_t wl, uint8_t *rd, size_t rl, TickType_t t)
    { (void)p; (void)a; (void)wr; (void)wl; (void)rd; (void)rl; (void)t; return ESP_OK; }
