#include "encoder_model.h"
#include "encoder_driver.h"
#include "config.h"
#include "esp_timer.h"

/* ─── Helpers ────────────────────────────────────────────────────────────── */

/*
 * Calcula el multiplicador de aceleración en función del tiempo
 * transcurrido desde el último detent completo.
 *
 *  dt ≤ FAST_US  →  MAX_STEP
 *  dt ≥ SLOW_US  →  1
 *  intermedio    →  interpolación lineal entera
 */
static int accel_multiplier(int64_t dt_us)
{
    if (dt_us <= CFG_ENC_ACCEL_FAST_US) {
        return CFG_ENC_ACCEL_MAX_STEP;
    }
    if (dt_us >= CFG_ENC_ACCEL_SLOW_US) {
        return 1;
    }
    /* Escala lineal: 1 + (MAX-1) * (SLOW - dt) / (SLOW - FAST) */
    int64_t range = CFG_ENC_ACCEL_SLOW_US - CFG_ENC_ACCEL_FAST_US;
    int64_t above_fast = dt_us - CFG_ENC_ACCEL_FAST_US;
    int mul = CFG_ENC_ACCEL_MAX_STEP
              - (int)((above_fast * (CFG_ENC_ACCEL_MAX_STEP - 1)) / range);
    return mul < 1 ? 1 : mul;
}

/* ─── Init ───────────────────────────────────────────────────────────────── */

void encoder_model_init(encoder_model_t *model)
{
    if (!model) return;

    model->prev_ab         = ((encoder_driver_get_level_a() & 0x01) << 1)
                             | (encoder_driver_get_level_b() & 0x01);
    model->accumulator     = 0;
    model->last_dir        = 0;
    model->prev_sw_level   = encoder_driver_get_level_sw() & 0x01;
    model->last_sw_event_us = 0;
    model->last_step_us    = esp_timer_get_time();
}

/* ─── Poll ───────────────────────────────────────────────────────────────── */

encoder_input_event_t encoder_model_poll(encoder_model_t *model)
{
    encoder_input_event_t event = { .step = 0, .pressed = false };
    if (!model) return event;

    /* ── Tabla de transiciones en cuadratura ──────────────────────────────
     * idx = (prev_ab << 2) | current_ab  (4 bits)
     *
     *  +1 → transición CW válida
     *  -1 → transición CCW válida
     *   0 → sin movimiento o transición inválida (ruido / glitch)
     *   2 → dos pasos CW perdidos   (no se usa aquí, ver Fix A)
     *  -2 → dos pasos CCW perdidos  (ídem)
     * ─────────────────────────────────────────────────────────────────── */
    static const int8_t transition[16] = {
         0, -1,  1,  0,
         1,  0,  0, -1,
        -1,  0,  0,  1,
         0,  1, -1,  0,
    };

    int a           = encoder_driver_get_level_a() & 0x01;
    int b           = encoder_driver_get_level_b() & 0x01;
    int current_ab  = (a << 1) | b;
    int previous_ab = model->prev_ab & 0x03;
    int idx         = (previous_ab << 2) | current_ab;
    int delta       = transition[idx & 0x0F];

    /* ── FIX A: eliminado el bloque de salto doble ────────────────────────
     *
     * El bloque original inyectaba delta=±2 cuando ambos bits cambiaban
     * simultáneamente (changed == 0x03), usando last_dir como referencia.
     * Esto causaba inversiones espurias porque last_dir puede reflejar
     * un rebote anterior.
     *
     * Decisión: ignorar transiciones ambiguas. Una transición 00→11 o
     * 01→10 implica pérdida de al menos una muestra (polling demasiado
     * lento para la velocidad de giro). El acumulador absorbe el error
     * y el usuario no nota la pérdida de un sub-paso ocasional.
     * ─────────────────────────────────────────────────────────────────── */

    /* ── FIX B: resetear acumulador al cambiar de dirección ───────────────
     *
     * Sin este reset, al invertir el giro el acumulador retiene sesgo del
     * sentido anterior: necesitás recorrer ese remanente antes de generar
     * el primer step inverso. Esto se percibe como "el primer paso en
     * sentido contrario no responde".
     * ─────────────────────────────────────────────────────────────────── */
    if (delta != 0) {
        bool dir_changed = (model->last_dir != 0) &&
                           ((delta > 0) != (model->last_dir > 0));
        if (dir_changed) {
            model->accumulator = 0;
        }
        model->last_dir = (delta > 0) ? 1 : -1;
    }

    model->prev_ab     = current_ab;
    model->accumulator += delta;

    /* ── Detent detection + aceleración ───────────────────────────────────
     *
     * Cuando el acumulador cruza ±CFG_ENC_STEPS_PER_DETENT se genera un
     * paso lógico. El multiplicador de aceleración se calcula a partir del
     * intervalo entre el detent anterior y éste: cuanto más rápido girás,
     * mayor el salto.
     * ─────────────────────────────────────────────────────────────────── */
    if (model->accumulator >= CFG_ENC_STEPS_PER_DETENT ||
        model->accumulator <= -CFG_ENC_STEPS_PER_DETENT)
    {
        int64_t now = esp_timer_get_time();
        int64_t dt  = now - model->last_step_us;
        int     mul = accel_multiplier(dt);

        if (model->accumulator >= CFG_ENC_STEPS_PER_DETENT) {
            event.step         =  mul;
            model->accumulator -= CFG_ENC_STEPS_PER_DETENT;
        } else {
            event.step         = -mul;
            model->accumulator += CFG_ENC_STEPS_PER_DETENT;
        }

        model->last_step_us = now;
    }

    /* ── FIX C: switch — verificar polaridad activa ───────────────────────
     *
     * La condición (prev==1 && sw==0) asume switch activo en bajo
     * (pull-up + cierre a GND). Si tu hardware es activo en alto,
     * invertí la condición a (prev==0 && sw==1).
     *
     * El debounce sigue igual: solo se registra si pasaron al menos
     * CFG_ENC_SW_DEBOUNCE_US desde el último evento.
     * ─────────────────────────────────────────────────────────────────── */
    int     sw  = encoder_driver_get_level_sw() & 0x01;
    int64_t now = esp_timer_get_time();

    if (model->prev_sw_level == 1 && sw == 0 &&
        (now - model->last_sw_event_us) >= CFG_ENC_SW_DEBOUNCE_US)
    {
        model->last_sw_event_us = now;
        event.pressed = true;
    }
    model->prev_sw_level = sw;

    return event;
}