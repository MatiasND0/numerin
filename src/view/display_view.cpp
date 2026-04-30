#include "display_view.h"

#include <stdio.h>

typedef struct {
    char c;
    uint8_t rows[5];
} glyph3x5_t;

static const glyph3x5_t font3x5[] = {
    { ' ', { 0, 0, 0, 0, 0 } },
    { ':', { 0, 2, 0, 2, 0 } },
    { '/', { 1, 1, 2, 4, 4 } },
    { '*', { 5, 2, 7, 2, 5 } },
    { '-', { 0, 0, 7, 0, 0 } },
    { '+', { 0, 2, 7, 2, 0 } },
    { '.', { 0, 0, 0, 0, 2 } },
    { '%', { 5, 1, 2, 4, 5 } },
    { '?', { 7, 1, 3, 0, 2 } },
    { '0', { 7, 5, 5, 5, 7 } },
    { '1', { 2, 6, 2, 2, 7 } },
    { '2', { 7, 1, 7, 4, 7 } },
    { '3', { 7, 1, 7, 1, 7 } },
    { '4', { 5, 5, 7, 1, 1 } },
    { '5', { 7, 4, 7, 1, 7 } },
    { '6', { 7, 4, 7, 5, 7 } },
    { '7', { 7, 1, 1, 1, 1 } },
    { '8', { 7, 5, 7, 5, 7 } },
    { '9', { 7, 5, 7, 1, 7 } },
    { 'A', { 7, 5, 7, 5, 5 } },
    { 'B', { 6, 5, 6, 5, 6 } },
    { 'C', { 7, 4, 4, 4, 7 } },
    { 'D', { 6, 5, 5, 5, 6 } },
    { 'E', { 7, 4, 6, 4, 7 } },
    { 'F', { 7, 4, 6, 4, 4 } },
    { 'G', { 7, 4, 5, 5, 7 } },
    { 'H', { 5, 5, 7, 5, 5 } },
    { 'I', { 7, 2, 2, 2, 7 } },
    { 'J', { 1, 1, 1, 5, 7 } },
    { 'K', { 5, 5, 6, 5, 5 } },
    { 'L', { 4, 4, 4, 4, 7 } },
    { 'M', { 5, 7, 7, 5, 5 } },
    { 'N', { 5, 7, 7, 7, 5 } },
    { 'O', { 7, 5, 5, 5, 7 } },
    { 'P', { 7, 5, 7, 4, 4 } },
    { 'Q', { 7, 5, 5, 7, 1 } },
    { 'R', { 7, 5, 7, 6, 5 } },
    { 'S', { 7, 4, 7, 1, 7 } },
    { 'T', { 7, 2, 2, 2, 2 } },
    { 'U', { 5, 5, 5, 5, 7 } },
    { 'V', { 5, 5, 5, 5, 2 } },
    { 'W', { 5, 5, 7, 7, 5 } },
    { 'X', { 5, 5, 2, 5, 5 } },
    { 'Y', { 5, 5, 2, 2, 2 } },
    { 'Z', { 7, 1, 2, 4, 7 } },
};

#define FONT_CHAR_W 3
#define FONT_CHAR_H 5

static inline uint8_t rgb332(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint8_t)((r & 0xE0) | ((g & 0xE0) >> 3) | (b >> 6));
}

static inline void put_pixel(uint8_t *framebuffer, int x, int y, uint8_t color)
{
    if (x < 0 || x >= UI_WIDTH || y < 0 || y >= UI_HEIGHT) {
        return;
    }
    framebuffer[(y * UI_WIDTH) + x] = color;
}

static void fill_screen(uint8_t *framebuffer, uint8_t color)
{
    for (int i = 0; i < UI_PIXELS; i++) {
        framebuffer[i] = color;
    }
}

