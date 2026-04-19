#pragma once

#include "config.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Keymap por defecto para teclado numerico 5x4.
 * Fila 0 = fila superior, Columna 0 = columna izquierda.
 *
 *  Col:   0      1      2      3
 * Row 0: [Esc]  [/]    [*]    [-]
 * Row 1: [7]    [8]    [9]    [+]
 * Row 2: [4]    [5]    [6]    [+] (span, mismo keycode)
 * Row 3: [1]    [2]    [3]    [Enter]
 * Row 4: [0]    [0]    [.]    [Enter] (span, mismo keycode)
 *
 * Los keycodes usan valores ASCII imprimibles para teclas simples
 * y valores de control (<32) para teclas especiales:
 *   0x1B = Escape
 *   0x0D = Enter
 *   0x00 = sin asignar
 */
#define MATRIX_KEY_ESC 0x1B
#define MATRIX_KEY_ENTER 0x0D
#define MATRIX_KEY_ACTION 0x01
#define MATRIX_KEY_NONE 0x00
#define MATRIX_KEY_EQUAL 0x3D

typedef struct {
  /* Estado logico por tecla: true = presionada */
  bool keys[CFG_MATRIX_ROWS][CFG_MATRIX_COLS];
  /* Keymap ASCII/control */
  uint8_t keymap[CFG_MATRIX_ROWS][CFG_MATRIX_COLS];
} matrix_model_t;

/** Inicializa el modelo con el keymap por defecto. */
void matrix_model_init(matrix_model_t *model);

/**
 * Actualiza el estado de una tecla en el modelo.
 * Llamar desde el callback del driver.
 */
void matrix_model_update(matrix_model_t *model, uint8_t row, uint8_t col,
                         bool pressed);

/**
 * Devuelve el caracter/keycode ASCII asociado a (row, col).
 * Retorna MATRIX_KEY_NONE si la celda no tiene asignacion.
 */
uint8_t matrix_model_get_keycode(const matrix_model_t *model, uint8_t row,
                                 uint8_t col);

/**
 * Convierte un keycode ASCII del keymap a un USB HID Usage ID.
 * @param ascii_key  Valor del keymap (ej. '0'-'9', '+', '-', etc.)
 * @param out_hid    HID Usage ID resultante (Boot Protocol Keyboard).
 * @param out_mod    Modificador HID (0x02 = Shift, 0 = ninguno).
 * @return true si la conversion fue exitosa.
 */
bool matrix_model_ascii_to_hid(uint8_t ascii_key, uint8_t *out_hid,
                               uint8_t *out_mod);

/**
 * Devuelve true si alguna tecla esta actualmente presionada.
 */
bool matrix_model_any_pressed(const matrix_model_t *model);

#ifdef __cplusplus
}
#endif
