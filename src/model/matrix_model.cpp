#include "matrix_model.h"

#include "esp_log.h"
#include <string.h>

static const char *TAG = "matrix_model";

/*
 * Keymap corregido segun cableado real:
 *   scan_col 0 (GPIO1) -> col fisica 0  [Num, 7, 4, 1, 0]
 *   scan_col 1 (GPIO7) -> col fisica 3  [-,  +,  +, Enter, Enter]
 *   scan_col 2 (GPIO8) -> col fisica 2  [*,  9,  6, 3, .]
 *   scan_col 3 (GPIO9) -> col fisica 1  [/,  8,  5, 2, 0]
 */
static const uint8_t k_default_keymap[CFG_MATRIX_ROWS][CFG_MATRIX_COLS] = {
    {'-',               '/', '=', '*'},
    {'+',               '8', '7', '9'},
    {MATRIX_KEY_ENTER,  '5', '4', '6'},
    {MATRIX_KEY_ACTION, '2', '1', '3'},
    {MATRIX_KEY_ACTION, '0', '0', '.'},
};

void matrix_model_init(matrix_model_t *model) {
  if (!model)
    return;
  memset(model->keys, 0, sizeof(model->keys));
  memcpy(model->keymap, k_default_keymap, sizeof(k_default_keymap));
  ESP_LOGI(TAG, "matrix_model_init OK");
}

void matrix_model_update(matrix_model_t *model, uint8_t row, uint8_t col,
                         bool pressed) {
  if (!model || row >= CFG_MATRIX_ROWS || col >= CFG_MATRIX_COLS)
    return;
  model->keys[row][col] = pressed;
  uint8_t kc = model->keymap[row][col];
  /* Debug: siempre imprimir coordenada raw + keycode */
  if (pressed) {
    if (kc >= 0x20) {
      ESP_LOGI(TAG, "MATRIX [row=%d][col=%d] -> '%c' (0x%02X)", row, col,
               (char)kc, kc);
    } else {
      ESP_LOGI(TAG, "MATRIX [row=%d][col=%d] -> 0x%02X", row, col, kc);
    }
  }
}

uint8_t matrix_model_get_keycode(const matrix_model_t *model, uint8_t row,
                                 uint8_t col) {
  if (!model || row >= CFG_MATRIX_ROWS || col >= CFG_MATRIX_COLS)
    return MATRIX_KEY_NONE;
  return model->keymap[row][col];
}

bool matrix_model_any_pressed(const matrix_model_t *model) {
  if (!model)
    return false;
  for (int r = 0; r < CFG_MATRIX_ROWS; r++) {
    for (int c = 0; c < CFG_MATRIX_COLS; c++) {
      if (model->keys[r][c])
        return true;
    }
  }
  return false;
}

/* Tabla ASCII -> HID USB Usage ID (Keyboard/Keypad page 0x07)
 * Referencia: USB HID Usage Tables 1.12, tabla 12.
 *   Numpad keycodes: 0x54(*) 0x55(+) 0x56(-) 0x57(+) 0x58(Enter)
 *   0x59-0x62 = Num1-Num9, 0x62=Num0, 0x63(.), 0x54(*), 0x56(-)
 *
 * Para numpad usamos los Usage IDs del bloque Numpad (no los del teclado
 * principal), ya que el teclado reporta NumLock activo por defecto.
 */
bool matrix_model_ascii_to_hid(uint8_t ascii_key, uint8_t *out_hid,
                               uint8_t *out_mod) {
  if (!out_hid || !out_mod)
    return false;
  *out_mod = 0x00;

  if (ascii_key == MATRIX_KEY_ACTION)
    return false;

  /* Digitos numpad */
  if (ascii_key >= '1' && ascii_key <= '9') {
    *out_hid = (uint8_t)(0x58 + (ascii_key - '0')); /* 0x59..0x61 */
    return true;
  }
  switch (ascii_key) {
  case '0':
    *out_hid = 0x62;
    return true; /* KP_0       */
  case '.':
    *out_hid = 0x63;
    return true; /* KP_.       */
  case '+':
    *out_hid = 0x57;
    return true; /* KP_Plus    */
  case '-':
    *out_hid = 0x56;
    return true; /* KP_Minus   */
  case '*':
    *out_hid = 0x55;
    return true; /* KP_Star    */
  case '/':
    *out_hid = 0x54;
    return true; /* KP_Slash   */
  case '=':
    *out_hid = 0x67;
    return true;  /* KP_Equal   */
  case MATRIX_KEY_ENTER:
    *out_hid = 0x58;
    return true; /* KP_Enter */
  case MATRIX_KEY_ESC:
    *out_hid = 0x29;
    return true; /* Escape   */
  default:
    break;
  }
  return false; /* sin asignacion HID */
}