static void fill_rect(uint8_t *framebuffer, int x, int y, int w, int h, uint8_t color)
{
    if (w <= 0 || h <= 0) {
        return;
    }

    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = (x + w) > UI_WIDTH ? UI_WIDTH : (x + w);
    int y1 = (y + h) > UI_HEIGHT ? UI_HEIGHT : (y + h);

    for (int yy = y0; yy < y1; yy++) {
        for (int xx = x0; xx < x1; xx++) {
            framebuffer[(yy * UI_WIDTH) + xx] = color;
        }
    }
}

static void rect_outline(uint8_t *framebuffer, int x, int y, int w, int h, uint8_t color)
{
    fill_rect(framebuffer, x, y, w, 1, color);
    fill_rect(framebuffer, x, y + h - 1, w, 1, color);
    fill_rect(framebuffer, x, y, 1, h, color);
    fill_rect(framebuffer, x + w - 1, y, 1, h, color);
}

static const uint8_t *get_glyph(char ch)
{
    if (ch >= 'a' && ch <= 'z') {
        ch = (char)(ch - ('a' - 'A'));
    }

    for (size_t i = 0; i < sizeof(font3x5) / sizeof(font3x5[0]); i++) {
        if (font3x5[i].c == ch) {
            return font3x5[i].rows;
        }
    }

    return get_glyph('?');
}

static void draw_char(uint8_t *framebuffer, int x, int y, char ch, uint8_t color, int scale)
{
    if (scale < 1) {
        scale = 1;
    }

    const uint8_t *glyph = get_glyph(ch);

    for (int row = 0; row < FONT_CHAR_H; row++) {
        for (int col = 0; col < FONT_CHAR_W; col++) {
            if (((glyph[row] >> (FONT_CHAR_W - 1 - col)) & 0x01) == 0) {
                continue;
            }

            for (int sy = 0; sy < scale; sy++) {
                for (int sx = 0; sx < scale; sx++) {
                    put_pixel(framebuffer, x + (col * scale) + sx, y + (row * scale) + sy, color);
                }
            }
        }
    }
}

static int text_width(const char *text, int scale)
{
    if (!text || !*text) {
        return 0;
    }

    const int adv = (FONT_CHAR_W + 1) * scale;
    int count = 0;

    while (text[count] != '\0') {
        count++;
    }

    return (count * adv) - scale;
}

static void draw_text(uint8_t *framebuffer, int x, int y, const char *text, uint8_t color, int scale)
{
    if (!text) {
        return;
    }

    int cursor_x = x;
    const int adv = (FONT_CHAR_W + 1) * scale;

    for (size_t i = 0; text[i] != '\0'; i++) {
        draw_char(framebuffer, cursor_x, y, text[i], color, scale);
        cursor_x += adv;
    }
}

static void draw_text_center(uint8_t *framebuffer, int y, const char *text, uint8_t color, int scale)
{
    int width = text_width(text, scale);
    int x = (UI_WIDTH - width) / 2;
    if (x < 0) {
        x = 0;
    }
    draw_text(framebuffer, x, y, text, color, scale);
}

static void draw_text_right(uint8_t *framebuffer, int right_x, int y, const char *text, uint8_t color, int scale)
{
    int width = text_width(text, scale);
    int x = right_x - width;
    if (x < 0) {
        x = 0;
    }
    draw_text(framebuffer, x, y, text, color, scale);
}

static int fit_text_scale(const char *text, int max_width, int max_scale, int min_scale)
{
    if (max_scale < min_scale) {
        return min_scale;
    }

    for (int scale = max_scale; scale >= min_scale; scale--) {
        if (text_width(text, scale) <= max_width) {
            return scale;
        }
    }

    return min_scale;
}

