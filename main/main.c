#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_spiffs.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "rom/ets_sys.h"

#include "hid_ble.h"
#include "st7789.h"
#include "ui_menu.h"

#if CONFIG_IDF_TARGET_ESP32S3
// ESP32-S3-Zero: el mapeo del proyecto en ESP32 (23/18/32/33/25) no es válido.
// Usar GPIOs generales expuestos y válidos en S3.
#define PIN_MOSI 11
#define PIN_CLK  12
#define PIN_DC   10
#define PIN_BL   13

#define PIN_ENC_A   4
#define PIN_ENC_B   5
#define PIN_ENC_SW  6
#else
#define PIN_MOSI 23
#define PIN_CLK  18
#define PIN_DC   2
#define PIN_BL   15

#define PIN_ENC_A   32
#define PIN_ENC_B   33
#define PIN_ENC_SW  25
#endif

#define LCD_W               240
#define LCD_H               240
#define FRAME_BYTES         (LCD_W * LCD_H * 2)
#define CHUNK_SIZE          (16 * 1024)
#define PIPELINE_DEPTH      4
#define TARGET_FRAME_US     0
#define MAX_PATH_LEN        64
#define MAX_FRAMES          32
#define ENC_SW_DEBOUNCE_US  160000
#define UI_INPUT_POLL_MS    4
#define ENC_STEPS_PER_DETENT 4
#define ENCODER_DEBUG_LOGS  1
#define ENC_LOG_THROTTLE_US 12000

typedef enum {
    APP_SCREEN_MENU = 0,
    APP_SCREEN_PLAY_GIF,
    APP_SCREEN_HID_CONFIG,
    APP_SCREEN_BT_CONNECT,
    APP_SCREEN_SYSTEM_INFO,
    APP_SCREEN_ERROR,
} app_screen_t;

static const char *TAG = "app";

static spi_device_handle_t spi;
static FILE *frames[MAX_FRAMES];
static int frame_count = 0;

static TickType_t ui_poll_delay_ticks(void)
{
    TickType_t ticks = pdMS_TO_TICKS(UI_INPUT_POLL_MS);
    return (ticks == 0) ? 1 : ticks;
}

static void drain_pending_transactions(void)
{
    spi_transaction_t *ret_t = NULL;
    while (spi_device_get_trans_result(spi, &ret_t, 0) == ESP_OK) {
        ;
    }
}

static esp_err_t init_spiffs(void)
{
    esp_vfs_spiffs_conf_t conf = {
        .base_path = "/spiffs",
        .partition_label = "storage",
        .max_files = MAX_FRAMES + 2,
        .format_if_mount_failed = false,
    };

    esp_err_t err = esp_vfs_spiffs_register(&conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_vfs_spiffs_register failed: %s", esp_err_to_name(err));
        return err;
    }

    size_t total = 0;
    size_t used = 0;
    err = esp_spiffs_info(NULL, &total, &used);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "SPIFFS mounted. Total=%u Used=%u", (unsigned)total, (unsigned)used);
    }

    return ESP_OK;
}

static esp_err_t open_frames(void)
{
    char path[MAX_PATH_LEN];

    frame_count = 0;
    for (int i = 0; i < MAX_FRAMES; i++) {
        snprintf(path, sizeof(path), "/spiffs/frame_%04d.bin", i);
        FILE *f = fopen(path, "rb");
        if (!f) {
            break;
        }
        frames[frame_count++] = f;
    }

    if (frame_count == 0) {
        ESP_LOGW(TAG, "No frames found in /spiffs");
        return ESP_ERR_NOT_FOUND;
    }

    ESP_LOGI(TAG, "Opened %d frame files", frame_count);
    return ESP_OK;
}

static esp_err_t init_display_and_spi(void)
{
    gpio_set_direction(PIN_BL, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_BL, 1);

    spi_bus_config_t buscfg = {
        .mosi_io_num = PIN_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = PIN_CLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = CHUNK_SIZE,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO), TAG, "spi_bus_initialize failed");

    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = 26600000,
        .mode = 3,
        .spics_io_num = -1,
        .queue_size = PIPELINE_DEPTH,
        .flags = SPI_DEVICE_HALFDUPLEX,
    };
    ESP_RETURN_ON_ERROR(spi_bus_add_device(SPI2_HOST, &devcfg, &spi), TAG, "spi_bus_add_device failed");

    st7789_init(spi);
    return ESP_OK;
}

