#include "usb_hid_driver.h"

#include "class/hid/hid_device.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tinyusb.h"

static const char *TAG = "usb_hid_driver";

static volatile usb_hid_power_state_t s_power_state =
    USB_HID_POWER_INACTIVE;
static usb_hid_power_cb_t s_power_cb = nullptr;
static void *s_power_cb_ctx = nullptr;

static void usb_hid_driver_notify_power_state(usb_hid_power_state_t state) {
  if (s_power_state == state) {
    return;
  }

  s_power_state = state;
  if (s_power_cb) {
    s_power_cb(state, s_power_cb_ctx);
  }
}

/************* TinyUSB descriptors ****************/

#define TUSB_DESC_TOTAL_LEN                                                    \
  (TUD_CONFIG_DESC_LEN + CFG_TUD_HID * TUD_HID_DESC_LEN)

enum {
  REPORT_ID_KEYBOARD = 1,
  REPORT_ID_CONSUMER = 2,
};

const uint8_t hid_report_descriptor[] = {
    TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(REPORT_ID_KEYBOARD)),
    HID_USAGE_PAGE(HID_USAGE_PAGE_CONSUMER),
    HID_USAGE(HID_USAGE_CONSUMER_CONTROL),
    HID_COLLECTION(HID_COLLECTION_APPLICATION),
        HID_REPORT_ID(REPORT_ID_CONSUMER)
        HID_LOGICAL_MIN(0x00),
        HID_LOGICAL_MAX_N(0x03FF, 2),
        HID_USAGE_MIN(0x00),
        HID_USAGE_MAX_N(0x03FF, 2),
        HID_REPORT_SIZE(16),
        HID_REPORT_COUNT(1),
        HID_INPUT(HID_DATA | HID_ARRAY | HID_ABSOLUTE),
    HID_COLLECTION_END,
};

const char *hid_string_descriptor[5] = {
    (char[]){0x09, 0x04}, // 0: English
    "Numerin",            // 1: Manufacturer
    "Numerin Keyboard",   // 2: Product
    "000001",             // 3: Serial
    "HID Keyboard",       // 4: HID Interface
};

static const uint8_t hid_configuration_descriptor[] = {
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, TUSB_DESC_TOTAL_LEN,
                          TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 100),
    TUD_HID_DESCRIPTOR(0, 4, false, sizeof(hid_report_descriptor), 0x81, 16,
                       10),
};

/********* TinyUSB HID callbacks (obligatorios) ***************/

uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance) {
  (void)instance;
  return hid_report_descriptor;
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id,
                               hid_report_type_t report_type, uint8_t *buffer,
                               uint16_t reqlen) {
  (void)instance;
  (void)report_id;
  (void)report_type;
  (void)buffer;
  (void)reqlen;
  return 0;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id,
                           hid_report_type_t report_type, uint8_t const *buffer,
                           uint16_t bufsize) {
  (void)instance;
  (void)report_id;
  (void)report_type;
  (void)buffer;
  (void)bufsize;
}

void tud_mount_cb(void) {
  usb_hid_driver_notify_power_state(USB_HID_POWER_ACTIVE);
}

void tud_umount_cb(void) {
  usb_hid_driver_notify_power_state(USB_HID_POWER_INACTIVE);
}

void tud_suspend_cb(bool remote_wakeup_en) {
  (void)remote_wakeup_en;
  usb_hid_driver_notify_power_state(USB_HID_POWER_INACTIVE);
}

void tud_resume_cb(void) {
  usb_hid_driver_notify_power_state(USB_HID_POWER_ACTIVE);
}

/********* Driver API ***************/

esp_err_t usb_hid_driver_init(void) {
  ESP_LOGI(TAG, "Inicializando TinyUSB HID keyboard...");

  const tinyusb_config_t tusb_cfg = {
      .device_descriptor = NULL,
      .string_descriptor = hid_string_descriptor,
      .string_descriptor_count =
          sizeof(hid_string_descriptor) / sizeof(hid_string_descriptor[0]),
      .external_phy = false,
#if (TUD_OPT_HIGH_SPEED)
      .fs_configuration_descriptor = hid_configuration_descriptor,
      .hs_configuration_descriptor = hid_configuration_descriptor,
      .qualifier_descriptor = NULL,
#else
      .configuration_descriptor = hid_configuration_descriptor,
#endif
      .self_powered = false,
      .vbus_monitor_io = -1,
  };

  esp_err_t err = tinyusb_driver_install(&tusb_cfg);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "tinyusb_driver_install failed: %s", esp_err_to_name(err));
    return err;
  }

  s_power_state = (tud_mounted() && !tud_suspended())
                      ? USB_HID_POWER_ACTIVE
                      : USB_HID_POWER_INACTIVE;

  ESP_LOGI(TAG, "TinyUSB HID keyboard OK");
  return ESP_OK;
}

void usb_hid_driver_register_power_callback(usb_hid_power_cb_t cb, void *ctx) {
  s_power_cb = cb;
  s_power_cb_ctx = ctx;
}

esp_err_t usb_hid_driver_send_key(uint8_t keycode, uint8_t modifier) {
  if (!tud_mounted()) {
    return ESP_ERR_INVALID_STATE;
  }

  if (!tud_hid_ready()) {
    return ESP_ERR_NOT_FINISHED;
  }

  /* Press: enviar keycode */
  uint8_t keycodes[6] = {keycode, 0, 0, 0, 0, 0};
  bool ok = tud_hid_keyboard_report(REPORT_ID_KEYBOARD, modifier, keycodes);
  if (!ok) {
    ESP_LOGW(TAG, "keyboard_report (press) failed");
    return ESP_FAIL;
  }

  /* Espera breve para que el host procese el press */
  vTaskDelay(pdMS_TO_TICKS(10));

  /* Release: enviar reporte vacio */
  ok = tud_hid_keyboard_report(REPORT_ID_KEYBOARD, 0, NULL);
  if (!ok) {
    ESP_LOGW(TAG, "keyboard_report (release) failed");
    return ESP_FAIL;
  }

  return ESP_OK;
}

esp_err_t usb_hid_driver_send_consumer(uint16_t usage) {
  if (!tud_mounted()) {
    return ESP_ERR_INVALID_STATE;
  }

  if (!tud_hid_ready()) {
    return ESP_ERR_NOT_FINISHED;
  }

  bool ok = tud_hid_report(REPORT_ID_CONSUMER, &usage, sizeof(usage));
  if (!ok) {
    ESP_LOGW(TAG, "consumer_report (press) failed");
    return ESP_FAIL;
  }

  vTaskDelay(pdMS_TO_TICKS(8));

  usage = 0;
  ok = tud_hid_report(REPORT_ID_CONSUMER, &usage, sizeof(usage));
  if (!ok) {
    ESP_LOGW(TAG, "consumer_report (release) failed");
    return ESP_FAIL;
  }

  return ESP_OK;
}

bool usb_hid_driver_is_mounted(void) { return tud_mounted(); }

bool usb_hid_driver_is_suspended(void) { return tud_suspended(); }

usb_hid_power_state_t usb_hid_driver_get_power_state(void) {
  return s_power_state;
}
