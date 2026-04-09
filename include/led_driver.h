#pragma once

#include <stdbool.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t led_driver_init(void);
void led_driver_set(bool on);

#ifdef __cplusplus
}
#endif
