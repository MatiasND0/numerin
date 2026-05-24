#include "numpad_presenter.h"

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <sys/time.h>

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
#include "rom/ets_sys.h"
#include "st7789_driver.h"
#include "usb_hid_driver.h"

#include <stdlib.h>

static const char *TAG = "numpad_presenter";
static constexpr const char *FRAME_MOUNT_PATH = "/gif_frames";
static constexpr const char *FRAME_PARTITION_LABEL = "storage";
static constexpr uint16_t HID_USAGE_VOLUME_UP = 0x00E9;
static constexpr uint16_t HID_USAGE_VOLUME_DOWN = 0x00EA;
static constexpr int64_t UI_MENU_TIMEOUT_US = 30 * 1000000LL;

static spi_device_handle_t s_spi = nullptr;
static FILE *s_frames[CFG_MAX_FRAMES] = {0};
static int s_frame_count = 0;

static matrix_model_t s_matrix = {};
static communication_model_t s_comm = {};
static display_model_t *s_ui_display = nullptr;
static bool *s_ui_redraw = nullptr;
static volatile bool s_ui_action_pending = false;
static volatile int64_t s_last_ui_input_us = 0;

static volatile bool s_usb_power_event_pending = false;
static volatile usb_hid_power_state_t s_usb_power_event_state =
  USB_HID_POWER_INACTIVE;
static bool s_usb_power_active = true;
static int64_t s_usb_inactive_since_us = 0;
static bool s_backlight_on = true;

/* Estado de repeticion de tecla (estilo teclado estandar) */
typedef struct
{
  bool active;             /* Hay una tecla siendo trackeada */
  uint8_t row, col;        /* Coordenada de la tecla */
  uint8_t hid_kc, hid_mod; /* HID code cacheado */
  int64_t next_fire_us;    /* Proximo instante de disparo */
  bool in_delay_phase;     /* true = delay inicial, false = tasa repeat */
} key_repeat_state_t;

static key_repeat_state_t s_repeat = {};

typedef enum
{
  CALC_MODE_NORMAL = 0,
  CALC_MODE_SPECIAL,
} calc_mode_t;

typedef struct
{
  char entry[24];
  size_t entry_len;
  double stack[8];
  size_t depth;
  char entry_view[24];
  char stack_view[3][24];
  calc_mode_t mode;
  bool has_error;
  int stack_offset;
  double last_x;
  bool has_last_x;
  double undo_stack[8];
  size_t undo_depth;
  bool has_undo;
} calculator_state_t;

static calculator_state_t s_calc = {};

typedef struct
{
  bool pressed;
  int64_t pressed_at_us;
} key_hold_state_t;

static key_hold_state_t s_calc_eq_hold = {};
static key_hold_state_t s_calc_esc_hold = {};

static constexpr int64_t CALC_LONG_PRESS_US = 600 * 1000LL;

static esp_err_t present_ui_frame(const uint8_t *framebuffer, uint8_t *tx_buf);

static inline void ui_record_activity(void)
{
  s_last_ui_input_us = esp_timer_get_time();
}

static void apply_backlight(bool on)
{
  if (s_backlight_on == on)
  {
    return;
  }

  led_driver_set(on);
  s_backlight_on = on;
}

static void on_usb_power_event(usb_hid_power_state_t state, void *ctx)
{
  (void)ctx;
  s_usb_power_event_state = state;
  s_usb_power_event_pending = true;
}

static void process_usb_power_state(void)
{
  if (s_usb_power_event_pending)
  {
    usb_hid_power_state_t state = s_usb_power_event_state;
    s_usb_power_event_pending = false;

    if (state == USB_HID_POWER_ACTIVE)
    {
      s_usb_power_active = true;
      s_usb_inactive_since_us = 0;
      apply_backlight(true);
    }
    else
    {
      s_usb_power_active = false;
      s_usb_inactive_since_us = esp_timer_get_time();
    }
  }

  if (!s_usb_power_active && s_usb_inactive_since_us > 0)
  {
    int64_t now_us = esp_timer_get_time();
    if (now_us - s_usb_inactive_since_us >=
        (CFG_USB_SLEEP_DELAY_MS * 1000LL))
    {
      if (usb_hid_driver_is_suspended() || !usb_hid_driver_is_mounted())
      {
        apply_backlight(false);
      }
      s_usb_inactive_since_us = 0;
    }
  }
}

static int month_from_str(const char *mon)
{
  static const char *months[] = {
      "Jan", "Feb", "Mar", "Apr", "May", "Jun",
      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
  };

  if (!mon)
  {
    return -1;
  }

  for (int i = 0; i < 12; i++)
  {
    if (strncmp(mon, months[i], 3) == 0)
    {
      return i;
    }
  }

  return -1;
}

static bool parse_build_datetime(struct tm *out)
{
  char mon[4] = {};
  int day = 0;
  int year = 0;
  int hour = 0;
  int min = 0;
  int sec = 0;

  if (!out)
  {
    return false;
  }

  if (sscanf(__DATE__, "%3s %d %d", mon, &day, &year) != 3)
  {
    return false;
  }
  if (sscanf(__TIME__, "%d:%d:%d", &hour, &min, &sec) != 3)
  {
    return false;
  }

  int month = month_from_str(mon);
  if (month < 0)
  {
    return false;
  }

  memset(out, 0, sizeof(*out));
  out->tm_year = year - 1900;
  out->tm_mon = month;
  out->tm_mday = day;
  out->tm_hour = hour;
  out->tm_min = min;
  out->tm_sec = sec;
  out->tm_isdst = -1;
  return true;
}

