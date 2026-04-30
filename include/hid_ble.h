#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t hid_ble_init(void);
esp_err_t hid_ble_set_pairing_enabled(bool enabled);
bool hid_ble_is_pairing_enabled(void);
bool hid_ble_is_connected(void);
bool hid_ble_is_ready(void);
esp_err_t hid_ble_send_scroll(int8_t wheel);
esp_err_t hid_ble_send_consumer(uint16_t usage);
esp_err_t hid_ble_disconnect(void);
/**
 * Envia un keycode HID (press + release immediato).
 * @param keycode  Keycode HID USB (ej. 0x28 = Enter, 0x2C = Space).
 * @param modifier Modificadores (Shift=0x02, Ctrl=0x01, etc.). 0 = ninguno.
 */
esp_err_t hid_ble_send_key(uint8_t keycode, uint8_t modifier);

#ifdef __cplusplus
}
#endif
