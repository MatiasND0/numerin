#pragma once

#include <stdint.h>
#include "sdkconfig.h"

#if CONFIG_IDF_TARGET_ESP32S3
#define CFG_PIN_MOSI 11
#define CFG_PIN_CLK  12
#define CFG_PIN_DC   10
#define CFG_PIN_RST  9
#define CFG_PIN_BL   13

#define CFG_PIN_ENC_A   4
#define CFG_PIN_ENC_B   5
#define CFG_PIN_ENC_SW  6
#else
#define CFG_PIN_MOSI 23
#define CFG_PIN_CLK  18
#define CFG_PIN_DC   2
#define CFG_PIN_RST  5
#define CFG_PIN_BL   15

#define CFG_PIN_ENC_A   32
#define CFG_PIN_ENC_B   33
#define CFG_PIN_ENC_SW  25
#endif

#define CFG_LCD_WIDTH   240
#define CFG_LCD_HEIGHT  240
#define CFG_UI_PIXELS   (CFG_LCD_WIDTH * CFG_LCD_HEIGHT)

#define CFG_FRAME_BYTES     (CFG_LCD_WIDTH * CFG_LCD_HEIGHT * 2)
#define CFG_CHUNK_SIZE      (16 * 1024)
#define CFG_PIPELINE_DEPTH  4

#define CFG_MAX_PATH_LEN    64
#define CFG_MAX_FRAMES      32

#define CFG_UI_INPUT_POLL_MS      4
#define CFG_ENC_STEPS_PER_DETENT  4
#define CFG_ENC_SW_DEBOUNCE_US    160000
