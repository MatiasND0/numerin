#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef enum {
  POWER_STATE_ACTIVE = 0,   /* Dispositivo activo, conectado a PC */
  POWER_STATE_IDLE,         /* Pantalla apagada, en espera */
  POWER_STATE_DEEP_SLEEP,   /* Deep sleep, consumo minimo */
} power_state_t;

typedef struct {
  power_state_t state;
  int64_t last_usb_activity_us;
  int64_t idle_timeout_us;
  bool usb_was_connected;
} power_manager_t;

/* Inicializa el gestor de energía. Debe llamarse una vez al inicio */
esp_err_t power_manager_init(power_manager_t *mgr);

/* Debe llamarse periodicamente en el loop principal.
 * Maneja transiciones entre estados y entra en sleep si corresponde */
void power_manager_process(power_manager_t *mgr, bool usb_connected);

/* Obtiene el estado actual del power manager */
power_state_t power_manager_get_state(const power_manager_t *mgr);

/* Fuerza transicion a un estado especifico */
esp_err_t power_manager_set_state(power_manager_t *mgr, power_state_t state);

/* Reporta actividad USB para resetear timeout */
void power_manager_report_usb_activity(power_manager_t *mgr);