void display_view_render_home(uint8_t *framebuffer, const char *date_text,
                              const char *time_text, const char *profile,
                              int battery_percent, bool usb_connected,
                              bool ble_connected, const char *transport,
                              const char *volume_hint)
{
    char line[32];

    const uint8_t bg = rgb332(9, 19, 24);
    const uint8_t top = rgb332(18, 58, 64);
    const uint8_t panel = rgb332(18, 34, 40);
    const uint8_t panel2 = rgb332(28, 48, 54);
    const uint8_t linec = rgb332(74, 113, 111);
    const uint8_t text = rgb332(235, 244, 234);
    const uint8_t muted = rgb332(154, 184, 177);
    const uint8_t accent = rgb332(230, 194, 76);
    const uint8_t ok = rgb332(120, 226, 164);

    fill_screen(framebuffer, bg);
    fill_rect(framebuffer, 0, 0, UI_WIDTH, 58, top);
    fill_rect(framebuffer, 0, 52, UI_WIDTH, 8, rgb332(13, 36, 42));

    draw_text(framebuffer, 14, 9, date_text ? date_text : "--/--", muted, 2);
    draw_text_right(framebuffer, UI_WIDTH - 14, 7, time_text ? time_text : "--:--", text, 4);
    draw_text(framebuffer, 14, 39, "PANEL PRINCIPAL", accent, 1);

    fill_rect(framebuffer, 10, 70, 220, 48, panel);
    rect_outline(framebuffer, 10, 70, 220, 48, linec);
    draw_text(framebuffer, 20, 82, "PERFIL", muted, 2);
    draw_text_right(framebuffer, 218, 82, profile ? profile : "NUMPAD", text, 3);

    fill_rect(framebuffer, 10, 128, 104, 54, panel2);
    rect_outline(framebuffer, 10, 128, 104, 54, linec);
    draw_text(framebuffer, 20, 139, "BATERIA", muted, 1);
    if (battery_percent >= 0) {
        snprintf(line, sizeof(line), "%d%%", battery_percent);
    } else {
        snprintf(line, sizeof(line), "--%%");
    }
    draw_text(framebuffer, 20, 156, line, usb_connected ? ok : accent, 3);

    fill_rect(framebuffer, 126, 128, 104, 54, panel2);
    rect_outline(framebuffer, 126, 128, 104, 54, linec);
    draw_text(framebuffer, 136, 139, "HID", muted, 1);
    draw_text(framebuffer, 136, 156, transport ? transport : "IDLE", ble_connected ? ok : text, 2);

    fill_rect(framebuffer, 10, 192, 220, 34, panel);
    rect_outline(framebuffer, 10, 192, 220, 34, linec);
    draw_text(framebuffer, 20, 203, volume_hint ? volume_hint : "ENCODER VOLUMEN", accent, 2);
    draw_text_right(framebuffer, 224, 229, "PULSAR MENU", muted, 1);
}

void display_view_render_menu(uint8_t *framebuffer, const menu_model_t *menu)
{
    static const char *options[MENU_ITEM_COUNT] = {
        "CALCULADORA",
        "BLUETOOTH",
        "VOLVER PANEL",
    };

    const uint8_t bg = rgb332(12, 18, 26);
    const uint8_t top = rgb332(24, 46, 79);
    const uint8_t card = rgb332(28, 44, 63);
    const uint8_t card_border = rgb332(56, 84, 116);
    const uint8_t selected = rgb332(245, 188, 64);
    const uint8_t selected_text = rgb332(18, 18, 18);
    const uint8_t normal_text = rgb332(240, 245, 250);

    fill_screen(framebuffer, bg);
    fill_rect(framebuffer, 0, 0, UI_WIDTH, 42, top);

    draw_text_center(framebuffer, 8, "MENU", normal_text, 3);
    draw_text_center(framebuffer, 30, "HERRAMIENTAS", rgb332(200, 222, 250), 1);

    const int card_h = 40;
    const int gap = 8;
    const int first_y = 50;

    for (int i = 0; i < MENU_ITEM_COUNT; i++) {
        bool is_selected = (menu && menu->selected == i);

        int y = first_y + (i * (card_h + gap));
        uint8_t box_color = is_selected ? selected : card;
        uint8_t text_color = is_selected ? selected_text : normal_text;

        fill_rect(framebuffer, 14, y, 212, card_h, box_color);
        rect_outline(framebuffer, 14, y, 212, card_h, is_selected ? rgb332(255, 230, 150) : card_border);

        int text_y = y + 13;
        int text_x = 22;
        draw_text(framebuffer, text_x, text_y, options[i], text_color, 2);
    }

    draw_text(framebuffer, 14, 230, "GIRA MOVER", rgb332(180, 196, 214), 1);
    draw_text(framebuffer, 145, 230, "PULSAR ENTRAR", rgb332(210, 226, 245), 1);
}

