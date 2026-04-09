#pragma once

#include <stdbool.h>

#include "esp_err.h"

typedef struct {
    bool on;
} led_model_t;

esp_err_t led_model_init(led_model_t *model);
void led_model_set(led_model_t *model, bool on);
