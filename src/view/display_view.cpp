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
    { '-', { 0, 0, 7, 0, 0 } },
    { '+', { 0, 2, 7, 2, 0 } },
    { '.', { 0, 0, 0, 0, 2 } },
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

void display_view_render_menu(uint8_t *framebuffer, const menu_model_t *menu, bool gif_available)
{
    static const char *options[MENU_ITEM_COUNT] = {
        "REPRODUCIR GIF",
        "CALCULADORA",
    };

    const uint8_t bg = rgb332(12, 18, 26);
    const uint8_t top = rgb332(24, 46, 79);
    const uint8_t card = rgb332(28, 44, 63);
    const uint8_t card_border = rgb332(56, 84, 116);
    const uint8_t selected = rgb332(245, 188, 64);
    const uint8_t selected_text = rgb332(18, 18, 18);
    const uint8_t normal_text = rgb332(240, 245, 250);
    const uint8_t disabled = rgb332(70, 70, 70);

    fill_screen(framebuffer, bg);
    fill_rect(framebuffer, 0, 0, UI_WIDTH, 42, top);

    draw_text_center(framebuffer, 8, "MENU", normal_text, 3);
    draw_text_center(framebuffer, 30, "GIF + CALCULADORA", rgb332(200, 222, 250), 1);

    const int card_h = 40;
    const int gap = 8;
    const int first_y = 50;

    for (int i = 0; i < MENU_ITEM_COUNT; i++) {
        bool is_selected = (menu && menu->selected == i);
        bool is_disabled = (i == MENU_ITEM_PLAY_GIF && !gif_available);

        int y = first_y + (i * (card_h + gap));
        uint8_t box_color = is_selected ? selected : card;
        uint8_t text_color = is_selected ? selected_text : normal_text;

        if (is_disabled) {
            box_color = rgb332(42, 42, 42);
            text_color = rgb332(146, 146, 146);
        }

        fill_rect(framebuffer, 14, y, 212, card_h, box_color);
        rect_outline(framebuffer, 14, y, 212, card_h, is_selected ? rgb332(255, 230, 150) : card_border);

        int text_y = y + 13;
        int text_x = 22;
        draw_text(framebuffer, text_x, text_y, options[i], text_color, 2);

        if (is_disabled) {
            draw_text(framebuffer, 152, text_y + 14, "SIN FRAMES", disabled, 1);
        }
    }

    draw_text(framebuffer, 14, 230, "GIRA MOVER", rgb332(180, 196, 214), 1);
    draw_text(framebuffer, 145, 230, "PULSAR", rgb332(210, 226, 245), 1);
}

void display_view_render_bluetooth(uint8_t *framebuffer, bool bt_ready, bool bt_pairing_enabled, bool bt_connected)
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
        draw_text(framebuffer, 16, 148, "SELECT O GIRO: VOLVER", help, 1);
        return;
    }

    draw_text(framebuffer, 16, 70, bt_connected ? "ESTADO: CONECTADO" : "ESTADO: DESCONECTADO", text, 2);
    draw_text(framebuffer, 16, 106, bt_pairing_enabled ? "PAIRING: ON" : "PAIRING: OFF", text, 2);

    if (bt_connected) {
        draw_text(framebuffer, 16, 152, "GIRA: SCROLL HID", help, 1);
        draw_text(framebuffer, 16, 176, "SELECT: VOLVER", help, 1);
    } else {
        draw_text(framebuffer, 16, 152, "SELECT CAMBIA PAIRING", help, 1);
        draw_text(framebuffer, 16, 176, "GIRA PARA VOLVER", help, 1);
    }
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

void display_view_render_calculator(uint8_t *framebuffer, const char *expr, const char *result, bool has_error)
{
    const uint8_t bg = rgb332(10, 18, 14);
    const uint8_t top = rgb332(22, 68, 50);
    const uint8_t panel = rgb332(20, 34, 28);
    const uint8_t border = rgb332(56, 92, 76);
    const uint8_t text = rgb332(238, 248, 242);
    const uint8_t err = rgb332(252, 118, 118);
    const uint8_t ok = rgb332(152, 230, 174);

    fill_screen(framebuffer, bg);
    fill_rect(framebuffer, 0, 0, UI_WIDTH, 42, top);

    draw_text_center(framebuffer, 10, "CALCULADORA", text, 3);

    fill_rect(framebuffer, 10, 52, 220, 56, panel);
    rect_outline(framebuffer, 10, 52, 220, 56, border);
    draw_text(framebuffer, 16, 60, "EXPR:", rgb332(188, 220, 202), 1);
    draw_text(framebuffer, 16, 78, (expr && expr[0]) ? expr : "0", text, 2);

    fill_rect(framebuffer, 10, 118, 220, 50, panel);
    rect_outline(framebuffer, 10, 118, 220, 50, border);
    draw_text(framebuffer, 16, 126, "RESULT:", rgb332(188, 220, 202), 1);
    draw_text(framebuffer, 16, 142, (result && result[0]) ? result : "-", has_error ? err : ok, 2);

    draw_text(framebuffer, 12, 178, "MATRIZ: DIGITOS + - * /", rgb332(180, 204, 190), 1);
    draw_text(framebuffer, 12, 192, "ENTER CALCULA", rgb332(180, 204, 190), 1);
    draw_text(framebuffer, 12, 206, "= LIMPIA", rgb332(180, 204, 190), 1);
    draw_text(framebuffer, 12, 220, "SELECT VOLVER", rgb332(214, 230, 220), 1);
}
