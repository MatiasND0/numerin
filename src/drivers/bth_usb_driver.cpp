#include "bth_usb_driver.h"

extern "C" {
#include "hid_ble.h"
}

#include "esp_log.h"
#include "usb_hid_driver.h"

static const char *TAG = "bth_usb_driver";

esp_err_t bth_usb_driver_init(void) {
  /* Inicializar USB HID */
  esp_err_t usb_err = usb_hid_driver_init();
  if (usb_err != ESP_OK) {
    ESP_LOGW(TAG, "USB HID init failed: %s", esp_err_to_name(usb_err));
  }

  /* Inicializar BLE HID (puede no estar habilitado) */
  esp_err_t ble_err = hid_ble_init();
  if (ble_err == ESP_OK) {
    ESP_LOGI(TAG, "BLE HID init OK");
  }

  /* OK si al menos uno funciona */
  return (usb_err == ESP_OK || ble_err == ESP_OK) ? ESP_OK : usb_err;
}

esp_err_t bth_usb_driver_set_pairing_enabled(bool enabled) {
  return hid_ble_set_pairing_enabled(enabled);
}

bool bth_usb_driver_is_pairing_enabled(void) {
  return hid_ble_is_pairing_enabled();
}

bool bth_usb_driver_is_usb_connected(void) {
  return usb_hid_driver_is_mounted();
}

bool bth_usb_driver_is_connected(void) {
  /* USB tiene prioridad, si no BLE */
  if (usb_hid_driver_is_mounted())
    return true;
  return hid_ble_is_connected();
}

bool bth_usb_driver_is_ready(void) {
  if (usb_hid_driver_is_mounted())
    return true;
  return hid_ble_is_ready();
}

esp_err_t bth_usb_driver_send_scroll(int8_t wheel) {
  return hid_ble_send_scroll(wheel);
}

esp_err_t bth_usb_driver_send_scroll_usb(int8_t wheel) {
  (void)wheel;
  /* USB scroll no implementado aun */
  return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t bth_usb_driver_send_consumer(uint16_t usage) {
  return hid_ble_send_consumer(usage);
}

esp_err_t bth_usb_driver_send_consumer_usb(uint16_t usage) {
  return usb_hid_driver_send_consumer(usage);
}

esp_err_t bth_usb_driver_send_key(uint8_t keycode, uint8_t modifier) {
  return hid_ble_send_key(keycode, modifier);
}

esp_err_t bth_usb_driver_send_key_usb(uint8_t keycode, uint8_t modifier) {
  return usb_hid_driver_send_key(keycode, modifier);
}

esp_err_t bth_usb_driver_disconnect_ble(void) { return hid_ble_disconnect(); }
