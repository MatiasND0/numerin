#include "tasks.h"

#include "numpad_presenter.h"

esp_err_t app_tasks_start(void)
{
    return numpad_presenter_start();
}
