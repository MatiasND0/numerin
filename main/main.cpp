#include "tasks.h"

#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "main";

// --- GPIO toggle test (temporal) ---
#define TEST_GPIO_A GPIO_NUM_14
#define TEST_GPIO_B GPIO_NUM_15

static void gpio_toggle_task(void *arg) {
  // Configurar GPIO 20 y 21 como salida
  gpio_config_t io_conf = {};
  io_conf.pin_bit_mask = (1ULL << TEST_GPIO_A) | (1ULL << TEST_GPIO_B);
  io_conf.mode = GPIO_MODE_OUTPUT;
  io_conf.pull_up_en = GPIO_PULLUP_DISABLE;
  io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
  io_conf.intr_type = GPIO_INTR_DISABLE;
  gpio_config(&io_conf);

  bool state = false;
  while (true) {
    gpio_set_level(TEST_GPIO_A, state ? 1 : 0);
    gpio_set_level(TEST_GPIO_B, state ? 0 : 1); // fase opuesta
    ESP_LOGI(TAG, "GPIO20=%d  GPIO21=%d", state ? 1 : 0, state ? 0 : 1);
    state = !state;
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}
// ------------------------------------

extern "C" void app_main(void) {
  // --- Tarea principal (comentada mientras se prueba GPIO) ---
  // esp_err_t err = app_tasks_start();
  // if (err != ESP_OK) {
  //     ESP_LOGE(TAG, "app_tasks_start failed: %s", esp_err_to_name(err));
  // }
  // else {
  //     ESP_LOGI(TAG, "app_tasks_start succeeded");
  // }

  // Prueba temporal: toggle GPIO 20 y 21 cada 1 segundo
  xTaskCreate(gpio_toggle_task, "gpio_toggle", 2048, NULL, 5, NULL);
}
