#pragma once

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

#include "driver/spi_master.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t st7789_driver_init(spi_device_handle_t *out_spi);
void st7789_driver_set_window(spi_device_handle_t spi, int x0, int y0, int x1, int y1);
esp_err_t st7789_driver_write_bytes(spi_device_handle_t spi, const uint8_t *data, size_t len_bytes);
void st7789_driver_backlight(bool on);

#ifdef __cplusplus
}
#endif