static void ensure_time_initialized(void)
{
  static bool initialized = false;
  if (initialized)
  {
    return;
  }
  initialized = true;

  time_t now = 0;
  time(&now);

  struct tm tm_now = {};
  localtime_r(&now, &tm_now);
  if ((tm_now.tm_year + 1900) >= 2024)
  {
    return;
  }

  struct tm tm_build = {};
  if (!parse_build_datetime(&tm_build))
  {
    return;
  }

  time_t build_ts = mktime(&tm_build);
  if (build_ts <= 0)
  {
    return;
  }

  struct timeval tv = {};
  tv.tv_sec = build_ts;
  tv.tv_usec = 0;
  settimeofday(&tv, nullptr);
}

static void calc_format_number(double value, char *out, size_t out_len)
{
  if (!out || out_len == 0)
    return;
  snprintf(out, out_len, "%.6g", value);
}

static void calc_clamp_offset(calculator_state_t *calc)
{
  if (!calc)
    return;
  int max_offset = (calc->depth == 0) ? 0 : (int)calc->depth - 1;
  if (calc->stack_offset < 0)
    calc->stack_offset = 0;
  if (calc->stack_offset > max_offset)
    calc->stack_offset = max_offset;
}

static void calc_clear_entry(calculator_state_t *calc)
{
  if (!calc)
    return;
  calc->entry[0] = '\0';
  calc->entry_len = 0;
  calc->entry_view[0] = '\0';
}

static void calc_backspace_entry(calculator_state_t *calc)
{
  if (!calc)
    return;
  if (calc->entry_len == 0)
  {
    return;
  }
  calc->entry_len--;
  calc->entry[calc->entry_len] = '\0';
  if (calc->entry_len == 0)
  {
    calc->entry_view[0] = '\0';
  }
}

static void calc_save_undo(calculator_state_t *calc)
{
  if (!calc)
    return;
  memcpy(calc->undo_stack, calc->stack, sizeof(calc->stack));
  calc->undo_depth = calc->depth;
  calc->has_undo = true;
}

static bool calc_restore_undo(calculator_state_t *calc)
{
  if (!calc || !calc->has_undo)
    return false;
  memcpy(calc->stack, calc->undo_stack, sizeof(calc->stack));
  calc->depth = calc->undo_depth;
  calc_clamp_offset(calc);
  return true;
}

static void calc_refresh_view(calculator_state_t *calc)
{
  if (!calc)
    return;

  calc_clamp_offset(calc);

  for (int i = 0; i < 3; i++)
  {
    calc->stack_view[i][0] = '\0';
  }

  /* S1 es el tope (ultimo valor pusheado), luego S2 y S3. */
  for (int i = 0; i < 3; i++)
  {
    int idx = (int)calc->depth - 1 - i - calc->stack_offset;
    if (idx >= 0 && idx < (int)calc->depth)
    {
      calc_format_number(calc->stack[idx], calc->stack_view[i],
                         sizeof(calc->stack_view[i]));
    }
  }

  if (calc->entry_len > 0)
  {
    snprintf(calc->entry_view, sizeof(calc->entry_view), "%s", calc->entry);
  }
  else if (calc->entry_view[0] == '\0')
  {
    snprintf(calc->entry_view, sizeof(calc->entry_view), "0");
  }
}

static void calc_clear_all(calculator_state_t *calc, bool keep_mode)
{
  if (!calc)
    return;
  calc_clear_entry(calc);
  calc->depth = 0;
  if (!keep_mode)
  {
    calc->mode = CALC_MODE_NORMAL;
  }
  calc->has_error = false;
  calc->stack_offset = 0;
  calc->has_last_x = false;
  calc->has_undo = false;
  snprintf(calc->entry_view, sizeof(calc->entry_view), "0");
  calc_refresh_view(calc);
}

static void calc_reset(calculator_state_t *calc)
{
  calc_clear_all(calc, false);
}