static void init_encoder_inputs(void)
{
    const gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << PIN_ENC_A) | (1ULL << PIN_ENC_B) | (1ULL << PIN_ENC_SW),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    ESP_ERROR_CHECK(gpio_config(&cfg));
}

static bool button_falling_edge(int pin, int *prev_level, int64_t *last_event_us)
{
    int level = gpio_get_level(pin);
    int64_t now = esp_timer_get_time();

    bool pressed = false;
    if (*prev_level == 1 && level == 0 && (now - *last_event_us) >= ENC_SW_DEBOUNCE_US) {
        *last_event_us = now;
        pressed = true;
    }

    *prev_level = level;
    return pressed;
}

static int encoder_read_step(int *prev_ab, int *accumulator, int *last_dir)
{
    // Gray-code transition table for a mechanical quadrature encoder.
    // Invalid transitions evaluate to 0, reducing bounce artifacts.
    static const int8_t transition[16] = {
        0, -1, 1,  0,
        1,  0, 0, -1,
        -1, 0, 0,  1,
        0,  1, -1, 0,
    };

    int a = gpio_get_level(PIN_ENC_A) & 0x01;
    int b = gpio_get_level(PIN_ENC_B) & 0x01;
    int previous_ab = *prev_ab & 0x03;
    int current_ab = (a << 1) | b;

    int idx = (previous_ab << 2) | current_ab;
    int delta = transition[idx & 0x0F];
    bool recovered_skip = false;
    if (delta == 0 && current_ab != previous_ab) {
        int changed = previous_ab ^ current_ab;
        // Two bits changed at once means we likely skipped an intermediate state.
        if (changed == 0x03 && *last_dir != 0) {
            delta = (*last_dir > 0) ? 2 : -2;
            recovered_skip = true;
        }
    }

    if (delta != 0) {
        *last_dir = (delta > 0) ? 1 : -1;
    }

    *prev_ab = current_ab;

    *accumulator += delta;
    int step = 0;
    if (*accumulator >= ENC_STEPS_PER_DETENT) {
        step = 1;
        *accumulator -= ENC_STEPS_PER_DETENT;
    } else if (*accumulator <= -ENC_STEPS_PER_DETENT) {
        step = -1;
        *accumulator += ENC_STEPS_PER_DETENT;
    }

#if ENCODER_DEBUG_LOGS
    if (current_ab != previous_ab) {
        static int64_t last_trans_log_us = 0;
        int64_t now = esp_timer_get_time();

        if ((now - last_trans_log_us) >= ENC_LOG_THROTTLE_US) {
            ESP_LOGI(TAG,
                     "ENC trans prev=%d curr=%d idx=0x%X delta=%d acc=%d step=%d%s",
                     previous_ab,
                     current_ab,
                     idx & 0x0F,
                     delta,
                     *accumulator,
                     step,
                     recovered_skip ? " recovered-skip" : "");
            last_trans_log_us = now;
        }
    }

    if (current_ab != previous_ab && delta == 0) {
        static int64_t last_invalid_log_us = 0;
        int64_t now = esp_timer_get_time();
        if ((now - last_invalid_log_us) >= (ENC_LOG_THROTTLE_US * 3)) {
            ESP_LOGW(TAG,
                     "ENC invalid transition prev=%d curr=%d (rebote o A/B invertidos)",
                     previous_ab,
                     current_ab);
            last_invalid_log_us = now;
        }
    }
#endif

    return step;
}

