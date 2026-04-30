#pragma once

#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Inicializa el driver USB HID (TinyUSB) como teclado.
 * Debe llamarse una sola vez al arranque.
 */
esp_err_t usb_hid_driver_init(void);

/**
 * Envia un keypress + release de un keycode HID.
 * @param keycode  USB HID Usage ID (Keyboard/Keypad page).
 * @param modifier Byte de modificadores (0x01=CtrlL, 0x02=ShiftL, etc.).
 * @return ESP_OK si se envio correctamente.
 */
esp_err_t usb_hid_driver_send_key(uint8_t keycode, uint8_t modifier);
esp_err_t usb_hid_driver_send_consumer(uint16_t usage);

/**
 * Devuelve true si el host USB esta conectado (dispositivo montado).
 */
bool usb_hid_driver_is_mounted(void);

#ifdef __cplusplus
}
#endif
