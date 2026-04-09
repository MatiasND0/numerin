#pragma once

#include <stdint.h>
#include "driver/spi_master.h"

void st7789_init(spi_device_handle_t spi);
void st7789_send_color(spi_device_handle_t spi, const uint16_t *data, int len);
void st7789_set_window(spi_device_handle_t spi, int x0, int y0, int x1, int y1);