static esp_err_t stream_frame_dma(FILE *f, uint8_t **bufs)
{
    spi_transaction_t trans[PIPELINE_DEPTH] = { 0 };
    spi_transaction_t *ret_t = NULL;

    size_t sent = 0;
    int in_flight = 0;

    size_t current_len = fread(bufs[0], 1, CHUNK_SIZE, f);
    int current_idx = 0;
    if (current_len == 0) {
        return ESP_FAIL;
    }

    st7789_set_window(spi, 0, 0, LCD_W - 1, LCD_H - 1);
    gpio_set_level(PIN_DC, 1);

    while (current_len > 0) {
        memset(&trans[current_idx], 0, sizeof(spi_transaction_t));
        trans[current_idx].length = current_len * 8;
        trans[current_idx].tx_buffer = bufs[current_idx];

        esp_err_t qret = spi_device_queue_trans(spi, &trans[current_idx], portMAX_DELAY);
        if (qret != ESP_OK) {
            drain_pending_transactions();
            ESP_LOGE(TAG, "queue_trans failed: %s", esp_err_to_name(qret));
            return qret;
        }
        in_flight++;
        sent += current_len;

        int next_idx = (current_idx + 1) % PIPELINE_DEPTH;
        size_t remaining = (sent < FRAME_BYTES) ? (FRAME_BYTES - sent) : 0;
        size_t to_read = (remaining > CHUNK_SIZE) ? CHUNK_SIZE : remaining;
        size_t next_len = 0;

        if (in_flight >= PIPELINE_DEPTH) {
            esp_err_t gret = spi_device_get_trans_result(spi, &ret_t, portMAX_DELAY);
            if (gret != ESP_OK) {
                drain_pending_transactions();
                ESP_LOGE(TAG, "get_trans_result failed: %s", esp_err_to_name(gret));
                return gret;
            }
            in_flight--;
        }

        if (to_read > 0) {
            next_len = fread(bufs[next_idx], 1, to_read, f);
        }

        if (next_len == 0 && in_flight > 0) {
            esp_err_t gret = spi_device_get_trans_result(spi, &ret_t, portMAX_DELAY);
            if (gret != ESP_OK) {
                drain_pending_transactions();
                ESP_LOGE(TAG, "get_trans_result failed: %s", esp_err_to_name(gret));
                return gret;
            }
            in_flight--;
        }

        current_idx = next_idx;
        current_len = next_len;
    }

    while (in_flight > 0) {
        esp_err_t dret = spi_device_get_trans_result(spi, &ret_t, portMAX_DELAY);
        if (dret != ESP_OK) {
            drain_pending_transactions();
            ESP_LOGE(TAG, "drain get_trans_result failed: %s", esp_err_to_name(dret));
            return dret;
        }
        in_flight--;
    }

    return (sent == FRAME_BYTES) ? ESP_OK : ESP_FAIL;
}

static esp_err_t present_ui_frame(const uint8_t *framebuffer, uint8_t *tx_buf)
{
    st7789_set_window(spi, 0, 0, LCD_W - 1, LCD_H - 1);
    gpio_set_level(PIN_DC, 1);

    size_t total_pixels = LCD_W * LCD_H;
    size_t sent_pixels = 0;
    const size_t max_chunk_pixels = CHUNK_SIZE / 2;

    while (sent_pixels < total_pixels) {
        size_t chunk_pixels = total_pixels - sent_pixels;
        if (chunk_pixels > max_chunk_pixels) {
            chunk_pixels = max_chunk_pixels;
        }

        for (size_t i = 0; i < chunk_pixels; i++) {
            uint8_t px = framebuffer[sent_pixels + i];

            uint8_t r3 = (px >> 5) & 0x07;
            uint8_t g3 = (px >> 2) & 0x07;
            uint8_t b2 = px & 0x03;

            uint8_t r5 = (uint8_t)((r3 << 2) | (r3 >> 1));
            uint8_t g6 = (uint8_t)((g3 << 3) | g3);
            uint8_t b5 = (uint8_t)((b2 << 3) | (b2 << 1) | (b2 >> 1));

            uint16_t rgb565 = (uint16_t)((r5 << 11) | (g6 << 5) | b5);
            tx_buf[(i * 2) + 0] = (uint8_t)(rgb565 >> 8);
            tx_buf[(i * 2) + 1] = (uint8_t)(rgb565 & 0xFF);
        }

        spi_transaction_t t = {
            .length = (chunk_pixels * 2) * 8,
            .tx_buffer = tx_buf,
        };

        esp_err_t err = spi_device_transmit(spi, &t);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "present_ui_frame transmit failed: %s", esp_err_to_name(err));
            return err;
        }

        sent_pixels += chunk_pixels;
    }

    return ESP_OK;
}

