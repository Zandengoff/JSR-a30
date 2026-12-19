/* First-run setup renderer: dark screen, game graffiti background, logo and
 * green progress bar, styled after the JGR Portable A30 setup. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "jsr_setup_ui.h"

static inline uint32_t px(unsigned r, unsigned g, unsigned b, unsigned a) {
    return (r & 255u) | ((g & 255u) << 8) | ((b & 255u) << 16) | ((a & 255u) << 24);
}
static inline unsigned red(uint32_t c) { return c & 255u; }
static inline unsigned green(uint32_t c) { return (c >> 8) & 255u; }
static inline unsigned blue(uint32_t c) { return (c >> 16) & 255u; }
static inline unsigned alpha(uint32_t c) { return (c >> 24) & 255u; }

static void blend(uint32_t *dst, uint32_t src, unsigned opacity) {
    unsigned sa = alpha(src) * opacity / 255u;
    if (!sa) return;
    if (sa >= 255u) { *dst = src | 0xff000000u; return; }
    unsigned ia = 255u - sa;
    unsigned r = (red(src) * sa + red(*dst) * ia) / 255u;
    unsigned g = (green(src) * sa + green(*dst) * ia) / 255u;
    unsigned b = (blue(src) * sa + blue(*dst) * ia) / 255u;
    *dst = px(r, g, b, 255);
}
static void put(JsrSetupUi *ui, int x, int y, uint32_t color) {
    if (x < 0 || y < 0 || x >= JSR_UI_W || y >= JSR_UI_H) return;
    blend(&ui->pixels[y * JSR_UI_W + x], color, 255);
}

static const char MICRO_CHARSET[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:.-!/_";
static const char *MICRO_GLYPHS[][7] = {
    { "..#..", ".#.#.", "#...#", "#...#", "#####", "#...#", "#...#" },
    { "####.", "#...#", "#...#", "####.", "#...#", "#...#", "####." },
    { ".###.", "#...#", "#....", "#....", "#....", "#...#", ".###." },
    { "####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####." },
    { "#####", "#....", "#....", "####.", "#....", "#....", "#####" },
    { "#####", "#....", "#....", "####.", "#....", "#....", "#...." },
    { ".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".###." },
    { "#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#" },
    { "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "#####" },
    { "..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##.." },
    { "#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#" },
    { "#....", "#....", "#....", "#....", "#....", "#....", "#####" },
    { "#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#" },
    { "#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#", "#...#" },
    { ".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###." },
    { "####.", "#...#", "#...#", "####.", "#....", "#....", "#...." },
    { ".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#" },
    { "####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#" },
    { ".####", "#....", "#....", ".###.", "....#", "....#", "####." },
    { "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.." },
    { "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###." },
    { "#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.." },
    { "#...#", "#...#", "#...#", "#.#.#", "#.#.#", "##.##", "#...#" },
    { "#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#" },
    { "#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.." },
    { "#####", "....#", "...#.", "..#..", ".#...", "#....", "#####" },
    { ".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###." },
    { "..#..", ".##..", "..#..", "..#..", "..#..", "..#..", "#####" },
    { ".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####" },
    { ".###.", "#...#", "....#", "..##.", "....#", "#...#", ".###." },
    { "...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#." },
    { "#####", "#....", "####.", "....#", "....#", "#...#", ".###." },
    { ".###.", "#....", "####.", "#...#", "#...#", "#...#", ".###." },
    { "#####", "....#", "...#.", "..#..", "..#..", "..#..", "..#.." },
    { ".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###." },
    { ".###.", "#...#", "#...#", ".####", "....#", "....#", ".###." },
    { ".....", "..#..", "..#..", ".....", "..#..", "..#..", "....." },
    { ".....", ".....", ".....", ".....", ".....", ".##..", ".##.." },
    { ".....", ".....", ".....", ".###.", ".....", ".....", "....." },
    { "..#..", "..#..", "..#..", "..#..", "..#..", ".....", "..#.." },
    { "....#", "...#.", "..#..", ".#...", "#....", ".....", "....." },
    { ".....", ".....", ".....", ".....", ".....", ".....", "#####" },
};


static int micro_index(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    const char *p = c ? strchr(MICRO_CHARSET, c) : NULL;
    return p ? (int)(p - MICRO_CHARSET) : -1;
}
static void draw_micro(JsrSetupUi *ui, int x, int y, int scale, uint32_t color, char c) {
    int index = micro_index(c);
    if (index < 0) return;
    for (int row = 0; row < 7; row++)
        for (int col = 0; col < 5; col++)
            if (MICRO_GLYPHS[index][row][col] == '#')
                for (int sy = 0; sy < scale; sy++)
                    for (int sx = 0; sx < scale; sx++)
                        put(ui, x + col * scale + sx, y + row * scale + sy, color);
}

int jsr_ui_init(JsrSetupUi *ui) {
    memset(ui, 0, sizeof *ui);
    ui->pixels = calloc((size_t)JSR_UI_W * JSR_UI_H, 4);
    ui->background = calloc((size_t)JSR_UI_W * JSR_UI_H, 4);
    return ui->pixels && ui->background ? 0 : -1;
}
void jsr_ui_free(JsrSetupUi *ui) {
    free(ui->pixels); free(ui->background); free(ui->logo);
    memset(ui, 0, sizeof *ui);
}
void jsr_ui_clear(JsrSetupUi *ui, uint32_t color) {
    for (int i = 0; i < JSR_UI_W * JSR_UI_H; i++) ui->pixels[i] = color;
}
void jsr_ui_reset(JsrSetupUi *ui) {
    memcpy(ui->pixels, ui->background, (size_t)JSR_UI_W * JSR_UI_H * 4);
}
void jsr_ui_rect(JsrSetupUi *ui, int x, int y, int w, int h, uint32_t color) {
    if (w < 0) { x += w; w = -w; }
    if (h < 0) { y += h; h = -h; }
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++) put(ui, xx, yy, color);
}
void jsr_ui_frame(JsrSetupUi *ui, int x, int y, int w, int h, int t, uint32_t color) {
    jsr_ui_rect(ui, x, y, w, t, color);
    jsr_ui_rect(ui, x, y + h - t, w, t, color);
    jsr_ui_rect(ui, x, y, t, h, color);
    jsr_ui_rect(ui, x + w - t, y, t, h, color);
}
int jsr_ui_text_width(const char *text, int scale) {
    if (!text) return 0;
    if (scale < 1) scale = 1;
    return (int)strlen(text) * 6 * scale;
}
void jsr_ui_text(JsrSetupUi *ui, int x, int y, int scale, uint32_t color, const char *text) {
    if (!ui || !text || scale < 1) return;
    int cx = x;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        draw_micro(ui, cx, y, scale, color, (char)*p);
        cx += 6 * scale;
    }
}
void jsr_ui_text_center(JsrSetupUi *ui, int y, int scale, uint32_t color, const char *text) {
    int w = jsr_ui_text_width(text, scale);
    jsr_ui_text(ui, (JSR_UI_W - w) / 2, y, scale, color, text);
}
void jsr_ui_logo(JsrSetupUi *ui, int x, int y, int width) {
    if (!ui->logo || ui->logo_w <= 0 || ui->logo_h <= 0 || width <= 0) return;
    int height = width * ui->logo_h / ui->logo_w;
    for (int dy = 0; dy < height; dy++) {
        int sy = dy * ui->logo_h / height;
        for (int dx = 0; dx < width; dx++) {
            int sx = dx * ui->logo_w / width;
            uint32_t s = ui->logo[sy * ui->logo_w + sx];
            if (!alpha(s)) continue;
            if (x + dx < 0 || y + dy < 0 || x + dx >= JSR_UI_W || y + dy >= JSR_UI_H) continue;
            blend(&ui->pixels[(y + dy) * JSR_UI_W + x + dx], s, 255);
        }
    }
}
void jsr_ui_progress(JsrSetupUi *ui, int x, int y, int w, int h, unsigned percent) {
    if (percent > 100) percent = 100;
    jsr_ui_rect(ui, x, y, w, h, px(2, 12, 6, 255));
    jsr_ui_frame(ui, x, y, w, h, 2, px(0, 78, 22, 255));
    int inner = w - 8;
    int fill = inner * (int)percent / 100;
    if (fill > 0) {
        jsr_ui_rect(ui, x + 4, y + 4, fill, h - 8, px(0, 255, 51, 255));
        jsr_ui_rect(ui, x + 4, y + 4, fill, 2, px(160, 255, 170, 255));
    }
    if (fill < inner) jsr_ui_rect(ui, x + 4 + fill, y + 3, 2, h - 6, px(0, 255, 51, 255));
}