static bool calc_append_char(calculator_state_t *calc, char ch)
{
  if (!calc)
    return false;

  if (ch == '.')
  {
    for (size_t i = 0; i < calc->entry_len; i++)
    {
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

static bool calc_push(calculator_state_t *calc, double value)
{
  if (!calc)
    return false;
  if (calc->depth < (sizeof(calc->stack) / sizeof(calc->stack[0])))
  {
    calc->stack[calc->depth++] = value;
    return true;
  }

  for (size_t i = 1; i < calc->depth; i++)
  {
    calc->stack[i - 1] = calc->stack[i];
  }
  calc->stack[calc->depth - 1] = value;
  return true;
}

static void calc_set_last_x(calculator_state_t *calc, double value)
{
  if (!calc)
    return;
  calc->last_x = value;
  calc->has_last_x = true;
}

static bool calc_dup_top(calculator_state_t *calc)
{
  if (!calc || calc->depth == 0)
    return false;
  calc_save_undo(calc);
  bool ok = calc_push(calc, calc->stack[calc->depth - 1]);
  calc_clamp_offset(calc);
  return ok;
}

static bool calc_drop_top(calculator_state_t *calc)
{
  if (!calc || calc->depth == 0)
    return false;
  calc_save_undo(calc);
  calc->depth--;
  calc_clamp_offset(calc);
  return true;
}

static bool calc_roll_up(calculator_state_t *calc)
{
  if (!calc || calc->depth < 2)
    return false;
  calc_save_undo(calc);
  double top = calc->stack[calc->depth - 1];
  for (size_t i = calc->depth - 1; i > 0; i--)
  {
    calc->stack[i] = calc->stack[i - 1];
  }
  calc->stack[0] = top;
  calc_clamp_offset(calc);
  return true;
}

static bool calc_change_sign(calculator_state_t *calc)
{
  if (!calc || calc->depth == 0)
    return false;
  calc_save_undo(calc);
  double v = calc->stack[calc->depth - 1];
  calc_set_last_x(calc, v);
  calc->stack[calc->depth - 1] = -v;
  return true;
}

static bool calc_square_top(calculator_state_t *calc)
{
  if (!calc || calc->depth == 0)
    return false;
  calc_save_undo(calc);
  double v = calc->stack[calc->depth - 1];
  calc_set_last_x(calc, v);
  double out = v * v;
  if (!isfinite(out))
    return false;
  calc->stack[calc->depth - 1] = out;
  return true;
}

static bool calc_percent_top(calculator_state_t *calc)
{
  if (!calc || calc->depth == 0)
    return false;
  calc_save_undo(calc);
  double v = calc->stack[calc->depth - 1];
  calc_set_last_x(calc, v);
  calc->stack[calc->depth - 1] = v / 100.0;
  return true;
}

static bool calc_fill_stack(calculator_state_t *calc)
{
  if (!calc || calc->depth == 0)
    return false;
  calc_save_undo(calc);
  double v = calc->stack[calc->depth - 1];
  size_t max_depth = sizeof(calc->stack) / sizeof(calc->stack[0]);
  for (size_t i = calc->depth; i < max_depth; i++)
  {
    calc->stack[i] = v;
  }
  calc->depth = max_depth;
  calc_clamp_offset(calc);
  return true;
}

static bool calc_recall_last_x(calculator_state_t *calc)
{
  if (!calc || !calc->has_last_x)
    return false;
  calc_save_undo(calc);
  if (calc->depth == 0)
  {
    calc->stack[0] = calc->last_x;
    calc->depth = 1;
  }
  else
  {
    calc->stack[calc->depth - 1] = calc->last_x;
  }
  calc_clamp_offset(calc);
  return true;
}

static bool calc_commit_entry(calculator_state_t *calc)
{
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
  calc_clamp_offset(calc);
  return true;
}

static bool calc_apply_operator(calculator_state_t *calc, char op)
{
  if (!calc)
    return false;
  if (calc->depth < 2)
    return false;

  calc_save_undo(calc);
  double b = calc->stack[calc->depth - 1];
  double a = calc->stack[calc->depth - 2];
  double res = 0.0;

  switch (op)
  {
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

  calc_set_last_x(calc, b);
  calc->depth -= 2;
  bool ok = calc_push(calc, res);
  calc_clamp_offset(calc);
  return ok;
}

static bool calc_swap_top(calculator_state_t *calc)
{
  if (!calc)
    return false;
  if (calc->depth < 2)
    return false;

  calc_save_undo(calc);
  double tmp = calc->stack[calc->depth - 1];
  calc->stack[calc->depth - 1] = calc->stack[calc->depth - 2];
  calc->stack[calc->depth - 2] = tmp;
  calc_clamp_offset(calc);
  return true;
}

static bool calc_apply_inverse(calculator_state_t *calc)
{
  if (!calc)
    return false;
  if (calc->depth < 1)
    return false;

  calc_save_undo(calc);
  double v = calc->stack[calc->depth - 1];
  if (v == 0.0)
    return false;

  calc_set_last_x(calc, v);
  calc->stack[calc->depth - 1] = 1.0 / v;
  return true;
}

static bool calc_apply_sqrt(calculator_state_t *calc)
{
  if (!calc)
    return false;
  if (calc->depth < 1)
    return false;

  calc_save_undo(calc);
  double v = calc->stack[calc->depth - 1];
  if (v < 0.0)
    return false;

  calc_set_last_x(calc, v);
  calc->stack[calc->depth - 1] = sqrt(v);
  return true;
}

static bool calc_apply_power(calculator_state_t *calc)
{
  if (!calc)
    return false;
  if (calc->depth < 2)
    return false;

  calc_save_undo(calc);
  double exp = calc->stack[calc->depth - 1];
  double base = calc->stack[calc->depth - 2];
  double out = pow(base, exp);

  if (!isfinite(out))
    return false;

  calc_set_last_x(calc, exp);
  calc->depth -= 2;
  bool ok = calc_push(calc, out);
  calc_clamp_offset(calc);
  return ok;
}

static bool calc_scroll_stack(calculator_state_t *calc, int delta)
{
  if (!calc || calc->depth == 0 || delta == 0)
    return false;
  int max_offset = (int)calc->depth - 1;
  int next = calc->stack_offset + delta;
  if (next < 0)
    next = 0;
  if (next > max_offset)
    next = max_offset;
  if (next == calc->stack_offset)
    return false;
  calc->stack_offset = next;
  calc_refresh_view(calc);
  return true;
}

static void calc_compute(calculator_state_t *calc, char op)
{
  if (!calc)
    return;

  if (!calc_commit_entry(calc) || !calc_apply_operator(calc, op))
  {
    calc->has_error = true;
  }
  else
  {
    calc->has_error = false;
    if (calc->depth > 0)
    {
      calc_format_number(calc->stack[calc->depth - 1], calc->entry_view,
                         sizeof(calc->entry_view));
    }
    else
    {
      snprintf(calc->entry_view, sizeof(calc->entry_view), "0");
    }
  }
  calc_refresh_view(calc);
}

static bool calc_handle_special_key(calculator_state_t *calc, uint8_t ascii_kc)
{
  if (!calc)
    return false;

  bool ok = true;

  switch (ascii_kc)
  {
  case '+':
    ok = calc_commit_entry(calc) && calc_swap_top(calc);
    break;
  case '-':
    ok = calc_commit_entry(calc) && calc_roll_up(calc);
    break;
  case '*':
    ok = calc_commit_entry(calc) && calc_apply_sqrt(calc);
    break;
  case '/':
    ok = calc_commit_entry(calc) && calc_apply_inverse(calc);
    break;
  case '1':
    ok = calc_commit_entry(calc) && calc_dup_top(calc);
    break;
  case '2':
    ok = calc_commit_entry(calc) && calc_drop_top(calc);
    break;
  case '3':
    ok = calc_restore_undo(calc);
    break;
  case '4':
    ok = calc_commit_entry(calc) && calc_change_sign(calc);
    break;
  case '5':
    ok = calc_commit_entry(calc) && calc_square_top(calc);
    break;
  case '6':
    ok = calc_commit_entry(calc) && calc_apply_power(calc);
    break;
  case '7':
    ok = calc_commit_entry(calc) && calc_percent_top(calc);
    break;
  case '8':
    ok = calc_commit_entry(calc) && calc_fill_stack(calc);
    break;
  case '9':
    ok = calc_commit_entry(calc) && calc_recall_last_x(calc);
    break;
  case '0':
    calc_clear_entry(calc);
    ok = true;
    break;
  case MATRIX_KEY_ENTER:
    ok = calc_commit_entry(calc) && calc_dup_top(calc);
    break;
  default:
    return false;
  }

  calc->has_error = !ok;

  if (ok)
  {
    if (calc->depth > 0)
    {
      calc_format_number(calc->stack[calc->depth - 1], calc->entry_view,
                         sizeof(calc->entry_view));
    }
    else
    {
      snprintf(calc->entry_view, sizeof(calc->entry_view), "0");
    }
  }

  calc_refresh_view(calc);
  return true;
}

static void calc_toggle_mode(calculator_state_t *calc)
{
  if (!calc)
    return;

  calc->mode = (calc->mode == CALC_MODE_NORMAL) ? CALC_MODE_SPECIAL
                                                : CALC_MODE_NORMAL;
}

static bool calc_handle_normal_key(calculator_state_t *calc, uint8_t ascii_kc)
{
  if (!calc)
    return false;

  if (ascii_kc == '+' || ascii_kc == '-' || ascii_kc == '*' ||
      ascii_kc == '/')
  {
    calc_compute(calc, (char)ascii_kc);
    return true;
  }

  if ((ascii_kc >= '0' && ascii_kc <= '9') || ascii_kc == '.')
  {
    bool ok = calc_append_char(calc, (char)ascii_kc);
    if (ok)
      calc->has_error = false;
    calc_refresh_view(calc);
    return ok;
  }

  if (ascii_kc == MATRIX_KEY_ENTER)
  {
    if (!calc_commit_entry(calc))
    {
      calc->has_error = true;
    }
    else
    {
      calc->has_error = false;
      /* Tras ENTER, el valor queda en S1 y la linea principal queda lista para nuevo ingreso. */
      snprintf(calc->entry_view, sizeof(calc->entry_view), "0");
    }
    calc_refresh_view(calc);
    return true;
  }

  return false;
}

static bool calc_handle_key(calculator_state_t *calc, uint8_t ascii_kc)
{
  if (!calc)
    return false;

  if (calc->mode == CALC_MODE_SPECIAL)
  {
    return calc_handle_special_key(calc, ascii_kc);
  }

  return calc_handle_normal_key(calc, ascii_kc);
}

static const char *transport_label(const communication_model_t *comm)
{
  communication_transport_t transport = communication_model_get_transport(comm);
  if (transport == COMM_TRANSPORT_USB)
  {
    return "USB";
  }
  if (transport == COMM_TRANSPORT_BLE)
  {
    return communication_model_is_connected(comm) ? "BT" : "BT PAIR";
  }
  return "IDLE";
}

static void format_home_datetime(char *date_out, size_t date_len,
                                 char *time_out, size_t time_len)
{
  ensure_time_initialized();
  time_t now = 0;
  time(&now);

  struct tm tm_now = {};
  localtime_r(&now, &tm_now);

  if ((tm_now.tm_year + 1900) < 2024)
  {
    snprintf(date_out, date_len, "--/--/--");
    snprintf(time_out, time_len, "--:--");
    return;
  }

  strftime(date_out, date_len, "%d/%m/%y", &tm_now);
  strftime(time_out, time_len, "%H:%M", &tm_now);
}

static void render_home(uint8_t *framebuffer, uint8_t *tx_buf)
{
  char date_text[12] = {};
  char time_text[8] = {};
  format_home_datetime(date_text, sizeof(date_text), time_text,
                       sizeof(time_text));

  int battery_percent = s_comm.usb_connected ? 100 : -1;
  display_view_render_home(
      framebuffer, date_text, time_text, "NUMPAD", battery_percent,
      s_comm.usb_connected, communication_model_is_connected(&s_comm) && communication_model_get_transport(&s_comm) == COMM_TRANSPORT_BLE,
      transport_label(&s_comm));
  ESP_ERROR_CHECK(present_ui_frame(framebuffer, tx_buf));
}

static void trigger_ui_action_press(void)
{
  if (!s_ui_display || !s_ui_redraw)
    return;

  switch (s_ui_display->screen)
  {
  case DISPLAY_SCREEN_HOME:
    s_ui_display->screen = DISPLAY_SCREEN_MENU;
    *s_ui_redraw = true;
    break;

  case DISPLAY_SCREEN_MENU:
  {
    menu_item_t selected = display_model_selected_item(s_ui_display);
    if (selected == MENU_ITEM_CALCULATOR)
    {
      s_ui_display->screen = DISPLAY_SCREEN_CALCULATOR;
    }
    else if (selected == MENU_ITEM_HOME)
    {
      s_ui_display->screen = DISPLAY_SCREEN_HOME;
    }
    else
    {
      s_ui_display->screen = DISPLAY_SCREEN_BLUETOOTH;
    }
    *s_ui_redraw = true;
    break;
  }

  case DISPLAY_SCREEN_BLUETOOTH:
    (void)communication_model_toggle_ble_connection(&s_comm);
    *s_ui_redraw = true;
    break;

  case DISPLAY_SCREEN_CALCULATOR:
  case DISPLAY_SCREEN_ERROR:
    s_ui_display->screen = DISPLAY_SCREEN_MENU;
    *s_ui_redraw = true;
    break;

  default:
    s_ui_display->screen = DISPLAY_SCREEN_HOME;
    *s_ui_redraw = true;
    break;
  }
}

/* Callback del driver de matriz: actualiza modelo, envia tecla HID
 * y gestiona el estado de repeticion. */
static void on_matrix_key(uint8_t row, uint8_t col, bool pressed)
{
  matrix_model_update(&s_matrix, row, col, pressed);

  if (pressed)
  {
    ui_record_activity();
    uint8_t ascii_kc = matrix_model_get_keycode(&s_matrix, row, col);
    if (ascii_kc == MATRIX_KEY_NONE)
      return;

    if (ascii_kc == MATRIX_KEY_ACTION)
    {
      ESP_LOGI(TAG, "MATRIX_ACTION press row=%u col=%u", (unsigned)row,
               (unsigned)col);
      s_ui_action_pending = true;
      return;
    }

    if (s_ui_display && s_ui_display->screen == DISPLAY_SCREEN_CALCULATOR)
    {
      if (ascii_kc == '=')
      {
        s_calc_eq_hold.pressed = true;
        s_calc_eq_hold.pressed_at_us = esp_timer_get_time();
        return;
      }

      if (ascii_kc == MATRIX_KEY_ESC)
      {
        s_calc_esc_hold.pressed = true;
        s_calc_esc_hold.pressed_at_us = esp_timer_get_time();
        return;
      }

      if (calc_handle_key(&s_calc, ascii_kc) && s_ui_redraw)
      {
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
        err != ESP_ERR_NOT_SUPPORTED)
    {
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
  }
  else
  {
    if (s_ui_display && s_ui_display->screen == DISPLAY_SCREEN_CALCULATOR)
    {
      uint8_t ascii_kc = matrix_model_get_keycode(&s_matrix, row, col);
      if (ascii_kc == '=' && s_calc_eq_hold.pressed)
      {
        int64_t held_us = esp_timer_get_time() - s_calc_eq_hold.pressed_at_us;
        s_calc_eq_hold.pressed = false;
        if (held_us >= CALC_LONG_PRESS_US)
        {
          calc_clear_all(&s_calc, true);
        }
        else
        {
          calc_toggle_mode(&s_calc);
        }
        if (s_ui_redraw)
        {
          *s_ui_redraw = true;
        }
        return;
      }

      if (ascii_kc == MATRIX_KEY_ESC && s_calc_esc_hold.pressed)
      {
        int64_t held_us = esp_timer_get_time() - s_calc_esc_hold.pressed_at_us;
        s_calc_esc_hold.pressed = false;
        if (held_us >= CALC_LONG_PRESS_US)
        {
          calc_clear_entry(&s_calc);
        }
        else
        {
          calc_backspace_entry(&s_calc);
        }
        s_calc.has_error = false;
        calc_refresh_view(&s_calc);
        if (s_ui_redraw)
        {
          *s_ui_redraw = true;
        }
        return;
      }
    }

    /* Cancelar repeticion si se suelta la tecla activa */
    if (s_repeat.active && s_repeat.row == row && s_repeat.col == col)
    {
      s_repeat.active = false;
    }
  }
}

static TickType_t ui_poll_delay_ticks(void)
{
  TickType_t ticks = pdMS_TO_TICKS(CFG_UI_INPUT_POLL_MS);
  return (ticks == 0) ? 1 : ticks;
}

[[maybe_unused]] static esp_err_t init_spiffs(void)
{
  esp_vfs_spiffs_conf_t conf = {};
  conf.base_path = FRAME_MOUNT_PATH;
  conf.partition_label = FRAME_PARTITION_LABEL;
  conf.max_files = CFG_MAX_FRAMES + 2;
  conf.format_if_mount_failed = false;

  esp_err_t err = esp_vfs_spiffs_register(&conf);
  if (err != ESP_OK)
  {
    ESP_LOGE(TAG, "esp_vfs_spiffs_register failed: %s", esp_err_to_name(err));
    return err;
  }

  size_t total = 0;
  size_t used = 0;
  err = esp_spiffs_info(FRAME_PARTITION_LABEL, &total, &used);
  if (err == ESP_OK)
  {
    ESP_LOGI(TAG, "GIF SPIFFS mounted at %s. Total=%u Used=%u",
             FRAME_MOUNT_PATH, (unsigned)total, (unsigned)used);
  }

  return ESP_OK;
}

[[maybe_unused]] static esp_err_t open_frames(void)
{
  char path[CFG_MAX_PATH_LEN] = {0};

  s_frame_count = 0;
  for (int i = 0; i < CFG_MAX_FRAMES; i++)
  {
    snprintf(path, sizeof(path), "%s/frame_%04d.bin", FRAME_MOUNT_PATH, i);
    FILE *f = fopen(path, "rb");
    if (!f)
    {
      break;
    }

    if (fseek(f, 0, SEEK_END) != 0)
    {
      ESP_LOGW(TAG, "Could not inspect frame file: %s", path);
      fclose(f);
      break;
    }

    long frame_size = ftell(f);
    rewind(f);

    if (frame_size != (long)CFG_FRAME_BYTES)
    {
      ESP_LOGW(TAG, "Invalid frame size for %s: got %ld expected %u", path,
               frame_size, (unsigned)CFG_FRAME_BYTES);
      fclose(f);
      break;
    }

    s_frames[s_frame_count++] = f;
  }

  if (s_frame_count == 0)
  {
    ESP_LOGW(TAG, "No frames found in %s", FRAME_MOUNT_PATH);
    return ESP_ERR_NOT_FOUND;
  }

  ESP_LOGI(TAG, "Opened %d frame files", s_frame_count);
  return ESP_OK;
}

static void rgb332_to_rgb565_chunk(const uint8_t *src, uint8_t *dst,
                                   size_t pixels)
{
  for (size_t i = 0; i < pixels; i++)
  {
    uint8_t px = src[i];

    uint8_t r3 = (px >> 5) & 0x07;
    uint8_t g3 = (px >> 2) & 0x07;
    uint8_t b2 = px & 0x03;

    uint8_t r5 = (uint8_t)((r3 << 2) | (r3 >> 1));
    uint8_t g6 = (uint8_t)((g3 << 3) | g3);
    uint8_t b5 = (uint8_t)((b2 << 3) | (b2 << 1) | (b2 >> 1));

    uint16_t rgb565 = (uint16_t)((r5 << 11) | (g6 << 5) | b5);
    dst[(i * 2) + 0] = (uint8_t)(rgb565 >> 8);
    dst[(i * 2) + 1] = (uint8_t)(rgb565 & 0xFF);
  }
}

[[maybe_unused]] static esp_err_t stream_frame(FILE *f, uint8_t **bufs)
{
  uint8_t *read_buf = bufs[0];
  uint8_t *tx_buf = bufs[1];

  st7789_driver_set_window(s_spi, 0, 0, CFG_LCD_WIDTH - 1, CFG_LCD_HEIGHT - 1);

  size_t total_pixels = CFG_LCD_WIDTH * CFG_LCD_HEIGHT;
  size_t sent_pixels = 0;
  const size_t max_chunk_pixels = CFG_CHUNK_SIZE / 2;

  while (sent_pixels < total_pixels)
  {
    size_t chunk_pixels = total_pixels - sent_pixels;
    if (chunk_pixels > max_chunk_pixels)
    {
      chunk_pixels = max_chunk_pixels;
    }

    size_t got = fread(read_buf, 1, chunk_pixels, f);
    if (got != chunk_pixels)
    {
      ESP_LOGW(TAG, "Short GIF frame read: got %u expected %u",
               (unsigned)got, (unsigned)chunk_pixels);
      return ESP_FAIL;
    }

    rgb332_to_rgb565_chunk(read_buf, tx_buf, chunk_pixels);

    esp_err_t err = st7789_driver_write_bytes(s_spi, tx_buf, chunk_pixels * 2);
    if (err != ESP_OK)
    {
      ESP_LOGE(TAG, "stream_frame transmit failed: %s", esp_err_to_name(err));
      return err;
    }

    sent_pixels += chunk_pixels;
  }

  return ESP_OK;
}

static esp_err_t present_ui_frame(const uint8_t *framebuffer, uint8_t *tx_buf)
{
  st7789_driver_set_window(s_spi, 0, 0, CFG_LCD_WIDTH - 1, CFG_LCD_HEIGHT - 1);

  size_t total_pixels = CFG_LCD_WIDTH * CFG_LCD_HEIGHT;
  size_t sent_pixels = 0;
  const size_t max_chunk_pixels = CFG_CHUNK_SIZE / 2;

  while (sent_pixels < total_pixels)
  {
    size_t chunk_pixels = total_pixels - sent_pixels;
    if (chunk_pixels > max_chunk_pixels)
    {
      chunk_pixels = max_chunk_pixels;
    }

    rgb332_to_rgb565_chunk(&framebuffer[sent_pixels], tx_buf, chunk_pixels);

    esp_err_t err = st7789_driver_write_bytes(s_spi, tx_buf, chunk_pixels * 2);
    if (err != ESP_OK)
    {
      ESP_LOGE(TAG, "present_ui_frame transmit failed: %s",
               esp_err_to_name(err));
      return err;
    }

    sent_pixels += chunk_pixels;
  }

  return ESP_OK;
}

static void numpad_presenter_task(void *arg)
{
  (void)arg;

  ESP_ERROR_CHECK(st7789_driver_init(&s_spi));
  ESP_ERROR_CHECK(encoder_driver_init());
  ESP_ERROR_CHECK(matrix_driver_init(on_matrix_key));
  matrix_model_init(&s_matrix);
  led_driver_init();

  /* GIF queda en standby: no se monta ni se abre desde el flujo principal. */

  uint8_t *ui_framebuffer =
      (uint8_t *)heap_caps_malloc(CFG_UI_PIXELS, MALLOC_CAP_8BIT);
  if (!ui_framebuffer)
  {
    ESP_LOGE(TAG, "UI framebuffer allocation failed (need=%u)",
             (unsigned)CFG_UI_PIXELS);
    vTaskDelete(nullptr);
    return;
  }

  uint8_t *dma_bufs[CFG_PIPELINE_DEPTH] = {0};
  for (int i = 0; i < CFG_PIPELINE_DEPTH; i++)
  {
    dma_bufs[i] = (uint8_t *)heap_caps_malloc(CFG_CHUNK_SIZE, MALLOC_CAP_DMA);
    if (!dma_bufs[i])
    {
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
  if (comm_init == ESP_OK)
  {
    ESP_LOGI(TAG, "BLE HID listo (menu BT para pairing)");
  }
  else if (comm_init == ESP_ERR_NOT_SUPPORTED)
  {
    ESP_LOGI(TAG, "BLE HID no habilitado en sdkconfig");
  }
  else
  {
    ESP_LOGW(TAG, "BLE HID no disponible: %s", esp_err_to_name(comm_init));
  }

  usb_hid_driver_register_power_callback(on_usb_power_event, nullptr);
  s_usb_power_active =
      (usb_hid_driver_get_power_state() == USB_HID_POWER_ACTIVE);
  s_usb_inactive_since_us =
      s_usb_power_active ? 0 : esp_timer_get_time();
  apply_backlight(true);

  bool redraw = true;
  s_ui_display = &display;
  s_ui_redraw = &redraw;

  int64_t next_home_refresh_us = 0;
  ui_record_activity();

  /* Dibujar panel inicial antes de entrar al loop. */
  render_home(ui_framebuffer, dma_bufs[0]);
  next_home_refresh_us = esp_timer_get_time() + 1000000LL;
  redraw = false;

  while (true)
  {
    communication_model_process(&s_comm);

    process_usb_power_state();

    /* LED RGB: indicar modo de transporte */
    communication_transport_t transport =
        communication_model_get_transport(&s_comm);
    if (transport == COMM_TRANSPORT_USB)
    {
      led_driver_set_rgb(0, 0, 255); /* Azul = USB HID */
    }
    else if (transport == COMM_TRANSPORT_BLE &&
             communication_model_is_connected(&s_comm))
    {
      led_driver_set_rgb(255, 0, 0); /* Rojo = BLE HID */
    }
    else
    {
      led_driver_set_rgb(0, 0, 0); /* Apagado = sin conexion */
    }

    /* Escaneo de matriz de teclado */
    matrix_driver_scan();

    if (s_ui_action_pending)
    {
      s_ui_action_pending = false;
      ui_record_activity();
      trigger_ui_action_press();
    }

    /* Key repeat: disparar si la tecla sigue pulsada y vencio el timer */
    if (s_repeat.active)
    {
      if (!matrix_driver_is_pressed(s_repeat.row, s_repeat.col))
      {
        /* La tecla fue soltada entre callbacks (seguridad) */
        s_repeat.active = false;
      }
      else
      {
        int64_t now_us = esp_timer_get_time();
        if (now_us >= s_repeat.next_fire_us)
        {
          esp_err_t err = communication_model_send_key(&s_comm, s_repeat.hid_kc,
                                                       s_repeat.hid_mod);
          if (err != ESP_OK && err != ESP_ERR_INVALID_STATE &&
              err != ESP_ERR_NOT_SUPPORTED)
          {
            ESP_LOGW(TAG, "repeat send_key err: %s", esp_err_to_name(err));
          }
          if (s_repeat.in_delay_phase)
          {
            s_repeat.in_delay_phase = false;
          }
          s_repeat.next_fire_us = now_us + CFG_KEY_REPEAT_RATE_US;
        }
      }
    }

    encoder_input_event_t input = encoder_model_poll(&encoder);
    if (input.pressed)
    {
      ESP_LOGI(TAG, "ENCODER_SW press");
      ui_record_activity();
      s_ui_action_pending = true;
    }

    if (input.step != 0)
    {
      ui_record_activity();
    }

    if (display.screen != DISPLAY_SCREEN_HOME)
    {
      int64_t now_us = esp_timer_get_time();
      if (now_us - s_last_ui_input_us >= UI_MENU_TIMEOUT_US)
      {
        display.screen = DISPLAY_SCREEN_HOME;
        redraw = true;
        next_home_refresh_us = 0;
      }
    }

    switch (display.screen)
    {
    case DISPLAY_SCREEN_HOME:
    {
      if (input.step != 0)
      {
        uint16_t usage = (input.step > 0)
                             ? HID_USAGE_VOLUME_UP
                             : HID_USAGE_VOLUME_DOWN;

        /*
         * Un solo press → espera ≥ 1 connection interval → release.
         * No loopeamos: el acelerador ya vive en encoder_model (event.step
         * lleva la magnitud), pero HID consumer no entiende "magnitud".
         * El volumen se ajusta de a 1 unidad HID por detent, siempre.
         *
         * Si querés saltos mayores al girar rápido, la única forma portable
         * es repetir el ciclo press/release con un gap suficiente entre cada
         * uno (≥ 1 conn. interval), nunca en ráfaga.
         */
        int steps = (input.step > 0) ? input.step : -input.step;

        for (int i = 0; i < steps; i++)
        {
          esp_err_t err = communication_model_send_consumer(&s_comm, usage);
          if (err != ESP_OK &&
              err != ESP_ERR_INVALID_STATE &&
              err != ESP_ERR_NOT_SUPPORTED &&
              err != ESP_ERR_NOT_FINISHED)
          {
            ESP_LOGW(TAG, "volume HID press err: %s", esp_err_to_name(err));
          }

          /* Esperar al menos un connection interval completo antes
           * del release para que el host vea el press con seguridad. */
          vTaskDelay(pdMS_TO_TICKS(20)); /* ≥ connection interval mínimo */

          err = communication_model_send_consumer(&s_comm, 0);
          if (err != ESP_OK &&
              err != ESP_ERR_INVALID_STATE &&
              err != ESP_ERR_NOT_SUPPORTED &&
              err != ESP_ERR_NOT_FINISHED)
          {
            ESP_LOGW(TAG, "volume HID release err: %s", esp_err_to_name(err));
          }

          /* Gap entre repeticiones también debe ser ≥ 1 conn. interval */
          if (i + 1 < steps)
          {
            vTaskDelay(pdMS_TO_TICKS(20));
          }
        }

      }

      int64_t now_us = esp_timer_get_time();
      if (now_us >= next_home_refresh_us)
      {
        redraw = true;
        next_home_refresh_us = now_us + 1000000LL;
      }

      if (redraw)
      {
        render_home(ui_framebuffer, dma_bufs[0]);
        redraw = false;
      }

      vTaskDelay(ui_poll_delay_ticks());
      break;
    }

    case DISPLAY_SCREEN_MENU:
      if (input.step < 0)
      {
        display_model_menu_prev(&display);
        redraw = true;
      }
      if (input.step > 0)
      {
        display_model_menu_next(&display);
        redraw = true;
      }

      if (redraw)
      {
        display_view_render_menu(ui_framebuffer, &display.menu);
        ESP_ERROR_CHECK(present_ui_frame(ui_framebuffer, dma_bufs[0]));
        redraw = false;
      }
      vTaskDelay(ui_poll_delay_ticks());
      break;

    case DISPLAY_SCREEN_CALCULATOR:
      if (input.step != 0)
      {
        if (calc_scroll_stack(&s_calc, (int)input.step))
        {
          redraw = true;
        }
      }

      if (redraw)
      {
        display_view_render_calculator(
            ui_framebuffer, s_calc.entry_view, s_calc.stack_view[0],
            s_calc.stack_view[1], s_calc.stack_view[2],
          (s_calc.mode == CALC_MODE_SPECIAL), s_comm.usb_connected,
            s_calc.has_error);
        ESP_ERROR_CHECK(present_ui_frame(ui_framebuffer, dma_bufs[0]));
        redraw = false;
      }
      vTaskDelay(ui_poll_delay_ticks());
      break;

    case DISPLAY_SCREEN_BLUETOOTH:
      if (input.step != 0)
      {
        display.screen = DISPLAY_SCREEN_MENU;
        redraw = true;
        break;
      }

      if (redraw)
      {
        bool bt_connected =
            communication_model_get_transport(&s_comm) == COMM_TRANSPORT_BLE &&
            communication_model_is_connected(&s_comm);
        const char *action = s_comm.usb_connected
                                 ? "USB TIENE PRIORIDAD"
                                 : (bt_connected ? "PULSAR DESCONECTA"
                                                 : "PULSAR CONECTA");
        display_view_render_bluetooth(
            ui_framebuffer, s_comm.ble_ready,
            communication_model_is_pairing_enabled(&s_comm), bt_connected,
            communication_model_connected_device_label(&s_comm), action);
        ESP_ERROR_CHECK(present_ui_frame(ui_framebuffer, dma_bufs[0]));
        redraw = false;
      }
      vTaskDelay(ui_poll_delay_ticks());
      break;

    case DISPLAY_SCREEN_ERROR:
      if (redraw)
      {
        display_view_render_placeholder(ui_framebuffer, "ERROR",
                                        "ACCION NO DISP", "VUELVE AL MENU");
        ESP_ERROR_CHECK(present_ui_frame(ui_framebuffer, dma_bufs[0]));
        redraw = false;
      }
      vTaskDelay(ui_poll_delay_ticks());
      break;

    default:
      display.screen = DISPLAY_SCREEN_HOME;
      redraw = true;
      break;
    }
  }
}

esp_err_t numpad_presenter_start(void)
{
  BaseType_t ok = xTaskCreate(numpad_presenter_task, "numpad_presenter", 8192,
                              nullptr, 5, nullptr);
  return (ok == pdPASS) ? ESP_OK : ESP_FAIL;
}
