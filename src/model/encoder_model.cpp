#include "encoder_model.h"

#include "encoder_driver.h"
#include "config.h"
#include "esp_timer.h"

void encoder_model_init(encoder_model_t *model)
{
    if (!model) {
        return;
    }

    model->prev_ab = ((encoder_driver_get_level_a() & 0x01) << 1) | (encoder_driver_get_level_b() & 0x01);
    model->accumulator = 0;
    model->last_dir = 0;
    model->prev_sw_level = encoder_driver_get_level_sw() & 0x01;
    model->last_sw_event_us = 0;
}

encoder_input_event_t encoder_model_poll(encoder_model_t *model)
{
    encoder_input_event_t event = {
        .step = 0,
        .pressed = false,
    };

    if (!model) {
        return event;
    }

    static const int8_t transition[16] = {
        0, -1, 1, 0,
        1, 0, 0, -1,
        -1, 0, 0, 1,
        0, 1, -1, 0,
    };

    int a = encoder_driver_get_level_a() & 0x01;
    int b = encoder_driver_get_level_b() & 0x01;
    int current_ab = (a << 1) | b;
    int previous_ab = model->prev_ab & 0x03;
    int idx = (previous_ab << 2) | current_ab;
    int delta = transition[idx & 0x0F];

    if (delta == 0 && current_ab != previous_ab) {
        int changed = previous_ab ^ current_ab;
        if (changed == 0x03 && model->last_dir != 0) {
            delta = (model->last_dir > 0) ? 2 : -2;
        }
    }

    if (delta != 0) {
        model->last_dir = (delta > 0) ? 1 : -1;
    }

    model->prev_ab = current_ab;
    model->accumulator += delta;

    if (model->accumulator >= CFG_ENC_STEPS_PER_DETENT) {
        event.step = 1;
        model->accumulator -= CFG_ENC_STEPS_PER_DETENT;
    } else if (model->accumulator <= -CFG_ENC_STEPS_PER_DETENT) {
        event.step = -1;
        model->accumulator += CFG_ENC_STEPS_PER_DETENT;
    }

    int sw = encoder_driver_get_level_sw() & 0x01;
    int64_t now = esp_timer_get_time();
    if (model->prev_sw_level == 1 && sw == 0 && (now - model->last_sw_event_us) >= CFG_ENC_SW_DEBOUNCE_US) {
        model->last_sw_event_us = now;
        event.pressed = true;
    }
    model->prev_sw_level = sw;

    return event;
}
