#include "hid_ble.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "sdkconfig.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "led_strip.h"
#include "nvs_flash.h"

#if !defined(CONFIG_GATTS_ENABLE) && defined(CONFIG_BT_GATTS_ENABLE)
#define CONFIG_GATTS_ENABLE CONFIG_BT_GATTS_ENABLE
#endif

#if CONFIG_BT_ENABLED && CONFIG_BT_BLE_ENABLED && CONFIG_BT_BLUEDROID_ENABLED && (CONFIG_GATTS_ENABLE)

#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_gap_ble_api.h"
#include "esp_gatts_api.h"
#include "esp_hid_common.h"
#include "esp_hidd.h"
#include "esp_hidd_gatts.h"

static const char *TAG = "hid_ble";

#if CONFIG_IDF_TARGET_ESP32S3
#define STATUS_LED_GPIO 21
#else
#define STATUS_LED_GPIO 2
#endif

#define AUTO_PAIRING_WINDOW_MS  (60 * 1000)
#define LED_BLINK_PERIOD_MS     250
#define LED_TASK_POLL_MS        50
#define LED_GREEN_HOLD_MS       2000

static const uint8_t s_mouse_report_map[] = {
    0x05, 0x01,  // Usage Page (Generic Desktop)
    0x09, 0x02,  // Usage (Mouse)
    0xA1, 0x01,  // Collection (Application)
    0x09, 0x01,  //   Usage (Pointer)
    0xA1, 0x00,  //   Collection (Physical)
    0x05, 0x09,  //     Usage Page (Button)
    0x19, 0x01,  //     Usage Min (Button 1)
    0x29, 0x03,  //     Usage Max (Button 3)
    0x15, 0x00,  //     Logical Min (0)
    0x25, 0x01,  //     Logical Max (1)
    0x95, 0x03,  //     Report Count (3)
    0x75, 0x01,  //     Report Size (1)
    0x81, 0x02,  //     Input (Data,Var,Abs)
    0x95, 0x01,  //     Report Count (1)
    0x75, 0x05,  //     Report Size (5)
    0x81, 0x03,  //     Input (Const,Var,Abs)
    0x05, 0x01,  //     Usage Page (Generic Desktop)
    0x09, 0x30,  //     Usage (X)
    0x09, 0x31,  //     Usage (Y)
    0x09, 0x38,  //     Usage (Wheel)
    0x15, 0x81,  //     Logical Min (-127)
    0x25, 0x7F,  //     Logical Max (127)
    0x75, 0x08,  //     Report Size (8)
    0x95, 0x03,  //     Report Count (3)
    0x81, 0x06,  //     Input (Data,Var,Rel)
    0xC0,        //   End Collection
    0xC0,        // End Collection
};

static esp_hid_raw_report_map_t s_report_maps[] = {
    {
        .data = s_mouse_report_map,
        .len = sizeof(s_mouse_report_map),
    },
};

static esp_hid_device_config_t s_hid_config = {
    .vendor_id = 0x303A,
    .product_id = 0x4001,
    .version = 0x0100,
    .device_name = "ESP32 HID Scroll",
    .manufacturer_name = "st7789-project",
    .serial_number = "enc-scroll-001",
    .report_maps = s_report_maps,
    .report_maps_len = 1,
};

typedef struct {
    esp_hidd_dev_t *dev;
    bool initialized;
    bool pairing_enabled;
    bool connected;
    bool adv_data_ready;
} hid_ble_state_t;

static hid_ble_state_t s_state = {
    .dev = NULL,
    .initialized = false,
    .pairing_enabled = false,
    .connected = false,
    .adv_data_ready = false,
};

static led_strip_handle_t s_led = NULL;
static TaskHandle_t s_pairing_led_task = NULL;
static int64_t s_pairing_deadline_us = 0;
static bool s_connection_green_pending = false;

static void status_led_set_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    if (!s_led) {
        return;
    }

    led_strip_set_pixel(s_led, 0, r, g, b);
    led_strip_refresh(s_led);
}

static void status_led_off(void)
{
    status_led_set_rgb(0, 0, 0);
}

