#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    DISPLAY_SCREEN_HOME = 0,
    DISPLAY_SCREEN_MENU,
    DISPLAY_SCREEN_BLUETOOTH,
    DISPLAY_SCREEN_CALCULATOR,
    DISPLAY_SCREEN_ERROR,
} display_screen_t;

typedef enum {
    MENU_ITEM_CALCULATOR = 0,
    MENU_ITEM_BLUETOOTH,
    MENU_ITEM_HOME,
    MENU_ITEM_COUNT,
} menu_item_t;

typedef struct {
    int selected;
} menu_model_t;

typedef struct {
    display_screen_t screen;
    menu_model_t menu;
} display_model_t;

void display_model_init(display_model_t *model);
void display_model_menu_next(display_model_t *model);
void display_model_menu_prev(display_model_t *model);
menu_item_t display_model_selected_item(const display_model_t *model);

#ifdef __cplusplus
}
#endif
