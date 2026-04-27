#include "numpad_presenter.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

#include "communication_model.h"
#include "config.h"
#include "display_model.h"
#include "display_view.h"
#include "encoder_driver.h"
#include "encoder_model.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_spiffs.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_driver.h"
#include "matrix_driver.h"
#include "matrix_model.h"
#include "power_manager.h"
#include "rom/ets_sys.h"
#include "st7789_driver.h"

#include <stdlib.h>

static const char *TAG = "numpad_presenter";
static constexpr int TARGET_FRAME_US = 0;

static spi_device_handle_t s_spi = nullptr;
static FILE *s_frames[CFG_MAX_FRAMES] = {0};
static int s_frame_count = 0;

static matrix_model_t s_matrix = {};
static communication_model_t s_comm = {};
static power_manager_t s_power_mgr = {};
static display_model_t *s_ui_display = nullptr;
static bool *s_ui_redraw = nullptr;
static bool s_gif_available = false;
static volatile bool s_ui_action_pending = false;

/* Estado de repeticion de tecla (estilo teclado estandar) */
typedef struct {
  bool active;             /* Hay una tecla siendo trackeada */
  uint8_t row, col;        /* Coordenada de la tecla */
  uint8_t hid_kc, hid_mod; /* HID code cacheado */
  int64_t next_fire_us;    /* Proximo instante de disparo */
  bool in_delay_phase;     /* true = delay inicial, false = tasa repeat */
} key_repeat_state_t;

static key_repeat_state_t s_repeat = {};

typedef enum {
  CALC_MODE_BASIC = 0,
  CALC_MODE_ADVANCED,
} calc_mode_t;

typedef struct {
  char entry[24];
  size_t entry_len;
  double stack[8];
  size_t depth;
  char entry_view[24];
  char stack_view[3][24];
  calc_mode_t mode;
  bool has_error;
} calculator_state_t;

static calculator_state_t s_calc = {};

static void calc_format_number(double value, char *out, size_t out_len) {
  if (!out || out_len == 0)
    return;
  snprintf(out, out_len, "%.6g", value);
}

static void calc_refresh_view(calculator_state_t *calc) {
  if (!calc)
    return;

  for (int i = 0; i < 3; i++) {
    calc->stack_view[i][0] = '\0';
  }

  /* S1 es el tope (ultimo valor pusheado), luego S2 y S3. */
  for (int i = 0; i < 3; i++) {
    int idx = (int)calc->depth - 1 - i;
    if (idx >= 0 && idx < (int)calc->depth) {
      calc_format_number(calc->stack[idx], calc->stack_view[i],
                         sizeof(calc->stack_view[i]));
    }
  }

  if (calc->entry_len > 0) {
    snprintf(calc->entry_view, sizeof(calc->entry_view), "%s", calc->entry);
  } else if (calc->entry_view[0] == '\0') {
    snprintf(calc->entry_view, sizeof(calc->entry_view), "0");
  }
}

static void calc_reset(calculator_state_t *calc) {
  if (!calc)
    return;
  calc->entry[0] = '\0';
  calc->entry_len = 0;
  calc->depth = 0;
  calc->mode = CALC_MODE_BASIC;
  calc->has_error = false;
  snprintf(calc->entry_view, sizeof(calc->entry_view), "0");
  calc_refresh_view(calc);
}

static bool calc_append_char(calculator_state_t *calc, char ch) {
  if (!calc)
    return false;

  if (ch == '.') {
    for (size_t i = 0; i < calc->entry_len; i++) {
      if (calc->entry[i] == '.')
        return true;
    }
  }

  if (calc->entry_len + 1 >= sizeof(calc->entry))
    return false;
  calc->entry[calc->entry_len++] = ch;
  calc->entry[calc->entry_len] = '\0';
  return true;
}

static bool calc_push(calculator_state_t *calc, double value) {
  if (!calc)
    return false;
  if (calc->depth < (sizeof(calc->stack) / sizeof(calc->stack[0]))) {
    calc->stack[calc->depth++] = value;
    return true;
  }

  for (size_t i = 1; i < calc->depth; i++) {
    calc->stack[i - 1] = calc->stack[i];
  }
  calc->stack[calc->depth - 1] = value;
  return true;
}

