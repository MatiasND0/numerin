#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t bth_usb_driver_init(void);
esp_err_t bth_usb_driver_set_pairing_enabled(bool enabled);
bool bth_usb_driver_is_pairing_enabled(void);
bool bth_usb_driver_is_usb_connected(void);
bool bth_usb_driver_is_connected(void);
bool bth_usb_driver_is_ready(void);
esp_err_t bth_usb_driver_send_scroll(int8_t wheel);
esp_err_t bth_usb_driver_send_scroll_usb(int8_t wheel);
esp_err_t bth_usb_driver_send_consumer(uint16_t usage);
esp_err_t bth_usb_driver_send_consumer_usb(uint16_t usage);
esp_err_t bth_usb_driver_send_key(uint8_t keycode, uint8_t modifier);
esp_err_t bth_usb_driver_send_key_usb(uint8_t keycode, uint8_t modifier);
esp_err_t bth_usb_driver_disconnect_ble(void);

#ifdef __cplusplus
}
#endif