void app_main(void)
{
    ESP_ERROR_CHECK(init_display_and_spi());
    init_encoder_inputs();

    ESP_LOGI(TAG,
             "Encoder pins: A=GPIO%d B=GPIO%d SW=GPIO%d",
             PIN_ENC_A,
             PIN_ENC_B,
             PIN_ENC_SW);

    bool gif_available = false;
    if (init_spiffs() == ESP_OK && open_frames() == ESP_OK) {
        gif_available = true;
    } else {
        ESP_LOGW(TAG, "GIF playback not available. Check SPIFFS frames.");
    }

    size_t heap8_free = heap_caps_get_free_size(MALLOC_CAP_8BIT);
    size_t heap8_largest = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
    ESP_LOGI(TAG,
             "Heap 8-bit before UI fb alloc: free=%u largest=%u need=%u",
             (unsigned)heap8_free,
             (unsigned)heap8_largest,
             (unsigned)UI_PIXELS);

    uint8_t *ui_framebuffer = (uint8_t *)heap_caps_malloc(UI_PIXELS, MALLOC_CAP_8BIT);
    if (!ui_framebuffer) {
        ESP_LOGE(TAG, "UI framebuffer allocation failed (need=%u)", (unsigned)UI_PIXELS);
        return;
    }

    uint8_t *dma_bufs[PIPELINE_DEPTH] = { 0 };
    for (int i = 0; i < PIPELINE_DEPTH; i++) {
        dma_bufs[i] = (uint8_t *)heap_caps_malloc(CHUNK_SIZE, MALLOC_CAP_DMA);
        if (!dma_bufs[i]) {
            ESP_LOGE(TAG, "DMA buffer allocation failed at %d", i);
            return;
        }
    }

    int prev_ab = ((gpio_get_level(PIN_ENC_A) & 0x01) << 1) | (gpio_get_level(PIN_ENC_B) & 0x01);
    int enc_accumulator = 0;
    int enc_last_dir = 0;
    int prev_select = gpio_get_level(PIN_ENC_SW) & 0x01;
    int64_t select_t0 = 0;

    ui_menu_state_t menu;
    ui_menu_init(&menu);

    bool bt_ready = false;
    esp_err_t bt_init = hid_ble_init();
    if (bt_init == ESP_OK) {
        bt_ready = true;
        ESP_LOGI(TAG, "BLE HID listo (menu BT para pairing)");
    } else {
        if (bt_init == ESP_ERR_NOT_SUPPORTED) {
            ESP_LOGI(TAG, "BLE HID no habilitado en sdkconfig");
        } else {
            ESP_LOGW(TAG, "BLE HID no disponible: %s", esp_err_to_name(bt_init));
        }
    }

    app_screen_t screen = APP_SCREEN_MENU;
    bool redraw = true;

    int frame_index = 0;
    int frames_shown = 0;
    int64_t fps_t0 = esp_timer_get_time();

    while (1) {
        int enc_step = encoder_read_step(&prev_ab, &enc_accumulator, &enc_last_dir);
        bool select_pressed = button_falling_edge(PIN_ENC_SW, &prev_select, &select_t0);

#if ENCODER_DEBUG_LOGS
        if (enc_step != 0) {
            ESP_LOGI(TAG, "ENC detent step=%d screen=%d menu_idx=%d", enc_step, (int)screen, menu.selected);
        }
        if (select_pressed) {
            ESP_LOGI(TAG, "ENC button pressed screen=%d menu_idx=%d ab=%d", (int)screen, menu.selected, prev_ab);
        }
#endif

        switch (screen) {
        case APP_SCREEN_MENU: {
            if (enc_step < 0) {
                ui_menu_prev(&menu);
                redraw = true;
            }
            if (enc_step > 0) {
                ui_menu_next(&menu);
                redraw = true;
            }
            if (select_pressed) {
                ui_menu_item_t selected = ui_menu_get_selected(&menu);
                if (selected == UI_MENU_ITEM_PLAY_GIF) {
                    if (gif_available) {
                        screen = APP_SCREEN_PLAY_GIF;
                    } else {
                        screen = APP_SCREEN_ERROR;
                    }
                } else if (selected == UI_MENU_ITEM_HID_CONFIG) {
                    screen = APP_SCREEN_HID_CONFIG;
                } else if (selected == UI_MENU_ITEM_BT_CONNECT) {
                    screen = APP_SCREEN_BT_CONNECT;
                } else {
                    screen = APP_SCREEN_SYSTEM_INFO;
                }
                redraw = true;
            }

            if (redraw) {
                ui_menu_render(ui_framebuffer, &menu, gif_available);
                ESP_ERROR_CHECK(present_ui_frame(ui_framebuffer, dma_bufs[0]));
                redraw = false;
            }

            vTaskDelay(ui_poll_delay_ticks());
            break;
        }

        case APP_SCREEN_PLAY_GIF: {
            if (select_pressed) {
                screen = APP_SCREEN_MENU;
                redraw = true;
                break;
            }

            if (!gif_available || frame_count == 0) {
                screen = APP_SCREEN_ERROR;
                redraw = true;
                break;
            }

            int64_t start_us = esp_timer_get_time();

            FILE *f = frames[frame_index];
            rewind(f);

            esp_err_t err = stream_frame_dma(f, dma_bufs);
            if (err != ESP_OK) {
                ESP_LOGW(TAG, "Invalid frame index: %d", frame_index);
                frame_index = 0;
                continue;
            }

            frame_index = (frame_index + 1) % frame_count;
            frames_shown++;

            int64_t now_us = esp_timer_get_time();
            if (now_us - fps_t0 >= 1000000) {
                float fps = (frames_shown * 1000000.0f) / (float)(now_us - fps_t0);
                ESP_LOGI(TAG, "GIF FPS: %.1f", fps);
                frames_shown = 0;
                fps_t0 = now_us;
            }

            int64_t elapsed_us = esp_timer_get_time() - start_us;
            if (TARGET_FRAME_US > 0) {
                int32_t wait_us = (int32_t)(TARGET_FRAME_US - elapsed_us);
                if (wait_us > 0) {
                    ets_delay_us(wait_us);
                }
            } else {
                // Sin framerate objetivo, ceder CPU para que IDLE0 alimente el Task WDT.
                // Evita watchdog cuando la reproduccion de GIF corre en bucle continuo.
                vTaskDelay(pdMS_TO_TICKS(1));
            }
            break;
        }

        case APP_SCREEN_HID_CONFIG: {
            if (redraw) {
                ui_render_placeholder(ui_framebuffer,
                                      "CONFIG HID",
                                      "PROXIMA ETAPA",
                                      "MAPEO Y MACROS");
                ESP_ERROR_CHECK(present_ui_frame(ui_framebuffer, dma_bufs[0]));
                redraw = false;
            }

            if (select_pressed) {
                screen = APP_SCREEN_MENU;
                redraw = true;
            }

            vTaskDelay(ui_poll_delay_ticks());
            break;
        }

        case APP_SCREEN_BT_CONNECT: {
            bool bt_pairing_enabled = bt_ready && hid_ble_is_pairing_enabled();
            bool bt_connected = bt_ready && hid_ble_is_connected();

            if (redraw) {
                ui_render_bluetooth(ui_framebuffer, bt_ready, bt_pairing_enabled, bt_connected);
                ESP_ERROR_CHECK(present_ui_frame(ui_framebuffer, dma_bufs[0]));
                redraw = false;
            }

            if (select_pressed) {
                if (!bt_ready) {
                    screen = APP_SCREEN_MENU;
                } else if (bt_connected) {
                    screen = APP_SCREEN_MENU;
                } else {
                    bool next_pairing = !bt_pairing_enabled;
                    esp_err_t err = hid_ble_set_pairing_enabled(next_pairing);
                    if (err == ESP_OK) {
                        ESP_LOGI(TAG, "BT pairing %s", next_pairing ? "ENABLED" : "DISABLED");
                    } else {
                        ESP_LOGW(TAG, "No se pudo cambiar pairing: %s", esp_err_to_name(err));
                    }
                }
                redraw = true;
            }

            if (enc_step != 0 && !select_pressed) {
                if (bt_ready && bt_connected) {
                    int step_count = (enc_step > 0) ? enc_step : -enc_step;
                    int8_t wheel = (enc_step > 0) ? 1 : -1;

                    for (int i = 0; i < step_count; i++) {
                        esp_err_t err = hid_ble_send_scroll(wheel);
                        if (err != ESP_OK) {
                            ESP_LOGW(TAG, "HID scroll fallo: %s", esp_err_to_name(err));
                            break;
                        }
                    }
                } else {
                    screen = APP_SCREEN_MENU;
                    redraw = true;
                }
            }

            vTaskDelay(ui_poll_delay_ticks());
            break;
        }

        case APP_SCREEN_SYSTEM_INFO: {
            if (redraw) {
                ui_render_system_info(ui_framebuffer, frame_count, gif_available);
                ESP_ERROR_CHECK(present_ui_frame(ui_framebuffer, dma_bufs[0]));
                redraw = false;
            }

            if (select_pressed) {
                screen = APP_SCREEN_MENU;
                redraw = true;
            }

            vTaskDelay(ui_poll_delay_ticks());
            break;
        }

        case APP_SCREEN_ERROR: {
            if (redraw) {
                ui_render_placeholder(ui_framebuffer,
                                      "ERROR",
                                      "NO HAY FRAMES",
                                      "EN /SPIFFS");
                ESP_ERROR_CHECK(present_ui_frame(ui_framebuffer, dma_bufs[0]));
                redraw = false;
            }

            if (select_pressed) {
                screen = APP_SCREEN_MENU;
                redraw = true;
            }

            vTaskDelay(ui_poll_delay_ticks());
            break;
        }

        default:
            screen = APP_SCREEN_MENU;
            redraw = true;
            break;
        }
    }
}
