#include "led_model.h"

#include "led_driver.h"

esp_err_t led_model_init(led_model_t *model)
{
    if (!model) {
        return ESP_ERR_INVALID_ARG;
    }

    model->on = false;
    return led_driver_init();
}

void led_model_set(led_model_t *model, bool on)
{
    if (!model) {
        return;
    }

    model->on = on;
    led_driver_set(on);
}
