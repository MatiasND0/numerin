#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int step;
    bool pressed;
} encoder_input_event_t;

typedef struct {
    int prev_ab;
    int accumulator;
    int last_dir;
    int prev_sw_level;
    int64_t last_sw_event_us;
    int64_t last_step_us;
} encoder_model_t;

void encoder_model_init(encoder_model_t *model);
encoder_input_event_t encoder_model_poll(encoder_model_t *model);