static void status_led_init(void)
{
    if (s_led) {
        return;
    }

    led_strip_config_t strip_config = {
        .strip_gpio_num = STATUS_LED_GPIO,
        .max_leds = 1,
        .led_model = LED_MODEL_WS2812,
    };

    led_strip_rmt_config_t rmt_config = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 10 * 1000 * 1000,
    };

    esp_err_t err = led_strip_new_rmt_device(&strip_config, &rmt_config, &s_led);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "status LED init failed: %s", esp_err_to_name(err));
        s_led = NULL;
        return;
    }

    status_led_off();
}

static esp_err_t hid_ble_start_pairing_window(uint32_t window_ms)
{
    esp_err_t err = hid_ble_set_pairing_enabled(true);
    if (err != ESP_OK) {
        return err;
    }

    s_pairing_deadline_us = esp_timer_get_time() + ((int64_t)window_ms * 1000);
    ESP_LOGI(TAG, "Pairing enabled for %u ms", (unsigned)window_ms);
    return ESP_OK;
}

static void hid_ble_pairing_led_task(void *arg)
{
    (void)arg;
    bool blue_on = false;
    int64_t last_toggle_us = 0;

    for (;;) {
        int64_t now_us = esp_timer_get_time();

        if (s_connection_green_pending && s_state.connected) {
            s_connection_green_pending = false;
            status_led_set_rgb(64, 0, 0);
            vTaskDelay(pdMS_TO_TICKS(LED_GREEN_HOLD_MS));
            status_led_off();
            continue;
        }

        if (s_state.connected) {
            status_led_off();
            vTaskDelay(pdMS_TO_TICKS(LED_TASK_POLL_MS));
            continue;
        }

        if (s_state.pairing_enabled && s_pairing_deadline_us > 0) {
            if (now_us >= s_pairing_deadline_us) {
                s_pairing_deadline_us = 0;
                hid_ble_set_pairing_enabled(false);
                status_led_off();
                ESP_LOGI(TAG, "Pairing window expired");
            } else {
                if ((now_us - last_toggle_us) >= (LED_BLINK_PERIOD_MS * 1000LL)) {
                    blue_on = !blue_on;
                    if (blue_on) {
                        status_led_set_rgb(0, 0, 64);
                    } else {
                        status_led_off();
                    }
                    last_toggle_us = now_us;
                }
            }
        } else {
            blue_on = false;
            status_led_off();
        }

        vTaskDelay(pdMS_TO_TICKS(LED_TASK_POLL_MS));
    }
}

static esp_err_t hid_ble_start_advertising(void)
{
    static esp_ble_adv_params_t adv_params = {
        .adv_int_min = 0x20,
        .adv_int_max = 0x30,
        .adv_type = ADV_TYPE_IND,
        .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
        .channel_map = ADV_CHNL_ALL,
        .adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
    };

    if (!s_state.initialized || !s_state.adv_data_ready || s_state.connected || !s_state.pairing_enabled) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t err = esp_ble_gap_start_advertising(&adv_params);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "BLE advertising started");
    } else if (err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "BLE advertising start failed: %s", esp_err_to_name(err));
    }
    return err;
}

static esp_err_t hid_ble_stop_advertising(void)
{
    if (!s_state.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t err = esp_ble_gap_stop_advertising();
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "BLE advertising stopped");
    } else if (err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "BLE advertising stop failed: %s", esp_err_to_name(err));
    }
    return err;
}

static void hid_ble_hidd_event_cb(void *handler_args, esp_event_base_t base, int32_t id, void *event_data)
{
    (void)handler_args;
    (void)base;
    esp_hidd_event_t event = (esp_hidd_event_t)id;
    esp_hidd_event_data_t *param = (esp_hidd_event_data_t *)event_data;

    switch (event) {
    case ESP_HIDD_START_EVENT:
        ESP_LOGI(TAG, "HID started");
        if (s_state.pairing_enabled) {
            hid_ble_start_advertising();
        }
        break;
    case ESP_HIDD_CONNECT_EVENT:
        s_state.connected = true;
        s_connection_green_pending = true;
        s_pairing_deadline_us = 0;
        ESP_LOGI(TAG, "HID connected");
        break;
    case ESP_HIDD_DISCONNECT_EVENT:
        s_state.connected = false;
        ESP_LOGI(TAG,
                 "HID disconnected reason=%d",
                 param ? param->disconnect.reason : -1);
        if (s_state.pairing_enabled) {
            hid_ble_start_advertising();
        }
        break;
    case ESP_HIDD_PROTOCOL_MODE_EVENT:
        ESP_LOGI(TAG,
                 "HID protocol map=%u mode=%s",
                 (unsigned)param->protocol_mode.map_index,
                 param->protocol_mode.protocol_mode ? "REPORT" : "BOOT");
        break;
    case ESP_HIDD_STOP_EVENT:
        ESP_LOGI(TAG, "HID stopped");
        break;
    default:
        break;
    }
}