static bool calc_commit_entry(calculator_state_t *calc) {
  if (!calc)
    return false;
  if (calc->entry_len == 0)
    return true;

  char *end = nullptr;
  double value = strtod(calc->entry, &end);
  if (end == calc->entry)
    return false;
  while (*end == ' ')
    end++;
  if (*end != '\0')
    return false;

  if (!calc_push(calc, value))
    return false;

  calc->entry[0] = '\0';
  calc->entry_len = 0;
  return true;
}

static bool calc_apply_operator(calculator_state_t *calc, char op) {
  if (!calc)
    return false;
  if (calc->depth < 2)
    return false;

  double b = calc->stack[calc->depth - 1];
  double a = calc->stack[calc->depth - 2];
  double res = 0.0;

  switch (op) {
  case '+':
    res = a + b;
    break;
  case '-':
    res = a - b;
    break;
  case '*':
    res = a * b;
    break;
  case '/':
    if (b == 0.0)
      return false;
    res = a / b;
    break;
  default:
    return false;
  }

  calc->depth -= 2;
  return calc_push(calc, res);
}

static bool calc_swap_top(calculator_state_t *calc) {
  if (!calc)
    return false;
  if (calc->depth < 2)
    return false;

  double tmp = calc->stack[calc->depth - 1];
  calc->stack[calc->depth - 1] = calc->stack[calc->depth - 2];
  calc->stack[calc->depth - 2] = tmp;
  return true;
}

static bool calc_apply_inverse(calculator_state_t *calc) {
  if (!calc)
    return false;
  if (calc->depth < 1)
    return false;

  double v = calc->stack[calc->depth - 1];
  if (v == 0.0)
    return false;

  calc->stack[calc->depth - 1] = 1.0 / v;
  return true;
}

static bool calc_apply_sqrt(calculator_state_t *calc) {
  if (!calc)
    return false;
  if (calc->depth < 1)
    return false;

  double v = calc->stack[calc->depth - 1];
  if (v < 0.0)
    return false;

  calc->stack[calc->depth - 1] = sqrt(v);
  return true;
}

static bool calc_apply_power(calculator_state_t *calc) {
  if (!calc)
    return false;
  if (calc->depth < 2)
    return false;

  double exp = calc->stack[calc->depth - 1];
  double base = calc->stack[calc->depth - 2];
  double out = pow(base, exp);

  if (!isfinite(out))
    return false;

  calc->depth -= 2;
  return calc_push(calc, out);
}

static void calc_compute(calculator_state_t *calc, char op) {
  if (!calc)
    return;

  if (!calc_commit_entry(calc) || !calc_apply_operator(calc, op)) {
    calc->has_error = true;
  } else {
    calc->has_error = false;
    if (calc->depth > 0) {
      calc_format_number(calc->stack[calc->depth - 1], calc->entry_view,
                         sizeof(calc->entry_view));
    } else {
      snprintf(calc->entry_view, sizeof(calc->entry_view), "0");
    }
  }
  calc_refresh_view(calc);
}

static void calc_apply_advanced_key(calculator_state_t *calc, char key_op) {
  if (!calc)
    return;

  bool ok = calc_commit_entry(calc);

  if (ok) {
    switch (key_op) {
    case '/':
      ok = calc_apply_inverse(calc); /* 1/x */
      break;
    case '*':
      ok = calc_apply_sqrt(calc); /* sqrt(x) */
      break;
    case '-':
      ok = calc_apply_power(calc); /* y^x */
      break;
    case '+':
      ok = calc_swap_top(calc); /* swap S1<->S2 */
      break;
    default:
      ok = false;
      break;
    }
  }

  calc->has_error = !ok;

  if (calc->depth > 0) {
    calc_format_number(calc->stack[calc->depth - 1], calc->entry_view,
                       sizeof(calc->entry_view));
  } else {
    snprintf(calc->entry_view, sizeof(calc->entry_view), "0");
  }

  calc_refresh_view(calc);
}

