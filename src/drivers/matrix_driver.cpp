#include "matrix_driver.h"

#include "config.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include <string.h>

static const char *TAG = "matrix_driver";

/* Pines de filas y columnas tomados de config.h */
static const int s_rows[CFG_MATRIX_ROWS] = {
    CFG_PIN_MAT_ROW0, CFG_PIN_MAT_ROW1, CFG_PIN_MAT_ROW2,
    CFG_PIN_MAT_ROW3, CFG_PIN_MAT_ROW4,
};

static const int s_cols[CFG_MATRIX_COLS] = {
    CFG_PIN_MAT_COL0,
    CFG_PIN_MAT_COL1,
    CFG_PIN_MAT_COL2,
    CFG_PIN_MAT_COL3,
};

/* Estado de debounce por tecla: contador de muestras estables */
static int8_t s_debounce[CFG_MATRIX_ROWS][CFG_MATRIX_COLS];
/* Estado logico confirmado (true = presionada) */
static bool s_state[CFG_MATRIX_ROWS][CFG_MATRIX_COLS];

static matrix_key_cb_t s_callback = NULL;

/*
 * Numero de ciclos de scan consecutivos iguales requeridos para
 * confirmar un cambio de estado.  Con CFG_MATRIX_DEBOUNCE_MS ms de ciclo
 * de scan en el presenter, 3 ciclos dan ~ 12 ms de antirrebote.
 */
#define DEBOUNCE_STABLE_COUNT 3

esp_err_t matrix_driver_init(matrix_key_cb_t cb) {
  s_callback = cb;

  memset(s_debounce, 0, sizeof(s_debounce));
  memset(s_state, 0, sizeof(s_state));

  /* --- Filas: entradas con pull-up (logica activa-LOW) --- */
  gpio_config_t row_cfg = {
      .pin_bit_mask = 0,
      .mode = GPIO_MODE_INPUT,
      .pull_up_en = GPIO_PULLUP_ENABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };
  for (int r = 0; r < CFG_MATRIX_ROWS; r++) {
    row_cfg.pin_bit_mask |= (1ULL << s_rows[r]);
  }
  esp_err_t err = gpio_config(&row_cfg);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "row gpio_config failed: %s", esp_err_to_name(err));
    return err;
  }

  /* --- Columnas: salidas, inactivas HIGH --- */
  gpio_config_t col_cfg = {
      .pin_bit_mask = 0,
      .mode = GPIO_MODE_OUTPUT,
      .pull_up_en = GPIO_PULLUP_DISABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };
  for (int c = 0; c < CFG_MATRIX_COLS; c++) {
    col_cfg.pin_bit_mask |= (1ULL << s_cols[c]);
  }
  err = gpio_config(&col_cfg);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "col gpio_config failed: %s", esp_err_to_name(err));
    return err;
  }

  /* Poner todas las columnas en HIGH (inactivas) */
  for (int c = 0; c < CFG_MATRIX_COLS; c++) {
    gpio_set_level((gpio_num_t)s_cols[c], 1);
  }

  ESP_LOGI(TAG, "matrix_driver_init OK (%dx%d)", CFG_MATRIX_ROWS,
           CFG_MATRIX_COLS);
  return ESP_OK;
}

void matrix_driver_scan(void) {
  for (int c = 0; c < CFG_MATRIX_COLS; c++) {
    /* Activar columna (LOW) */
    gpio_set_level((gpio_num_t)s_cols[c], 0);

    /* Pequena espera para estabilizar el nivel en la linea */
    esp_rom_delay_us(5);

    for (int r = 0; r < CFG_MATRIX_ROWS; r++) {
      /* Lectura: LOW = tecla presionada (pull-up activo) */
      bool raw = (gpio_get_level((gpio_num_t)s_rows[r]) == 0);

      if (raw == s_state[r][c]) {
        /* Sin cambio -> resetear contador */
        s_debounce[r][c] = 0;
      } else {
        s_debounce[r][c]++;
        if (s_debounce[r][c] >= DEBOUNCE_STABLE_COUNT) {
          s_debounce[r][c] = 0;
          s_state[r][c] = raw;
          ESP_LOGD(TAG, "key [%d][%d] %s", r, c, raw ? "PRESS" : "RELEASE");
          if (s_callback) {
            s_callback((uint8_t)r, (uint8_t)c, raw);
          }
        }
      }
    }

    /* Desactivar columna (HIGH) */
    gpio_set_level((gpio_num_t)s_cols[c], 1);
  }
}

bool matrix_driver_is_pressed(uint8_t row, uint8_t col) {
  if (row >= CFG_MATRIX_ROWS || col >= CFG_MATRIX_COLS) {
    return false;
  }
  return s_state[row][col];
}
