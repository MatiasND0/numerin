#include "hid_ble.h"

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
