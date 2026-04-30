#include "hid_ble.h"

static bool s_pairing_enabled = false;

esp_err_t hid_ble_init(void) {
  s_pairing_enabled = false;
  return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t hid_ble_set_pairing_enabled(bool enabled) {
  s_pairing_enabled = enabled;
  return ESP_ERR_NOT_SUPPORTED;
}

bool hid_ble_is_pairing_enabled(void) { return s_pairing_enabled; }

bool hid_ble_is_connected(void) { return false; }

bool hid_ble_is_ready(void) { return false; }

esp_err_t hid_ble_send_scroll(int8_t wheel) {
  (void)wheel;
  return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t hid_ble_send_consumer(uint16_t usage) {
  (void)usage;
  return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t hid_ble_disconnect(void) { return ESP_ERR_NOT_SUPPORTED; }

esp_err_t hid_ble_send_key(uint8_t keycode, uint8_t modifier) {
  (void)keycode;
  (void)modifier;
  /* TODO: implementar reporte HID keyboard cuando BLE este activo */
  return ESP_ERR_NOT_SUPPORTED;
}
