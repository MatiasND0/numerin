#include "encoder_driver.h"

#include "config.h"
#include "driver/gpio.h"

esp_err_t encoder_driver_init(void)
{
    const gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << CFG_PIN_ENC_A) | (1ULL << CFG_PIN_ENC_B) | (1ULL << CFG_PIN_ENC_SW),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    return gpio_config(&cfg);
}

int encoder_driver_get_level_a(void)
{
    return gpio_get_level((gpio_num_t)CFG_PIN_ENC_A) & 0x01;
}

int encoder_driver_get_level_b(void)
{
    return gpio_get_level((gpio_num_t)CFG_PIN_ENC_B) & 0x01;
}

int encoder_driver_get_level_sw(void)
{
    return gpio_get_level((gpio_num_t)CFG_PIN_ENC_SW) & 0x01;
}