void display_view_render_bluetooth(uint8_t *framebuffer, bool bt_ready, bool bt_pairing_enabled, bool bt_connected,
                                   const char *device_name, const char *action_label)
{
    const uint8_t bg = rgb332(14, 24, 40);
    const uint8_t top = rgb332(21, 58, 102);
    const uint8_t text = rgb332(237, 246, 255);
    const uint8_t help = rgb332(200, 224, 248);

    fill_screen(framebuffer, bg);
    fill_rect(framebuffer, 0, 0, UI_WIDTH, 42, top);

    draw_text_center(framebuffer, 10, "BLUETOOTH", text, 3);

    if (!bt_ready) {
        draw_text(framebuffer, 16, 82, "BT HID: NO DISPONIBLE", text, 2);
        draw_text(framebuffer, 16, 124, "REVISA SDKCONFIG BT", help, 1);
        draw_text(framebuffer, 16, 148, "GIRA: VOLVER", help, 1);
        return;
    }

    draw_text(framebuffer, 16, 70, bt_connected ? "ESTADO: CONECTADO" : "ESTADO: DESCONECTADO", text, 2);
    draw_text(framebuffer, 16, 106, bt_pairing_enabled ? "PAIRING: ON" : "PAIRING: OFF", text, 2);
    draw_text(framebuffer, 16, 138, "DISP:", help, 2);
    draw_text(framebuffer, 74, 138, device_name ? device_name : "SIN DISPOSITIVO", text, 1);

    draw_text(framebuffer, 16, 178, action_label ? action_label : "PULSAR CAMBIA", help, 1);
    draw_text(framebuffer, 16, 204, "GIRA PARA VOLVER", help, 1);
}

void display_view_render_system_info(uint8_t *framebuffer, int frame_count, bool gif_available)
{
    char line[32];

    const uint8_t bg = rgb332(16, 31, 23);
    const uint8_t top = rgb332(34, 79, 56);
    const uint8_t text = rgb332(237, 248, 241);

    fill_screen(framebuffer, bg);
    fill_rect(framebuffer, 0, 0, UI_WIDTH, 42, top);

    draw_text_center(framebuffer, 10, "INFO SISTEMA", text, 3);

    snprintf(line, sizeof(line), "FRAMES DISP: %d", frame_count);
    draw_text(framebuffer, 22, 78, line, text, 2);

    draw_text(framebuffer, 22, 116, gif_available ? "GIF: OK" : "GIF: FALTA", text, 2);
    draw_text(framebuffer, 22, 154, "ESP32 + ST7789", text, 2);
    draw_text(framebuffer, 22, 200, "SELECT VOLVER", rgb332(180, 233, 200), 2);
}

void display_view_render_placeholder(uint8_t *framebuffer, const char *title, const char *line1, const char *line2)
{
    const uint8_t bg = rgb332(27, 22, 16);
    const uint8_t top = rgb332(83, 58, 31);
    const uint8_t text = rgb332(248, 238, 223);

    fill_screen(framebuffer, bg);
    fill_rect(framebuffer, 0, 0, UI_WIDTH, 42, top);

    draw_text_center(framebuffer, 10, title ? title : "PANTALLA", text, 3);
    draw_text(framebuffer, 22, 84, line1 ? line1 : "", text, 2);
    draw_text(framebuffer, 22, 122, line2 ? line2 : "", text, 2);
    draw_text(framebuffer, 22, 200, "SELECT VOLVER", rgb332(233, 214, 184), 2);
}

