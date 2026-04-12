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

#ifdef __cplusplus
}
#endif