static void calc_toggle_mode(calculator_state_t *calc) {
  if (!calc)
    return;

  calc->mode = (calc->mode == CALC_MODE_BASIC) ? CALC_MODE_ADVANCED
                                                : CALC_MODE_BASIC;
}

static bool calc_handle_key(calculator_state_t *calc, uint8_t ascii_kc) {
  if (!calc)
    return false;

  if (ascii_kc == '+' || ascii_kc == '-' || ascii_kc == '*' ||
      ascii_kc == '/') {
    if (calc->mode == CALC_MODE_BASIC) {
      calc_compute(calc, (char)ascii_kc);
    } else {
      calc_apply_advanced_key(calc, (char)ascii_kc);
    }
    return true;
  }

  if ((ascii_kc >= '0' && ascii_kc <= '9') || ascii_kc == '.') {
    bool ok = calc_append_char(calc, (char)ascii_kc);
    if (ok)
      calc->has_error = false;
    calc_refresh_view(calc);
    return ok;
  }

  if (ascii_kc == MATRIX_KEY_ENTER) {
    if (!calc_commit_entry(calc)) {
      calc->has_error = true;
    } else {
      calc->has_error = false;
      /* Tras ENTER, el valor queda en S1 y la linea principal queda lista para nuevo ingreso. */
      snprintf(calc->entry_view, sizeof(calc->entry_view), "0");
    }
    calc_refresh_view(calc);
    return true;
  }

  if (ascii_kc == '=') {
    calc_reset(calc);
    return true;
  }

  return false;
}

static void trigger_ui_action_press(void) {
  if (!s_ui_display || !s_ui_redraw)
    return;

  switch (s_ui_display->screen) {
  case DISPLAY_SCREEN_MENU: {
    menu_item_t selected = display_model_selected_item(s_ui_display);
    if (selected == MENU_ITEM_PLAY_GIF) {
      s_ui_display->screen =
          s_gif_available ? DISPLAY_SCREEN_PLAY_GIF : DISPLAY_SCREEN_ERROR;
    } else {
      s_ui_display->screen = DISPLAY_SCREEN_CALCULATOR;
    }
    *s_ui_redraw = true;
    break;
  }

  case DISPLAY_SCREEN_PLAY_GIF:
  case DISPLAY_SCREEN_CALCULATOR:
  case DISPLAY_SCREEN_ERROR:
    s_ui_display->screen = DISPLAY_SCREEN_MENU;
    *s_ui_redraw = true;
    break;

  default:
    s_ui_display->screen = DISPLAY_SCREEN_MENU;
    *s_ui_redraw = true;
    break;
  }
}

/* Callback del driver de matriz: actualiza modelo, envia tecla HID
 * y gestiona el estado de repeticion. */
static void on_matrix_key(uint8_t row, uint8_t col, bool pressed) {
  matrix_model_update(&s_matrix, row, col, pressed);

  if (pressed) {
    uint8_t ascii_kc = matrix_model_get_keycode(&s_matrix, row, col);
    if (ascii_kc == MATRIX_KEY_NONE)
      return;

    if (ascii_kc == MATRIX_KEY_ACTION) {
      ESP_LOGI(TAG, "MATRIX_ACTION press row=%u col=%u", (unsigned)row,
               (unsigned)col);
      s_ui_action_pending = true;
      return;
    }

    if (s_ui_display && s_ui_display->screen == DISPLAY_SCREEN_CALCULATOR) {
      if (calc_handle_key(&s_calc, ascii_kc) && s_ui_redraw) {
        *s_ui_redraw = true;
      }
      return;
    }

    uint8_t hid_kc = 0, hid_mod = 0;
    if (!matrix_model_ascii_to_hid(ascii_kc, &hid_kc, &hid_mod))
      return;

    /* Enviar el primer evento inmediatamente */
    esp_err_t err = communication_model_send_key(&s_comm, hid_kc, hid_mod);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE &&
        err != ESP_ERR_NOT_SUPPORTED) {
      ESP_LOGW(TAG, "send_key err: %s", esp_err_to_name(err));
    }

    /* Armar estado de repeticion */
    s_repeat.active = true;
    s_repeat.row = row;
    s_repeat.col = col;
    s_repeat.hid_kc = hid_kc;
    s_repeat.hid_mod = hid_mod;
    s_repeat.in_delay_phase = true;
    s_repeat.next_fire_us = esp_timer_get_time() + CFG_KEY_REPEAT_DELAY_US;

  } else {
    /* Cancelar repeticion si se suelta la tecla activa */
    if (s_repeat.active && s_repeat.row == row && s_repeat.col == col) {
      s_repeat.active = false;
    }
  }
}

