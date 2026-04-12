#include "tasks.h"

#include "esp_err.h"
#include "esp_log.h"

static const char *TAG = "main";

extern "C" void app_main(void)
{
    esp_err_t err = app_tasks_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "app_tasks_start failed: %s", esp_err_to_name(err));
    }
    else {
        ESP_LOGI(TAG, "app_tasks_start succeeded");
    }
}
