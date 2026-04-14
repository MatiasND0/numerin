#include "bth_usb_driver.h"

extern "C" {
#include "hid_ble.h"
}

#if __has_include("driver/usb_serial_jtag.h")
#include "driver/usb_serial_jtag.h"
#define BTH_USB_HAS_USB_SERIAL_JTAG 1
#else
#define BTH_USB_HAS_USB_SERIAL_JTAG 0
#endif

esp_err_t bth_usb_driver_init(void) { return hid_ble_init(); }

esp_err_t bth_usb_driver_set_pairing_enabled(bool enabled) {
  return hid_ble_set_pairing_enabled(enabled);
}

bool bth_usb_driver_is_pairing_enabled(void) {
  return hid_ble_is_pairing_enabled();
}

bool bth_usb_driver_is_usb_connected(void) {
#if BTH_USB_HAS_USB_SERIAL_JTAG
  return usb_serial_jtag_is_connected();
#else
  return false;
#endif
}

bool bth_usb_driver_is_connected(void) { return hid_ble_is_connected(); }

bool bth_usb_driver_is_ready(void) { return hid_ble_is_ready(); }

esp_err_t bth_usb_driver_send_scroll(int8_t wheel) {
  return hid_ble_send_scroll(wheel);
}

esp_err_t bth_usb_driver_send_scroll_usb(int8_t wheel) {
  (void)wheel;
  return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t bth_usb_driver_send_key(uint8_t keycode, uint8_t modifier) {
  return hid_ble_send_key(keycode, modifier);
}

esp_err_t bth_usb_driver_send_key_usb(uint8_t keycode, uint8_t modifier) {
  (void)keycode;
  (void)modifier;
  /* TODO: USB HID keyboard report */
  return ESP_ERR_NOT_SUPPORTED;
}