static TickType_t ui_poll_delay_ticks(void) {
  TickType_t ticks = pdMS_TO_TICKS(CFG_UI_INPUT_POLL_MS);
  return (ticks == 0) ? 1 : ticks;
}

static void drain_pending_transactions(void) {
  spi_transaction_t *ret_t = nullptr;
  while (spi_device_get_trans_result(s_spi, &ret_t, 0) == ESP_OK) {
  }
}

static esp_err_t init_spiffs(void) {
  esp_vfs_spiffs_conf_t conf = {};
  conf.base_path = "/spiffs";
  conf.partition_label = "storage";
  conf.max_files = CFG_MAX_FRAMES + 2;
  conf.format_if_mount_failed = false;

  esp_err_t err = esp_vfs_spiffs_register(&conf);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "esp_vfs_spiffs_register failed: %s", esp_err_to_name(err));
    return err;
  }

  size_t total = 0;
  size_t used = 0;
  err = esp_spiffs_info(nullptr, &total, &used);
  if (err == ESP_OK) {
    ESP_LOGI(TAG, "SPIFFS mounted. Total=%u Used=%u", (unsigned)total,
             (unsigned)used);
  }

  return ESP_OK;
}

static esp_err_t open_frames(void) {
  char path[CFG_MAX_PATH_LEN] = {0};

  s_frame_count = 0;
  for (int i = 0; i < CFG_MAX_FRAMES; i++) {
    snprintf(path, sizeof(path), "/spiffs/frame_%04d.bin", i);
    FILE *f = fopen(path, "rb");
    if (!f) {
      break;
    }
    s_frames[s_frame_count++] = f;
  }

  if (s_frame_count == 0) {
    ESP_LOGW(TAG, "No frames found in /spiffs");
    return ESP_ERR_NOT_FOUND;
  }

  ESP_LOGI(TAG, "Opened %d frame files", s_frame_count);
  return ESP_OK;
}

static esp_err_t stream_frame_dma(FILE *f, uint8_t **bufs) {
  spi_transaction_t trans[CFG_PIPELINE_DEPTH] = {};
  spi_transaction_t *ret_t = nullptr;

  size_t sent = 0;
  int in_flight = 0;

  size_t current_len = fread(bufs[0], 1, CFG_CHUNK_SIZE, f);
  int current_idx = 0;
  if (current_len == 0) {
    return ESP_FAIL;
  }

  st7789_driver_set_window(s_spi, 0, 0, CFG_LCD_WIDTH - 1, CFG_LCD_HEIGHT - 1);

  while (current_len > 0) {
    memset(&trans[current_idx], 0, sizeof(spi_transaction_t));
    trans[current_idx].length = current_len * 8;
    trans[current_idx].tx_buffer = bufs[current_idx];

    esp_err_t qret =
        spi_device_queue_trans(s_spi, &trans[current_idx], portMAX_DELAY);
    if (qret != ESP_OK) {
      drain_pending_transactions();
      ESP_LOGE(TAG, "queue_trans failed: %s", esp_err_to_name(qret));
      return qret;
    }
    in_flight++;
    sent += current_len;

    int next_idx = (current_idx + 1) % CFG_PIPELINE_DEPTH;
    size_t remaining = (sent < CFG_FRAME_BYTES) ? (CFG_FRAME_BYTES - sent) : 0;
    size_t to_read = (remaining > CFG_CHUNK_SIZE) ? CFG_CHUNK_SIZE : remaining;
    size_t next_len = 0;

    if (in_flight >= CFG_PIPELINE_DEPTH) {
      esp_err_t gret =
          spi_device_get_trans_result(s_spi, &ret_t, portMAX_DELAY);
      if (gret != ESP_OK) {
        drain_pending_transactions();
        ESP_LOGE(TAG, "get_trans_result failed: %s", esp_err_to_name(gret));
        return gret;
      }
      in_flight--;
    }

    if (to_read > 0) {
      next_len = fread(bufs[next_idx], 1, to_read, f);
    }

    if (next_len == 0 && in_flight > 0) {
      esp_err_t gret =
          spi_device_get_trans_result(s_spi, &ret_t, portMAX_DELAY);
      if (gret != ESP_OK) {
        drain_pending_transactions();
        ESP_LOGE(TAG, "get_trans_result failed: %s", esp_err_to_name(gret));
        return gret;
      }
      in_flight--;
    }

    current_idx = next_idx;
    current_len = next_len;
  }

  while (in_flight > 0) {
    esp_err_t dret = spi_device_get_trans_result(s_spi, &ret_t, portMAX_DELAY);
    if (dret != ESP_OK) {
      drain_pending_transactions();
      ESP_LOGE(TAG, "drain get_trans_result failed: %s", esp_err_to_name(dret));
      return dret;
    }
    in_flight--;
  }

  return (sent == CFG_FRAME_BYTES) ? ESP_OK : ESP_FAIL;
}

