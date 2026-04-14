#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Inicializa el driver del LED (backlight + WS2812 RGB onboard).
 */
esp_err_t led_driver_init(void);

/**
 * Control de backlight del display.
 */
void led_driver_set(bool on);

/**
 * Setea color del LED RGB onboard WS2812 (0-255 por canal).
 */
void led_driver_set_rgb(uint8_t r, uint8_t g, uint8_t b);

#ifdef __cplusplus
}
#endif