void display_view_render_calculator(uint8_t *framebuffer, const char *entry,
                                    const char *stack0, const char *stack1,
                                    const char *stack2, bool advanced_mode,
                                    bool usb_connected,
                                    bool has_error)
{
    const uint8_t bg = rgb332(14, 18, 24);
    const uint8_t panel = rgb332(20, 28, 38);
    const uint8_t panel_line = rgb332(78, 96, 116);
    const uint8_t display_text = rgb332(224, 238, 208);
    const uint8_t display_dim = rgb332(156, 176, 188);
    const uint8_t accent = rgb332(196, 226, 138);
    const uint8_t err = rgb332(255, 110, 110);

    const char *s1 = (stack0 && stack0[0]) ? stack0 : "-";
    const char *s2 = (stack1 && stack1[0]) ? stack1 : "-";
    const char *s3 = (stack2 && stack2[0]) ? stack2 : "-";
    const char *result = (entry && entry[0]) ? entry : "0";
    const char *mode_label = advanced_mode ? "ADV" : "BAS";

    const int right_x = UI_WIDTH - 14;
    const int row_label_x = 14;
    const int row_value_y0 = 54;
    const int row_step = 32;
    const int status_y = 10;
    const int status_h = 20;

    fill_screen(framebuffer, bg);

    fill_rect(framebuffer, 4, 4, 232, 232, panel);
    rect_outline(framebuffer, 4, 4, 232, 232, panel_line);

    fill_rect(framebuffer, 10, status_y, 220, status_h, rgb332(15, 22, 31));
    rect_outline(framebuffer, 10, status_y, 220, status_h, panel_line);

    rect_outline(framebuffer, 16, status_y + 5, 24, 10, accent);
    fill_rect(framebuffer, 18, status_y + 7, 16, 6, accent);
    fill_rect(framebuffer, 40, status_y + 8, 3, 4, accent);

    if (usb_connected) {
        /* Rayo de carga dentro del icono de bateria */
        fill_rect(framebuffer, 24, status_y + 6, 2, 3, panel);
        fill_rect(framebuffer, 22, status_y + 9, 4, 3, panel);
        fill_rect(framebuffer, 24, status_y + 12, 2, 2, panel);
    }

    draw_text(framebuffer, 50, status_y + 4, "DEG", accent, 2);
    draw_text(framebuffer, 104, status_y + 4, "MODO", display_dim, 2);
    draw_text(framebuffer, 160, status_y + 4, mode_label, accent, 2);

    draw_text(framebuffer, row_label_x, row_value_y0, "S3:", display_dim, 3);
    draw_text_right(framebuffer, right_x, row_value_y0, s3, display_text, 4);

    draw_text(framebuffer, row_label_x, row_value_y0 + row_step, "S2:", display_dim, 3);
    draw_text_right(framebuffer, right_x, row_value_y0 + row_step, s2, display_text, 4);

    draw_text(framebuffer, row_label_x, row_value_y0 + (row_step * 2), "S1:", display_dim, 3);
    draw_text_right(framebuffer, right_x, row_value_y0 + (row_step * 2), s1, display_text, 4);

    fill_rect(framebuffer, 12, 146, 216, 2, panel_line);

    draw_text(framebuffer, row_label_x, 154, "RES:", display_dim, 2);
    if (has_error) {
        draw_text(framebuffer, 176, 154, "ERR", err, 2);
    }

    const int result_scale = fit_text_scale(result, 204, 7, 4);
    const int result_y = 178;
    const uint8_t result_color = has_error ? err : accent;

    draw_text_right(framebuffer, right_x, result_y, result, result_color, result_scale);

    {
        int cursor_x = right_x + 2;
        int cursor_h = FONT_CHAR_H * result_scale;
        if (cursor_x < (UI_WIDTH - 2)) {
            fill_rect(framebuffer, cursor_x, result_y, 6, cursor_h, result_color);
        }
    }
}