static void hid_ble_gap_cb(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param)
{
    switch (event) {
    case ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT:
        s_state.adv_data_ready = true;
        ESP_LOGI(TAG, "BLE adv data configured");
        if (s_state.pairing_enabled && !s_state.connected) {
            hid_ble_start_advertising();
        }
        break;
    case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
        if (param->adv_start_cmpl.status != ESP_BT_STATUS_SUCCESS) {
            ESP_LOGW(TAG, "BLE adv start status=%d", param->adv_start_cmpl.status);
        }
        break;
    case ESP_GAP_BLE_ADV_STOP_COMPLETE_EVT:
        if (param->adv_stop_cmpl.status != ESP_BT_STATUS_SUCCESS) {
            ESP_LOGW(TAG, "BLE adv stop status=%d", param->adv_stop_cmpl.status);
        }
        break;
    case ESP_GAP_BLE_SEC_REQ_EVT:
        esp_ble_gap_security_rsp(param->ble_security.ble_req.bd_addr, true);
        break;
    case ESP_GAP_BLE_AUTH_CMPL_EVT:
        if (param->ble_security.auth_cmpl.success) {
            ESP_LOGI(TAG, "BLE auth success");
        } else {
            ESP_LOGW(TAG, "BLE auth failed: 0x%x", param->ble_security.auth_cmpl.fail_reason);
        }
        break;
    default:
        break;
    }
}

static esp_err_t hid_ble_init_nvs(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    return err;
}

static esp_err_t hid_ble_init_stack(void)
{
    esp_err_t err = hid_ble_init_nvs();
    if (err != ESP_OK) {
        return err;
    }

    err = esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }

    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
#if CONFIG_IDF_TARGET_ESP32
    bt_cfg.mode = ESP_BT_MODE_BLE;
#endif

    err = esp_bt_controller_init(&bt_cfg);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }

    err = esp_bt_controller_enable(ESP_BT_MODE_BLE);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }

    esp_bluedroid_config_t bluedroid_cfg = BT_BLUEDROID_INIT_CONFIG_DEFAULT();
    err = esp_bluedroid_init_with_cfg(&bluedroid_cfg);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }

    err = esp_bluedroid_enable();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }

    return ESP_OK;
}

static esp_err_t hid_ble_configure_gap(const char *device_name)
{
    esp_err_t err = esp_ble_gap_register_callback(hid_ble_gap_cb);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }

    const uint8_t hid_service_uuid128[] = {
        0xFB, 0x34, 0x9B, 0x5F, 0x80, 0x00, 0x00, 0x80,
        0x00, 0x10, 0x00, 0x00, 0x12, 0x18, 0x00, 0x00,
    };

    esp_ble_adv_data_t adv_data = {
        .set_scan_rsp = false,
        .include_name = true,
        .include_txpower = true,
        .min_interval = 0x0006,
        .max_interval = 0x0010,
        .appearance = ESP_HID_APPEARANCE_MOUSE,
        .manufacturer_len = 0,
        .p_manufacturer_data = NULL,
        .service_data_len = 0,
        .p_service_data = NULL,
        .service_uuid_len = sizeof(hid_service_uuid128),
        .p_service_uuid = (uint8_t *)hid_service_uuid128,
        .flag = ESP_BLE_ADV_FLAG_GEN_DISC | ESP_BLE_ADV_FLAG_BREDR_NOT_SPT,
    };

    esp_ble_auth_req_t auth_req = ESP_LE_AUTH_REQ_SC_BOND;
    esp_ble_io_cap_t io_cap = ESP_IO_CAP_NONE;
    uint8_t init_key = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
    uint8_t rsp_key = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
    uint8_t key_size = 16;

    err = esp_ble_gap_set_security_param(ESP_BLE_SM_AUTHEN_REQ_MODE, &auth_req, sizeof(auth_req));
    if (err != ESP_OK) {
        return err;
    }
    err = esp_ble_gap_set_security_param(ESP_BLE_SM_IOCAP_MODE, &io_cap, sizeof(io_cap));
    if (err != ESP_OK) {
        return err;
    }
    err = esp_ble_gap_set_security_param(ESP_BLE_SM_SET_INIT_KEY, &init_key, sizeof(init_key));
    if (err != ESP_OK) {
        return err;
    }
    err = esp_ble_gap_set_security_param(ESP_BLE_SM_SET_RSP_KEY, &rsp_key, sizeof(rsp_key));
    if (err != ESP_OK) {
        return err;
    }
    err = esp_ble_gap_set_security_param(ESP_BLE_SM_MAX_KEY_SIZE, &key_size, sizeof(key_size));
    if (err != ESP_OK) {
        return err;
    }

    err = esp_ble_gap_set_device_name(device_name);
    if (err != ESP_OK) {
        return err;
    }

    err = esp_ble_gap_config_adv_data(&adv_data);
    if (err != ESP_OK) {
        return err;
    }

    return ESP_OK;
}

