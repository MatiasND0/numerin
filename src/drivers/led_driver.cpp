#include "led_driver.h"

#include "driver/gpio.h"

#include "config.h"

esp_err_t led_driver_init(void)
{
    gpio_set_direction((gpio_num_t)CFG_PIN_BL, GPIO_MODE_OUTPUT);
    return ESP_OK;
}

void led_driver_set(bool on)
{
    gpio_set_level((gpio_num_t)CFG_PIN_BL, on ? 1 : 0);
}
