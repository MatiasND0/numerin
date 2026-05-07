#pragma once

#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
	USB_HID_POWER_ACTIVE = 0,
	USB_HID_POWER_INACTIVE,
} usb_hid_power_state_t;

typedef void (*usb_hid_power_cb_t)(usb_hid_power_state_t state, void *ctx);

/**
 * Inicializa el driver USB HID (TinyUSB) como teclado.
 * Debe llamarse una sola vez al arranque.
 */
esp_err_t usb_hid_driver_init(void);

/**
 * Registra un callback para eventos de energia USB (activo/inactivo).
 * El callback debe ser liviano (no bloquear ni hacer IO pesado).
 */
void usb_hid_driver_register_power_callback(usb_hid_power_cb_t cb, void *ctx);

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

/**
 * Devuelve true si TinyUSB reporta estado suspendido.
 */
bool usb_hid_driver_is_suspended(void);

/**
 * Estado actual de energia USB (segun callbacks TinyUSB).
 */
usb_hid_power_state_t usb_hid_driver_get_power_state(void);

#ifdef __cplusplus
}
#endif