esp_err_t hid_ble_init(void)
{
    if (s_state.initialized) {
        return ESP_OK;
    }

    esp_err_t err = hid_ble_init_stack();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "stack init failed: %s", esp_err_to_name(err));
        return err;
    }

    err = hid_ble_configure_gap(s_hid_config.device_name);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "GAP config failed: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_ble_gatts_register_callback(esp_hidd_gatts_event_handler);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "GATTS cb register failed: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_hidd_dev_init(&s_hid_config, ESP_HID_TRANSPORT_BLE, hid_ble_hidd_event_cb, &s_state.dev);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HID init failed: %s", esp_err_to_name(err));
        return err;
    }

    s_state.initialized = true;
    status_led_init();

    if (s_pairing_led_task == NULL) {
        BaseType_t task_ok = xTaskCreate(hid_ble_pairing_led_task,
                                         "hid_ble_pair_led",
                                         3072,
                                         NULL,
                                         4,
                                         &s_pairing_led_task);
        if (task_ok != pdPASS) {
            ESP_LOGW(TAG, "Could not create pairing LED task");
        }
    }

    esp_err_t pair_err = hid_ble_start_pairing_window(AUTO_PAIRING_WINDOW_MS);
    if (pair_err != ESP_OK) {
        ESP_LOGW(TAG, "Auto pairing start failed: %s", esp_err_to_name(pair_err));
    }

    ESP_LOGI(TAG, "BLE HID initialized");
    return ESP_OK;
}

esp_err_t hid_ble_set_pairing_enabled(bool enabled)
{
    if (!s_state.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    s_state.pairing_enabled = enabled;
    if (!enabled) {
        s_pairing_deadline_us = 0;
    }
    if (enabled) {
        esp_err_t err = hid_ble_start_advertising();
        if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
            return err;
        }
        return ESP_OK;
    }

    esp_err_t err = hid_ble_stop_advertising();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }
    return ESP_OK;
}

bool hid_ble_is_pairing_enabled(void)
{
    return s_state.pairing_enabled;
}

bool hid_ble_is_connected(void)
{
    return s_state.connected;
}

bool hid_ble_is_ready(void)
{
    return s_state.initialized;
}

esp_err_t hid_ble_send_scroll(int8_t wheel)
{
    if (!s_state.initialized || !s_state.dev || !s_state.connected || wheel == 0) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t report[4] = { 0, 0, 0, (uint8_t)wheel };
    return esp_hidd_dev_input_set(s_state.dev, 0, 0, report, sizeof(report));
}

#else

esp_err_t hid_ble_init(void)
{
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t hid_ble_set_pairing_enabled(bool enabled)
{
    (void)enabled;
    return ESP_ERR_NOT_SUPPORTED;
}

bool hid_ble_is_pairing_enabled(void)
{
    return false;
}

bool hid_ble_is_connected(void)
{
    return false;
}

bool hid_ble_is_ready(void)
{
    return false;
}

esp_err_t hid_ble_send_scroll(int8_t wheel)
{
    (void)wheel;
    return ESP_ERR_NOT_SUPPORTED;
}

#endif
