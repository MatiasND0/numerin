#include "display_model.h"

void display_model_init(display_model_t *model)
{
    if (!model) {
        return;
    }

    model->screen = DISPLAY_SCREEN_HOME;
    model->menu.selected = 0;
}

void display_model_menu_next(display_model_t *model)
{
    if (!model) {
        return;
    }

    model->menu.selected = (model->menu.selected + 1) % MENU_ITEM_COUNT;
}

void display_model_menu_prev(display_model_t *model)
{
    if (!model) {
        return;
    }

    model->menu.selected = (model->menu.selected + MENU_ITEM_COUNT - 1) % MENU_ITEM_COUNT;
}

menu_item_t display_model_selected_item(const display_model_t *model)
{
    if (!model) {
        return MENU_ITEM_CALCULATOR;
    }

    return (menu_item_t)model->menu.selected;
}
