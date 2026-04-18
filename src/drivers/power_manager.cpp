#include "power_manager.h"

#include "config.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_timer.h"

static const char *TAG = "power_manager";

esp_err_t power_manager_init(power_manager_t *mgr) {
  if (!mgr) {
    return ESP_ERR_INVALID_ARG;
  }

  mgr->state = POWER_STATE_ACTIVE;
  mgr->last_usb_activity_us = esp_timer_get_time();
  mgr->idle_timeout_us = CFG_USB_IDLE_TIMEOUT_US;
  mgr->usb_was_connected = false;

  return ESP_OK;
}

void power_manager_process(power_manager_t *mgr, bool usb_connected) {
  if (!mgr) {
    return;
  }

  int64_t now_us = esp_timer_get_time();
  power_state_t prev_state = mgr->state;

  /* Detectar cambio: USB desconectado */
  if (mgr->usb_was_connected && !usb_connected) {
    ESP_LOGI(TAG, "USB desconectado. Entrando en deep sleep en %ld ms",
             CFG_USB_SLEEP_DELAY_MS);
    mgr->last_usb_activity_us = now_us;
  }

  mgr->usb_was_connected = usb_connected;

  /* Si USB esta conectado, mantenerse activo */
  if (usb_connected) {
    if (mgr->state != POWER_STATE_ACTIVE) {
      mgr->state = POWER_STATE_ACTIVE;
      if (prev_state != POWER_STATE_ACTIVE) {
        ESP_LOGI(TAG, "USB reconectado. Volviendo a ACTIVE");
      }
    }
    return;
  }

  /* USB no esta conectado: transicionar a deep sleep tras timeout */
  if (mgr->state == POWER_STATE_ACTIVE) {
    int64_t elapsed_us = now_us - mgr->last_usb_activity_us;
    if (elapsed_us >= (CFG_USB_SLEEP_DELAY_MS * 1000LL)) {
      mgr->state = POWER_STATE_DEEP_SLEEP;
      ESP_LOGI(TAG, "Timeout alcanzado. Entrando en DEEP_SLEEP");
    }
  }

  /* Ejecutar deep sleep */
  if (mgr->state == POWER_STATE_DEEP_SLEEP) {
    ESP_LOGI(TAG, "Iniciando esp_deep_sleep...");
    
    /* Configurar wake-up solo por GPIO cuando USB se reconecte
     * (si hay un pin dedicado para ello, o esperar manual wakeup) */
    esp_deep_sleep_start();
  }
}

power_state_t power_manager_get_state(const power_manager_t *mgr) {
  return mgr ? mgr->state : POWER_STATE_ACTIVE;
}

esp_err_t power_manager_set_state(power_manager_t *mgr, power_state_t state) {
  if (!mgr) {
    return ESP_ERR_INVALID_ARG;
  }

  if (state == POWER_STATE_DEEP_SLEEP) {
    ESP_LOGI(TAG, "Solicitud manual de DEEP_SLEEP");
    mgr->state = state;
    esp_deep_sleep_start();
  } else {
    mgr->state = state;
  }

  return ESP_OK;
}

void power_manager_report_usb_activity(power_manager_t *mgr) {
  if (!mgr) {
    return;
  }
  mgr->last_usb_activity_us = esp_timer_get_time();
}
