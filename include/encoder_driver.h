#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t encoder_driver_init(void);
int encoder_driver_get_level_a(void);
int encoder_driver_get_level_b(void);
int encoder_driver_get_level_sw(void);

#ifdef __cplusplus
}
#endif