static esp_err_t present_ui_frame(const uint8_t *framebuffer, uint8_t *tx_buf) {
  st7789_driver_set_window(s_spi, 0, 0, CFG_LCD_WIDTH - 1, CFG_LCD_HEIGHT - 1);

  size_t total_pixels = CFG_LCD_WIDTH * CFG_LCD_HEIGHT;
  size_t sent_pixels = 0;
  const size_t max_chunk_pixels = CFG_CHUNK_SIZE / 2;

  while (sent_pixels < total_pixels) {
    size_t chunk_pixels = total_pixels - sent_pixels;
    if (chunk_pixels > max_chunk_pixels) {
      chunk_pixels = max_chunk_pixels;
    }

    for (size_t i = 0; i < chunk_pixels; i++) {
      uint8_t px = framebuffer[sent_pixels + i];

      uint8_t r3 = (px >> 5) & 0x07;
      uint8_t g3 = (px >> 2) & 0x07;
      uint8_t b2 = px & 0x03;

      uint8_t r5 = (uint8_t)((r3 << 2) | (r3 >> 1));
      uint8_t g6 = (uint8_t)((g3 << 3) | g3);
      uint8_t b5 = (uint8_t)((b2 << 3) | (b2 << 1) | (b2 >> 1));

      uint16_t rgb565 = (uint16_t)((r5 << 11) | (g6 << 5) | b5);
      tx_buf[(i * 2) + 0] = (uint8_t)(rgb565 >> 8);
      tx_buf[(i * 2) + 1] = (uint8_t)(rgb565 & 0xFF);
    }

    esp_err_t err = st7789_driver_write_bytes(s_spi, tx_buf, chunk_pixels * 2);
    if (err != ESP_OK) {
      ESP_LOGE(TAG, "present_ui_frame transmit failed: %s",
               esp_err_to_name(err));
      return err;
    }

    sent_pixels += chunk_pixels;
  }

  return ESP_OK;
}

