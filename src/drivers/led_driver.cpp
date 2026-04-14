#include "led_driver.h"

#include "config.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "led_strip.h"

static const char *TAG = "led_driver";
static led_strip_handle_t s_strip = NULL;

esp_err_t led_driver_init(void) {
  /* Backlight */
  gpio_set_direction((gpio_num_t)CFG_PIN_BL, GPIO_MODE_OUTPUT);

  /* WS2812 RGB LED onboard */
  led_strip_config_t strip_cfg = {
      .strip_gpio_num = CFG_PIN_LED_RGB,
      .max_leds = 1,
      .led_model = LED_MODEL_WS2812,
      .color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB,
      .flags =
          {
              .invert_out = false,
          },
  };

  led_strip_rmt_config_t rmt_cfg = {
      .clk_src = RMT_CLK_SRC_DEFAULT,
      .resolution_hz = 10000000, /* 10 MHz */
      .mem_block_symbols = 64,
      .flags =
          {
              .with_dma = false,
          },
  };

  esp_err_t err = led_strip_new_rmt_device(&strip_cfg, &rmt_cfg, &s_strip);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "led_strip_new_rmt_device failed: %s (LED RGB no disponible)",
             esp_err_to_name(err));
    s_strip = NULL;
  } else {
    /* Apagar LED al inicio */
    led_strip_clear(s_strip);
    ESP_LOGI(TAG, "LED RGB WS2812 en GPIO%d OK", CFG_PIN_LED_RGB);
  }

  return ESP_OK;
}

void led_driver_set(bool on) {
  gpio_set_level((gpio_num_t)CFG_PIN_BL, on ? 1 : 0);
}

void led_driver_set_rgb(uint8_t r, uint8_t g, uint8_t b) {
  if (!s_strip)
    return;
  /* Brillo bajo para no encandilar (~10%) */
  led_strip_set_pixel(s_strip, 0, r / 10, g / 10, b / 10);
  led_strip_refresh(s_strip);
}
