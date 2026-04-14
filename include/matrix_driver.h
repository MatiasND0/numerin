#pragma once

#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Callback invocado cuando cambia el estado de una tecla.
 * @param row    Fila  (0 .. CFG_MATRIX_ROWS-1)
 * @param col    Columna (0 .. CFG_MATRIX_COLS-1)
 * @param pressed true = tecla presionada, false = liberada
 */
typedef void (*matrix_key_cb_t)(uint8_t row, uint8_t col, bool pressed);

/**
 * Inicializa GPIOs de la matriz y registra el callback de eventos.
 * @param cb  Callback a invocar en cada cambio de tecla (puede ser NULL).
 * @return ESP_OK en exito.
 */
esp_err_t matrix_driver_init(matrix_key_cb_t cb);

/**
 * Ejecuta un ciclo completo de escaneo de la matriz.
 * Debe llamarse periodicamente desde la tarea principal.
 */
void matrix_driver_scan(void);

/**
 * Devuelve true si la tecla (row, col) esta actualmente presionada
 * segun el ultimo escaneo.
 */
bool matrix_driver_is_pressed(uint8_t row, uint8_t col);

#ifdef __cplusplus
}
#endif