static void numpad_presenter_task(void *arg) {
  (void)arg;

  ESP_ERROR_CHECK(st7789_driver_init(&s_spi));
  ESP_ERROR_CHECK(encoder_driver_init());
  ESP_ERROR_CHECK(matrix_driver_init(on_matrix_key));
  matrix_model_init(&s_matrix);
  led_driver_init();

  bool gif_available = false;
  if (init_spiffs() == ESP_OK && open_frames() == ESP_OK) {
    gif_available = true;
  } else {
    ESP_LOGW(TAG, "GIF playback not available. Check SPIFFS frames.");
  }

  uint8_t *ui_framebuffer =
      (uint8_t *)heap_caps_malloc(CFG_UI_PIXELS, MALLOC_CAP_8BIT);
  if (!ui_framebuffer) {
    ESP_LOGE(TAG, "UI framebuffer allocation failed (need=%u)",
             (unsigned)CFG_UI_PIXELS);
    vTaskDelete(nullptr);
    return;
  }

  uint8_t *dma_bufs[CFG_PIPELINE_DEPTH] = {0};
  for (int i = 0; i < CFG_PIPELINE_DEPTH; i++) {
    dma_bufs[i] = (uint8_t *)heap_caps_malloc(CFG_CHUNK_SIZE, MALLOC_CAP_DMA);
    if (!dma_bufs[i]) {
      ESP_LOGE(TAG, "DMA buffer allocation failed at %d", i);
      vTaskDelete(nullptr);
      return;
    }
  }

  encoder_model_t encoder = {};
  encoder_model_init(&encoder);

  display_model_t display = {};
  display_model_init(&display);
  calc_reset(&s_calc);

  /* s_comm es variable estatica compartida con on_matrix_key */
  esp_err_t comm_init = communication_model_init(&s_comm);
  if (comm_init == ESP_OK) {
    ESP_LOGI(TAG, "BLE HID listo (menu BT para pairing)");
  } else if (comm_init == ESP_ERR_NOT_SUPPORTED) {
    ESP_LOGI(TAG, "BLE HID no habilitado en sdkconfig");
  } else {
    ESP_LOGW(TAG, "BLE HID no disponible: %s", esp_err_to_name(comm_init));
  }

  /* Inicializar power manager para deteccion de USB */
  esp_err_t power_init = power_manager_init(&s_power_mgr);
  if (power_init == ESP_OK) {
    ESP_LOGI(TAG, "Power manager inicializado. Sleep timeout: %ld ms",
             CFG_USB_SLEEP_DELAY_MS);
  } else {
    ESP_LOGW(TAG, "Power manager init fallo: %s", esp_err_to_name(power_init));
  }

  bool redraw = true;
  s_ui_display = &display;
  s_ui_redraw = &redraw;
  s_gif_available = gif_available;

  int frame_index = 0;
  int frames_shown = 0;
  int64_t fps_t0 = esp_timer_get_time();

  /* Dibujar menu inicial antes de entrar al loop para que el display
   * muestre contenido en cuanto termina la init de hardware. */
  display_view_render_menu(ui_framebuffer, &display.menu, gif_available);
  present_ui_frame(ui_framebuffer, dma_bufs[0]);
  redraw = false;

  while (true) {
    communication_model_process(&s_comm);

    /* Procesar power manager: detectar desconexion USB y deep sleep */
    bool usb_connected = s_comm.usb_connected;
    power_manager_process(&s_power_mgr, usb_connected);

    /* LED RGB: indicar modo de transporte */
    communication_transport_t transport =
        communication_model_get_transport(&s_comm);
    if (transport == COMM_TRANSPORT_USB) {
      led_driver_set_rgb(0, 0, 255); /* Azul = USB HID */
    } else if (transport == COMM_TRANSPORT_BLE &&
               communication_model_is_connected(&s_comm)) {
      led_driver_set_rgb(255, 0, 0); /* Rojo = BLE HID */
    } else {
      led_driver_set_rgb(0, 0, 0); /* Apagado = sin conexion */
    }

    /* Escaneo de matriz de teclado */
    matrix_driver_scan();

    if (s_ui_action_pending) {
      s_ui_action_pending = false;
      trigger_ui_action_press();
    }

    /* Key repeat: disparar si la tecla sigue pulsada y vencio el timer */
    if (s_repeat.active) {
      if (!matrix_driver_is_pressed(s_repeat.row, s_repeat.col)) {
        /* La tecla fue soltada entre callbacks (seguridad) */
        s_repeat.active = false;
      } else {
        int64_t now_us = esp_timer_get_time();
        if (now_us >= s_repeat.next_fire_us) {
          esp_err_t err = communication_model_send_key(&s_comm, s_repeat.hid_kc,
                                                       s_repeat.hid_mod);
          if (err != ESP_OK && err != ESP_ERR_INVALID_STATE &&
              err != ESP_ERR_NOT_SUPPORTED) {
            ESP_LOGW(TAG, "repeat send_key err: %s", esp_err_to_name(err));
          }
          if (s_repeat.in_delay_phase) {
            s_repeat.in_delay_phase = false;
          }
          s_repeat.next_fire_us = now_us + CFG_KEY_REPEAT_RATE_US;
        }
      }
    }

    encoder_input_event_t input = encoder_model_poll(&encoder);
    if (input.pressed) {
      ESP_LOGI(TAG, "ENCODER_SW press");
      s_ui_action_pending = true;
    }

    switch (display.screen) {
    case DISPLAY_SCREEN_MENU:
      if (input.step < 0) {
        display_model_menu_prev(&display);
        redraw = true;
      }
      if (input.step > 0) {
        display_model_menu_next(&display);
        redraw = true;
      }

      if (redraw) {
        display_view_render_menu(ui_framebuffer, &display.menu, gif_available);
        ESP_ERROR_CHECK(present_ui_frame(ui_framebuffer, dma_bufs[0]));
        redraw = false;
      }
      vTaskDelay(ui_poll_delay_ticks());
      break;

    case DISPLAY_SCREEN_PLAY_GIF:
      if (!gif_available || s_frame_count == 0) {
        display.screen = DISPLAY_SCREEN_ERROR;
        redraw = true;
        break;
      }

      {
        int64_t start_us = esp_timer_get_time();
        FILE *f = s_frames[frame_index];
        rewind(f);

        esp_err_t err = stream_frame_dma(f, dma_bufs);
        if (err != ESP_OK) {
          ESP_LOGW(TAG, "Invalid frame index: %d", frame_index);
          frame_index = 0;
          continue;
        }

        frame_index = (frame_index + 1) % s_frame_count;
        frames_shown++;

        int64_t now_us = esp_timer_get_time();
        if (now_us - fps_t0 >= 1000000) {
          float fps = (frames_shown * 1000000.0f) / (float)(now_us - fps_t0);
          ESP_LOGI(TAG, "GIF FPS: %.1f", fps);
          frames_shown = 0;
          fps_t0 = now_us;
        }

        int64_t elapsed_us = esp_timer_get_time() - start_us;
        if (TARGET_FRAME_US > 0) {
          int32_t wait_us = (int32_t)(TARGET_FRAME_US - elapsed_us);
          if (wait_us > 0) {
            ets_delay_us(wait_us);
          }
        } else {
          vTaskDelay(pdMS_TO_TICKS(1));
        }
      }
      break;

    case DISPLAY_SCREEN_CALCULATOR:
      if (input.step != 0) {
        calc_toggle_mode(&s_calc);
        redraw = true;
      }

      if (redraw) {
        display_view_render_calculator(
            ui_framebuffer, s_calc.entry_view, s_calc.stack_view[0],
            s_calc.stack_view[1], s_calc.stack_view[2],
          (s_calc.mode == CALC_MODE_ADVANCED), s_comm.usb_connected,
          s_calc.has_error);
        ESP_ERROR_CHECK(present_ui_frame(ui_framebuffer, dma_bufs[0]));
        redraw = false;
      }
      vTaskDelay(ui_poll_delay_ticks());
      break;

    case DISPLAY_SCREEN_ERROR:
      if (redraw) {
        display_view_render_placeholder(ui_framebuffer, "ERROR",
                                        "NO HAY FRAMES", "EN /SPIFFS");
        ESP_ERROR_CHECK(present_ui_frame(ui_framebuffer, dma_bufs[0]));
        redraw = false;
      }
      vTaskDelay(ui_poll_delay_ticks());
      break;

    default:
      display.screen = DISPLAY_SCREEN_MENU;
      redraw = true;
      break;
    }
  }
}

esp_err_t numpad_presenter_start(void) {
  BaseType_t ok = xTaskCreate(numpad_presenter_task, "numpad_presenter", 8192,
                              nullptr, 5, nullptr);
  return (ok == pdPASS) ? ESP_OK : ESP_FAIL;
}
