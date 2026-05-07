#pragma once

#include "sdkconfig.h"
#include <stdint.h>

#if CONFIG_IDF_TARGET_ESP32S3
#define CFG_PIN_MOSI 11
#define CFG_PIN_CLK 12
#define CFG_PIN_DC 13
#define CFG_PIN_RST 10
#define CFG_PIN_BL 16

#define CFG_PIN_ENC_A                                                          \
  15 /* Reasignado: era GPIO4 (conflicto con ROW2 de matriz) */
#define CFG_PIN_ENC_B                                                          \
  14 /* Reasignado: era GPIO5 (conflicto con ROW3 de matriz) */
#define CFG_PIN_ENC_SW                                                         \
  16 /* Reasignado: era GPIO6 (conflicto con ROW4 de matriz) */

/* LED RGB WS2812 onboard (ESP32-S3-Zero Waveshare) */
#define CFG_PIN_LED_RGB 21

/* Matriz de teclado 5x4 (filas activas LOW, columnas activas LOW) */
#define CFG_MATRIX_ROWS 5
#define CFG_MATRIX_COLS 4
#define CFG_MATRIX_DEBOUNCE_MS 10

/* Filas: GPIO 2 ... 6 */
#define CFG_PIN_MAT_ROW0 1
#define CFG_PIN_MAT_ROW1 2
#define CFG_PIN_MAT_ROW2 3
#define CFG_PIN_MAT_ROW3 4
#define CFG_PIN_MAT_ROW4 5

/* Columnas: GPIO 1, 7, 8, 9 */
#define CFG_PIN_MAT_COL0 9
#define CFG_PIN_MAT_COL1 7
#define CFG_PIN_MAT_COL2 8
#define CFG_PIN_MAT_COL3 6

#else
#define CFG_PIN_MOSI 23
#define CFG_PIN_CLK 18
#define CFG_PIN_DC 2
#define CFG_PIN_RST 10
#define CFG_PIN_BL 15

#define CFG_PIN_ENC_A 32
#define CFG_PIN_ENC_B 33
#define CFG_PIN_ENC_SW 25

#define CFG_MATRIX_ROWS 5
#define CFG_MATRIX_COLS 4
#define CFG_MATRIX_DEBOUNCE_MS 10

#define CFG_PIN_MAT_ROW0 12
#define CFG_PIN_MAT_ROW1 13
#define CFG_PIN_MAT_ROW2 14
#define CFG_PIN_MAT_ROW3 15
#define CFG_PIN_MAT_ROW4 16
#define CFG_PIN_MAT_COL0 17
#define CFG_PIN_MAT_COL1 18
#define CFG_PIN_MAT_COL2 19
#define CFG_PIN_MAT_COL3 21
#endif

#define CFG_LCD_WIDTH 240
#define CFG_LCD_HEIGHT 240
#define CFG_UI_PIXELS (CFG_LCD_WIDTH * CFG_LCD_HEIGHT)

#define CFG_FRAME_BYTES CFG_UI_PIXELS
#define CFG_CHUNK_SIZE (16 * 1024)
#define CFG_PIPELINE_DEPTH 4

#define CFG_MAX_PATH_LEN 64
#define CFG_MAX_FRAMES 32

#define CFG_UI_INPUT_POLL_MS 4
#define CFG_ENC_STEPS_PER_DETENT 4
#define CFG_ENC_SW_DEBOUNCE_US 160000

// Encoder acceleration parameters
#define CFG_ENC_ACCEL_FAST_US  2000      // Fastest acceleration threshold (us)
#define CFG_ENC_ACCEL_SLOW_US  100000    // Slowest acceleration threshold (us)
#define CFG_ENC_ACCEL_MAX_STEP 4         // Maximum step multiplier

/* Key-repeat timing (microseconds) */
#define CFG_KEY_REPEAT_DELAY_US 500000 /* 500 ms initial delay  */
#define CFG_KEY_REPEAT_RATE_US 33000   /* ~30 Hz repeat rate    */
/* USB power: debounce antes de apagar backlight cuando USB queda inactivo (ms) */
#define CFG_USB_SLEEP_DELAY_MS 5000 /* 5 segundos tras USB inactivo */
#define CFG_USB_IDLE_TIMEOUT_US (CFG_USB_SLEEP_DELAY_MS * 1000LL)
