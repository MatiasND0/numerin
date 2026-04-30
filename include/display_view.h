#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "display_model.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UI_WIDTH  240
#define UI_HEIGHT 240
#define UI_PIXELS (UI_WIDTH * UI_HEIGHT)

void display_view_render_home(uint8_t *framebuffer, const char *date_text,
                              const char *time_text, const char *profile,
                              int battery_percent, bool usb_connected,
                              bool ble_connected, const char *transport,
                              const char *volume_hint);
void display_view_render_menu(uint8_t *framebuffer, const menu_model_t *menu);
void display_view_render_bluetooth(uint8_t *framebuffer, bool bt_ready,
                                   bool bt_pairing_enabled, bool bt_connected,
                                   const char *device_name,
                                   const char *action_label);
void display_view_render_system_info(uint8_t *framebuffer, int frame_count, bool gif_available);
void display_view_render_placeholder(uint8_t *framebuffer, const char *title, const char *line1, const char *line2);
void display_view_render_calculator(uint8_t *framebuffer, const char *entry,
									const char *stack0, const char *stack1,
									const char *stack2, bool advanced_mode,
									bool usb_connected,
									bool has_error);

#ifdef __cplusplus
}
#endif
