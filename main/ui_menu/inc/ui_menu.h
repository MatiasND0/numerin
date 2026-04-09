#pragma once

#include <stdbool.h>
#include <stdint.h>

#define UI_WIDTH   240
#define UI_HEIGHT  240
#define UI_PIXELS  (UI_WIDTH * UI_HEIGHT)

typedef enum {
    UI_MENU_ITEM_PLAY_GIF = 0,
    UI_MENU_ITEM_HID_CONFIG,
    UI_MENU_ITEM_BT_CONNECT,
    UI_MENU_ITEM_SYSTEM_INFO,
    UI_MENU_ITEM_COUNT,
} ui_menu_item_t;

typedef struct {
    int selected;
} ui_menu_state_t;

void ui_menu_init(ui_menu_state_t *state);
void ui_menu_next(ui_menu_state_t *state);
void ui_menu_prev(ui_menu_state_t *state);
ui_menu_item_t ui_menu_get_selected(const ui_menu_state_t *state);

void ui_menu_render(uint8_t *framebuffer, const ui_menu_state_t *state, bool gif_available);
void ui_render_bluetooth(uint8_t *framebuffer, bool bt_ready, bool bt_pairing_enabled, bool bt_connected);
void ui_render_system_info(uint8_t *framebuffer, int frame_count, bool gif_available);
void ui_render_placeholder(uint8_t *framebuffer, const char *title, const char *line1, const char *line2);
